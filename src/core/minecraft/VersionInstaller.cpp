#include "core/minecraft/VersionInstaller.h"

#include "core/JsonUtil.h"
#include "core/Paths.h"
#include "core/Format.h"
#include "core/minecraft/ZipExtractor.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSet>
#include <QTimer>

namespace {

QString assetObjectPath(const QString &assetsDir, const QString &hash)
{
    return QDir(QDir(assetsDir).filePath(QStringLiteral("objects")))
        .filePath(hash.left(2) + QLatin1Char('/') + hash);
}

// Adds public BMCLAPI mirrors for the official Mojang hosts. The primary URL
// is always tried first; DownloadManager rotates through the mirrors on
// retries, so a blocked or slow official host still yields a verified file.
void addDownloadMirrors(DownloadRequest &request)
{
    const QString &url = request.url;
    QString mirror;
    if (url.startsWith(QStringLiteral("https://libraries.minecraft.net/"))) {
        mirror = QStringLiteral("https://bmclapi2.bangbang93.com/maven/")
            + url.mid(QStringLiteral("https://libraries.minecraft.net/").size());
    } else if (url.startsWith(QStringLiteral("https://resources.download.minecraft.net/"))) {
        mirror = QStringLiteral("https://bmclapi2.bangbang93.com/assets/")
            + url.mid(QStringLiteral("https://resources.download.minecraft.net/").size());
    } else if (url.startsWith(QStringLiteral("https://piston-meta.mojang.com/"))) {
        mirror = QStringLiteral("https://bmclapi2.bangbang93.com/")
            + url.mid(QStringLiteral("https://piston-meta.mojang.com/").size());
    } else if (url.startsWith(QStringLiteral("https://piston-data.mojang.com/"))) {
        mirror = QStringLiteral("https://bmclapi2.bangbang93.com/")
            + url.mid(QStringLiteral("https://piston-data.mojang.com/").size());
    } else if (url.startsWith(QStringLiteral("https://launchermeta.mojang.com/"))) {
        mirror = QStringLiteral("https://bmclapi2.bangbang93.com/")
            + url.mid(QStringLiteral("https://launchermeta.mojang.com/").size());
    }
    if (!mirror.isEmpty() && !request.mirrors.contains(mirror))
        request.mirrors.append(mirror);
}

bool writeMarker(const QString &instanceDir, QString *error)
{
    const QString path = QDir(instanceDir).filePath(QStringLiteral(".veyra-installing"));
    QFile marker(path);
    if (!marker.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = marker.errorString();
        return false;
    }
    marker.write("installation in progress\n");
    return true;
}

} // namespace

VersionInstaller::VersionInstaller(QObject *parent)
    : QObject(parent)
{
}

VersionInstaller::~VersionInstaller()
{
    if (m_downloads) {
        m_downloads->disconnect(this);
        m_downloads->cancel();
        m_downloads->deleteLater();
    }
}

void VersionInstaller::install(const VersionSummary &summary, const QString &instanceId)
{
    if (m_running)
        return;

    m_summary = summary;
    m_instanceId = instanceId;
    m_cancelRequested = false;
    m_meta = {};
    m_assetIndexObject = {};
    m_requiredJava = 8;
    // The assets, the libraries and the version jars are the same for every
    // instance, so they are stored once and passed to the game with the
    // launch arguments.
    m_versionsDir = Paths::versionsDir();
    m_librariesDir = Paths::librariesDir();
    m_assetsDir = Paths::assetsDir();
    QString shareError;
    if (!Paths::ensureGameDirs(&shareError))
        emit logMessage(tr("Note: %1").arg(shareError));

    QDir().mkpath(QDir(m_versionsDir).filePath(summary.id));
    QDir().mkpath(m_librariesDir);
    QDir().mkpath(QDir(m_assetsDir).filePath(QStringLiteral("indexes")));
    QDir().mkpath(QDir(m_assetsDir).filePath(QStringLiteral("objects")));

    // The marker tells the launcher that this instance is being installed.
    QDir().mkpath(Paths::instanceDir(instanceId));
    QString markerError;
    if (!writeMarker(Paths::instanceDir(instanceId), &markerError)) {
        fail(tr("Could not prepare the instance directory: %1").arg(markerError));
        return;
    }

    m_running = true;
    setProgress(0.0);
    emit runningChanged();
    emit logMessage(tr("Preparing Minecraft %1 (%2)").arg(summary.id, summary.type));

    startMetadataDownload();
}

