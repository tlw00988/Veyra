#include "core/minecraft/VersionMeta.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSysInfo>

namespace {

QString platformOsName()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("osx");
#else
    return QStringLiteral("linux");
#endif
}

QString platformOsArch()
{
    const QString arch = QSysInfo::currentCpuArchitecture();
    if (arch == QLatin1String("i386") || arch == QLatin1String("i686"))
        return QStringLiteral("x86");
    if (arch == QLatin1String("arm64") || arch == QLatin1String("aarch64"))
        return QStringLiteral("arm64");
    return arch;
}

QString platformOsVersion()
{
#if defined(Q_OS_LINUX)
    return QSysInfo::kernelVersion();
#else
    return QSysInfo::productVersion();
#endif
}

qint64 jsonSize(const QJsonValue &value)
{
    return static_cast<qint64>(value.toDouble());
}

LibraryDownload parseDownload(const QJsonObject &object)
{
    LibraryDownload download;
    download.path = object.value(QStringLiteral("path")).toString();
    download.url = object.value(QStringLiteral("url")).toString();
    download.sha1 = object.value(QStringLiteral("sha1")).toString();
    download.size = jsonSize(object.value(QStringLiteral("size")));
    return download;
}

void addUnique(QVector<LibraryDownload> *downloads, const LibraryDownload &download)
{
    if (!download.isValid())
        return;
    for (const LibraryDownload &existing : *downloads) {
        if (existing.path == download.path)
            return;
    }
    downloads->append(download);
}

} // namespace

QVector<Rule> parseRules(const QJsonArray &array)
{
    QVector<Rule> rules;
    rules.reserve(array.size());
    for (const QJsonValue &value : array) {
        const QJsonObject object = value.toObject();
        Rule rule;
        rule.action = object.value(QStringLiteral("action")).toString();
        const QJsonObject os = object.value(QStringLiteral("os")).toObject();
        rule.osName = os.value(QStringLiteral("name")).toString();
        rule.osArch = os.value(QStringLiteral("arch")).toString();
        rule.osVersion = os.value(QStringLiteral("version")).toString();
        const QJsonObject features = object.value(QStringLiteral("features")).toObject();
        for (auto it = features.constBegin(); it != features.constEnd(); ++it)
            rule.features.insert(it.key(), it.value().toBool());
        rules.append(rule);
    }
    return rules;
}

bool Rule::matches(const QString &currentOs, const QString &currentArch,
                   const QHash<QString, bool> &currentFeatures,
                   const QString &currentOsVersion) const
{
    if (!osName.isEmpty() && osName != currentOs)
        return false;
    if (!osArch.isEmpty() && osArch != currentArch)
        return false;
    if (!osVersion.isEmpty()) {
        // Mojang currently uses a plain prefix/regex here for rare legacy rules.
        const QRegularExpression expression(osVersion);
        if (expression.isValid()) {
            if (!expression.match(currentOsVersion).hasMatch())
                return false;
        } else if (!currentOsVersion.startsWith(osVersion)) {
            return false;
        }
    }
    for (auto it = features.constBegin(); it != features.constEnd(); ++it) {
        if (currentFeatures.value(it.key(), false) != it.value())
            return false;
    }
    return true;
}

bool rulesAllow(const QVector<Rule> &rules, const QString &osName, const QString &osArch,
                const QHash<QString, bool> &features, const QString &osVersion)
{
    if (rules.isEmpty())
        return true;

    bool allowed = false;
    for (const Rule &rule : rules) {
        if (!rule.matches(osName, osArch, features, osVersion))
            continue;
        if (rule.action == QLatin1String("disallow"))
            return false;
        if (rule.action.isEmpty() || rule.action == QLatin1String("allow"))
            allowed = true;
    }
    return allowed;
}

Platform Platform::current()
{
    Platform platform;
    platform.osName = platformOsName();
    platform.osArch = platformOsArch();
    platform.osVersion = platformOsVersion();
    platform.features = {
        {QStringLiteral("is_demo_user"), false},
        {QStringLiteral("has_custom_resolution"), false},
        {QStringLiteral("has_quick_plays_support"), false},
        {QStringLiteral("is_quick_play_singleplayer"), false},
        {QStringLiteral("is_quick_play_multiplayer"), false},
        {QStringLiteral("is_quick_play_realms"), false},
    };
    return platform;
}

