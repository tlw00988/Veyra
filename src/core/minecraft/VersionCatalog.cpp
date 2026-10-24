#include "core/minecraft/VersionCatalog.h"

#include "core/Paths.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QSet>
#include <QUrl>

namespace {
constexpr auto kManifestUrl = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";
constexpr qint64 kRefreshIntervalSeconds = 12 * 60 * 60;

// The April fools versions. Mojang publishes them as ordinary snapshots,
// the manifest does not distinguish them; the list is what other launchers
// hand-maintain as well. New joke versions need to be added here.
bool isAprilFoolsVersion(const QString &id)
{
    static const QSet<QString> known = {
        QStringLiteral("2.0"),                               // 2013
        QStringLiteral("1.RV-Pre1"),                         // 2016 Trendy
        QStringLiteral("15w14a"),                            // 2015 Love and Hugs
        QStringLiteral("3D Shareware v1.34"),                // 2019
        QStringLiteral("20w14infinite"),                     // 2020
        QStringLiteral("22w13oneBlockAtATime"),              // 2022
        QStringLiteral("23w13a_or_b"),                       // 2023 Voting
        QStringLiteral("24w14potato"),                       // 2024
        QStringLiteral("25w14craftmine"),                    // 2025
        QStringLiteral("26w14a"),                            // 2026 Herdcraft
    };
    return known.contains(id);
}
} // namespace

VersionCatalog::VersionCatalog(QObject *parent)
    : QObject(parent)
{
    loadCached();
}

QVariantList VersionCatalog::versions() const
{
    return m_versions;
}

QString VersionCatalog::latestRelease() const
{
    return m_manifest.latestRelease;
}

QString VersionCatalog::latestSnapshot() const
{
    return m_manifest.latestSnapshot;
}

bool VersionCatalog::isLoading() const
{
    return m_loading;
}

QString VersionCatalog::error() const
{
    return m_error;
}

bool VersionCatalog::hasData() const
{
    return !m_manifest.versions.isEmpty();
}

QString VersionCatalog::lastUpdated() const
{
    return m_lastUpdated;
}

bool VersionCatalog::usingCachedData() const
{
    return m_fromCache;
}

QString VersionCatalog::cachePath() const
{
    return QDir(Paths::cacheDir()).filePath(QStringLiteral("version_manifest_v2.json"));
}

void VersionCatalog::loadCached()
{
    const QString path = cachePath();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return;

    QString error;
    const VersionManifest manifest = VersionManifest::parse(file.readAll(), &error);
    if (!manifest.isValid())
        return;

    applyManifest(manifest, true);
    m_lastUpdated =
        QLocale().toString(QFileInfo(path).lastModified().toLocalTime(), QLocale::ShortFormat);
    emit versionsChanged();
    emit latestChanged();
}

void VersionCatalog::ensureLoaded()
{
    if (!hasData()) {
        loadCached();
        if (!hasData()) {
            refresh();
            return;
        }
    }

    const QFileInfo info(cachePath());
    if (!m_autoRefreshAttempted
        && (!info.exists()
            || info.lastModified().secsTo(QDateTime::currentDateTime()) > kRefreshIntervalSeconds)) {
        m_autoRefreshAttempted = true;
        refresh();
    }
}

void VersionCatalog::refresh()
{
    if (m_loading)
        return;

    setError({});
    setLoading(true);

    QNetworkRequest request{QUrl(QString::fromLatin1(kManifestUrl))};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));
    m_reply = m_network.get(request);

    connect(m_reply, &QNetworkReply::finished, this, [this] {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->deleteLater();
        setLoading(false);

        if (reply->error() != QNetworkReply::NoError) {
            setError(tr("Could not load the Minecraft version list: %1")
                         .arg(reply->errorString()));
            return;
        }

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300) {
            setError(tr("The Minecraft version server returned HTTP %1.").arg(status));
            return;
        }

        const QByteArray data = reply->readAll();
        QString parseError;
        const VersionManifest manifest = VersionManifest::parse(data, &parseError);
        if (!manifest.isValid()) {
            setError(tr("The Minecraft version list could not be parsed: %1").arg(parseError));
            return;
        }

        QDir().mkpath(Paths::cacheDir());
        QSaveFile cache(cachePath());
        if (cache.open(QIODevice::WriteOnly)) {
            cache.write(data);
            cache.commit();
        }

        applyManifest(manifest, false);
        m_lastUpdated = QLocale().toString(QDateTime::currentDateTime(), QLocale::ShortFormat);
        emit versionsChanged();
    });
}

void VersionCatalog::applyManifest(const VersionManifest &manifest, bool fromCache)
{
    m_manifest = manifest;
    m_fromCache = fromCache;

    QVariantList versions;
    versions.reserve(manifest.versions.size());
    for (const VersionSummary &summary : manifest.versions) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), summary.id);
        item.insert(QStringLiteral("type"), summary.type);
        item.insert(QStringLiteral("releaseTime"),
                    QLocale().toString(summary.releaseTime.toLocalTime(), QLocale::ShortFormat));
        item.insert(QStringLiteral("releaseTimestamp"),
                    static_cast<double>(summary.releaseTime.toMSecsSinceEpoch()));
        item.insert(QStringLiteral("isRelease"), summary.type == QLatin1String("release"));
        item.insert(QStringLiteral("isAprilFools"), isAprilFoolsVersion(summary.id));
        item.insert(QStringLiteral("isLatestRelease"),
                    summary.id == manifest.latestRelease);
        item.insert(QStringLiteral("isLatestSnapshot"),
                    summary.id == manifest.latestSnapshot);
        versions.append(item);
    }
    m_versions = versions;
    emit latestChanged();

    qInfo().noquote() << QStringLiteral("Minecraft version catalog: %1 version(s) %2")
                             .arg(manifest.versions.size())
                             .arg(fromCache ? QStringLiteral("(cache)")
                                            : QStringLiteral("(refreshed)"));
}

QVariantMap VersionCatalog::versionInfo(const QString &id) const
{
    const VersionSummary *summary = find(id);
    if (!summary)
        return {};

    return {
        {QStringLiteral("id"), summary->id},
        {QStringLiteral("type"), summary->type},
        {QStringLiteral("url"), summary->url},
        {QStringLiteral("sha1"), summary->sha1},
        {QStringLiteral("releaseTime"),
         QLocale().toString(summary->releaseTime.toLocalTime(), QLocale::ShortFormat)},
    };
}

void VersionCatalog::setLoading(bool loading)
{
    if (loading == m_loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void VersionCatalog::setError(const QString &error)
{
    if (error == m_error)
        return;
    m_error = error;
    emit errorChanged();
}
