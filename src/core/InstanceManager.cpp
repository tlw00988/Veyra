#include "core/InstanceManager.h"

#include "core/JsonUtil.h"
#include "core/Paths.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QLocale>
#include <QUuid>

InstanceManager::InstanceManager(QObject *parent)
    : QAbstractListModel(parent)
{
    reload();
}

int InstanceManager::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_instances.size();
}

QVariant InstanceManager::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_instances.size())
        return {};

    const InstanceRecord &record = m_instances.at(index.row());
    switch (role) {
    case IdRole:
        return record.id;
    case NameRole:
        return record.name;
    case VersionIdRole:
        return record.versionId;
    case VersionTypeRole:
        return record.versionType;
    case GameDirRole:
        return record.gameDir;
    case JavaPathRole:
        return record.javaPath;
    case LoaderTypeRole:
        return record.loaderType;
    case LoaderVersionRole:
        return record.loaderVersion;
    case LaunchVersionIdRole:
        return record.launchVersionId;
    case LastPlayedRole:
        return record.lastPlayedAt;
    case LastPlayedTextRole:
        if (record.lastPlayedAt <= 0)
            return tr("Never played");
        return QLocale().toString(QDateTime::fromMSecsSinceEpoch(record.lastPlayedAt),
                                  QLocale::ShortFormat);
    case CreatedRole:
        return record.createdAt;
    case MemoryMbRole:
        return record.memoryMb;
    case CustomJvmArgsRole:
        return record.customJvmArgs;
    case CustomGameArgsRole:
        return record.customGameArgs;
    case ModpackProjectIdRole:
        return record.modpackProjectId;
    case ModpackVersionIdRole:
        return record.modpackVersionId;
    case ModpackVersionNumberRole:
        return record.modpackVersionNumber;
    case ModpackNameRole:
        return record.modpackName;
    case TagsRole:
        return record.tags;
    default:
        return {};
    }
}

QHash<int, QByteArray> InstanceManager::roleNames() const
{
    return {
        {IdRole, "instanceId"},
        {NameRole, "name"},
        {VersionIdRole, "versionId"},
        {VersionTypeRole, "versionType"},
        {GameDirRole, "gameDir"},
        {JavaPathRole, "javaPath"},
        {LoaderTypeRole, "loaderType"},
        {LoaderVersionRole, "loaderVersion"},
        {LaunchVersionIdRole, "launchVersionId"},
        {LastPlayedRole, "lastPlayed"},
        {LastPlayedTextRole, "lastPlayedText"},
        {CreatedRole, "createdAt"},
        {MemoryMbRole, "memoryMb"},
        {CustomJvmArgsRole, "customJvmArgs"},
        {CustomGameArgsRole, "customGameArgs"},
        {ModpackProjectIdRole, "modpackProjectId"},
        {ModpackVersionIdRole, "modpackVersionId"},
        {ModpackVersionNumberRole, "modpackVersionNumber"},
        {ModpackNameRole, "modpackName"},
        {TagsRole, "tags"},
    };
}

int InstanceManager::count() const
{
    return m_instances.size();
}

bool InstanceManager::hasInstances() const
{
    return !m_instances.isEmpty();
}

QString InstanceManager::lastError() const
{
    return m_lastError;
}

void InstanceManager::reload()
{
    beginResetModel();
    m_instances.clear();
    QString error;
    if (!loadAll(&error))
        setLastError(error);
    endResetModel();
    emit countChanged();

    qInfo().noquote() << QStringLiteral("Instance list: %1 instance(s) loaded.")
                             .arg(m_instances.size());
}