Library Library::parse(const QJsonObject &object)
{
    Library library;
    library.name = object.value(QStringLiteral("name")).toString();

    const QStringList parts = library.name.split(QLatin1Char(':'));
    if (parts.size() >= 3) {
        library.groupId = parts.at(0);
        library.artifactId = parts.at(1);
        library.version = parts.at(2);
    }
    if (parts.size() >= 4)
        library.classifier = parts.at(3);

    library.rules = parseRules(object.value(QStringLiteral("rules")).toArray());

    const QJsonObject downloads = object.value(QStringLiteral("downloads")).toObject();
    library.artifact = parseDownload(downloads.value(QStringLiteral("artifact")).toObject());
    const QJsonObject classifiers = downloads.value(QStringLiteral("classifiers")).toObject();
    for (auto it = classifiers.constBegin(); it != classifiers.constEnd(); ++it)
        library.classifiers.insert(it.key(), parseDownload(it.value().toObject()));

    const QJsonObject natives = object.value(QStringLiteral("natives")).toObject();
    for (auto it = natives.constBegin(); it != natives.constEnd(); ++it)
        library.natives.insert(it.key(), it.value().toString());

    return library;
}

bool Library::allowed(const QString &osName, const QString &osArch,
                      const QHash<QString, bool> &features, const QString &osVersion) const
{
    return rulesAllow(rules, osName, osArch, features, osVersion);
}

bool Library::isNativeClassifier() const
{
    return classifier.startsWith(QLatin1String("natives-"));
}

bool Library::requiresExtraction() const
{
    return isNativeClassifier() || !natives.isEmpty();
}

QString Library::nativeClassifierFor(const QString &osName) const
{
    QString classifierName;
    if (natives.contains(osName))
        classifierName = natives.value(osName);
    else if (isNativeClassifier())
        classifierName = classifier;
    // Old (pre-1.8) Windows metadata parameterizes the classifier by
    // architecture: "natives-windows-${arch}" resolves to the 32 or 64
    // entry of the classifiers map.
    if (classifierName.contains(QLatin1String("${arch}"))) {
        const QString arch = QSysInfo::currentCpuArchitecture() == QLatin1String("x86")
            ? QStringLiteral("32")
            : QStringLiteral("64");
        classifierName.replace(QLatin1String("${arch}"), arch);
    }
    return classifierName;
}

LibraryDownload Library::nativeDownloadFor(const QString &osName) const
{
    const QString nativeClassifier = nativeClassifierFor(osName);
    if (nativeClassifier.isEmpty())
        return {};

    if (classifiers.contains(nativeClassifier))
        return classifiers.value(nativeClassifier);

    // Since 1.19 many native jars are declared as ordinary artifacts with a
    // "natives-linux" classifier in the Maven name.
    if (classifier == nativeClassifier && isNativeClassifier())
        return artifact;

    return {};
}

QVector<LibraryDownload> Library::downloadsFor(const QString &osName) const
{
    QVector<LibraryDownload> result;
    addUnique(&result, artifact);
    addUnique(&result, nativeDownloadFor(osName));

    // Some metadata declares classifier downloads without a "natives" map.
    if (nativeClassifierFor(osName).isEmpty()) {
        for (auto it = classifiers.constBegin(); it != classifiers.constEnd(); ++it) {
            if (it.key().startsWith(QLatin1String("natives-")))
                addUnique(&result, it.value());
        }
    }
    return result;
}

VersionMeta VersionMeta::parse(const QByteArray &json, QString *error)
{
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("Invalid version metadata: %1").arg(parseError.errorString());
        return {};
    }
    return parseObject(doc.object(), error);
}

