#include "core/mods/LoaderManager.h"

#include "core/Mirrors.h"
#include "core/Paths.h"
#include "core/Format.h"
#include "core/Proxy.h"
#include "core/minecraft/DownloadManager.h"
#include "core/minecraft/ZipExtractor.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QXmlStreamReader>

#include <algorithm>

namespace {

const QString kFabricBase = QStringLiteral("https://meta.fabricmc.net/v2");
const QString kQuiltBase = QStringLiteral("https://meta.quiltmc.org/v3");
const QString kForgeBase = QStringLiteral("https://maven.minecraftforge.net");
const QString kNeoForgeBase = QStringLiteral("https://maven.neoforged.net/releases");

QString baseFor(const QString &type)
{
    if (type == QLatin1String("quilt"))
        return kQuiltBase;
    if (type == QLatin1String("forge"))
        return kForgeBase;
    if (type == QLatin1String("neoforge"))
        return kNeoForgeBase;
    return kFabricBase;
}

bool isInstallerLoader(const QString &type)
{
    return type == QLatin1String("forge") || type == QLatin1String("neoforge");
}

// Compares version strings ("1.21.1-52.1.20") by their numeric runs; the
// maven metadata does not guarantee an ascending order.
bool versionDescending(const QString &a, const QString &b)
{
    const QRegularExpression separators(QStringLiteral("[^0-9]+"));
    const QStringList aParts = a.split(separators, Qt::SkipEmptyParts);
    const QStringList bParts = b.split(separators, Qt::SkipEmptyParts);
    const int count = qMax(aParts.size(), bParts.size());
    for (int i = 0; i < count; ++i) {
        const int aNumber = i < aParts.size() ? aParts.at(i).toInt() : -1;
        const int bNumber = i < bParts.size() ? bParts.at(i).toInt() : -1;
        if (aNumber != bNumber)
            return aNumber > bNumber;
    }
    return a > b;
}

} // namespace

LoaderManager::LoaderManager(QObject *parent)
    : QObject(parent)
{
}

LoaderManager::~LoaderManager()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
    if (m_downloads) {
        m_downloads->disconnect(this);
        m_downloads->cancel();
        m_downloads->deleteLater();
    }
}

QString LoaderManager::profilePath(const QString &instanceId)
{
    return QDir(Paths::instanceDir(instanceId)).filePath(QStringLiteral("loader.json"));
}

LoaderProfile LoaderManager::loadProfile(const QString &instanceId)
{
    QFile file(profilePath(instanceId));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return {};
    return LoaderProfile::fromJsonObject(document.object());
}

static bool isLegacyNeoForgeVersion(const QString &loaderVersion)
{
    const QString version = loaderVersion.trimmed();
    return version.startsWith(QStringLiteral("47."))
        || version.startsWith(QStringLiteral("1.20.1-47."));
}

static QString legacyNeoForgeMavenVersion(const QString &loaderVersion)
{
    const QString version = loaderVersion.trimmed();
    if (version.startsWith(QStringLiteral("1.20.1-")))
        return version;
    return QStringLiteral("1.20.1-") + version;
}

QString LoaderManager::installerUrl(const QString &type, const QString &loaderVersion)
{
    if (type == QLatin1String("forge")) {
        return QStringLiteral("%1/net/minecraftforge/forge/%2/forge-%2-installer.jar")
            .arg(kForgeBase, loaderVersion);
    }
    if (type == QLatin1String("neoforge")) {
        // NeoForge for Minecraft 1.20.1 was still published under the
        // net.neoforged:forge coordinates with "1.20.1-47.x" versions.
        if (isLegacyNeoForgeVersion(loaderVersion)) {
            const QString version = legacyNeoForgeMavenVersion(loaderVersion);
            return QStringLiteral("%1/net/neoforged/forge/%2/forge-%2-installer.jar")
                .arg(kNeoForgeBase, version);
        }
        return QStringLiteral("%1/net/neoforged/neoforge/%2/neoforge-%2-installer.jar")
            .arg(kNeoForgeBase, loaderVersion);
    }
    return {};
}