bool InstanceManager::loadAll(QString *error)
{
    const QDir root(Paths::instancesDir());
    if (!root.exists()) {
        QDir().mkpath(root.absolutePath());
        return true;
    }

    const QFileInfoList entries = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot,
                                                     QDir::Name);
    for (const QFileInfo &entry : entries) {
        const QString manifestPath = QDir(entry.absoluteFilePath())
                                         .filePath(QStringLiteral("instance.json"));
        if (!QFileInfo::exists(manifestPath)) {
            // Leftover staging directory from a cancelled installation.
            continue;
        }

        QJsonObject object;
        QString readError;
        if (!JsonUtil::readObject(manifestPath, &object, &readError)) {
            if (error)
                *error = readError;
            continue;
        }

        InstanceRecord record = InstanceRecord::fromJson(object);
        if (!record.isValid()) {
            if (error)
                *error = tr("Skipped an invalid instance manifest: %1").arg(manifestPath);
            continue;
        }
        if (record.gameDir.isEmpty())
            record.gameDir = Paths::gameDirForName(record.name);
        m_instances.append(record);
    }

    std::sort(m_instances.begin(), m_instances.end(), [](const InstanceRecord &a,
                                                        const InstanceRecord &b) {
        if (a.lastPlayedAt != b.lastPlayedAt)
            return a.lastPlayedAt > b.lastPlayedAt;
        return a.createdAt > b.createdAt;
    });
    return true;
}

QVariantMap InstanceManager::findById(const QString &id) const
{
    const int row = rowForId(id);
    if (row < 0)
        return {};

    QVariantMap map;
    const auto roles = roleNames();
    for (auto it = roles.cbegin(); it != roles.cend(); ++it)
        map.insert(QString::fromUtf8(it.value()), data(index(row, 0), it.key()));
    map.insert(QStringLiteral("manifestPath"),
               QDir(Paths::instanceDir(id)).filePath(QStringLiteral("instance.json")));
    return map;
}

QString InstanceManager::uniqueDisplayName(const QString &wanted,
                                           const QString &exceptId) const
{
    const QString base = wanted.trimmed();
    auto taken = [this, &exceptId](const QString &candidate) {
        for (const InstanceRecord &record : m_instances) {
            if (record.id == exceptId)
                continue;
            if (record.name.compare(candidate, Qt::CaseInsensitive) == 0)
                return true;
        }
        return false;
    };
    if (!taken(base))
        return base;
    int counter = 2;
    QString candidate;
    do {
        candidate = QStringLiteral("%1 (%2)").arg(base).arg(counter++);
    } while (taken(candidate));
    return candidate;
}

QStringList InstanceManager::ids() const
{
    QStringList result;
    result.reserve(m_instances.size());
    for (const InstanceRecord &record : m_instances)
        result.append(record.id);
    return result;
}

QString InstanceManager::createInstance(const QString &id, const QString &name,
                                        const QString &versionId, const QString &versionType,
                                        const QString &gameDir, QString *error)
{
    if (id.isEmpty() || name.trimmed().isEmpty() || versionId.isEmpty()) {
        if (error)
            *error = tr("The instance name and Minecraft version must not be empty.");
        return {};
    }
    if (rowForId(id) >= 0) {
        if (error)
            *error = tr("An instance with this identifier already exists.");
        return {};
    }

    InstanceRecord record;
    record.id = id;
    record.name = uniqueDisplayName(name);
    record.versionId = versionId;
    record.versionType = versionType;
    record.gameDir = gameDir.isEmpty() ? Paths::gameDirForName(Paths::uniqueGameDirName(name))
                                       : gameDir;
    record.createdAt = QDateTime::currentMSecsSinceEpoch();

    // The game directory of an instance lives in the versions folder.
    QDir().mkpath(record.gameDir);

    const QString manifestPath = QDir(Paths::instanceDir(id))
                                     .filePath(QStringLiteral("instance.json"));
    QString writeError;
    if (!JsonUtil::writeObject(manifestPath, record.toJson(), &writeError)) {
        if (error)
            *error = writeError;
        setLastError(writeError);
        return {};
    }

    const int row = m_instances.size();
    beginInsertRows(QModelIndex(), row, row);
    m_instances.append(record);
    endInsertRows();
    emit countChanged();
    emit instanceAdded(id);
    return id;
}

