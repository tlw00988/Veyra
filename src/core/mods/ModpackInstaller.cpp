#include "core/mods/ModpackInstaller.h"

#include "core/Paths.h"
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

namespace {

QString sha1OfFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha1);
    if (!hash.addData(&file))
        return {};
    return QString::fromLatin1(hash.result().toHex());
}

bool isSafeRelativePath(const QString &path)
{
    if (path.isEmpty() || QDir::isAbsolutePath(path))
        return false;
    const QString clean = QDir::cleanPath(path);
    return clean != QLatin1String("..") && !clean.startsWith(QLatin1String("../"))
        && !clean.startsWith(QLatin1Char('/'));
}

bool isProtectedPath(const QString &path)
{
    static const QStringList protectedPrefixes = {
        QStringLiteral("saves/"), QStringLiteral("screenshots/"),
        QStringLiteral("logs/"), QStringLiteral("crash-reports/"),
        QStringLiteral("backups/"),
    };
    for (const QString &prefix : protectedPrefixes) {
        if (path.startsWith(prefix, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

QStringList manifestPaths(const QJsonObject &manifest)
{
    QStringList result;
    for (const QJsonValue &value : manifest.value(QStringLiteral("files")).toArray()) {
        const QString path = value.toObject().value(QStringLiteral("path")).toString();
        if (!path.isEmpty() && !result.contains(path))
            result.append(path);
    }
    return result;
}

QString backupJsonPath(const QString &backupDir)
{
    return QDir(backupDir).filePath(QStringLiteral("backup.json"));
}

QString backupManifestPath(const QString &backupDir)
{
    return QDir(backupDir).filePath(QStringLiteral("manifest.json"));
}

QString backupFilesDir(const QString &backupDir)
{
    return QDir(backupDir).filePath(QStringLiteral("files"));
}

QStringList backupDirs(const QString &instanceId)
{
    const QDir root(QDir(Paths::instanceDir(instanceId)).filePath(QStringLiteral("modpack-backups")));
    if (!root.exists())
        return {};
    QStringList dirs;
    const QFileInfoList entries = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot,
                                                     QDir::Name);
    for (const QFileInfo &info : entries) {
        if (QFileInfo::exists(QDir(info.absoluteFilePath()).filePath(QStringLiteral("backup.json"))))
            dirs.append(info.absoluteFilePath());
    }
    return dirs;
}

bool readBackupRecords(const QString &backupDir, QVector<QJsonObject> *records, QString *error)
{
    QFile file(backupJsonPath(backupDir));
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("Cannot read backup metadata.");
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error)
            *error = QStringLiteral("Invalid backup metadata.");
        return false;
    }
    QVector<QJsonObject> result;
    for (const QJsonValue &value : document.object().value(QStringLiteral("files")).toArray())
        result.append(value.toObject());
    *records = result;
    return true;
}

void removeEmptyParentDirs(const QString &filePath, const QString &rootDir)
{
    const QString root = QDir(rootDir).absolutePath();
    QDir dir = QFileInfo(filePath).absoluteDir();
    while (dir.absolutePath() != root && dir.absolutePath().startsWith(root + QLatin1Char('/'))) {
        if (!dir.entryList(QDir::NoDotAndDotDot | QDir::AllEntries).isEmpty())
            break;
        const QString path = dir.absolutePath();
        if (!dir.cdUp() || !QDir().rmdir(path))
            break;
    }
}

bool writeJsonFile(const QString &path, const QJsonObject &object)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    return true;
}

} // namespace

qint64 ModpackInfo::totalSize() const
{
    qint64 total = 0;
    for (const ModpackFile &file : files)
        total += file.size;
    return total;
}

int ModpackInfo::clientFileCount() const
{
    int count = 0;
    for (const ModpackFile &file : files) {
        if (file.appliesToClient())
            ++count;
    }
    return count;
}

