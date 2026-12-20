#include "core/mods/ModManager.h"

#include "core/Paths.h"
#include "core/Format.h"
#include "core/minecraft/DownloadManager.h"
#include "core/modrinth/ModrinthApi.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <functional>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace {

QString sha512Of(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha512);
    if (!hash.addData(&file))
        return {};
    return QString::fromLatin1(hash.result().toHex());
}

} // namespace

ModManager::ModManager(QObject *parent)
    : QObject(parent)
{
}

void ModManager::setApi(ModrinthApi *api)
{
    m_api = api;
    if (!m_api)
        return;
    QObject::connect(m_api, &ModrinthApi::versionFinished, this,
                     &ModManager::onVersionFinished, Qt::UniqueConnection);
    QObject::connect(m_api, &ModrinthApi::projectVersionsFinished, this,
                     &ModManager::onProjectVersionsFinished, Qt::UniqueConnection);
    // A failed lookup has to release its fetch counter as well, otherwise the
    // installation would wait for a result that never comes (a dependency
    // project that was removed from Modrinth answers with 404, for example).
    QObject::connect(m_api, &ModrinthApi::failed, this, &ModManager::onApiFailed,
                     Qt::UniqueConnection);
}

ModManager::~ModManager()
{
    if (m_downloads) {
        m_downloads->disconnect(this);
        m_downloads->cancel();
        m_downloads->deleteLater();
    }
}

QString ModManager::modsDirectory(const QString &gameDir)
{
    return QDir(gameDir).filePath(QStringLiteral("mods"));
}

QString ModManager::indexPath(const QString &instanceId)
{
    return QDir(Paths::instanceDir(instanceId)).filePath(QStringLiteral("mods.json"));
}

QJsonObject ModManager::loadIndex(const QString &instanceId)
{
    QFile file(indexPath(instanceId));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return {};
    return document.object();
}

bool ModManager::saveIndex(const QString &instanceId, const QJsonObject &index)
{
    const QString path = indexPath(instanceId);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    file.write(QJsonDocument(index).toJson(QJsonDocument::Indented));
    file.close();
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
    return true;
}

QVariantMap ModManager::modToMap(const QString &fileName, const QString &title,
                                 const QString &projectId, const QString &versionId,
                                 const QString &versionNumber, const QString &sha1,
                                 qint64 size, qint64 installedAt)
{
    QVariantMap map;
    map.insert(QStringLiteral("fileName"), fileName);
    map.insert(QStringLiteral("title"), title);
    map.insert(QStringLiteral("projectId"), projectId);
    map.insert(QStringLiteral("versionId"), versionId);
    map.insert(QStringLiteral("versionNumber"), versionNumber);
    map.insert(QStringLiteral("sha1"), sha1);
    map.insert(QStringLiteral("size"), size);
    map.insert(QStringLiteral("installedAt"), installedAt);
    return map;
}

void ModManager::upsertIndexEntry(const QString &instanceId, const QString &gameDir,
                                  const QVariantMap &entry)
{
    QJsonObject index = loadIndex(instanceId);
    QJsonArray mods = index.value(QStringLiteral("mods")).toArray();
    const QString fileName = entry.value(QStringLiteral("fileName")).toString();
    const QString projectId = entry.value(QStringLiteral("projectId")).toString();
    const QString modsDir = modsDirectory(gameDir);

    for (int i = mods.size() - 1; i >= 0; --i) {
        const QJsonObject object = mods.at(i).toObject();
        const QString oldFile = object.value(QStringLiteral("fileName")).toString();
        const bool sameFile = oldFile == fileName;
        const bool sameProject = !projectId.isEmpty()
            && object.value(QStringLiteral("projectId")).toString() == projectId;
        if (!sameFile && !sameProject)
            continue;
        // The file of the replaced version has to go, otherwise the game
        // loads two versions of the same mod.
        if (!sameFile && !oldFile.isEmpty()) {
            QFile::remove(QDir(modsDir).filePath(oldFile));
            QFile::remove(QDir(modsDir).filePath(oldFile + QStringLiteral(".disabled")));
        }
        mods.removeAt(i);
    }
    mods.append(QJsonObject::fromVariantMap(entry));
    index.insert(QStringLiteral("mods"), mods);
    saveIndex(instanceId, index);
}

