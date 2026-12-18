#include "core/mods/ModpackInstaller.h"

#include "core/Format.h"
#include "core/minecraft/DownloadManager.h"
#include "core/minecraft/ZipExtractor.h"
#include "core/mods/ModManager.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QPair>

qint64 ModpackInfo::totalSize() const
{
    qint64 total = 0;
    for (const ModpackFile &file : files)
        total += file.size;
    return total;
}

ModpackInstaller::ModpackInstaller(QObject *parent)
    : QObject(parent)
{
}

ModpackInstaller::~ModpackInstaller()
{
    if (m_downloads) {
        m_downloads->disconnect(this);
        m_downloads->cancel();
        m_downloads->deleteLater();
    }
}

bool ModpackInstaller::inspect(const QString &archivePath, ModpackInfo *info, QString *error)
{
    QFileInfo archiveInfo(archivePath);
    if (!archiveInfo.exists() || !archiveInfo.isFile()) {
        if (error)
            *error = QObject::tr("The modpack file does not exist: %1").arg(archivePath);
        return false;
    }

    QByteArray indexData;
    if (!ZipExtractor::readEntry(archivePath, QStringLiteral("modrinth.index.json"), &indexData,
                                 error)) {
        if (error && error->isEmpty())
            *error = QObject::tr("%1 is not a Modrinth modpack (.mrpack): modrinth.index.json is "
                                 "missing.").arg(archiveInfo.fileName());
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(indexData, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error)
            *error = QObject::tr("The modpack index is invalid: %1").arg(parseError.errorString());
        return false;
    }

    const QJsonObject root = document.object();
    ModpackInfo result;
    result.archivePath = archivePath;
    result.name = root.value(QStringLiteral("name")).toString();
    result.summary = root.value(QStringLiteral("summary")).toString();
    result.versionId = root.value(QStringLiteral("versionId")).toString();
    if (result.name.isEmpty())
        result.name = archiveInfo.completeBaseName();

    const QJsonObject dependencies = root.value(QStringLiteral("dependencies")).toObject();
    result.minecraftVersion = dependencies.value(QStringLiteral("minecraft")).toString();
    const QList<QPair<QString, QString>> loaderKeys = {
        { QStringLiteral("fabric-loader"), QStringLiteral("fabric") },
        { QStringLiteral("quilt-loader"), QStringLiteral("quilt") },
        { QStringLiteral("forge"), QStringLiteral("forge") },
        { QStringLiteral("neoforge"), QStringLiteral("neoforge") },
    };
    for (const auto &loader : loaderKeys) {
        if (!dependencies.contains(loader.first))
            continue;
        result.loaderType = loader.second;
        result.loaderVersion = dependencies.value(loader.first).toString().trimmed();
        if (result.loaderType == QLatin1String("forge")
            && !result.loaderVersion.startsWith(result.minecraftVersion + QLatin1Char('-'))) {
            // mrpack stores Forge as its short version (for example 47.2.0),
            // while the Maven installer artifact uses <mc>-<forge>.
            result.loaderVersion = result.minecraftVersion + QLatin1Char('-') + result.loaderVersion;
        }
        break;
    }
    if (result.loaderType.isEmpty()) {
        // Do not silently import a pack into a vanilla instance when it asks
        // for an unknown loader. The standard Forge and NeoForge keys are
        // handled above; this catches future/unsupported loader declarations.
        for (auto it = dependencies.constBegin(); it != dependencies.constEnd(); ++it) {
            if (it.key() == QLatin1String("minecraft"))
                continue;
            if (error)
                *error = QObject::tr("The modpack requires an unsupported loader: %1.")
                             .arg(it.key());
            return false;
        }
    }
    if (!result.loaderType.isEmpty() && result.loaderVersion.isEmpty()) {
        if (error)
            *error = QObject::tr("The modpack does not specify a version for the %1 loader.")
                         .arg(result.loaderType);
        return false;
    }

    const QJsonArray files = root.value(QStringLiteral("files")).toArray();
    for (const QJsonValue &value : files) {
        const QJsonObject object = value.toObject();
        ModpackFile file;
        file.path = object.value(QStringLiteral("path")).toString();
        const QJsonObject hashes = object.value(QStringLiteral("hashes")).toObject();
        file.sha1 = hashes.value(QStringLiteral("sha1")).toString();
        file.sha512 = hashes.value(QStringLiteral("sha512")).toString();
        file.size = static_cast<qint64>(object.value(QStringLiteral("fileSize")).toDouble());
        for (const QJsonValue &download : object.value(QStringLiteral("downloads")).toArray())
            file.downloads.append(download.toString());
        const QJsonObject env = object.value(QStringLiteral("env")).toObject();
        file.clientEnvironment = env.value(QStringLiteral("client")).toString(
            QStringLiteral("required"));

        // Reject paths that would escape the game directory.
        QString clean = QDir::cleanPath(file.path);
        if (clean.startsWith(QLatin1String("../")) || clean == QLatin1String("..")
            || clean.startsWith(QLatin1Char('/'))) {
            if (error)
                *error = QObject::tr("The modpack contains an unsafe path: %1").arg(file.path);
            return false;
        }
        if (!file.isValid())
            continue;
        result.files.append(file);
    }

    QStringList entries;
    if (!ZipExtractor::listEntries(archivePath, &entries, error))
        return false;
    for (const QString &entry : entries) {
        if (entry.startsWith(QLatin1String("overrides/")))
            result.hasOverrides = true;
        else if (entry.startsWith(QLatin1String("client-overrides/")))
            result.hasClientOverrides = true;
    }

    if (result.minecraftVersion.isEmpty()) {
        if (error)
            *error = QObject::tr("The modpack does not declare a Minecraft version.");
        return false;
    }

    if (info)
        *info = result;
    return true;
}

