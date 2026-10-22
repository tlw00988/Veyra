#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;

// The authlib-injector (https://github.com/yushijinhun/authlib-injector) is a
// Java agent that redirects the session server of the game to a Yggdrasil
// server. Without it the skin of a third party account is not loaded.
class AuthlibInjector : public QObject
{
    Q_OBJECT

public:
    explicit AuthlibInjector(QObject *parent = nullptr);
    ~AuthlibInjector() override;

    // Downloads the injector if it is not in the cache yet.
    void ensure(const QString &serverUrl);

    bool isReady() const { return m_ready; }
    QString path() const { return m_path; }
    QString serverUrl() const { return m_serverUrl; }

    // The JVM argument that activates the agent.
    static QString argument(const QString &jarPath, const QString &serverUrl);
    // Where the injector is cached.
    static QString cachePath();
    // The path of the cached injector, empty when it was not downloaded yet.
    static QString cachedPath();

signals:
    void ready(const QString &path);
    void failed(const QString &error);
    void logMessage(const QString &message);
    // The number of bytes that have been downloaded.
    void progress(qint64 received, qint64 total);

private:
    void downloadLatest();
    void downloadAsset(const QUrl &url);

    QNetworkAccessManager m_network;
    QNetworkReply *m_reply = nullptr;
    QString m_serverUrl;
    QString m_path;
    bool m_ready = false;
};
