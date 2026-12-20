#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QVariantMap>

class QTcpSocket;
class QTimer;

// Queries a Minecraft Java Edition server with the Server List Ping protocol
// and reports its MOTD, version, player count and latency.
class ServerPing : public QObject
{
    Q_OBJECT

public:
    explicit ServerPing(QObject *parent = nullptr);
    ~ServerPing() override;

    // Splits "example.com", "example.com:25565" or "[::1]:25565" into host
    // and port. Returns false for an empty/invalid address.
    static bool parseAddress(const QString &address, QString *host, quint16 *port);

    // Starts one query; an older query is canceled first. finished() is
    // emitted exactly once, with online=false and "error" when the server
    // cannot be reached.
    void ping(const QString &address);
    void cancel();

signals:
    void finished(const QString &address, const QVariantMap &status);

private:
    void handleReadyRead();
    void finish(bool online, const QVariantMap &extra);
    void fail(const QString &error);
    static QByteArray varInt(int value);
    static bool readVarInt(const QByteArray &data, int *offset, int *value);
    static QByteArray packet(int id, const QByteArray &payload);
    static QString motdText(const QJsonValue &description);

    QTcpSocket *m_socket = nullptr;
    QTimer *m_timeout = nullptr;
    QByteArray m_buffer;
    QString m_address;
    QString m_host;
    quint16 m_port = 25565;
    QElapsedTimer m_timer;
    bool m_done = true;
};