void VersionInstaller::repair(const VersionSummary &summary, const QString &instanceId,
                              const VersionMeta &meta)
{
    if (m_running || (meta.id.isEmpty() && summary.id.isEmpty()))
        return;

    m_summary = summary;
    m_instanceId = instanceId;
    m_meta = meta;
    m_assetIndexObject = {};
    m_cancelRequested = false;
    m_requiredJava = meta.isValid() ? meta.javaMajorVersion : 8;

    m_versionsDir = Paths::versionsDir();
    m_librariesDir = Paths::librariesDir();
    m_assetsDir = Paths::assetsDir();
    QString shareError;
    if (!Paths::ensureGameDirs(&shareError))
        emit logMessage(tr("Note: %1").arg(shareError));

    // All shared directories, also while the local metadata is reused:
    // the asset index lands in assets/indexes/, the natives go under
    // versions/<client version>/natives/.
    const QString clientId = m_meta.clientVersionId.isEmpty() ? m_meta.id : m_meta.clientVersionId;
    QDir().mkpath(QDir(m_versionsDir).filePath(meta.id));
    QDir().mkpath(m_librariesDir);
    QDir().mkpath(QDir(m_assetsDir).filePath(QStringLiteral("indexes")));
    QDir().mkpath(QDir(m_assetsDir).filePath(QStringLiteral("objects")));
    if (!clientId.isEmpty())
        QDir().mkpath(QDir(m_versionsDir).filePath(clientId));

    // No ".veyra-installing" marker: the instance carries its own metadata
    // already and is not a fresh installation.
    m_running = true;
    setProgress(0.0);
    emit runningChanged();
    emit logMessage(meta.isValid()
                        ? tr("Checking the files of Minecraft %1").arg(meta.id)
                        : tr("Fetching the version list entry of Minecraft %1").arg(summary.id));

    // The existing metadata is reused; otherwise it is fetched with the
    // summary and verified against its SHA-1 first.
    if (meta.isValid())
        startLibrariesDownload();
    else
        startMetadataDownload();
}

void VersionInstaller::cancel()
{
    if (!m_running)
        return;
    m_cancelRequested = true;
    if (m_downloads) {
        m_downloads->cancel();
        return;
    }
    m_running = false;
    m_stage = Stage::Canceled;
    emit runningChanged();
    emit canceled();
}

QString VersionInstaller::stage() const
{
    return m_stageText;
}

QString VersionInstaller::detail() const
{
    return m_detail;
}

double VersionInstaller::progress() const
{
    return m_progress;
}

bool VersionInstaller::isRunning() const
{
    return m_running;
}

int VersionInstaller::requiredJavaMajor() const
{
    return m_requiredJava;
}

void VersionInstaller::startMetadataDownload()
{
    const QString versionJson = QDir(m_versionsDir)
                                    .filePath(m_summary.id + QLatin1Char('/')
                                              + m_summary.id + QStringLiteral(".json"));
    DownloadRequest request;
    request.url = m_summary.url;
    request.destination = versionJson;
    request.sha1 = m_summary.sha1;
    startStage({request}, Stage::VersionMetadata, tr("Fetching version metadata"),
               tr("Minecraft %1").arg(m_summary.id));
}

void VersionInstaller::startStage(const QVector<DownloadRequest> &requests, Stage stage,
                                  const QString &title, const QString &detail)
{
    setStage(stage, title, detail);
    setProgress(stageBase(stage));

    if (requests.isEmpty()) {
        QTimer::singleShot(0, this, [this] { onDownloadsFinished(); });
        return;
    }

    auto *manager = new DownloadManager(this);
    manager->setConcurrency(stage == Stage::Assets ? 8 : 4);
    m_downloads = manager;

    connect(manager, &DownloadManager::progress, this,
            [this](int completed, int total, qint64 received, qint64 bytesTotal) {
                updateDownloadProgress(completed, total, received, bytesTotal);
            });
    connect(manager, &DownloadManager::finished, this, [this, manager] {
        if (m_downloads != manager)
            return;
        m_downloads = nullptr;
        manager->deleteLater();
        onDownloadsFinished();
    });
    connect(manager, &DownloadManager::failed, this, [this, manager](const QString &error) {
        if (m_downloads != manager)
            return;
        m_downloads = nullptr;
        manager->deleteLater();
        fail(error);
    });
    connect(manager, &DownloadManager::canceled, this, [this, manager] {
        if (m_downloads != manager)
            return;
        m_downloads = nullptr;
        manager->deleteLater();
        m_running = false;
        m_stage = Stage::Canceled;
        setDetail(tr("Installation canceled."));
        emit runningChanged();
        emit canceled();
    });

    QVector<DownloadRequest> withMirrors = requests;
    for (DownloadRequest &request : withMirrors)
        addDownloadMirrors(request);
    manager->enqueue(withMirrors);
    manager->start();
}

