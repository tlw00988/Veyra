#pragma once

#include <QJsonObject>
#include <QMetaType>
#include <QString>
#include <QStringList>

struct InstanceRecord
{
    QString id;
    QString name;
    QString versionId;
    QString versionType;
    QString gameDir;
    QString javaPath;
    QString loaderType;    // "fabric", "quilt", "forge", "neoforge" or empty
    QString loaderVersion;
    // The version JSON that is launched. It differs from the Minecraft version
    // for Forge and NeoForge, which create their own version.
    QString launchVersionId;
    // Per-instance launch overrides. memoryMb == 0 uses the global setting;
    // empty argument strings inherit the global custom arguments.
    int memoryMb = 0;
    QString customJvmArgs;
    QString customGameArgs;
    // The Modrinth modpack this instance was installed from (empty for a
    // manually created instance); used to offer pack updates.
    QString modpackProjectId;
    QString modpackVersionId;
    QString modpackVersionNumber;
    QString modpackName;
    // User-defined tags for filtering the instance list.
    QStringList tags;
    qint64 createdAt = 0;
    qint64 lastPlayedAt = 0;

    static InstanceRecord fromJson(const QJsonObject &object);
    QJsonObject toJson() const;
    bool isValid() const { return !id.isEmpty() && !name.isEmpty() && !versionId.isEmpty(); }
};

Q_DECLARE_METATYPE(InstanceRecord)