VersionMeta VersionMeta::parseObject(const QJsonObject &object, QString *error)
{
    VersionMeta meta;
    meta.id = object.value(QStringLiteral("id")).toString();
    meta.type = object.value(QStringLiteral("type")).toString();
    meta.mainClass = object.value(QStringLiteral("mainClass")).toString();
    meta.assets = object.value(QStringLiteral("assets")).toString();
    meta.releaseTime = object.value(QStringLiteral("releaseTime")).toString();
    meta.minimumLauncherVersion =
        object.value(QStringLiteral("minimumLauncherVersion")).toInt();

    const QJsonObject javaVersion = object.value(QStringLiteral("javaVersion")).toObject();
    meta.javaComponent = javaVersion.value(QStringLiteral("component")).toString();
    if (javaVersion.contains(QStringLiteral("majorVersion")))
        meta.javaMajorVersion = javaVersion.value(QStringLiteral("majorVersion")).toInt();

    const QJsonObject downloads = object.value(QStringLiteral("downloads")).toObject();
    meta.client = parseDownload(downloads.value(QStringLiteral("client")).toObject());
    // Client/server download objects carry no path; the launcher derives it.
    if (meta.client.path.isEmpty() && !meta.client.url.isEmpty())
        meta.client.path = meta.id + QStringLiteral(".jar");
    meta.clientVersionId = meta.id;
    meta.server = parseDownload(downloads.value(QStringLiteral("server")).toObject());
    if (meta.server.path.isEmpty() && !meta.server.url.isEmpty())
        meta.server.path = meta.id + QStringLiteral("-server.jar");

    const QJsonObject assetIndex = object.value(QStringLiteral("assetIndex")).toObject();
    meta.assetIndex.id = assetIndex.value(QStringLiteral("id")).toString();
    meta.assetIndex.url = assetIndex.value(QStringLiteral("url")).toString();
    meta.assetIndex.sha1 = assetIndex.value(QStringLiteral("sha1")).toString();
    meta.assetIndex.size = jsonSize(assetIndex.value(QStringLiteral("size")));
    meta.assetIndex.totalSize = jsonSize(assetIndex.value(QStringLiteral("totalSize")));

    const QJsonObject logging = object.value(QStringLiteral("logging")).toObject();
    const QJsonObject clientLogging = logging.value(QStringLiteral("client")).toObject();
    const QJsonObject loggingFile = clientLogging.value(QStringLiteral("file")).toObject();
    meta.logging.file.id = loggingFile.value(QStringLiteral("id")).toString();
    meta.logging.file.url = loggingFile.value(QStringLiteral("url")).toString();
    meta.logging.file.sha1 = loggingFile.value(QStringLiteral("sha1")).toString();
    meta.logging.file.size = jsonSize(loggingFile.value(QStringLiteral("size")));
    meta.logging.argument = clientLogging.value(QStringLiteral("argument")).toString();
    meta.logging.type = clientLogging.value(QStringLiteral("type")).toString();

    const QJsonObject arguments = object.value(QStringLiteral("arguments")).toObject();
    meta.jvmArguments = arguments.value(QStringLiteral("jvm")).toArray();
    meta.gameArguments = arguments.value(QStringLiteral("game")).toArray();
    meta.legacyMinecraftArguments =
        object.value(QStringLiteral("minecraftArguments")).toString();

    const QJsonArray libraries = object.value(QStringLiteral("libraries")).toArray();
    meta.libraries.reserve(libraries.size());
    for (const QJsonValue &value : libraries)
        meta.libraries.append(Library::parse(value.toObject()));

    if (meta.id.isEmpty() || meta.mainClass.isEmpty()) {
        if (error)
            *error = QStringLiteral("Version metadata is missing an id or main class.");
        return {};
    }
    return meta;
}

VersionMeta VersionMeta::merge(const VersionMeta &parent, const VersionMeta &child)
{
    VersionMeta result = child;
    if (!result.id.isEmpty())
        result.id = child.id;
    else
        result.id = parent.id;

    // The client jar, the assets and the logging come from the parent.
    result.client = parent.client;
    result.server = parent.server;
    result.clientVersionId = parent.clientVersionId.isEmpty() ? parent.id
                                                              : parent.clientVersionId;
    result.assets = parent.assets;
    result.assetIndex = parent.assetIndex;
    result.logging = parent.logging;
    result.javaComponent = parent.javaComponent;
    result.javaMajorVersion = parent.javaMajorVersion;
    result.minimumLauncherVersion = parent.minimumLauncherVersion;
    result.releaseTime = child.releaseTime.isEmpty() ? parent.releaseTime : child.releaseTime;
    if (result.type.isEmpty())
        result.type = parent.type;

    // The libraries of both versions are used; a library of the child wins.
    QVector<Library> libraries = parent.libraries;
    for (const Library &library : child.libraries) {
        bool replaced = false;
        for (int i = 0; i < libraries.size(); ++i) {
            if (libraries.at(i).name == library.name) {
                libraries[i] = library;
                replaced = true;
                break;
            }
        }
        if (!replaced)
            libraries.append(library);
    }
    result.libraries = libraries;

    // The arguments of the parent come first, the child appends its own.
    if (parent.hasModernArguments()) {
        QJsonArray jvm = parent.jvmArguments;
        for (const QJsonValue &value : child.jvmArguments)
            jvm.append(value);
        result.jvmArguments = jvm;

        QJsonArray game = parent.gameArguments;
        for (const QJsonValue &value : child.gameArguments)
            game.append(value);
        result.gameArguments = game;
        result.legacyMinecraftArguments.clear();
    } else if (!child.hasModernArguments() && !parent.legacyMinecraftArguments.isEmpty()) {
        result.legacyMinecraftArguments = parent.legacyMinecraftArguments;
    }
    if (!child.mainClass.isEmpty())
        result.mainClass = child.mainClass;
    else
        result.mainClass = parent.mainClass;

    return result;
}