void VersionInstaller::onDownloadsFinished()
{
    if (m_cancelRequested)
        return;

    switch (m_stage) {
    case Stage::VersionMetadata: {
        const QString path = QDir(m_versionsDir)
                                 .filePath(m_summary.id + QLatin1Char('/')
                                           + m_summary.id + QStringLiteral(".json"));
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            fail(tr("Could not read the downloaded version metadata."));
            return;
        }
        QString error;
        m_meta = VersionMeta::parse(file.readAll(), &error);
        if (!m_meta.isValid()) {
            fail(tr("The version metadata could not be parsed: %1").arg(error));
            return;
        }
        if (!m_meta.client.isValid() || !m_meta.assetIndex.isValid()) {
            fail(tr("Minecraft %1 uses a version format that Veyra does not support yet.")
                     .arg(m_meta.id));
            return;
        }
        m_requiredJava = m_meta.javaMajorVersion;
        emit logMessage(tr("Minecraft %1 requires Java %2 or newer.")
                            .arg(m_meta.id)
                            .arg(m_requiredJava));
        startLibrariesDownload();
        break;
    }
    case Stage::Libraries:
        startAssetsDownload();
        break;
    case Stage::Assets:
        copyLegacyAssets();
        extractNatives();
        break;
    case Stage::Natives:
        finishSuccessfully();
        break;
    default:
        break;
    }
}

void VersionInstaller::startLibrariesDownload()
{
    const Platform platform = Platform::current();
    // The client jar lives in the directory of its own version; the version
    // of a mod loader inherits it, so the merged metadata points at the
    // version that owns the client.
    const QString clientId = m_meta.clientVersionId.isEmpty() ? m_meta.id : m_meta.clientVersionId;
    const QString versionDir = QDir(m_versionsDir).filePath(clientId);
    QVector<DownloadRequest> requests;
    QSet<QString> destinations;

    const auto addRequest = [&](const LibraryDownload &download) {
        if (!download.isValid() || download.path.isEmpty())
            return;
        const QString destination = QDir(m_librariesDir).filePath(download.path);
        if (destinations.contains(destination))
            return;
        DownloadRequest request;
        request.url = download.url;
        request.destination = destination;
        request.sha1 = download.sha1;
        // A missing size in the metadata is "unknown" (-1); 0 would be read
        // as an expected size of zero bytes.
        request.size = download.size > 0 ? download.size : -1;
        requests.append(request);
        destinations.insert(destination);
    };

    for (const LibraryDownload &library : m_meta.libraryDownloads(platform))
        addRequest(library);

    DownloadRequest client;
    client.url = m_meta.client.url;
    client.destination = QDir(versionDir).filePath(clientId + QStringLiteral(".jar"));
    client.sha1 = m_meta.client.sha1;
    client.size = m_meta.client.size > 0 ? m_meta.client.size : -1;
    if (!destinations.contains(client.destination)) {
        requests.append(client);
        destinations.insert(client.destination);
    }

    DownloadRequest assetIndex;
    assetIndex.url = m_meta.assetIndex.url;
    assetIndex.destination = QDir(m_assetsDir)
                                 .filePath(QStringLiteral("indexes/")
                                           + m_meta.assetIndex.id + QStringLiteral(".json"));
    assetIndex.sha1 = m_meta.assetIndex.sha1;
    assetIndex.size = m_meta.assetIndex.size > 0 ? m_meta.assetIndex.size : -1;
    if (!destinations.contains(assetIndex.destination)) {
        requests.append(assetIndex);
        destinations.insert(assetIndex.destination);
    }

    if (m_meta.logging.isValid()) {
        DownloadRequest logging;
        logging.url = m_meta.logging.file.url;
        logging.destination =
            QDir(m_assetsDir).filePath(QStringLiteral("log_configs/")
                                     + QFileInfo(m_meta.logging.file.id).fileName());
        logging.sha1 = m_meta.logging.file.sha1;
        logging.size = m_meta.logging.file.size > 0 ? m_meta.logging.file.size : -1;
        if (!destinations.contains(logging.destination)) {
            requests.append(logging);
            destinations.insert(logging.destination);
        }
    }

    startStage(requests, Stage::Libraries, tr("Downloading libraries"),
               tr("%n file(s)", nullptr, static_cast<int>(requests.size())));
}