QVariantList ModManager::installedMods(const QString &instanceId, const QString &gameDir)
{
    const QJsonObject index = loadIndex(instanceId);
    QVariantList result;
    QSet<QString> indexedFiles;
    const QJsonArray mods = index.value(QStringLiteral("mods")).toArray();
    const QString modsDir = modsDirectory(gameDir);
    for (const QJsonValue &value : mods) {
        const QJsonObject object = value.toObject();
        const QString fileName = object.value(QStringLiteral("fileName")).toString();
        // A mod that was removed by hand is not listed any more. A disabled
        // mod exists under the additional .disabled suffix.
        const bool enabledFile = !fileName.isEmpty()
            && QFileInfo::exists(QDir(modsDir).filePath(fileName));
        const bool disabledFile = !fileName.isEmpty()
            && QFileInfo::exists(QDir(modsDir).filePath(fileName + QStringLiteral(".disabled")));
        if (!enabledFile && !disabledFile)
            continue;
        indexedFiles.insert(fileName.toCaseFolded());
        QVariantMap map;
        map.insert(QStringLiteral("fileName"), object.value(QStringLiteral("fileName")).toString());
        map.insert(QStringLiteral("title"), object.value(QStringLiteral("title")).toString());
        map.insert(QStringLiteral("projectId"), object.value(QStringLiteral("projectId")).toString());
        map.insert(QStringLiteral("versionId"), object.value(QStringLiteral("versionId")).toString());
        map.insert(QStringLiteral("versionNumber"),
                   object.value(QStringLiteral("versionNumber")).toString());
        map.insert(QStringLiteral("sha1"), object.value(QStringLiteral("sha1")).toString());
        map.insert(QStringLiteral("size"),
                   static_cast<qint64>(object.value(QStringLiteral("size")).toDouble()));
        map.insert(QStringLiteral("installedAt"),
                   static_cast<qint64>(object.value(QStringLiteral("installedAt")).toDouble()));
        map.insert(QStringLiteral("enabled"), enabledFile);
        const QJsonArray dependencies = object.value(QStringLiteral("dependencies")).toArray();
        if (!dependencies.isEmpty())
            map.insert(QStringLiteral("dependencies"),
                       QJsonValue(dependencies).toVariant());
        result.append(map);
    }

    const QFileInfoList files = QDir(modsDir).entryInfoList(
        QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &info : files) {
        const QString diskName = info.fileName();
        const bool disabled = diskName.endsWith(QStringLiteral(".jar.disabled"),
                                                Qt::CaseInsensitive);
        const QString fileName = disabled
            ? diskName.left(diskName.size() - QStringLiteral(".disabled").size())
            : diskName;
        if (!fileName.endsWith(QStringLiteral(".jar"), Qt::CaseInsensitive)
            || indexedFiles.contains(fileName.toCaseFolded()))
            continue;
        indexedFiles.insert(fileName.toCaseFolded());

        result.append(QVariantMap {
            { QStringLiteral("fileName"), fileName },
            { QStringLiteral("title"), QFileInfo(fileName).completeBaseName() },
            { QStringLiteral("projectId"), QString() },
            { QStringLiteral("versionId"), QString() },
            { QStringLiteral("versionNumber"), QString() },
            { QStringLiteral("sha1"), QString() },
            { QStringLiteral("size"), info.size() },
            { QStringLiteral("installedAt"), info.lastModified().toMSecsSinceEpoch() },
            { QStringLiteral("enabled"), !disabled },
        });
    }
    return result;
}

bool ModManager::importLocalFile(const QString &instanceId, const QString &gameDir,
                                 const QString &sourcePath, QString *error)
{
    if (error)
        error->clear();

    const QFileInfo source(sourcePath);
    if (instanceId.isEmpty() || gameDir.isEmpty() || !source.isFile()
        || source.suffix().compare(QStringLiteral("jar"), Qt::CaseInsensitive) != 0) {
        if (error)
            *error = tr("Choose a valid mod file with the .jar extension.");
        return false;
    }

    const QString fileName = source.fileName();
    const QString modsDir = modsDirectory(gameDir);
    const QString destination = QDir(modsDir).filePath(fileName);
    if (QFileInfo::exists(destination)
        || QFileInfo::exists(destination + QStringLiteral(".disabled"))) {
        if (error)
            *error = tr("A mod with the same file name is already installed.");
        return false;
    }
    if (!QDir().mkpath(modsDir) || !QFile::copy(source.absoluteFilePath(), destination)) {
        if (error)
            *error = tr("The mod file could not be copied into the instance.");
        return false;
    }

    const QVariantMap entry = modToMap(fileName, source.completeBaseName(), QString(),
                                       QString(), QString(), QString(), source.size(),
                                       QDateTime::currentMSecsSinceEpoch());
    QJsonObject index = loadIndex(instanceId);
    QJsonArray entries = index.value(QStringLiteral("mods")).toArray();
    entries.append(QJsonObject::fromVariantMap(entry));
    index.insert(QStringLiteral("mods"), entries);
    if (!saveIndex(instanceId, index)) {
        QFile::remove(destination);
        if (error)
            *error = tr("The mod was copied, but its index could not be saved.");
        return false;
    }
    return true;
}

