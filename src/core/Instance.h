#pragma once

#include <QJsonObject>
#include <QMetaType>
#include <QString>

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
    qint64 createdAt = 0;
    qint64 lastPlayedAt = 0;

    static InstanceRecord fromJson(const QJsonObject &object);
    QJsonObject toJson() const;
    bool isValid() const { return !id.isEmpty() && !name.isEmpty() && !versionId.isEmpty(); }
};

Q_DECLARE_METATYPE(InstanceRecord)