void VersionInstaller::startAssetsDownload()
{
    const QString indexPath = QDir(m_assetsDir)
                                  .filePath(QStringLiteral("indexes/")
                                            + m_meta.assetIndex.id + QStringLiteral(".json"));
    QFile indexFile(indexPath);
    if (!indexFile.open(QIODevice::ReadOnly)) {
        fail(tr("Could not read the downloaded asset index."));
        return;
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(indexFile.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        fail(tr("The asset index is invalid: %1").arg(parseError.errorString()));
        return;
    }

    m_assetIndexObject = document.object();
    const QJsonObject objects = m_assetIndexObject.value(QStringLiteral("objects")).toObject();
    QVector<DownloadRequest> requests;
    requests.reserve(objects.size());

    for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
        const QJsonObject object = it.value().toObject();
        const QString hash = object.value(QStringLiteral("hash")).toString();
        const qint64 size = static_cast<qint64>(object.value(QStringLiteral("size")).toDouble());
        if (hash.size() < 2)
            continue;

        DownloadRequest request;
        request.url = QStringLiteral("https://resources.download.minecraft.net/")
            + hash.left(2) + QLatin1Char('/') + hash;
        request.destination = assetObjectPath(m_assetsDir, hash);
        request.sha1 = hash;
        request.size = size > 0 ? size : -1;
        requests.append(request);
    }

    startStage(requests, Stage::Assets, tr("Downloading assets"),
               tr("%n asset(s)", nullptr, static_cast<int>(requests.size())));
}

void VersionInstaller::copyLegacyAssets()
{
    const bool virtualAssets =
        m_assetIndexObject.value(QStringLiteral("virtual")).toBool();
    const bool mapToResources =
        m_assetIndexObject.value(QStringLiteral("map_to_resources")).toBool();
    if (!virtualAssets && !mapToResources)
        return;

    const QJsonObject objects = m_assetIndexObject.value(QStringLiteral("objects")).toObject();
    const QString virtualDir = QDir(m_assetsDir)
                                   .filePath(QStringLiteral("virtual/")
                                             + m_meta.assetIndex.id);
    const QString resourcesDir = QDir(m_assetsDir).filePath(QStringLiteral("resources"));

    setDetail(tr("Preparing legacy assets"));
    int copied = 0;
    for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
        const QString logicalPath = it.key();
        const QString hash = it.value().toObject().value(QStringLiteral("hash")).toString();
        if (hash.isEmpty())
            continue;
        const QString source = assetObjectPath(m_assetsDir, hash);
        if (virtualAssets) {
            const QString target = QDir(virtualDir).filePath(logicalPath);
            QDir().mkpath(QFileInfo(target).absolutePath());
            QFile::remove(target);
            if (QFile::copy(source, target))
                ++copied;
        }
        if (mapToResources) {
            const QString target = QDir(resourcesDir).filePath(logicalPath);
            QDir().mkpath(QFileInfo(target).absolutePath());
            QFile::remove(target);
            QFile::copy(source, target);
        }
    }
    if (virtualAssets)
        emit logMessage(tr("Copied %1 legacy asset(s) into the virtual asset directory.").arg(copied));
}