QVariantList ModManager::modNotices(const QString &instanceId, const QString &gameDir)
{
    const QVariantList mods = installedMods(instanceId, gameDir);
    QSet<QString> enabledProjectIds;
    QSet<QString> allProjectIds;
    for (const QVariant &value : mods) {
        const QVariantMap mod = value.toMap();
        const QString id = mod.value(QStringLiteral("projectId")).toString();
        if (id.isEmpty())
            continue;
        allProjectIds.insert(id);
        if (mod.value(QStringLiteral("enabled")).toBool())
            enabledProjectIds.insert(id);
    }

    QVariantList notices;
    QSet<QString> seen;
    for (const QVariant &value : mods) {
        const QVariantMap mod = value.toMap();
        if (!mod.value(QStringLiteral("enabled")).toBool())
            continue;
        const QString ownerId = mod.value(QStringLiteral("projectId")).toString();
        const QString ownerTitle = mod.value(QStringLiteral("title")).toString();
        const QVariantList dependencies = mod.value(QStringLiteral("dependencies")).toList();
        for (const QVariant &depValue : dependencies) {
            const QVariantMap dependency = depValue.toMap();
            const QString type = dependency.value(QStringLiteral("type")).toString();
            const QString projectId = dependency.value(QStringLiteral("projectId")).toString();
            if (projectId.isEmpty())
                continue;
            if (type == QLatin1String("required")
                && !enabledProjectIds.contains(projectId)) {
                const QString key = QStringLiteral("missing:%1:%2").arg(ownerId, projectId);
                if (seen.contains(key))
                    continue;
                seen.insert(key);
                notices.append(QVariantMap {
                    { QStringLiteral("kind"), QStringLiteral("missing") },
                    { QStringLiteral("projectId"), projectId },
                    { QStringLiteral("versionId"),
                      dependency.value(QStringLiteral("versionId")) },
                    { QStringLiteral("title"), ownerTitle },
                    { QStringLiteral("other"), projectId },
                });
            } else if (type == QLatin1String("incompatible")
                       && allProjectIds.contains(projectId)) {
                const QString a = ownerId < projectId ? ownerId : projectId;
                const QString b = ownerId < projectId ? projectId : ownerId;
                const QString key = QStringLiteral("conflict:%1:%2").arg(a, b);
                if (seen.contains(key))
                    continue;
                seen.insert(key);
                notices.append(QVariantMap {
                    { QStringLiteral("kind"), QStringLiteral("conflict") },
                    { QStringLiteral("projectId"), ownerId },
                    { QStringLiteral("title"), ownerTitle },
                    { QStringLiteral("other"), projectId },
                });
            }
        }
    }
    return notices;
}

