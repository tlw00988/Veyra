#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QVector>

struct VersionSummary
{
    QString id;
    QString type;
    QString url;
    QString sha1;
    QDateTime releaseTime;
    QDateTime time;
};

struct VersionManifest
{
    QString latestRelease;
    QString latestSnapshot;
    QVector<VersionSummary> versions;

    static VersionManifest parse(const QByteArray &json, QString *error = nullptr);
    const VersionSummary *find(const QString &id) const;

    bool isValid() const { return !versions.isEmpty(); }
};