void VersionInstaller::extractNatives()
{
    const Platform platform = Platform::current();
    const QString nativesRoot = m_meta.nativesRootDir(m_versionsDir);
    const QString target = m_meta.nativesExtractionDir(m_versionsDir);

    QDir(nativesRoot).removeRecursively();
    QDir().mkpath(target);
    if (m_meta.usesSplitNatives()) {
        QDir().mkpath(QDir(nativesRoot).filePath(QStringLiteral("lwjgl")));
        QDir().mkpath(QDir(nativesRoot).filePath(QStringLiteral("jna")));
        QDir().mkpath(QDir(nativesRoot).filePath(QStringLiteral("netty")));
    }

    const auto nativeLibraries = m_meta.nativeLibraries(platform);
    setStage(Stage::Natives, tr("Extracting native libraries"),
             tr("%n archive(s)", nullptr, static_cast<int>(nativeLibraries.size())));

    if (nativeLibraries.isEmpty()) {
        emit logMessage(tr("This version does not declare separate native libraries."));
        finishSuccessfully();
        return;
    }

    for (int i = 0; i < nativeLibraries.size(); ++i) {
        const auto &[name, download] = nativeLibraries.at(i);
        const QString archive = QDir(m_librariesDir).filePath(download.path);
        QString error;
        emit logMessage(tr("Extracting %1").arg(name));
        if (!ZipExtractor::extract(archive, target, &error)) {
            fail(tr("Could not extract native library %1: %2").arg(name, error));
            return;
        }
        setProgress(stageBase(Stage::Natives)
                    + stageSpan(Stage::Natives) * (i + 1) / nativeLibraries.size());
        setDetail(tr("%1 of %2 native archives").arg(i + 1).arg(nativeLibraries.size()));
    }

    finishSuccessfully();
}

void VersionInstaller::finishSuccessfully()
{
    m_running = false;
    m_stage = Stage::Finished;
    m_stageText = tr("Installation complete");
    m_detail = tr("Minecraft %1 is ready.").arg(m_meta.id);
    m_progress = 1.0;
    emit stageChanged();
    emit detailChanged();
    emit progressChanged();
    emit runningChanged();

    qInfo().noquote() << tr("Installation of %1 finished.").arg(m_meta.id);

    emit finished(m_instanceId);
}

void VersionInstaller::fail(const QString &error)
{
    if (m_downloads) {
        m_downloads->disconnect(this);
        m_downloads->cancel();
        m_downloads->deleteLater();
        m_downloads = nullptr;
    }
    m_running = false;
    m_stage = Stage::Failed;
    m_stageText = tr("Installation failed");
    m_detail = error;
    emit runningChanged();
    emit stageChanged();
    emit detailChanged();
    emit failed(error);
}

void VersionInstaller::setStage(Stage stage, const QString &title, const QString &detail)
{
    m_stage = stage;
    m_stageText = title;
    setDetail(detail);
    emit stageChanged();
}

void VersionInstaller::setDetail(const QString &detail)
{
    if (detail == m_detail)
        return;
    m_detail = detail;
    emit detailChanged();
}

void VersionInstaller::setProgress(double value)
{
    const double clamped = qBound(0.0, value, 1.0);
    // The progress never goes back, even when the total of a stage grows
    // because the size of a file was not known in advance.
    if (clamped <= m_progress)
        return;
    m_progress = clamped;
    emit progressChanged();
}

void VersionInstaller::updateDownloadProgress(int completed, int total, qint64 received,
                                               qint64 bytesTotal)
{
    // The bytes give a smoother progress than the number of files.
    double ratio = 0.0;
    if (bytesTotal > 0)
        ratio = double(received) / double(bytesTotal);
    else if (total > 0)
        ratio = double(completed) / double(total);
    setProgress(stageBase(m_stage) + stageSpan(m_stage) * ratio);
    if (total <= 0)
        return;
    QString text = tr("%1 of %2 files").arg(completed).arg(total);
    if (bytesTotal > 0) {
        text += QStringLiteral(" · %1 / %2")
                    .arg(Format::bytes(received), Format::bytes(bytesTotal));
    }
    setDetail(text);
}

double VersionInstaller::stageBase(Stage stage) const
{
    switch (stage) {
    case Stage::VersionMetadata:
        return 0.0;
    case Stage::Libraries:
        return 0.01;
    case Stage::Assets:
        return 0.30;
    case Stage::Natives:
        return 0.95;
    case Stage::Finished:
        return 1.0;
    default:
        return 0.0;
    }
}

double VersionInstaller::stageSpan(Stage stage) const
{
    switch (stage) {
    case Stage::VersionMetadata:
        return 0.01;
    case Stage::Libraries:
        return 0.29;
    case Stage::Assets:
        return 0.65;
    case Stage::Natives:
        return 0.05;
    default:
        return 0.0;
    }
}
