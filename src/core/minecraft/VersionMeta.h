#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

struct Rule
{
    QString action;
    QString osName;
    QString osArch;
    QString osVersion;
    QHash<QString, bool> features;

    bool matches(const QString &osName, const QString &osArch,
                 const QHash<QString, bool> &features, const QString &osVersion = {}) const;
};

bool rulesAllow(const QVector<Rule> &rules, const QString &osName, const QString &osArch,
                const QHash<QString, bool> &features, const QString &osVersion = {});

QVector<Rule> parseRules(const QJsonArray &array);

struct LibraryDownload
{
    QString path;
    QString url;
    QString sha1;
    qint64 size = 0;

    bool isValid() const { return !url.isEmpty() && !path.isEmpty(); }
};

struct Library
{
    QString name;
    QString groupId;
    QString artifactId;
    QString version;
    QString classifier;
    QVector<Rule> rules;
    LibraryDownload artifact;
    QHash<QString, LibraryDownload> classifiers;
    QHash<QString, QString> natives;

    bool allowed(const QString &osName, const QString &osArch,
                 const QHash<QString, bool> &features, const QString &osVersion = {}) const;

    bool isNativeClassifier() const;
    bool requiresExtraction() const;
    QString nativeClassifierFor(const QString &osName) const;

    // The jar that should be extracted for the given platform, if any.
    LibraryDownload nativeDownloadFor(const QString &osName) const;

    // All artifacts that must be downloaded for this platform.
    QVector<LibraryDownload> downloadsFor(const QString &osName) const;

    static Library parse(const QJsonObject &object);
};

struct AssetIndexInfo
{
    QString id;
    QString url;
    QString sha1;
    qint64 size = 0;
    qint64 totalSize = 0;

    bool isValid() const { return !id.isEmpty() && !url.isEmpty(); }
};

struct LoggingFile
{
    QString id;
    QString url;
    QString sha1;
    qint64 size = 0;
};

struct LoggingConfig
{
    LoggingFile file;
    QString argument;
    QString type;

    bool isValid() const { return file.url.isEmpty() == false; }
};

// Describes the platform used to evaluate Mojang's rule arrays.
struct Platform
{
    QString osName;
    QString osArch;
    QString osVersion;
    QHash<QString, bool> features;

    static Platform current();

    bool operator==(const Platform &other) const
    {
        return osName == other.osName && osArch == other.osArch
            && osVersion == other.osVersion && features == other.features;
    }
};

class VersionMeta
{
public:
    QString id;
    QString type;
    QString mainClass;
    QString assets;
    QString releaseTime;
    QString javaComponent;
    int javaMajorVersion = 8;
    int minimumLauncherVersion = 0;

    LibraryDownload client;
    LibraryDownload server;
    // The version the client jar belongs to. A mod loader version (Forge,
    // NeoForge) inherits the client of its parent version.
    QString clientVersionId;
    AssetIndexInfo assetIndex;
    LoggingConfig logging;
    QVector<Library> libraries;

    // Raw argument arrays. LaunchBuilder evaluates the rule entries.
    QJsonArray jvmArguments;
    QJsonArray gameArguments;
    QString legacyMinecraftArguments;

    bool hasModernArguments() const { return !jvmArguments.isEmpty() || !gameArguments.isEmpty(); }
    bool isValid() const { return !id.isEmpty() && !mainClass.isEmpty(); }

    // Recent versions (26.x) point java.library.path at <natives>/java and use
    // separate extraction directories for LWJGL, JNA and Netty.
    bool usesSplitNatives() const;
    QString nativesRootDir(const QString &versionsDir) const;
    QString nativesExtractionDir(const QString &versionsDir) const;

    static VersionMeta parse(const QByteArray &json, QString *error = nullptr);
    static VersionMeta parseObject(const QJsonObject &object, QString *error = nullptr);

    // Merges a child version (a mod loader version with "inheritsFrom") into
    // its parent: the libraries and arguments of both are used, the main class
    // and the id come from the child and the assets, the client and the
    // logging come from the parent.
    static VersionMeta merge(const VersionMeta &parent, const VersionMeta &child);

    QVector<const Library *> allowedLibraries(const Platform &platform) const;
    // The libraries and the client jar are shared, they are not part of the
    // game directory of an instance.
    QStringList classpath(const QString &libraryDir, const QString &versionsDir,
                           const Platform &platform) const;
    QVector<QPair<QString, LibraryDownload>> nativeLibraries(const Platform &platform) const;
    QVector<LibraryDownload> libraryDownloads(const Platform &platform) const;
};