QString LoaderManager::minecraftVersionOfNeoForge(const QString &loaderVersion)
{
    // The NeoForge versions of Minecraft 1.20 and 1.21 look like "21.1.90"
    // and belong to Minecraft 1.21.1. The newer versions carry the Minecraft
    // version completely: "26.3.0.95" belongs to Minecraft 26.3.
    QString version = loaderVersion;
    // The qualifiers ("+build.5", "-alpha.1") are not part of the version.
    const int cut = version.indexOf(QRegularExpression(QStringLiteral("[^0-9.]")));
    if (cut > 0)
        version = version.left(cut);

    const QStringList parts = version.split(QLatin1Char('.'));
    if (parts.size() < 2)
        return {};
    bool ok = false;
    const int major = parts.at(0).toInt(&ok);
    if (!ok)
        return {};
    const int minor = parts.at(1).toInt(&ok);
    if (!ok)
        return {};

    if (parts.size() >= 4) {
        // The newer versions: <major>.<minor>.<revision>.<build>.
        return QStringLiteral("%1.%2").arg(major).arg(minor);
    }
    if (major >= 20 && major <= 25) {
        // The versions of Minecraft 1.20 and 1.21 leave out the leading one.
        // A zero minor is not part of the Minecraft version either: the
        // NeoForge versions 20.0.x belong to Minecraft "1.20".
        if (minor == 0)
            return QStringLiteral("1.%1").arg(major);
        return QStringLiteral("1.%1.%2").arg(major).arg(minor);
    }
    // The first NeoForge versions (47.x for Minecraft 1.20.1) do not carry
    // the Minecraft version at all, and their Maven artifacts are named
    // "1.20.1-47.x".
    if (isLegacyNeoForgeVersion(loaderVersion))
        return QStringLiteral("1.20.1");
    return {};
}

QVariantList LoaderManager::parseMavenVersions(const QByteArray &xml, const QString &type,
                                               const QString &gameVersion)
{
    QVariantList result;
    QStringList versions;

    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.name() != QLatin1String("version"))
            continue;
        const QString version = reader.readElementText().trimmed();
        if (!version.isEmpty())
            versions.append(version);
    }

    // The maven metadata does not guarantee an order, so the versions are
    // sorted by themselves; the newest version comes first.
    for (const QString &version : versions) {
        QString minecraftVersion;
        QString displayVersion = version;
        if (type == QLatin1String("forge")) {
            // Forge versions look like "1.21.1-52.1.20".
            const int dash = version.indexOf(QLatin1Char('-'));
            if (dash <= 0)
                continue;
            minecraftVersion = version.left(dash);
        } else if (type == QLatin1String("neoforge")) {
            minecraftVersion = minecraftVersionOfNeoForge(version);
            if (minecraftVersion.isEmpty())
                continue;
            // The legacy 1.20.1 repository publishes "1.20.1-47.1.106";
            // modpacks and the installer URL helper use "47.1.106".
            if (version.startsWith(QStringLiteral("1.20.1-47.")))
                displayVersion = version.mid(QStringLiteral("1.20.1-").size());
        } else {
            continue;
        }

        if (!gameVersion.isEmpty() && minecraftVersion != gameVersion)
            continue;

        QVariantMap map;
        map.insert(QStringLiteral("type"), type);
        map.insert(QStringLiteral("version"), displayVersion);
        map.insert(QStringLiteral("stable"), true);
        map.insert(QStringLiteral("minecraftVersion"), minecraftVersion);
        result.append(map);
    }
    std::sort(result.begin(), result.end(),
              [](const QVariant &a, const QVariant &b) {
                  return versionDescending(a.toMap().value(QStringLiteral("version")).toString(),
                                           b.toMap().value(QStringLiteral("version")).toString());
              });
    return result;
}

void LoaderManager::loadVersions(const QString &type, const QString &gameVersion)
{
    if (gameVersion.trimmed().isEmpty()) {
        setError(tr("A Minecraft version is required to list loader versions."));
        return;
    }

    m_type = type;

    if (isInstallerLoader(type)) {
        // Forge and NeoForge publish their versions in a maven repository.
        // NeoForge for Minecraft 1.20.1 still lives under the legacy
        // net.neoforged:forge artifact.
        QString url;
        if (type == QLatin1String("forge"))
            url = QStringLiteral("%1/net/minecraftforge/forge/maven-metadata.xml").arg(kForgeBase);
        else if (gameVersion.trimmed() == QLatin1String("1.20.1"))
            url = QStringLiteral("%1/net/neoforged/forge/maven-metadata.xml").arg(kNeoForgeBase);
        else
            url = QStringLiteral("%1/net/neoforged/neoforge/maven-metadata.xml").arg(kNeoForgeBase);
        if (m_reply) {
            m_reply->disconnect(this);
            m_reply->abort();
            m_reply->deleteLater();
            m_reply = nullptr;
        }
        Mirrors::get(&m_network, this, QUrl(url), &m_reply,
                     [this, type, gameVersion](int status, const QByteArray &payload,
                                               const QString &networkError) {
            if (status == 0 && !networkError.isEmpty()) {
                setError(tr("Could not load the %1 versions: %2").arg(type, networkError));
                emit failed(error());
                return;
            }
            if (status < 200 || status >= 300) {
                setError(tr("Could not load the %1 versions (HTTP %2).").arg(type).arg(status));
                emit failed(error());
                return;
            }
            const QVariantList versions = parseMavenVersions(payload, type, gameVersion);
            emit versionsReady(type, versions);
        });
        return;
    }

    const QUrl url(baseFor(type) + QStringLiteral("/versions/loader/") + gameVersion.trimmed());

    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    Mirrors::get(&m_network, this, url, &m_reply,
                 [this, type, gameVersion](int status, const QByteArray &payload,
                                           const QString &networkError) {
        if (status == 0 && !networkError.isEmpty()) {
            setError(tr("Could not load %1 loader versions: %2").arg(type, networkError));
            emit failed(error());
            return;
        }
        if (status < 200 || status >= 300) {
            setError(tr("Could not load %1 loader versions (HTTP %2).").arg(type).arg(status));
            emit failed(error());
            return;
        }

        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
            setError(tr("The loader service returned an invalid response."));
            emit failed(error());
            return;
        }

        QVariantList versions;
        const QJsonArray array = document.array();
        for (const QJsonValue &value : array) {
            const QJsonObject entry = value.toObject();
            const QJsonObject loader = entry.value(QStringLiteral("loader")).toObject();
            const QString version = loader.value(QStringLiteral("version")).toString();
            if (version.isEmpty())
                continue;
            QVariantMap map;
            map.insert(QStringLiteral("type"), type);
            map.insert(QStringLiteral("version"), version);
            map.insert(QStringLiteral("stable"), loader.value(QStringLiteral("stable")).toBool(false));
            map.insert(QStringLiteral("maven"), loader.value(QStringLiteral("maven")).toString());
            map.insert(QStringLiteral("minecraftVersion"), gameVersion);
            versions.append(map);
        }
        emit versionsReady(type, versions);
    });
}