bool InstanceManager::renameInstance(const QString &id, const QString &name)
{
    const int row = rowForId(id);
    if (row < 0) {
        setLastError(tr("Instance not found."));
        return false;
    }
    const QString cleaned = name.trimmed();
    if (cleaned.isEmpty()) {
        setLastError(tr("The instance name must not be empty."));
        return false;
    }

    InstanceRecord record = m_instances.at(row);
    const QString previousDir = record.gameDir;

    // The directory of an instance in the versions folder follows its name.
    const QString wanted =
        Paths::gameDirForName(Paths::uniqueGameDirName(cleaned, previousDir));
    if (!previousDir.isEmpty() && wanted != previousDir
        && QFileInfo::exists(previousDir)) {
        QDir().mkpath(QFileInfo(wanted).absolutePath());
        if (!QDir().rename(previousDir, wanted)) {
            setLastError(tr("The instance directory could not be renamed."));
            return false;
        }
        record.gameDir = wanted;
    } else {
        record.name = cleaned;
    }
    record.name = cleaned;

    const QString manifestPath = QDir(Paths::instanceDir(id))
                                     .filePath(QStringLiteral("instance.json"));
    QString writeError;
    if (!JsonUtil::writeObject(manifestPath, record.toJson(), &writeError)) {
        setLastError(writeError);
        return false;
    }

    m_instances[row] = record;
    emit dataChanged(index(row, 0), index(row, 0), {NameRole});
    emit countChanged();
    return true;
}

bool InstanceManager::setLoader(const QString &id, const QString &type, const QString &version,
                                const QString &launchVersionId)
{
    const int row = rowForId(id);
    if (row < 0) {
        setLastError(tr("Instance not found."));
        return false;
    }

    InstanceRecord record = m_instances.at(row);
    record.loaderType = type.trimmed();
    record.loaderVersion = version.trimmed();
    record.launchVersionId = launchVersionId.trimmed();

    const QString manifestPath = QDir(Paths::instanceDir(id))
                                     .filePath(QStringLiteral("instance.json"));
    QString writeError;
    if (!JsonUtil::writeObject(manifestPath, record.toJson(), &writeError)) {
        setLastError(writeError);
        return false;
    }

    m_instances[row] = record;
    emit dataChanged(index(row, 0), index(row, 0),
                     {LoaderTypeRole, LoaderVersionRole, LaunchVersionIdRole});
    emit countChanged();
    return true;
}

bool InstanceManager::setLaunchSettings(const QString &id, int memoryMb,
                                        const QString &customJvmArgs,
                                        const QString &customGameArgs)
{
    const int row = rowForId(id);
    if (row < 0) {
        setLastError(tr("Instance not found."));
        return false;
    }

    InstanceRecord record = m_instances.at(row);
    record.memoryMb = memoryMb <= 0 ? 0 : qBound(512, memoryMb, 65536);
    record.customJvmArgs = customJvmArgs.trimmed();
    record.customGameArgs = customGameArgs.trimmed();
    if (record.memoryMb == m_instances.at(row).memoryMb
        && record.customJvmArgs == m_instances.at(row).customJvmArgs
        && record.customGameArgs == m_instances.at(row).customGameArgs)
        return true;

    const QString manifestPath = QDir(Paths::instanceDir(id))
                                     .filePath(QStringLiteral("instance.json"));
    QString writeError;
    if (!JsonUtil::writeObject(manifestPath, record.toJson(), &writeError)) {
        setLastError(writeError);
        return false;
    }

    m_instances[row] = record;
    emit dataChanged(index(row, 0), index(row, 0),
                     {MemoryMbRole, CustomJvmArgsRole, CustomGameArgsRole});
    emit countChanged();
    return true;
}

