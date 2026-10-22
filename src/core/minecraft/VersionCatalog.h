#pragma once

#include "core/minecraft/VersionManifest.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QVariantList>

class QNetworkReply;

class VersionCatalog : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList versions READ versions NOTIFY versionsChanged)
    Q_PROPERTY(QString latestRelease READ latestRelease NOTIFY latestChanged)
    Q_PROPERTY(QString latestSnapshot READ latestSnapshot NOTIFY latestChanged)
    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool hasData READ hasData NOTIFY versionsChanged)
    Q_PROPERTY(QString lastUpdated READ lastUpdated NOTIFY versionsChanged)
    Q_PROPERTY(bool usingCachedData READ usingCachedData NOTIFY versionsChanged)

public:
    explicit VersionCatalog(QObject *parent = nullptr);

    QVariantList versions() const;
    QString latestRelease() const;
    QString latestSnapshot() const;
    bool isLoading() const;
    QString error() const;
    bool hasData() const;
    QString lastUpdated() const;
    bool usingCachedData() const;

    Q_INVOKABLE void loadCached();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void ensureLoaded();
    Q_INVOKABLE QVariantMap versionInfo(const QString &id) const;

    const VersionManifest &manifest() const { return m_manifest; }
    const VersionSummary *find(const QString &id) const { return m_manifest.find(id); }

signals:
    void versionsChanged();
    void latestChanged();
    void loadingChanged();
    void errorChanged();

private:
    void applyManifest(const VersionManifest &manifest, bool fromCache);
    void setLoading(bool loading);
    void setError(const QString &error);
    QString cachePath() const;

    QNetworkAccessManager m_network;
    QNetworkReply *m_reply = nullptr;
    VersionManifest m_manifest;
    QVariantList m_versions;
    QString m_error;
    QString m_lastUpdated;
    bool m_loading = false;
    bool m_fromCache = false;
    bool m_autoRefreshAttempted = false;
};