void LoaderManager::install(const QString &type, const QString &gameVersion,
                            const QString &loaderVersion, const QString &instanceId,
                            const QString &gameDir, const QString &javaPath)
{
    if (m_busy) {
        setError(tr("Another loader operation is already running."));
        return;
    }
    if (m_type != type) {
        m_type = type;
        emit typeChanged();
    }
    m_gameVersion = gameVersion.trimmed();
    m_loaderVersion = loaderVersion.trimmed();
    m_instanceId = instanceId;
    m_gameDir = gameDir;
    m_javaPath = javaPath;
    m_profile = {};
    m_launchVersionId.clear();
    m_cancelRequested = false;
    m_outstandingHashes = 0;
    if (m_installerLogFailed) {
        m_installerLogFailed = false;
        emit installerLogChanged();
    }

    m_busy = true;
    setError({});
    setStatus(tr("Preparing the %1 loader…").arg(type));
    setProgress(-1.0, tr("Preparing…"));
    emit busyChanged();

    if (isInstallerLoader(type)) {
        downloadInstaller(type, m_loaderVersion);
        return;
    }
    fetchProfile(type, m_gameVersion, m_loaderVersion);
}

void LoaderManager::fetchProfile(const QString &type, const QString &gameVersion,
                                 const QString &loaderVersion)
{
    setProgress(-1.0, tr("Looking up the loader profile…"));
    const QUrl url(baseFor(type) + QStringLiteral("/versions/loader/") + gameVersion
                   + QLatin1Char('/') + loaderVersion + QStringLiteral("/profile/json"));

    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    Mirrors::get(&m_network, this, url, &m_reply,
                 [this](int status, const QByteArray &payload, const QString &networkError) {
        if (m_cancelRequested) {
            fail(tr("Loader installation canceled."));
            return;
        }
        if (status == 0 && !networkError.isEmpty()) {
            fail(tr("Could not download the loader profile: %1").arg(networkError));
            return;
        }
        if (status < 200 || status >= 300) {
            fail(tr("Could not download the loader profile (HTTP %1).").arg(status));
            return;
        }

        QString error;
        const LoaderProfile profile = LoaderProfile::parse(payload, &error);
        if (!profile.isValid()) {
            fail(error.isEmpty() ? tr("The loader profile is invalid.") : error);
            return;
        }
        m_profile = profile;
        emit logMessage(tr("Loader profile %1").arg(profile.id));
        fetchMissingHashes();
    });
}

void LoaderManager::fetchMissingHashes()
{
    // The loader services do not always publish a hash for every library.
    // Maven repositories expose the SHA-1 next to the artefact, so it is
    // fetched from there before the libraries are downloaded.
    setProgress(-1.0, tr("Looking up the library hashes…"));
    for (LoaderLibrary &library : m_profile.libraries) {
        if (!library.sha1.isEmpty())
            continue;
        ++m_outstandingHashes;
        const QString officialUrl = library.downloadUrl() + QStringLiteral(".sha1");
        Mirrors::get(&m_network, this, QUrl(officialUrl), nullptr,
                     [this, officialUrl](int status, const QByteArray &payload, const QString &) {
            --m_outstandingHashes;
            if (status >= 200 && status < 300) {
                const QString hash = QString::fromLatin1(payload).trimmed().toLower();
                if (hash.size() == 40) {
                    for (LoaderLibrary &library : m_profile.libraries) {
                        if (library.downloadUrl() + QStringLiteral(".sha1") == officialUrl) {
                            library.sha1 = hash;
                            break;
                        }
                    }
                }
            }
            if (m_outstandingHashes == 0 && !m_cancelRequested)
                startLibraryDownloads();
        });
    }

    if (m_outstandingHashes == 0)
        startLibraryDownloads();
}