QVariantList ModManager::dependencyTree(const QString &instanceId, const QString &gameDir)
{
    const QVariantList mods = installedMods(instanceId, gameDir);
    QHash<QString, QVariantMap> byProject;
    QHash<QString, QVariantMap> byVersion;
    for (const QVariant &value : mods) {
        const QVariantMap map = value.toMap();
        const QString projectId = map.value(QStringLiteral("projectId")).toString();
        const QString versionId = map.value(QStringLiteral("versionId")).toString();
        if (!projectId.isEmpty()) {
            const auto existing = byProject.constFind(projectId);
            if (existing == byProject.constEnd()
                || (!existing->value(QStringLiteral("enabled")).toBool()
                    && map.value(QStringLiteral("enabled")).toBool())) {
                byProject.insert(projectId, map);
            }
        }
        if (!versionId.isEmpty())
            byVersion.insert(versionId, map);
    }

    QVariantList result;
    QSet<QString> visitedRoots;
    std::function<void(const QVariantMap &, int, const QString &, QSet<QString> &)> walk;
    walk = [&](const QVariantMap &mod, int depth, const QString &relation,
               QSet<QString> &path) {
        const QString projectId = mod.value(QStringLiteral("projectId")).toString();
        const QString title = mod.value(QStringLiteral("title")).toString();
        result.append(QVariantMap {
            { QStringLiteral("projectId"), projectId },
            { QStringLiteral("versionId"), mod.value(QStringLiteral("versionId")) },
            { QStringLiteral("title"), title.isEmpty() ? projectId : title },
            { QStringLiteral("fileName"), mod.value(QStringLiteral("fileName")) },
            { QStringLiteral("enabled"), mod.value(QStringLiteral("enabled")).toBool() },
            { QStringLiteral("depth"), depth },
            { QStringLiteral("relation"), relation },
            { QStringLiteral("installed"), true },
            { QStringLiteral("missing"), false },
        });
        const QString pathKey = !mod.value(QStringLiteral("versionId")).toString().isEmpty()
            ? mod.value(QStringLiteral("versionId")).toString()
            : QStringLiteral("p:") + projectId;
        QSet<QString> nextPath = path;
        nextPath.insert(pathKey);
        const QVariantList dependencies = mod.value(QStringLiteral("dependencies")).toList();
        for (const QVariant &depValue : dependencies) {
            const QVariantMap dependency = depValue.toMap();
            const QString type = dependency.value(QStringLiteral("type")).toString();
            if (type != QLatin1String("required") && type != QLatin1String("optional")
                && type != QLatin1String("incompatible"))
                continue;
            const QString depProject = dependency.value(QStringLiteral("projectId")).toString();
            const QString depVersion = dependency.value(QStringLiteral("versionId")).toString();
            QVariantMap target = byProject.value(depProject);
            if (target.isEmpty() && !depVersion.isEmpty())
                target = byVersion.value(depVersion);
            if (target.isEmpty()) {
                if (!depProject.isEmpty() || !depVersion.isEmpty()) {
                    const QString label = !depProject.isEmpty() ? depProject : depVersion;
                    result.append(QVariantMap {
                        { QStringLiteral("projectId"), depProject },
                        { QStringLiteral("versionId"), depVersion },
                        { QStringLiteral("title"), label },
                        { QStringLiteral("fileName"), QString() },
                        { QStringLiteral("enabled"), false },
                        { QStringLiteral("depth"), depth + 1 },
                        { QStringLiteral("relation"), type },
                        { QStringLiteral("installed"), false },
                        { QStringLiteral("missing"), true },
                    });
                }
                continue;
            }
            const QString targetVersion = target.value(QStringLiteral("versionId")).toString();
            const QString key = !targetVersion.isEmpty()
                ? targetVersion
                : QStringLiteral("p:") + target.value(QStringLiteral("projectId")).toString();
            if (nextPath.contains(key))
                continue;
            walk(target, depth + 1, type, nextPath);
        }
    };

    for (const QVariant &value : mods) {
        const QVariantMap mod = value.toMap();
        const QString projectId = mod.value(QStringLiteral("projectId")).toString();
        const QString versionId = mod.value(QStringLiteral("versionId")).toString();
        const QString key = !projectId.isEmpty() ? QStringLiteral("p:") + projectId
                                                 : mod.value(QStringLiteral("fileName")).toString();
        if (visitedRoots.contains(key))
            continue;
        visitedRoots.insert(key);
        QSet<QString> path;
        path.insert(!versionId.isEmpty() ? versionId : key);
        walk(mod, 0, QStringLiteral("root"), path);
    }
    return result;
}

