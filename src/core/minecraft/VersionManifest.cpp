#include "core/minecraft/VersionManifest.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

VersionManifest VersionManifest::parse(const QByteArray &json, QString *error)
{
    VersionManifest manifest;

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) {
            *error = QStringLiteral("Invalid version manifest: %1")
                         .arg(parseError.errorString());
        }
        return manifest;
    }

    const QJsonObject root = doc.object();
    const QJsonObject latest = root.value(QStringLiteral("latest")).toObject();
    manifest.latestRelease = latest.value(QStringLiteral("release")).toString();
    manifest.latestSnapshot = latest.value(QStringLiteral("snapshot")).toString();

    const QJsonArray versions = root.value(QStringLiteral("versions")).toArray();
    manifest.versions.reserve(versions.size());
    for (const QJsonValue &value : versions) {
        const QJsonObject object = value.toObject();
        VersionSummary summary;
        summary.id = object.value(QStringLiteral("id")).toString();
        summary.type = object.value(QStringLiteral("type")).toString();
        summary.url = object.value(QStringLiteral("url")).toString();
        summary.sha1 = object.value(QStringLiteral("sha1")).toString();
        summary.releaseTime = QDateTime::fromString(
            object.value(QStringLiteral("releaseTime")).toString(), Qt::ISODate);
        summary.time = QDateTime::fromString(
            object.value(QStringLiteral("time")).toString(), Qt::ISODate);

        if (!summary.id.isEmpty() && !summary.url.isEmpty() && !summary.type.isEmpty())
            manifest.versions.append(summary);
    }

    if (manifest.versions.isEmpty() && error)
        *error = QStringLiteral("The version manifest contains no versions.");
    return manifest;
}

const VersionSummary *VersionManifest::find(const QString &id) const
{
    for (const VersionSummary &version : versions) {
        if (version.id == id)
            return &version;
    }
    return nullptr;
}