void LoaderManager::startLibraryDownloads()
{
    if (m_cancelRequested) {
        fail(tr("Loader installation canceled."));
        return;
    }
    if (m_profile.libraries.isEmpty()) {
        fail(tr("The loader profile does not contain any library."));
        return;
    }

    const QString librariesDir = Paths::librariesDir();
    QVector<DownloadRequest> requests;
    for (const LoaderLibrary &library : m_profile.libraries) {
        DownloadRequest request;
        request.url = library.downloadUrl();
        request.destination = QDir(librariesDir).filePath(library.relativePath());
        request.sha1 = library.sha1;
        request.size = library.size > 0 ? library.size : -1;
        requests.append(request);
    }

    if (m_downloads) {
        m_downloads->disconnect(this);
        m_downloads->cancel();
        m_downloads->deleteLater();
    }
    m_downloads = new DownloadManager(this);
    m_downloads->setConcurrency(4);
    m_downloads->setMaxAttempts(3);
    connect(m_downloads, &DownloadManager::finished, this, &LoaderManager::onDownloadFinished);
    connect(m_downloads, &DownloadManager::failed, this, [this](const QString &error) {
        fail(tr("Loader download failed: %1").arg(error));
    });
    connect(m_downloads, &DownloadManager::canceled, this, [this] {
        m_cancelRequested = true;
        fail(tr("Loader installation canceled."));
    });
    connect(m_downloads, &DownloadManager::progress, this,
            [this](int completed, int total, qint64 received, qint64 bytesTotal) {
                setStatus(tr("Downloading %1 loader libraries…").arg(m_profile.libraries.size()));
                setProgress(bytesTotal > 0 ? double(received) / double(bytesTotal) : -1.0,
                            Format::download(completed, total, received, bytesTotal));
            });

    setStatus(tr("Downloading %1 loader libraries…").arg(m_profile.libraries.size()));
    m_downloads->enqueue(requests);
    m_downloads->start();
}

void LoaderManager::onDownloadFinished()
{
    if (m_cancelRequested) {
        fail(tr("Loader installation canceled."));
        return;
    }

    // Store the profile so the launcher can use it when starting the game.
    const QString path = profilePath(m_instanceId);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonObject object;
    object.insert(QStringLiteral("id"), m_profile.id);
    object.insert(QStringLiteral("type"), m_type);
    object.insert(QStringLiteral("loaderVersion"), m_loaderVersion);
    object.insert(QStringLiteral("gameVersion"), m_gameVersion);
    object.insert(QStringLiteral("mainClass"), m_profile.mainClass);
    object.insert(QStringLiteral("inheritsFrom"), m_profile.inheritsFrom);
    object.insert(QStringLiteral("arguments"), QJsonObject{
        {QStringLiteral("jvm"), m_profile.jvmArguments},
        {QStringLiteral("game"), m_profile.gameArguments},
    });
    QJsonArray libraries;
    for (const LoaderLibrary &library : m_profile.libraries) {
        libraries.append(QJsonObject{
            {QStringLiteral("name"), library.name},
            {QStringLiteral("url"), library.url},
            {QStringLiteral("sha1"), library.sha1},
            {QStringLiteral("size"), library.size},
        });
    }
    object.insert(QStringLiteral("libraries"), libraries);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        fail(tr("Could not store the loader profile: %1").arg(file.errorString()));
        return;
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    file.close();

    m_busy = false;
    setStatus(tr("%1 %2 installed.").arg(m_type, m_loaderVersion));
    setProgress(1.0, {});
    emit busyChanged();
    emit finished(m_instanceId);
}