void ModManager::install(const QString &instanceId, const QString &gameDir,
                         const ModrinthVersion &version, const QString &gameVersion,
                         const QStringList &loaders,
                         const QStringList &includeOptionalProjects)
{
    m_includeOptionalProjects = includeOptionalProjects;
    if (m_busy) {
        setError(tr("Another mod operation is already running."));
        return;
    }
    if (!version.isValid()) {
        setError(tr("The selected mod version has no downloadable file."));
        return;
    }

    m_instanceId = instanceId;
    m_gameDir = gameDir;
    m_gameVersion = gameVersion;
    m_loaders = loaders;
    m_pending.clear();
    m_resolutionQueue.clear();
    m_visited.clear();
    m_requestedVersions.clear();
    m_pendingProjects.clear();
    m_resolvedProjects.clear();
    // The project of the picked version counts as resolved: a dependency
    // cycle back to it must not resolve the newest version over the one
    // the user picked.
    if (!version.projectId.isEmpty())
        m_resolvedProjects.insert(version.projectId);
    m_incompatible.clear();
    m_outstandingFetches = 0;
    m_cancelRequested = false;
    m_index = loadIndex(instanceId);

    m_busy = true;
    setError({});
    setStatus(tr("Installing %1…").arg(version.name));
    emit busyChanged();
    // While the dependencies are looked up the progress is not known yet.
    setProgress(-1.0, tr("Looking up the dependencies…"));

    enqueueVersion(version);
    if (!m_busy)
        return;
    // The dependencies of the root version have to be scanned as well.
    m_resolutionQueue.append(version);
    resolveDependencies();
}

bool ModManager::isSafeFileName(const QString &fileName) const
{
    if (fileName.isEmpty())
        return false;
    if (fileName.contains(QLatin1Char('/')) || fileName.contains(QLatin1Char('\\')))
        return false;
    if (fileName == QLatin1String(".") || fileName == QLatin1String(".."))
        return false;
    return !fileName.startsWith(QLatin1Char('.'));
}

// Whether a project shows up in the installed index of the instance and its
// file is still on disk; such a dependency is already satisfied and needs no
// download. A mod that was deleted by hand does not satisfy the dependency.
bool ModManager::installedProject(const QString &projectId) const
{
    const QJsonArray mods = m_index.value(QStringLiteral("mods")).toArray();
    const QString modsDir = modsDirectory(m_gameDir);
    for (const QJsonValue &value : mods) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("projectId")).toString() != projectId)
            continue;
        const QString fileName = object.value(QStringLiteral("fileName")).toString();
        if (!fileName.isEmpty() && !QFileInfo::exists(QDir(modsDir).filePath(fileName)))
            continue;
        return true;
    }
    return false;
}

void ModManager::enqueueVersion(const ModrinthVersion &version){
    if (version.id.isEmpty() || m_visited.contains(version.id))
        return;
    const ModrinthFile *file = version.primaryFile();
    if (!file)
        return;
    if (!isSafeFileName(file->filename)) {
        // A file name outside the mods directory is not a warning: the mod
        // cannot be installed, so the whole installation is aborted.
        fail(tr("The mod %1 has a file name that is not allowed.").arg(version.name));
        return;
    }
    m_visited.insert(version.id);
    m_pending.append({*file, version});
}

void ModManager::onApiFailed(const QString &error, const QString &request)
{
    if (!m_busy)
        return;
    // Only the failures of this manager's own lookups matter; the api object
    // is shared with the search and the project detail view.
    if (request.startsWith(QLatin1String("version:"))) {
        const QString versionId = request.mid(QStringLiteral("version:").size());
        if (!m_requestedVersions.remove(versionId))
            return;
    } else if (request.startsWith(QLatin1String("projectVersions:"))) {
        const QString projectId = request.mid(QStringLiteral("projectVersions:").size());
        if (!m_pendingProjects.remove(projectId))
            return;
    } else {
        return;
    }
    --m_outstandingFetches;
    fail(tr("A dependency could not be resolved: %1").arg(error));
}