bool ModpackInstaller::applyOverrides(const ModpackInfo &info, const QString &gameDir,
                                      QString *error)
{
    if (info.hasOverrides) {
        if (!ZipExtractor::extractSubdirectory(info.archivePath, QStringLiteral("overrides/"),
                                               gameDir, error)) {
            return false;
        }
    }
    if (info.hasClientOverrides) {
        // The client overrides win over the shared ones.
        if (!ZipExtractor::extractSubdirectory(info.archivePath,
                                               QStringLiteral("client-overrides/"), gameDir,
                                               error)) {
            return false;
        }
    }
    return true;
}

void ModpackInstaller::install(const ModpackInfo &info, const QString &instanceId,
                               const QString &gameDir)
{
    if (m_running)
        return;

    m_info = info;
    m_instanceId = instanceId;
    m_gameDir = gameDir;
    m_cancelRequested = false;
    m_progress = 0.0;

    m_running = true;
    setError({});
    setProgress(0.0);
    setStatus(tr("Preparing the modpack…"));
    emit runningChanged();

    startDownloads();
}

void ModpackInstaller::startDownloads()
{
    if (m_cancelRequested) {
        fail(tr("The modpack import was canceled."));
        return;
    }

    QDir().mkpath(m_gameDir);

    QVector<DownloadRequest> requests;
    requests.reserve(m_info.files.size());
    m_fileDestinations.clear();
    m_preexistingFiles.clear();
    for (const ModpackFile &file : m_info.files) {
        if (!file.appliesToClient())
            continue;
        DownloadRequest request;
        request.url = file.downloads.first();
        request.destination = QDir(m_gameDir).filePath(file.path);
        request.sha1 = file.sha1;
        request.size = file.size > 0 ? file.size : -1;
        m_fileDestinations.append(request.destination);
        // A file that was already there before this import is left alone when
        // the import fails; only the files of this import are cleaned up.
        if (QFileInfo::exists(request.destination))
            m_preexistingFiles.insert(request.destination);
        requests.append(request);
    }

    if (requests.isEmpty()) {
        onDownloadsFinished();
        return;
    }

    if (m_downloads) {
        m_downloads->disconnect(this);
        m_downloads->cancel();
        m_downloads->deleteLater();
    }
    m_downloads = new DownloadManager(this);
    m_downloads->setConcurrency(4);
    m_downloads->setMaxAttempts(3);
    connect(m_downloads, &DownloadManager::finished, this, &ModpackInstaller::onDownloadsFinished);
    connect(m_downloads, &DownloadManager::failed, this, [this](const QString &error) {
        fail(tr("Modpack download failed: %1").arg(error));
    });
    connect(m_downloads, &DownloadManager::canceled, this, [this] {
        m_cancelRequested = true;
        fail(tr("The modpack import was canceled."));
    });
    connect(m_downloads, &DownloadManager::progress, this,
            [this](int completed, int total, qint64 received, qint64 bytesTotal) {
                // The files make up the first nine tenths, the overrides the
                // last one.
                setProgress(total > 0 ? 0.9 * double(completed) / double(total) : 0.0);
                setProgressText(Format::download(completed, total, received, bytesTotal));
                setStatus(tr("Downloading modpack files… %1/%2").arg(completed).arg(total));
            });

    setStatus(tr("Downloading %1 modpack file(s)…").arg(requests.size()));
    m_downloads->enqueue(requests);
    m_downloads->start();
}

