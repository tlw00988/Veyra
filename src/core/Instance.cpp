#include "core/Instance.h"

#include <QDateTime>

InstanceRecord InstanceRecord::fromJson(const QJsonObject &object)
{
    InstanceRecord record;
    record.id = object.value(QStringLiteral("id")).toString();
    record.name = object.value(QStringLiteral("name")).toString();
    record.versionId = object.value(QStringLiteral("minecraftVersion")).toString();
    record.versionType = object.value(QStringLiteral("versionType")).toString();
    record.gameDir = object.value(QStringLiteral("gameDir")).toString();
    record.javaPath = object.value(QStringLiteral("javaPath")).toString();
    record.loaderType = object.value(QStringLiteral("loaderType")).toString();
    record.loaderVersion = object.value(QStringLiteral("loaderVersion")).toString();
    record.launchVersionId = object.value(QStringLiteral("launchVersionId")).toString();
    record.createdAt = static_cast<qint64>(object.value(QStringLiteral("createdAt")).toDouble());
    record.lastPlayedAt = static_cast<qint64>(object.value(QStringLiteral("lastPlayedAt")).toDouble());
    return record;
}

QJsonObject InstanceRecord::toJson() const
{
    return {
        {QStringLiteral("formatVersion"), 1},
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("minecraftVersion"), versionId},
        {QStringLiteral("versionType"), versionType},
        {QStringLiteral("gameDir"), gameDir},
        {QStringLiteral("javaPath"), javaPath},
        {QStringLiteral("loaderType"), loaderType},
        {QStringLiteral("loaderVersion"), loaderVersion},
        {QStringLiteral("launchVersionId"), launchVersionId},
        {QStringLiteral("createdAt"), static_cast<double>(createdAt)},
        {QStringLiteral("lastPlayedAt"), static_cast<double>(lastPlayedAt)},
    };
}