void ModManager::resolveDependencies()
{
    if (m_cancelRequested) {
        fail(tr("Installation canceled."));
        return;
    }
    // A failed enqueue aborts the whole installation.
    if (!m_busy)
        return;

    while (!m_resolutionQueue.isEmpty()) {
        const ModrinthVersion version = m_resolutionQueue.takeFirst();
        for (const ModrinthDependency &dependency : version.dependencies) {
            // A mod that is incompatible with an installed one is a warning:
            // the game crashes with both of them. Mods of the same batch
            // count as well; nothing is installed before the batch resolves.
            if (dependency.type == QLatin1String("incompatible")
                && !dependency.projectId.isEmpty()) {
                if (!m_incompatible.contains(dependency.projectId)) {
                    const QJsonArray mods = m_index.value(QStringLiteral("mods")).toArray();
                    const QString modsDir = modsDirectory(m_gameDir);
                    for (const QJsonValue &value : mods) {
                        const QJsonObject object = value.toObject();
                        if (object.value(QStringLiteral("projectId")).toString()
                                != dependency.projectId)
                            continue;
                        const QString fileName =
                            object.value(QStringLiteral("fileName")).toString();
                        if (!fileName.isEmpty()
                            && !QFileInfo::exists(QDir(modsDir).filePath(fileName)))
                            continue;
                        m_incompatible.append(dependency.projectId);
                        emit logMessage(
                            tr("%1 is not compatible with the installed mod %2.")
                                .arg(version.name,
                                      object.value(QStringLiteral("title")).toString()));
                        break;
                    }
                    if (!m_incompatible.contains(dependency.projectId)) {
                        for (const PendingMod &pending : m_pending) {
                            if (pending.version.projectId != dependency.projectId)
                                continue;
                            m_incompatible.append(dependency.projectId);
                            emit logMessage(
                                tr("%1 is not compatible with %2, which is part of this "
                                   "installation.")
                                    .arg(version.name, pending.version.name));
                            break;
                        }
                    }
                }
                continue;
            }
            if (!dependency.isRequired()) {
                if (dependency.type != QLatin1String("optional")
                    || !m_includeOptionalProjects.contains(dependency.projectId))
                    continue;
            }
            if (!dependency.versionId.isEmpty()) {
                // The dependency pins a version; that version is fetched.
                if (m_requestedVersions.contains(dependency.versionId)
                    || m_visited.contains(dependency.versionId)) {
                    continue;
                }
                if (!m_api)
                    continue;
                m_requestedVersions.insert(dependency.versionId);
                ++m_outstandingFetches;
                m_api->version(dependency.versionId);
                continue;
            }
            // A dependency that only names a project resolves into the newest
            // version that matches the instance; an installed project is left
            // alone. Most Modrinth dependencies look like this.
            if (dependency.projectId.isEmpty() || !m_api)
                continue;
            if (m_pendingProjects.contains(dependency.projectId)
                || m_resolvedProjects.contains(dependency.projectId))
                continue;
            if (installedProject(dependency.projectId)) {
                m_resolvedProjects.insert(dependency.projectId);
                continue;
            }
            m_resolvedProjects.insert(dependency.projectId);
            m_pendingProjects.insert(dependency.projectId);
            ++m_outstandingFetches;
            m_api->projectVersions(dependency.projectId, m_gameVersion, m_loaders);
        }
    }

    if (m_outstandingFetches == 0)
        startDownloads();
}

void ModManager::onProjectVersionsFinished(const QString &projectId,
                                           const QVector<ModrinthVersion> &versions)
{
    if (!m_pendingProjects.contains(projectId))
        return;
    m_pendingProjects.remove(projectId);
    --m_outstandingFetches;
    if (versions.isEmpty()) {
        emit logMessage(tr("No compatible version of the dependency %1 was found.")
                            .arg(projectId));
    } else {
        // The list is ordered from the newest; the first entry resolves the
        // dependency. Its own dependencies keep resolving recursively.
        const ModrinthVersion &version = versions.first();
        enqueueVersion(version);
        if (!m_busy)
            return;
        m_resolutionQueue.append(version);
    }
    resolveDependencies();
}

void ModManager::onVersionFinished(const ModrinthVersion &version)
{
    if (!m_requestedVersions.contains(version.id))
        return;
    m_requestedVersions.remove(version.id);
    --m_outstandingFetches;

    enqueueVersion(version);
    if (!m_busy)
        return;
    m_resolutionQueue.append(version);
    resolveDependencies();
}