void ModpackInstaller::onDownloadsFinished()
{
    if (m_cancelRequested) {
        fail(tr("The modpack import was canceled."));
        return;
    }

    setProgress(0.9);
    setProgressText(tr("Applying the pack overrides…"));
    setStatus(tr("Applying the pack overrides…"));
    QString error;
    if (!applyOverrides(m_info, m_gameDir, &error)) {
        fail(tr("Could not apply the modpack overrides: %1").arg(error));
        return;
    }

    // Make the mod files of the pack visible in the mod index of the instance.
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    for (const ModpackFile &file : m_info.files) {
        if (!file.appliesToClient())
            continue;
        if (!file.path.startsWith(QLatin1String("mods/")))
            continue;
        const QString fileName = file.path.mid(5);
        ModManager::upsertIndexEntry(
            m_instanceId, m_gameDir,
            ModManager::modToMap(fileName, QFileInfo(fileName).completeBaseName(), QString(),
                                 QString(), QString(), file.sha1, file.size, now));
    }

    emit logMessage(tr("Modpack %1 installed.").arg(m_info.name));
    finish();
}

void ModpackInstaller::cancel()
{
    if (!m_running)
        return;
    m_cancelRequested = true;
    if (m_downloads) {
        m_downloads->cancel();
        return;
    }
    fail(tr("The modpack import was canceled."));
}

void ModpackInstaller::finish()
{
    m_running = false;
    setProgress(1.0);
    setProgressText({});
    setStatus(tr("Modpack installed."));
    emit runningChanged();
    emit finished(m_instanceId);
}

void ModpackInstaller::fail(const QString &error)
{
    // Files that were downloaded but never made it into the index would be
    // loaded by the game without the launcher knowing about them.
    for (const QString &destination : m_fileDestinations) {
        if (!m_preexistingFiles.contains(destination))
            QFile::remove(destination);
    }
    m_fileDestinations.clear();
    m_preexistingFiles.clear();

    m_running = false;
    setError(error);
    setStatus({});
    setProgressText({});
    emit runningChanged();
    emit failed(error);
}

void ModpackInstaller::setStatus(const QString &status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void ModpackInstaller::setError(const QString &error)
{
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void ModpackInstaller::setProgress(double value)
{
    if (qFuzzyCompare(m_progress, value))
        return;
    m_progress = value;
    emit progressChanged();
}

void ModpackInstaller::setProgressText(const QString &text)
{
    if (m_progressText == text)
        return;
    m_progressText = text;
    emit progressChanged();
}
