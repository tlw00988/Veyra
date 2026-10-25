#include "core/mods/MrpackExport.h"

#include "core/minecraft/ZipWriter.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

namespace {

// Top-level entries of the game directory that never travel in a shared
// pack: personal worlds, logs, crash reports and the per-player state.
bool isPersonalTopLevel(const QString &name)
{
    static const QStringList personal = {
        QStringLiteral("saves"),
        QStringLiteral("logs"),
        QStringLiteral("crash-reports"),
        QStringLiteral("backups"),
        QStringLiteral("stats"),
        QStringLiteral("advancements"),
        QStringLiteral("playerdata"),
        QStringLiteral("usercache.json"),
        QStringLiteral("usernamecache.json"),
        QStringLiteral("servers.dat"),
        QStringLiteral("realms_persistence.json"),
        QStringLiteral("session.lock"),
        QStringLiteral("veyra-launch.log"),
    };
    return personal.contains(name, Qt::CaseInsensitive);
}

// The loader name of the instance maps to the dependency key of the mrpack
// format.
QString loaderDependencyKey(const QString &loaderType)
{
    if (loaderType == QLatin1String("fabric"))
        return QStringLiteral("fabric-loader");
    if (loaderType == QLatin1String("quilt"))
        return QStringLiteral("quilt-loader");
    // Forge and NeoForge use their plain names in the format.
    return loaderType;
}

} // namespace

namespace MrpackExport {

QByteArray buildIndexJson(const QString &name, const QString &versionId,
                          const QString &minecraftVersion, const QString &loaderType,
                          const QString &loaderVersion, const QVector<FileEntry> &files)
{
    QJsonObject root;
    root.insert(QStringLiteral("formatVersion"), 1);
    root.insert(QStringLiteral("game"), QStringLiteral("minecraft"));
    root.insert(QStringLiteral("versionId"), versionId);
    root.insert(QStringLiteral("name"), name);
    root.insert(QStringLiteral("summary"), QString());

    QJsonObject dependencies;
    dependencies.insert(QStringLiteral("minecraft"), minecraftVersion);
    const QString loaderKey = loaderDependencyKey(loaderType);
    if (!loaderKey.isEmpty() && !loaderVersion.isEmpty())
        dependencies.insert(loaderKey, loaderVersion);
    root.insert(QStringLiteral("dependencies"), dependencies);

    QJsonArray fileArray;
    for (const FileEntry &entry : files) {
        QJsonObject file;
        file.insert(QStringLiteral("path"), entry.path);
        file.insert(QStringLiteral("hashes"), QJsonObject {
            { QStringLiteral("sha1"), entry.sha1 },
            { QStringLiteral("sha512"), entry.sha512 },
        });
        file.insert(QStringLiteral("env"), QJsonObject {
            { QStringLiteral("client"), QStringLiteral("required") },
            { QStringLiteral("server"), QStringLiteral("unsupported") },
        });
        file.insert(QStringLiteral("downloads"), QJsonArray { entry.url });
        file.insert(QStringLiteral("fileSize"), static_cast<double>(entry.size));
        fileArray.append(file);
    }
    root.insert(QStringLiteral("files"), fileArray);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

QStringList collectOverridePaths(const QString &gameDir,
                                 const QStringList &downloadedModFiles)
{
    const QSet<QString> downloaded(downloadedModFiles.constBegin(),
                                   downloadedModFiles.constEnd());

    QStringList result;
    const QDir root(gameDir);
    QDirIterator it(gameDir,
                    QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo info(it.next());
        const QString relative = root.relativeFilePath(info.absoluteFilePath());
        if (info.isDir())
            continue;
        const QString topLevel = relative.section(QLatin1Char('/'), 0, 0);
        if (isPersonalTopLevel(topLevel))
            continue;
        // A mod that is exported as a download reference must not be packed
        // again below overrides/.
        if (topLevel == QLatin1String("mods") && downloaded.contains(relative))
            continue;
        result.append(relative);
    }
    return result;
}

bool write(const QString &archivePath, const QByteArray &indexJson,
           const QString &gameDir, const QStringList &overridePaths, QString *error)
{
    QTemporaryDir staging;
    if (!staging.isValid()) {
        if (error)
            *error = QStringLiteral("Cannot create the staging directory.");
        return false;
    }

    const QString stagingPath = staging.path();
    {
        QFile index(QDir(stagingPath).filePath(QStringLiteral("modrinth.index.json")));
        if (!index.open(QIODevice::WriteOnly)) {
            if (error)
                *error = QStringLiteral("Cannot write modrinth.index.json.");
            return false;
        }
        index.write(indexJson);
    }

    const QDir overridesDir(QDir(stagingPath).filePath(QStringLiteral("overrides")));
    for (const QString &relative : overridePaths) {
        const QFileInfo source(QDir(gameDir).filePath(relative));
        const QString target = overridesDir.filePath(relative);
        QDir().mkpath(QFileInfo(target).absolutePath());
        if (!QFile::copy(source.absoluteFilePath(), target)) {
            if (error)
                *error = QStringLiteral("Cannot copy %1 into the pack.").arg(relative);
            return false;
        }
    }

    return ZipWriter::writeDirectory(archivePath, stagingPath, error);
}

} // namespace MrpackExport