void ModManager::startDownloads()
{
    if (m_cancelRequested) {
        fail(tr("Installation canceled."));
        return;
    }
    if (m_pending.isEmpty()) {
        finish();
        return;
    }

    const QString modsDir = modsDirectory(m_gameDir);
    QDir().mkpath(modsDir);

    QVector<DownloadRequest> requests;
    requests.reserve(m_pending.size());
    for (const PendingMod &pending : m_pending) {
        DownloadRequest request;
        request.url = pending.file.url;
        request.destination = QDir(modsDir).filePath(pending.file.filename);
        request.sha1 = pending.file.sha1;
        request.size = pending.file.size > 0 ? pending.file.size : -1;
        requests.append(request);
    }

    if (m_downloads) {
        m_downloads->disconnect(this);
        m_downloads->cancel();
        m_downloads->deleteLater();
    }
    m_downloads = new DownloadManager(this);
    m_downloads->setConcurrency(3);
    m_downloads->setMaxAttempts(3);
    connect(m_downloads, &DownloadManager::finished, this, &ModManager::onDownloadFinished);
    connect(m_downloads, &DownloadManager::failed, this, [this](const QString &error) {
        fail(tr("Mod download failed: %1").arg(error));
    });
    connect(m_downloads, &DownloadManager::canceled, this, [this] {
        m_cancelRequested = true;
        fail(tr("Installation canceled."));
    });
    connect(m_downloads, &DownloadManager::progress, this,
            [this](int completed, int total, qint64 received, qint64 bytesTotal) {
                setStatus(tr("Downloading mods… %1/%2").arg(completed).arg(total));
                setProgress(bytesTotal > 0 ? double(received) / double(bytesTotal) : -1.0,
                            Format::download(completed, total, received, bytesTotal));
            });

    setStatus(tr("Downloading %1 mod file(s)…").arg(m_pending.size()));
    m_downloads->enqueue(requests);
    m_downloads->start();
}

void ModManager::onDownloadFinished()
{
    if (m_cancelRequested) {
        fail(tr("Installation canceled."));
        return;
    }

    const QString modsDir = modsDirectory(m_gameDir);

    // Verification pass with the SHA-512 hash Modrinth publishes. It runs
    // over the whole batch before anything is committed: a failure in the
    // middle must not leave half of the batch installed and the mods that
    // were replaced already deleted.
    for (const PendingMod &pending : m_pending) {
        if (pending.file.sha512.isEmpty())
            continue;
        const QString path = QDir(modsDir).filePath(pending.file.filename);
        const QString actual = sha512Of(path);
        if (actual.compare(pending.file.sha512, Qt::CaseInsensitive) != 0) {
            QFile::remove(path);
            fail(tr("SHA-512 mismatch for %1.").arg(pending.file.filename));
            return;
        }
    }

    // Commit pass: replace the index entries of the same file or project and
    // remove the files of the replaced versions.
    QJsonArray mods = m_index.value(QStringLiteral("mods")).toArray();
    const qint64 now = QDateTime::currentSecsSinceEpoch();

    for (const PendingMod &pending : m_pending) {
        QVariantMap entry = modToMap(pending.file.filename, pending.version.name,
                                     pending.version.projectId, pending.version.id,
                                     pending.version.versionNumber, pending.file.sha1,
                                     pending.file.size, now);
        QVariantList dependencies;
        for (const ModrinthDependency &dependency : pending.version.dependencies) {
            dependencies.append(QVariantMap {
                { QStringLiteral("projectId"), dependency.projectId },
                { QStringLiteral("versionId"), dependency.versionId },
                { QStringLiteral("type"), dependency.type },
            });
        }
        if (!dependencies.isEmpty())
            entry.insert(QStringLiteral("dependencies"), dependencies);
        for (int i = mods.size() - 1; i >= 0; --i) {
            const QJsonObject object = mods.at(i).toObject();
            const QString oldFile = object.value(QStringLiteral("fileName")).toString();
            const bool sameFile = oldFile == pending.file.filename;
            const bool sameProject = !pending.version.projectId.isEmpty()
                && object.value(QStringLiteral("projectId")).toString()
                       == pending.version.projectId;
            if (!sameFile && !sameProject)
                continue;
            if (!sameFile && !oldFile.isEmpty()) {
                QFile::remove(QDir(modsDir).filePath(oldFile));
                QFile::remove(QDir(modsDir).filePath(oldFile + QStringLiteral(".disabled")));
            }
            mods.removeAt(i);
        }
        mods.append(QJsonObject::fromVariantMap(entry));
        emit logMessage(tr("Installed %1").arg(pending.version.name));
    }

    m_index.insert(QStringLiteral("mods"), mods);
    if (!saveIndex(m_instanceId, m_index)) {
        fail(tr("Could not update the mod index."));
        return;
    }
    finish();
}

bool ModManager::verifySha512(const QString &path, const QString &expected)
{
    if (expected.isEmpty())
        return true;
    return sha512Of(path).compare(expected, Qt::CaseInsensitive) == 0;
}

