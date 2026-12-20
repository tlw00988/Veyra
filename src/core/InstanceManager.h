#pragma once

#include "core/Instance.h"

#include <QAbstractListModel>
#include <QVector>

class InstanceManager : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool hasInstances READ hasInstances NOTIFY countChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        VersionIdRole,
        VersionTypeRole,
        GameDirRole,
        JavaPathRole,
        LoaderTypeRole,
        LoaderVersionRole,
        LaunchVersionIdRole,
        LastPlayedRole,
        LastPlayedTextRole,
        CreatedRole,
        MemoryMbRole,
        CustomJvmArgsRole,
        CustomGameArgsRole,
        ModpackProjectIdRole,
        ModpackVersionIdRole,
        ModpackVersionNumberRole,
        ModpackNameRole,
        TagsRole,
    };
    Q_ENUM(Roles)

    explicit InstanceManager(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const;
    bool hasInstances() const;
    QString lastError() const;

    Q_INVOKABLE void reload();
    Q_INVOKABLE QVariantMap findById(const QString &id) const;
    Q_INVOKABLE QStringList ids() const;

    // Called after a successful installation.
    QString createInstance(const QString &id, const QString &name, const QString &versionId,
                           const QString &versionType, const QString &gameDir,
                           QString *error = nullptr);

    Q_INVOKABLE bool removeInstance(const QString &id, bool deleteFiles);
    Q_INVOKABLE bool renameInstance(const QString &id, const QString &name);
    Q_INVOKABLE bool setLoader(const QString &id, const QString &type, const QString &version,
                               const QString &launchVersionId = QString());
    // Per-instance launch settings. memoryMb == 0 follows the global memory
    // setting; empty argument strings follow the global arguments.
    Q_INVOKABLE bool setLaunchSettings(const QString &id, int memoryMb,
                                       const QString &customJvmArgs,
                                       const QString &customGameArgs);
    Q_INVOKABLE void markPlayed(const QString &id);
    // Records the Modrinth project and version that an instance was imported
    // from so that pack updates can be offered later.
    Q_INVOKABLE bool setModpackInfo(const QString &id, const QString &projectId,
                                    const QString &versionId, const QString &versionNumber,
                                    const QString &name);
    Q_INVOKABLE bool setInstanceTags(const QString &id, const QStringList &tags);

    // Adds " (2)", " (3)", … when another instance already uses the name.
    QString uniqueDisplayName(const QString &wanted, const QString &exceptId = QString()) const;

signals:
    void countChanged();
    void lastErrorChanged();
    void instanceAdded(const QString &id);
    void instanceRemoved(const QString &id);

private:
    int rowForId(const QString &id) const;
    bool loadAll(QString *error);
    void setLastError(const QString &error);

    QVector<InstanceRecord> m_instances;
    QString m_lastError;
};