void LoaderManager::downloadInstaller(const QString &type, const QString &loaderVersion)
{
    const QString url = installerUrl(type, loaderVersion);
    if (url.isEmpty()) {
        fail(tr("There is no installer for the %1 loader.").arg(type));
        return;
    }

    setStatus(tr("Downloading the %1 installer…").arg(type));
    setProgress(-1.0, tr("Downloading the installer…"));

    const QString directory = QDir(Paths::cacheDir())
                                  .filePath(QStringLiteral("installers/") + type);
    QDir().mkpath(directory);
    const QString path = QDir(directory).filePath(
        QStringLiteral("%1-%2-installer.jar").arg(type, loaderVersion));

    if (m_downloads) {
        m_downloads->disconnect(this);
        m_downloads->cancel();
        m_downloads->deleteLater();
    }
    m_downloads = new DownloadManager(this);
    m_downloads->setConcurrency(1);
    m_downloads->setMaxAttempts(4);
    connect(m_downloads, &DownloadManager::finished, this, [this, path] {
        if (m_cancelRequested) {
            fail(tr("Loader installation canceled."));
            return;
        }
        onInstallerDownloaded(path);
    });
    connect(m_downloads, &DownloadManager::failed, this, [this](const QString &error) {
        fail(tr("Could not download the %1 installer: %2").arg(m_type, error));
    });
    connect(m_downloads, &DownloadManager::canceled, this, [this] {
        m_cancelRequested = true;
        fail(tr("Loader installation canceled."));
    });
    connect(m_downloads, &DownloadManager::progress, this,
            [this](int, int, qint64 received, qint64 total) {
                setProgress(total > 0 ? double(received) / double(total) : -1.0,
                            Format::download(0, 0, received, total));
            });

    // Always fetch a fresh installer so a corrupt cached archive can never
    // reach the installer or its prefetched profile.
    QFile::remove(path);

    DownloadRequest request;
    request.url = url;
    request.destination = path;
    request.size = -1;
    m_downloads->enqueue({request});
    m_downloads->start();
}

QVector<DownloadRequest> LoaderManager::installerLibraryRequests(const QByteArray &installProfile,
                                                                 const QString &gameDir,
                                                                 QString *error)
{
    if (error)
        error->clear();
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(installProfile, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) {
            *error = parseError.error != QJsonParseError::NoError
                ? parseError.errorString()
                : QStringLiteral("the install profile is not a JSON object");
        }
        return {};
    }

    QVector<DownloadRequest> requests;
    const QJsonArray libraries =
        document.object().value(QStringLiteral("libraries")).toArray();
    for (const QJsonValue &value : libraries) {
        const QJsonObject entry = value.toObject();
        const QJsonObject artifact = entry.value(QStringLiteral("downloads"))
                                         .toObject()
                                         .value(QStringLiteral("artifact"))
                                         .toObject();
        const QString path = artifact.value(QStringLiteral("path")).toString();
        if (path.isEmpty())
            continue;

        // Reject paths that would write outside <gameDir>/libraries.
        const QString cleanPath = QDir::cleanPath(path);
        const bool driveLetter = cleanPath.size() >= 2 && cleanPath.at(1) == QLatin1Char(':')
            && cleanPath.at(0).isLetter();
        if (cleanPath.startsWith(QLatin1String("../")) || cleanPath == QLatin1String("..")
            || cleanPath.startsWith(QLatin1Char('/')) || cleanPath.contains(QLatin1String("/../"))
            || cleanPath.contains(QLatin1Char('\\')) || driveLetter) {
            if (error)
                *error = QStringLiteral("unsafe library path: %1").arg(path);
            return {};
        }

        // The repository of an entry without an absolute artifact URL is
        // the maven root of the entry itself.
        QString url = artifact.value(QStringLiteral("url")).toString();
        if (url.isEmpty()) {
            url = entry.value(QStringLiteral("url")).toString();
            if (!url.isEmpty() && !url.endsWith(QLatin1Char('/')))
                url += QLatin1Char('/');
            url += path;
        }
        if (url.isEmpty())
            continue;

        DownloadRequest request;
        request.url = url;
        request.destination = QDir(gameDir).filePath(QStringLiteral("libraries/") + cleanPath);
        request.sha1 = artifact.value(QStringLiteral("sha1")).toString();
        const double size = artifact.value(QStringLiteral("size")).toDouble(-1);
        request.size = size > 0 ? static_cast<qint64>(size) : -1;
        requests.append(request);
    }
    return requests;
}