void ModManager::finish()
{
    m_busy = false;
    if (!m_incompatible.isEmpty()) {
        setStatus(tr("Mods installed, but %1 of them are not compatible with an installed mod.")
                      .arg(m_incompatible.size()));
    } else {
        setStatus(tr("Mods installed."));
    }
    setProgress(1.0, {});
    emit busyChanged();
    emit installedChanged();
    emit finished(m_instanceId);
}

void ModManager::cleanupPendingFiles()
{
    // Files that were downloaded but are not in the index would be loaded by
    // the game without the launcher knowing about them.
    const QString modsDir = modsDirectory(m_gameDir);
    for (const PendingMod &pending : m_pending)
        QFile::remove(QDir(modsDir).filePath(pending.file.filename));
}

void ModManager::fail(const QString &error)
{
    cleanupPendingFiles();
    m_busy = false;
    setError(error);
    setStatus({});
    setProgress(0.0, {});
    emit busyChanged();
    emit failed(error);
}

void ModManager::setProgress(double value, const QString &text)
{
    const double clamped = qBound(-1.0, value, 1.0);
    const bool changed = !qFuzzyCompare(m_progress + 1.0, clamped + 1.0) || m_progressText != text;
    m_progress = clamped;
    m_progressText = text;
    if (changed)
        emit progressChanged();
}

void ModManager::setStatus(const QString &status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void ModManager::setError(const QString &error)
{
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void ModManager::pause()
{
    if (m_downloads && m_busy) {
        m_downloads->pause();
        emit progressChanged();
        emit statusChanged();
    }
}

void ModManager::resume()
{
    if (m_downloads && m_busy && m_downloads->isPaused()) {
        m_downloads->resume();
        emit progressChanged();
        emit statusChanged();
    }
}

bool ModManager::isPaused() const
{
    return m_downloads && m_downloads->isPaused();
}

qint64 ModManager::bytesPerSecond() const
{
    return m_downloads ? m_downloads->bytesPerSecond() : 0;
}

qint64 ModManager::etaSeconds() const
{
    return m_downloads ? m_downloads->etaSeconds() : -1;
}

void ModManager::cancel()
{

    if (!m_busy)
        return;
    m_cancelRequested = true;
    if (m_downloads) {
        m_downloads->cancel();
        return;
    }
    fail(tr("Installation canceled."));
}

bool ModManager::setModEnabled(const QString &gameDir, const QString &fileName, bool enabled)
{
    if (fileName.isEmpty() || fileName.contains(QLatin1Char('/'))
        || fileName.contains(QLatin1Char('\\')))
        return false;
    const QDir modsDir(modsDirectory(gameDir));
    const QString active = modsDir.filePath(fileName);
    const QString disabled = active + QStringLiteral(".disabled");
    if (enabled) {
        if (QFileInfo::exists(active))
            return true;
        return QFileInfo::exists(disabled) && QDir().rename(disabled, active);
    }
    if (!QFileInfo::exists(active))
        return !QFileInfo::exists(disabled);
    return QDir().rename(active, disabled);
}

int ModManager::setAllModsEnabled(const QString &instanceId, const QString &gameDir,
                                  bool enabled)
{
    int changed = 0;
    for (const QVariant &value : installedMods(instanceId, gameDir)) {
        const QVariantMap map = value.toMap();
        if (map.value(QStringLiteral("enabled")).toBool() == enabled)
            continue;
        if (setModEnabled(gameDir, map.value(QStringLiteral("fileName")).toString(), enabled))
            ++changed;
    }
    return changed;
}

void ModManager::remove(const QString &instanceId, const QString &gameDir,
                        const QString &fileName)
{
    QFile::remove(QDir(modsDirectory(gameDir)).filePath(fileName));
    QFile::remove(QDir(modsDirectory(gameDir)).filePath(fileName + QStringLiteral(".disabled")));

    QJsonObject index = loadIndex(instanceId);
    QJsonArray mods = index.value(QStringLiteral("mods")).toArray();
    for (int i = mods.size() - 1; i >= 0; --i) {
        if (mods.at(i).toObject().value(QStringLiteral("fileName")).toString() == fileName)
            mods.removeAt(i);
    }
    index.insert(QStringLiteral("mods"), mods);
    saveIndex(instanceId, index);

    emit installedChanged();
    emit logMessage(tr("Removed %1").arg(fileName));
}
