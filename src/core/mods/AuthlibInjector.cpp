#include "core/mods/AuthlibInjector.h"

#include "core/Paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace {

const QString kRepository = QStringLiteral("yushijinhun/authlib-injector");
const QString kReleasesApi =
    QStringLiteral("https://api.github.com/repos/%1/releases?per_page=1").arg(kRepository);

} // namespace

AuthlibInjector::AuthlibInjector(QObject *parent)
    : QObject(parent)
{
}

AuthlibInjector::~AuthlibInjector()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
}

QString AuthlibInjector::cachePath()
{
    return QDir(Paths::cacheDir()).filePath(QStringLiteral("authlib-injector/injector.jar"));
}

QString AuthlibInjector::cachedPath()
{
    const QString path = cachePath();
    const QFileInfo info(path);
    return info.exists() && info.size() > 0 ? path : QString();
}

QString AuthlibInjector::argument(const QString &jarPath, const QString &serverUrl)
{
    if (jarPath.isEmpty() || serverUrl.isEmpty())
        return {};
    return QStringLiteral("-javaagent:%1=%2").arg(jarPath, serverUrl);
}

void AuthlibInjector::ensure(const QString &serverUrl)
{
    m_serverUrl = serverUrl;
    if (serverUrl.isEmpty()) {
        emit failed(tr("The address of the authentication server is missing."));
        return;
    }

    const QString path = cachePath();
    if (QFileInfo::exists(path) && QFileInfo(path).size() > 0) {
        m_path = path;
        m_ready = true;
        emit ready(m_path);
        return;
    }

    downloadLatest();
}

void AuthlibInjector::downloadLatest()
{
    QNetworkRequest request{QUrl(kReleasesApi)};
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));
    request.setRawHeader("Accept", "application/vnd.github+json");

    m_reply = m_network.get(request);
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300) {
            emit failed(tr("The authlib-injector could not be looked up (HTTP %1).").arg(status));
            return;
        }

        const QJsonArray releases = QJsonDocument::fromJson(reply->readAll()).array();
        if (releases.isEmpty()) {
            emit failed(tr("The authlib-injector could not be found."));
            return;
        }
        const QJsonArray assets = releases.first().toObject()
                                      .value(QStringLiteral("assets")).toArray();
        for (const QJsonValue &value : assets) {
            const QJsonObject asset = value.toObject();
            const QString name = asset.value(QStringLiteral("name")).toString();
            if (!name.endsWith(QLatin1String(".jar")))
                continue;
            downloadAsset(QUrl(asset.value(QStringLiteral("browser_download_url")).toString()));
            return;
        }
        emit failed(tr("The authlib-injector release does not contain a jar file."));
    });
}

void AuthlibInjector::downloadAsset(const QUrl &url)
{
    emit logMessage(tr("Downloading the authlib-injector…"));

    QNetworkRequest request{url};
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));

    m_reply = m_network.get(request);
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this](qint64 received, qint64 total) {
                emit progress(received, total);
            });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300) {
            emit failed(tr("The authlib-injector could not be downloaded (HTTP %1).").arg(status));
            return;
        }
        emit progress(reply->size(), reply->size());
        const QByteArray payload = reply->readAll();
        if (payload.isEmpty()) {
            emit failed(tr("The downloaded authlib-injector is empty."));
            return;
        }

        const QString path = cachePath();
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            emit failed(tr("The authlib-injector could not be stored: %1").arg(file.errorString()));
            return;
        }
        file.write(payload);
        file.close();

        m_path = path;
        m_ready = true;
        emit ready(m_path);
    });
}