void LoaderManager::prefetchInstallerLibraries(const QString &installerPath)
{
    QString error;
    QByteArray profile;
    if (!ZipExtractor::readEntry(installerPath, QStringLiteral("install_profile.json"),
                                 &profile, &error)) {
        emit logMessage(
            tr("Note: the installer libraries could not be prepared (%1); the installer "
               "downloads them itself.")
                .arg(error));
        runInstaller(installerPath);
        return;
    }

    const QVector<DownloadRequest> requests =
        installerLibraryRequests(profile, m_gameDir, &error);
    if (requests.isEmpty()) {
        if (!error.isEmpty()) {
            emit logMessage(
                tr("Note: the installer libraries could not be read (%1); the installer "
                   "downloads them itself.")
                    .arg(error));
        }
        runInstaller(installerPath);
        return;
    }

    if (m_downloads) {
        m_downloads->disconnect(this);
        m_downloads->cancel();
        m_downloads->deleteLater();
    }
    m_downloads = new DownloadManager(this);
    m_downloads->setConcurrency(6);
    m_downloads->setMaxAttempts(4);
    connect(m_downloads, &DownloadManager::finished, this, [this, installerPath] {
        if (m_cancelRequested) {
            fail(tr("Loader installation canceled."));
            return;
        }
        runInstaller(installerPath);
    });
    connect(m_downloads, &DownloadManager::failed, this, [this, installerPath](const QString &error) {
        if (m_cancelRequested) {
            fail(tr("Loader installation canceled."));
            return;
        }
        emit logMessage(
            tr("Note: the installer libraries could not be downloaded (%1); the installer "
               "downloads them itself.")
                .arg(error));
        runInstaller(installerPath);
    });
    connect(m_downloads, &DownloadManager::canceled, this, [this] {
        m_cancelRequested = true;
        fail(tr("Loader installation canceled."));
    });
    const int count = requests.size();
    connect(m_downloads, &DownloadManager::progress, this,
            [this, count](int completed, int total, qint64 received, qint64 bytesTotal) {
                setStatus(tr("Downloading %1 installer libraries…").arg(count));
                setProgress(bytesTotal > 0 ? double(received) / double(bytesTotal) : -1.0,
                            Format::download(completed, total, received, bytesTotal));
            });

    setStatus(tr("Downloading %1 installer libraries…").arg(count));
    m_downloads->enqueue(requests);
    m_downloads->start();
}

void LoaderManager::writeLauncherProfile(const QString &gameDir)
{
    // The Forge and NeoForge installers need the profile files of the official
    // launcher, otherwise they refuse to run.
    QDir().mkpath(gameDir);

    QJsonObject profile{
        {QStringLiteral("name"), QStringLiteral("Default")},
        {QStringLiteral("type"), QStringLiteral("custom")},
        {QStringLiteral("created"), QDateTime::currentSecsSinceEpoch()},
        {QStringLiteral("lastUsed"), QDateTime::currentSecsSinceEpoch()},
        {QStringLiteral("lastVersion"), m_gameVersion},
        {QStringLiteral("gameDir"), QStringLiteral(".")},
        {QStringLiteral("javaArgs"), QString()},
        {QStringLiteral("resolution"), QJsonObject{{QStringLiteral("width"), 854},
                                                    {QStringLiteral("height"), 480}}},
        {QStringLiteral("icon"), QStringLiteral("Grass")},
        {QStringLiteral("env"), QJsonObject{{QStringLiteral("DISPLAY"), QStringLiteral("x11")}}},
        {QStringLiteral("minecraftArguments"), QString()},
        {QStringLiteral("hideLauncher"), false},
    };

    QJsonObject profiles{
        {QStringLiteral("profiles"), QJsonObject{{QStringLiteral("Default"), profile}}},
        {QStringLiteral("selectedProfile"), QStringLiteral("Default")},
        {QStringLiteral("clientToken"), QStringLiteral("veyra-launcher")},
        {QStringLiteral("authenticationDatabase"), QJsonObject()},
        {QStringLiteral("launcherVersion"),
         QJsonObject{{QStringLiteral("name"), QStringLiteral("Veyra")},
                     {QStringLiteral("format"), 21}}},
    };

    QFile file(QDir(gameDir).filePath(QStringLiteral("launcher_profiles.json")));
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(profiles).toJson(QJsonDocument::Indented));
        file.close();
    }

    QFile accounts(QDir(gameDir).filePath(QStringLiteral("launcher_accounts.json")));
    if (accounts.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        accounts.write(QJsonDocument(QJsonObject{{QStringLiteral("accounts"), QJsonObject()},
                                                  {QStringLiteral("selectedAccount"), QJsonValue()}})
                           .toJson(QJsonDocument::Indented));
        accounts.close();
    }
}

void LoaderManager::onInstallerDownloaded(const QString &installerPath)
{
    // The installer writes its log next to the game directory.
    const QString logPath = QDir(m_gameDir)
                                .filePath(QFileInfo(installerPath).fileName()
                                          + QStringLiteral(".log"));
    if (m_installerLogPath != logPath || m_installerLogFailed) {
        m_installerLogPath = logPath;
        m_installerLogFailed = false;
        emit installerLogChanged();
    }
    if (m_cancelRequested) {
        fail(tr("Loader installation canceled."));
        return;
    }
    if (QFileInfo(installerPath).size() <= 0) {
        fail(tr("The downloaded %1 installer is empty.").arg(m_type));
        return;
    }
    if (m_javaPath.isEmpty()) {
        fail(tr("A Java runtime is required to install the %1 loader.").arg(m_type));
        return;
    }

    writeLauncherProfile(m_gameDir);
    prefetchInstallerLibraries(installerPath);
}