QVector<const Library *> VersionMeta::allowedLibraries(const Platform &platform) const
{
    QVector<const Library *> result;
    for (const Library &library : libraries) {
        if (library.allowed(platform.osName, platform.osArch, platform.features,
                            platform.osVersion))
            result.append(&library);
    }
    return result;
}

bool VersionMeta::usesSplitNatives() const
{
    for (const QJsonValue &value : jvmArguments) {
        QStringList values;
        if (value.isString()) {
            values.append(value.toString());
        } else {
            const QJsonValue argumentValue = value.toObject().value(QStringLiteral("value"));
            if (argumentValue.isString())
                values.append(argumentValue.toString());
            else if (argumentValue.isArray()) {
                for (const QJsonValue &item : argumentValue.toArray())
                    values.append(item.toString());
            }
        }
        for (const QString &argument : values) {
            if (argument.contains(QLatin1String("${natives_directory}/java")))
                return true;
        }
    }
    return false;
}

QString VersionMeta::nativesRootDir(const QString &versionsDir) const
{
    // The natives belong to the version that owns the client jar.
    const QString versionId = clientVersionId.isEmpty() ? id : clientVersionId;
    return QDir(versionsDir).filePath(versionId + QStringLiteral("/natives"));
}

QString VersionMeta::nativesExtractionDir(const QString &versionsDir) const
{
    const QString root = nativesRootDir(versionsDir);
    return usesSplitNatives() ? QDir(root).filePath(QStringLiteral("java")) : root;
}

QStringList VersionMeta::classpath(const QString &libraryDir, const QString &versionsDir,
                                    const Platform &platform) const
{
    const QDir librariesDir(libraryDir);
    const bool splitNatives = usesSplitNatives();
    QStringList entries;
    for (const Library *library : allowedLibraries(platform)) {
        // In the split layout LWJGL resolves its own native jars from the
        // classpath. Older versions load natives strictly from java.library.path.
        if (library->isNativeClassifier() && !splitNatives)
            continue;
        // A library without a download URL was already installed by a mod
        // loader (the patched client jar of Forge for example) and still
        // belongs on the classpath.
        if (library->artifact.path.isEmpty())
            continue;
        entries.append(librariesDir.filePath(library->artifact.path));
    }
    if (client.isValid()) {
        // The client jar always lives in the directory of its own version.
        const QString clientId = clientVersionId.isEmpty() ? id : clientVersionId;
        const QDir versionDir(QDir(versionsDir).filePath(clientId));
        entries.append(versionDir.filePath(clientId + QStringLiteral(".jar")));
    }
    return entries;
}

QVector<QPair<QString, LibraryDownload>> VersionMeta::nativeLibraries(const Platform &platform) const
{
    QVector<QPair<QString, LibraryDownload>> result;
    for (const Library *library : allowedLibraries(platform)) {
        const LibraryDownload download = library->nativeDownloadFor(platform.osName);
        if (!download.isValid())
            continue;
        result.append({library->name, download});
    }
    return result;
}

QVector<LibraryDownload> VersionMeta::libraryDownloads(const Platform &platform) const
{
    QVector<LibraryDownload> result;
    for (const Library *library : allowedLibraries(platform)) {
        const auto downloads = library->downloadsFor(platform.osName);
        for (const LibraryDownload &download : downloads) {
            bool exists = false;
            for (const LibraryDownload &existing : result) {
                if (existing.path == download.path) {
                    exists = true;
                    break;
                }
            }
            if (!exists)
                result.append(download);
        }
    }
    return result;
}