bool InstanceManager::setInstanceTags(const QString &id, const QStringList &tags)
{
    const int row = rowForId(id);
    if (row < 0) {
        setLastError(tr("Instance not found."));
        return false;
    }
    QStringList cleaned;
    for (const QString &tag : tags) {
        const QString value = tag.trimmed();
        if (!value.isEmpty() && !cleaned.contains(value))
            cleaned.append(value);
    }
    if (cleaned == m_instances.at(row).tags)
        return true;
    InstanceRecord record = m_instances.at(row);
    record.tags = cleaned;
    const QString manifestPath = QDir(Paths::instanceDir(id))
                                     .filePath(QStringLiteral("instance.json"));
    QString writeError;
    if (!JsonUtil::writeObject(manifestPath, record.toJson(), &writeError)) {
        setLastError(writeError);
        return false;
    }
    m_instances[row] = record;
    emit dataChanged(index(row, 0), index(row, 0), {TagsRole});
    emit countChanged();
    return true;
}

bool InstanceManager::setModpackInfo(const QString &id, const QString &projectId,
                                     const QString &versionId, const QString &versionNumber,
                                     const QString &name)
{
    const int row = rowForId(id);
    if (row < 0) {
        setLastError(tr("Instance not found."));
        return false;
    }
    InstanceRecord record = m_instances.at(row);
    record.modpackProjectId = projectId;
    record.modpackVersionId = versionId;
    record.modpackVersionNumber = versionNumber;
    record.modpackName = name;
    const QString manifestPath = QDir(Paths::instanceDir(id))
                                     .filePath(QStringLiteral("instance.json"));
    QString writeError;
    if (!JsonUtil::writeObject(manifestPath, record.toJson(), &writeError)) {
        setLastError(writeError);
        return false;
    }
    m_instances[row] = record;
    emit dataChanged(index(row, 0), index(row, 0),
                     {ModpackProjectIdRole, ModpackVersionIdRole,
                      ModpackVersionNumberRole, ModpackNameRole});
    emit countChanged();
    return true;
}

int InstanceManager::rowForId(const QString &id) const
{
    for (int i = 0; i < m_instances.size(); ++i) {
        if (m_instances.at(i).id == id)
            return i;
    }
    return -1;
}

bool InstanceManager::removeInstance(const QString &id, bool deleteFiles)
{
    const int row = rowForId(id);
    if (row < 0) {
        setLastError(tr("Instance not found."));
        return false;
    }

    if (deleteFiles) {
        const QString path = Paths::instanceDir(id);
        // Only ever delete inside the launcher's own instances directory.
        const QString canonicalRoot = QDir(Paths::instancesDir()).absolutePath();
        const QString canonicalPath = QDir(path).absolutePath();
        if (!canonicalPath.startsWith(canonicalRoot + QDir::separator())
            || canonicalPath == canonicalRoot) {
            setLastError(tr("Refusing to remove an instance outside the launcher data directory."));
            return false;
        }
        QDir dir(path);
        if (dir.exists() && !dir.removeRecursively()) {
            setLastError(tr("Could not delete %1").arg(path));
            return false;
        }
    }

    beginRemoveRows(QModelIndex(), row, row);
    m_instances.removeAt(row);
    endRemoveRows();
    emit countChanged();
    emit instanceRemoved(id);
    return true;
}

void InstanceManager::markPlayed(const QString &id)
{
    const int row = rowForId(id);
    if (row < 0)
        return;

    m_instances[row].lastPlayedAt = QDateTime::currentMSecsSinceEpoch();
    const QString manifestPath = QDir(Paths::instanceDir(id))
                                     .filePath(QStringLiteral("instance.json"));
    QString error;
    if (!JsonUtil::writeObject(manifestPath, m_instances.at(row).toJson(), &error))
        setLastError(error);
    emit dataChanged(index(row, 0), index(row, 0), {LastPlayedRole, LastPlayedTextRole});
    // The list is ordered by recency; move the played instance to the top.
    if (row > 0) {
        beginMoveRows(QModelIndex(), row, row, QModelIndex(), 0);
        const InstanceRecord record = m_instances.takeAt(row);
        m_instances.prepend(record);
        endMoveRows();
    }
}

void InstanceManager::setLastError(const QString &error)
{
    if (error == m_lastError)
        return;
    m_lastError = error;
    emit lastErrorChanged();
}