void LoaderManager::runInstaller(const QString &installerPath)
{
    setStatus(tr("Running the %1 installer…").arg(m_type));
    setProgress(-1.0, tr("Running the installer…"));

    QProcess *process = new QProcess(this);
    process->setWorkingDirectory(m_gameDir);
    process->setProcessChannelMode(QProcess::MergedChannels);

    connect(process, &QProcess::readyReadStandardOutput, this, [process, this] {
        const QString line = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
        if (line.isEmpty())
            return;
        emit logMessage(line);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        if (m_installerProcess == process)
            m_installerProcess = nullptr;
        process->deleteLater();
        fail(tr("The %1 installer could not be started: %2")
                 .arg(m_type, process->errorString()));
    });
    connect(process, &QProcess::finished, this, [this, process](int exitCode, QProcess::ExitStatus) {
        if (m_installerProcess == process)
            m_installerProcess = nullptr;
        process->deleteLater();
        onInstallerFinished(exitCode);
    });

    // Some networks resolve the maven host to an address that does not answer
    // over IPv6, so the installer is told to use IPv4. Java does not read the
    // proxy of the environment, it is passed on explicitly.
    QStringList arguments{QStringLiteral("-Djava.net.preferIPv4Stack=true")};
    if (m_proxyUrl.trimmed().isEmpty()) {
        arguments += Proxy::javaArguments();
    } else {
        const QByteArray noProxyKey = "no_proxy";
        arguments += Proxy::javaArguments(m_proxyUrl,
                                          qEnvironmentVariable(noProxyKey.constData()));
    }
    arguments << QStringLiteral("-jar") << installerPath << QStringLiteral("--installClient")
              << m_gameDir;
    m_installerProcess = process;
    process->start(m_javaPath, arguments);
}

void LoaderManager::moveInstallerResults()
{
    // The Forge and NeoForge installers put the version and the libraries
    // into the game directory of the instance. The versions and the libraries
    // are shared, so they are moved into the shared store. A directory whose
    // content could not be moved is kept: deleting it would lose the version
    // the installer just created.
    QDir gameVersions(QDir(m_gameDir).filePath(QStringLiteral("versions")));
    if (gameVersions.exists()) {
        QDir().mkpath(Paths::versionsDir());
        const QFileInfoList entries =
            gameVersions.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        bool complete = true;
        for (const QFileInfo &entry : entries) {
            const QString target = QDir(Paths::versionsDir()).filePath(entry.fileName());
            if (QFileInfo::exists(target)) {
                QDir(entry.absoluteFilePath()).removeRecursively();
                continue;
            }
            if (QDir().rename(entry.absoluteFilePath(), target))
                continue;
            complete = false;
            emit logMessage(tr("Note: the version %1 could not be moved into the shared store.")
                                .arg(entry.fileName()));
        }
        if (complete)
            gameVersions.removeRecursively();
    }

    // The libraries of the loader are shared as well.
    QDir gameLibraries(QDir(m_gameDir).filePath(QStringLiteral("libraries")));
    if (gameLibraries.exists()) {
        QDir().mkpath(Paths::librariesDir());
        if (mergeLibraries(gameLibraries.absolutePath(), Paths::librariesDir()))
            gameLibraries.removeRecursively();
        else
            emit logMessage(
                tr("Note: some libraries could not be moved into the shared store; they stay "
                   "in the game directory."));
    }
}

bool LoaderManager::mergeLibraries(const QString &source, const QString &target)
{
    bool complete = true;
    QDirIterator it(source, QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        const QString relative = QDir(source).relativeFilePath(file);
        const QString destination = QDir(target).filePath(relative);
        if (QFileInfo::exists(destination))
            continue;
        QDir().mkpath(QFileInfo(destination).absolutePath());
        if (QFile::rename(file, destination))
            continue;
        if (QFile::copy(file, destination))
            continue;
        complete = false;
    }
    return complete;
}