int ModpackInfo::modCount() const
{
    int count = 0;
    for (const ModpackFile &file : files) {
        if (file.appliesToClient() && file.path.startsWith(QStringLiteral("mods/")))
            ++count;
    }
    return count;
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
    QStringList sharedOverrides;
    QStringList clientOverrides;
    for (const QString &entry : entries) {
        QString relative;
        if (entry.startsWith(QLatin1String("overrides/"))) {
            result.hasOverrides = true;
            relative = entry.mid(QStringLiteral("overrides/").size());
        } else if (entry.startsWith(QLatin1String("client-overrides/"))) {
            result.hasClientOverrides = true;
            relative = entry.mid(QStringLiteral("client-overrides/").size());
        } else {
            continue;
        }
        if (relative.isEmpty() || entry.endsWith(QLatin1Char('/')))
            continue;
        if (!isSafeRelativePath(relative)) {
            if (error)
                *error = QObject::tr("The modpack contains an unsafe override path: %1").arg(entry);
            return false;
        }
        const QString clean = QDir::cleanPath(relative);
        if (clean.startsWith(QLatin1String("overrides/")) && relative.isEmpty())
            continue;
        if (entry.startsWith(QLatin1String("client-overrides/")))
            clientOverrides.append(clean);
        else
            sharedOverrides.append(clean);
    }
    QStringList overrideFiles = sharedOverrides;
    for (const QString &path : clientOverrides) {
        if (!overrideFiles.contains(path))
            overrideFiles.append(path);
    }
    result.overrideFiles = overrideFiles;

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

QString ModpackInstaller::manifestPath(const QString &instanceId)
{
    return QDir(Paths::instanceDir(instanceId)).filePath(QStringLiteral("modpack-files.json"));
}

QJsonObject ModpackInstaller::loadManifest(const QString &instanceId)
{
    QFile file(manifestPath(instanceId));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    return error.error == QJsonParseError::NoError ? document.object() : QJsonObject();
}

bool ModpackInstaller::saveManifest(const QString &instanceId, const QString &gameDir,
                                    const ModpackInfo &info, const QStringList &paths)
{
    QJsonArray files;
    for (const QString &path : paths) {
        if (!isSafeRelativePath(path))
            continue;
        QJsonObject entry;
        entry.insert(QStringLiteral("path"), path);
        entry.insert(QStringLiteral("sha1"), sha1OfFile(QDir(gameDir).filePath(path)));
        files.append(entry);
    }
    QJsonObject manifest;
    manifest.insert(QStringLiteral("formatVersion"), 1);
    manifest.insert(QStringLiteral("name"), info.name);
    manifest.insert(QStringLiteral("versionId"), info.versionId);
    manifest.insert(QStringLiteral("files"), files);
    return writeJsonFile(manifestPath(instanceId), manifest);
}

QStringList ModpackInstaller::staleFilesFor(const QString &instanceId, const QString &gameDir,
                                            const ModpackInfo &info)
{
    const QJsonObject manifest = loadManifest(instanceId);
    QStringList newPaths;
    for (const ModpackFile &file : info.files) {
        if (file.appliesToClient())
            newPaths.append(QDir::cleanPath(file.path));
    }
    for (const QString &path : info.overrideFiles)
        newPaths.append(QDir::cleanPath(path));

    QStringList stale;
    for (const QJsonValue &value : manifest.value(QStringLiteral("files")).toArray()) {
        const QJsonObject object = value.toObject();
        const QString path = QDir::cleanPath(object.value(QStringLiteral("path")).toString());
        if (path.isEmpty() || newPaths.contains(path) || isProtectedPath(path))
            continue;
        const QString fullPath = QDir(gameDir).filePath(path);
        if (!QFileInfo::exists(fullPath))
            continue;
        // Only remove a file that is still exactly the one the old pack
        // installed; a file changed by the user stays.
        const QString storedSha1 = object.value(QStringLiteral("sha1")).toString();
        if (storedSha1.isEmpty() || sha1OfFile(fullPath).compare(storedSha1, Qt::CaseInsensitive) != 0)
            continue;
        stale.append(path);
    }
    return stale;
}

bool ModpackInstaller::createBackup(const QStringList &extraPaths, QString *error)
{
    if (m_backup.active)
        return true;
    const QString root = QDir(Paths::instanceDir(m_instanceId))
                             .filePath(QStringLiteral("modpack-backups"));
    const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
    const QString backupDir = QDir(root).filePath(stamp);
    QDir().mkpath(backupFilesDir(backupDir));

    QStringList paths;
    for (const ModpackFile &file : m_info.files) {
        if (file.appliesToClient())
            paths.append(QDir::cleanPath(file.path));
    }
    for (const QString &path : m_info.overrideFiles)
        paths.append(QDir::cleanPath(path));
    for (const QString &path : extraPaths)
        paths.append(QDir::cleanPath(path));
    paths.removeDuplicates();

    QJsonArray records;
    for (const QString &path : std::as_const(paths)) {
        if (!isSafeRelativePath(path))
            continue;
        const QString source = QDir(m_gameDir).filePath(path);
        const bool existed = QFileInfo::exists(source) && QFileInfo(source).isFile();
        QJsonObject record;
        record.insert(QStringLiteral("path"), path);
        record.insert(QStringLiteral("existed"), existed);
        if (existed) {
            const QString target = QDir(backupFilesDir(backupDir)).filePath(path);
            QDir().mkpath(QFileInfo(target).absolutePath());
            if (!QFile::copy(source, target)) {
                if (error)
                    *error = tr("Could not back up %1 before the update.").arg(path);
                QDir(backupDir).removeRecursively();
                return false;
            }
            record.insert(QStringLiteral("sha1"), sha1OfFile(source));
        }
        records.append(record);
    }
    const QString oldManifest = manifestPath(m_instanceId);
    if (QFileInfo::exists(oldManifest) && !QFile::copy(oldManifest, backupManifestPath(backupDir))) {
        if (error)
            *error = tr("Could not back up the modpack file list before the update.");
        QDir(backupDir).removeRecursively();
        return false;
    }
    QJsonObject metadata;
    metadata.insert(QStringLiteral("createdAt"), QDateTime::currentMSecsSinceEpoch());
    metadata.insert(QStringLiteral("files"), records);
    if (!writeJsonFile(backupJsonPath(backupDir), metadata)) {
        if (error)
            *error = tr("Could not write the update backup.");
        QDir(backupDir).removeRecursively();
        return false;
    }

    m_backup.active = true;
    m_backup.automatic = true;
    m_backup.dir = backupDir;

    // Keep the three newest backups; older ones are no longer offered for
    // rollback.
    const QStringList all = backupDirs(m_instanceId);
    for (int i = 0; i < all.size() - 3; ++i) {
        if (all.at(i) != backupDir)
            QDir(all.at(i)).removeRecursively();
    }
    return true;
}

bool ModpackInstaller::restoreBackup(const QString &backupDir, QString *error) const
{
    QVector<QJsonObject> records;
    if (!readBackupRecords(backupDir, &records, error))
        return false;
    for (const QJsonObject &record : records) {
        const QString path = QDir::cleanPath(record.value(QStringLiteral("path")).toString());
        if (!isSafeRelativePath(path))
            continue;
        const QString destination = QDir(m_gameDir).filePath(path);
        if (record.value(QStringLiteral("existed")).toBool()) {
            const QString source = QDir(backupFilesDir(backupDir)).filePath(path);
            QDir().mkpath(QFileInfo(destination).absolutePath());
            if (QFileInfo::exists(destination) && !QFile::remove(destination)) {
                if (error)
                    *error = tr("Could not restore %1 from the backup.").arg(path);
                return false;
            }
            if (!QFile::copy(source, destination)) {
                if (error)
                    *error = tr("Could not restore %1 from the backup.").arg(path);
                return false;
            }
        } else if (QFileInfo::exists(destination)) {
            QFile::remove(destination);
            removeEmptyParentDirs(destination, m_gameDir);
        }
    }
    const QString manifest = manifestPath(m_instanceId);
    const QString backupManifest = backupManifestPath(backupDir);
    const QStringList newerFiles = manifestPaths(loadManifest(m_instanceId));
    QStringList restoredFiles;
    if (QFileInfo::exists(backupManifest)) {
        QFile oldManifestFile(backupManifest);
        if (oldManifestFile.open(QIODevice::ReadOnly)) {
            QJsonParseError parseError{};
            const QJsonDocument document
                = QJsonDocument::fromJson(oldManifestFile.readAll(), &parseError);
            if (parseError.error == QJsonParseError::NoError && document.isObject())
                restoredFiles = manifestPaths(document.object());
        }
        QFile::remove(manifest);
        QDir().mkpath(QFileInfo(manifest).absolutePath());
        if (!QFile::copy(backupManifest, manifest)) {
            if (error)
                *error = tr("Could not restore the modpack file list.");
            return false;
        }
    } else {
        QFile::remove(manifest);
    }
    // Files that the newer pack version added are removed from the game
    // directory above; drop their mod index rows as well so they do not
    // linger as stale metadata.
    const QJsonObject currentIndex = ModManager::loadIndex(m_instanceId);
    QJsonArray mods = currentIndex.value(QStringLiteral("mods")).toArray();
    bool indexChanged = false;
    for (int i = mods.size() - 1; i >= 0; --i) {
        const QJsonObject row = mods.at(i).toObject();
        const QString fileName = row.value(QStringLiteral("fileName")).toString();
        if (fileName.isEmpty())
            continue;
        const QString path = QStringLiteral("mods/") + fileName;
        if (newerFiles.contains(path) && !restoredFiles.contains(path)) {
            mods.removeAt(i);
            indexChanged = true;
        }
    }
    if (indexChanged) {
        QJsonObject index = currentIndex;
        index.insert(QStringLiteral("mods"), mods);
        ModManager::saveIndex(m_instanceId, index);
    }
    return true;
}

bool ModpackInstaller::rollbackLatest(const QString &instanceId, const QString &gameDir,
                                      QString *error)
{
    const QStringList dirs = backupDirs(instanceId);
    if (dirs.isEmpty()) {
        if (error)
            *error = tr("There is no modpack update backup to restore.");
        return false;
    }
    const QString backupDir = dirs.last();
    ModpackInstaller installer;
    installer.m_instanceId = instanceId;
    installer.m_gameDir = gameDir;
    if (!installer.restoreBackup(backupDir, error))
        return false;
    QDir(backupDir).removeRecursively();
    return true;
}

bool ModpackInstaller::hasBackup(const QString &instanceId)
{
    return !backupDirs(instanceId).isEmpty();
}

void ModpackInstaller::discardBackup()
{
    if (m_backup.active && !m_backup.dir.isEmpty())
        QDir(m_backup.dir).removeRecursively();
    m_backup = {};
}

void ModpackInstaller::cleanupStaleFiles(const QStringList &newPaths)
{
    const QJsonObject manifest = loadManifest(m_instanceId);
    QStringList newSet = newPaths;
    newSet.removeDuplicates();

    for (const QJsonValue &value : manifest.value(QStringLiteral("files")).toArray()) {
        const QJsonObject object = value.toObject();
        const QString path = QDir::cleanPath(object.value(QStringLiteral("path")).toString());
        if (!isSafeRelativePath(path) || newSet.contains(path) || isProtectedPath(path))
            continue;
        const QString fullPath = QDir(m_gameDir).filePath(path);
        if (!QFileInfo::exists(fullPath))
            continue;
        const QString storedSha1 = object.value(QStringLiteral("sha1")).toString();
        // A stale file is only removed while it still matches what the old
        // pack installed; user modifications and personal files stay.
        if (storedSha1.isEmpty()
            || sha1OfFile(fullPath).compare(storedSha1, Qt::CaseInsensitive) != 0) {
            continue;
        }
        if (QFile::remove(fullPath)) {
            removeEmptyParentDirs(fullPath, m_gameDir);
            if (path.startsWith(QStringLiteral("mods/"))) {
                const QString fileName = path.mid(QStringLiteral("mods/").size());
                QJsonObject index = ModManager::loadIndex(m_instanceId);
                QJsonArray mods = index.value(QStringLiteral("mods")).toArray();
                for (int i = mods.size() - 1; i >= 0; --i) {
                    if (mods.at(i).toObject().value(QStringLiteral("fileName")).toString()
                        == fileName) {
                        mods.removeAt(i);
                    }
                }
                index.insert(QStringLiteral("mods"), mods);
                ModManager::saveIndex(m_instanceId, index);
            }
            emit logMessage(tr("Removed stale pack file %1").arg(path));
        }
    }
}

void ModpackInstaller::install(const ModpackInfo &info, const QString &instanceId,
                               const QString &gameDir, bool update)
{
    if (m_running)
        return;

    m_info = info;
    m_instanceId = instanceId;
    m_gameDir = gameDir;
    m_isUpdate = update || QFileInfo::exists(manifestPath(instanceId));
    m_cancelRequested = false;
    m_progress = 0.0;
    m_backup = {};

    m_running = true;
    setError({});
    setProgress(0.0);
    setStatus(update ? tr("Preparing the modpack update…") : tr("Preparing the modpack…"));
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

    if (m_isUpdate) {
        QString backupError;
        const QStringList oldPaths = manifestPaths(loadManifest(m_instanceId));
        if (!createBackup(oldPaths, &backupError)) {
            fail(backupError);
            return;
        }
    }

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

    QStringList newPaths;
    for (const ModpackFile &file : m_info.files) {
        if (file.appliesToClient())
            newPaths.append(QDir::cleanPath(file.path));
    }
    for (const QString &path : m_info.overrideFiles)
        newPaths.append(QDir::cleanPath(path));
    newPaths.removeDuplicates();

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

    if (m_isUpdate)
        cleanupStaleFiles(newPaths);

    if (!saveManifest(m_instanceId, m_gameDir, m_info, newPaths)) {
        fail(tr("Could not record the files of the modpack."));
        return;
    }

    if (m_backup.active)
        m_backup.automatic = false;
    emit logMessage(m_isUpdate ? tr("Modpack %1 updated.").arg(m_info.name)
                               : tr("Modpack %1 installed.").arg(m_info.name));
    finish();
}

void ModpackInstaller::pause()
{
    if (m_downloads && m_running) {
        m_downloads->pause();
        emit progressChanged();
        emit statusChanged();
    }
}

void ModpackInstaller::resume()
{
    if (m_downloads && m_running && m_downloads->isPaused()) {
        m_downloads->resume();
        emit progressChanged();
        emit statusChanged();
    }
}

bool ModpackInstaller::isPaused() const
{
    return m_downloads && m_downloads->isPaused();
}

qint64 ModpackInstaller::bytesPerSecond() const
{
    return m_downloads ? m_downloads->bytesPerSecond() : 0;
}

qint64 ModpackInstaller::etaSeconds() const
{
    return m_downloads ? m_downloads->etaSeconds() : -1;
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
    m_backup = {};
    m_running = false;
    setProgress(1.0);
    setProgressText({});
    setStatus(tr("Modpack installed."));
    emit runningChanged();
    emit finished(m_instanceId);
}

void ModpackInstaller::fail(const QString &error)
{
    QString rollbackNote;
    if (m_backup.active) {
        QString rollbackError;
        if (restoreBackup(m_backup.dir, &rollbackError)) {
            discardBackup();
            rollbackNote = tr(" The previous files were restored.");
        } else {
            rollbackNote = tr(" The update backup is kept at %1: %2")
                               .arg(m_backup.dir, rollbackError);
        }
    } else {
        // Files that were downloaded but never made it into the index would be
        // loaded by the game without the launcher knowing about them.
        for (const QString &destination : m_fileDestinations) {
            if (!m_preexistingFiles.contains(destination))
                QFile::remove(destination);
        }
    }
    m_fileDestinations.clear();
    m_preexistingFiles.clear();
    m_backup = {};

    const QString message = error + rollbackNote;
    m_running = false;
    setError(message);
    setStatus({});
    setProgressText({});
    emit runningChanged();
    emit failed(message);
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