void LoaderManager::onInstallerFinished(int exitCode)
{
    if (m_cancelRequested) {
        fail(tr("Loader installation canceled."));
        return;
    }
    if (exitCode != 0) {
        if (!m_installerLogFailed) {
            m_installerLogFailed = true;
            emit installerLogChanged();
        }
        fail(tr("The %1 installer failed with the exit code %2. The log of the installer "
                "shows the reason.")
                 .arg(m_type).arg(exitCode));
        return;
    }

    // The installer writes the version and its libraries into the game
    // directory, they belong into the shared store.
    moveInstallerResults();

    // The installer creates a version that inherits the Minecraft version.
    // The version the installer names for this loader version is preferred;
    // the mtime scan is only a fallback for installers that name it
    // differently, and it may pick a different loader version of the same
    // Minecraft version that was installed earlier.
    QDir versionsDir(Paths::versionsDir());
    const QString suffix = m_loaderVersion.startsWith(m_gameVersion + QLatin1Char('-'))
        ? m_loaderVersion.mid(m_gameVersion.size() + 1)
        : m_loaderVersion;
    QStringList expectedIds;
    if (m_type == QLatin1String("forge")) {
        expectedIds << m_gameVersion + QStringLiteral("-forge-") + suffix;
    } else if (m_type == QLatin1String("neoforge")) {
        if (isLegacyNeoForgeVersion(m_loaderVersion)) {
            // NeoForge 1.20.1 is installed by the Forge-style installer and
            // still names its version like the Forge one.
            expectedIds << m_gameVersion + QStringLiteral("-forge-") + suffix
                        << m_gameVersion + QStringLiteral("-neoforge-") + suffix;
        } else {
            expectedIds << QStringLiteral("neoforge-") + m_loaderVersion
                        << m_gameVersion + QStringLiteral("-neoforge-") + m_loaderVersion;
        }
    }
    QString found;
    QDateTime newest;
    const QFileInfoList entries =
        versionsDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &entry : entries) {
        const QString jsonPath = QDir(entry.absoluteFilePath())
                                     .filePath(entry.fileName() + QStringLiteral(".json"));
        if (expectedIds.contains(entry.fileName()) && QFileInfo::exists(jsonPath)) {
            found = entry.fileName();
            break;
        }
        QFile file(jsonPath);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        if (!document.isObject())
            continue;
        const QJsonObject object = document.object();
        if (object.value(QStringLiteral("inheritsFrom")).toString() != m_gameVersion)
            continue;
        const QDateTime modified = entry.lastModified();
        if (found.isEmpty() || modified > newest) {
            found = entry.fileName();
            newest = modified;
        }
    }

    if (found.isEmpty()) {
        if (!m_installerLogFailed) {
            m_installerLogFailed = true;
            emit installerLogChanged();
        }
        fail(tr("The %1 installer did not create a version for Minecraft %2.")
                 .arg(m_type, m_gameVersion));
        return;
    }

    m_launchVersionId = found;
    // The loader is stored in the instance manifest, not in a profile file.
    m_busy = false;
    setStatus(tr("%1 %2 installed.").arg(m_type, m_loaderVersion));
    setProgress(1.0, {});
    emit busyChanged();
    emit finished(m_instanceId);
}

void LoaderManager::removeLoader(const QString &instanceId)
{
    QFile::remove(profilePath(instanceId));
    emit logMessage(tr("Loader removed."));
}

void LoaderManager::pause()
{
    if (m_downloads && m_busy) {
        m_downloads->pause();
        emit progressChanged();
        emit statusChanged();
    }
}

void LoaderManager::resume()
{
    if (m_downloads && m_busy && m_downloads->isPaused()) {
        m_downloads->resume();
        emit progressChanged();
        emit statusChanged();
    }
}

bool LoaderManager::isPaused() const
{
    return m_downloads && m_downloads->isPaused();
}

qint64 LoaderManager::bytesPerSecond() const
{
    return m_downloads ? m_downloads->bytesPerSecond() : 0;
}

qint64 LoaderManager::etaSeconds() const
{
    return m_downloads ? m_downloads->etaSeconds() : -1;
}

void LoaderManager::cancel()
{

    if (!m_busy)
        return;
    m_cancelRequested = true;
    if (m_installerProcess) {
        m_installerProcess->kill();
        return;
    }
    if (m_reply) {
        m_reply->abort();
        return;
    }
    if (m_downloads) {
        m_downloads->cancel();
        return;
    }
    fail(tr("Loader installation canceled."));
}

QString LoaderManager::installerLog() const
{
    QString path = m_installerLogPath;
    if (path.isEmpty() && !m_gameDir.isEmpty()) {
        // The log of an earlier installation is still in the game directory.
        QDir dir(m_gameDir);
        const QFileInfoList entries =
            dir.entryInfoList({QStringLiteral("*-installer.jar.log")}, QDir::Files, QDir::Time);
        if (!entries.isEmpty())
            path = entries.first().absoluteFilePath();
    }
    if (path.isEmpty())
        return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QByteArray content = file.readAll();
    // Only the end of the log is interesting.
    const int maximum = 200 * 1024;
    if (content.size() > maximum)
        content = content.right(maximum);
    return QString::fromUtf8(content);
}

void LoaderManager::setStatus(const QString &status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void LoaderManager::setError(const QString &error)
{
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void LoaderManager::fail(const QString &error)
{
    m_busy = false;
    setError(error);
    setStatus({});
    setProgress(0.0, {});
    emit busyChanged();
    emit failed(error);
}

void LoaderManager::setProgress(double value, const QString &text)
{
    const double clamped = qBound(-1.0, value, 1.0);
    const bool changed = !qFuzzyCompare(m_progress + 1.0, clamped + 1.0) || m_progressText != text;
    m_progress = clamped;
    m_progressText = text;
    if (changed)
        emit progressChanged();
}
