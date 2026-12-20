#include "core/minecraft/ServerPing.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTimer>

namespace {
constexpr int kTimeoutMs = 6000;

QString stripFormatting(QString text)
{
    static const QRegularExpression code(QStringLiteral("\u00A7[0-9a-fk-or]"),
                                         QRegularExpression::CaseInsensitiveOption);
    text.remove(code);
    return text;
}

QString flattenDescription(const QJsonValue &value)
{
    if (value.isString())
        return value.toString();
    if (!value.isObject())
        return {};
    const QJsonObject object = value.toObject();
    QString text = object.value(QStringLiteral("text")).toString();
    if (object.contains(QStringLiteral("translate")))
        text += object.value(QStringLiteral("translate")).toString();
    for (const QJsonValue &extra : object.value(QStringLiteral("extra")).toArray())
        text += flattenDescription(extra);
    return text;
}
} // namespace

ServerPing::ServerPing(QObject *parent)
    : QObject(parent)
    , m_timeout(new QTimer(this))
{
    m_timeout->setSingleShot(true);
    connect(m_timeout, &QTimer::timeout, this, [this] {
        fail(tr("The server did not respond in time."));
    });
}

ServerPing::~ServerPing()
{
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
    }
}

bool ServerPing::parseAddress(const QString &address, QString *host, quint16 *port)
{
    QString input = address.trimmed();
    // Users paste "play.example.com:25565" and sometimes the whole URI.
    if (input.startsWith(QStringLiteral("minecraft://"), Qt::CaseInsensitive))
        input = input.mid(12);
    if (input.isEmpty() || input.contains(QLatin1Char(' ')) || input.contains(QLatin1Char('/')))
        return false;

    QString parsedHost;
    int parsedPort = 25565;
    if (input.startsWith(QLatin1Char('['))) {
        const int end = input.indexOf(QLatin1Char(']'));
        if (end <= 1)
            return false;
        parsedHost = input.mid(1, end - 1);
        if (end + 1 < input.size()) {
            if (input.at(end + 1) != QLatin1Char(':'))
                return false;
            bool ok = false;
            parsedPort = input.mid(end + 2).toInt(&ok);
            if (!ok)
                return false;
        }
    } else {
        const int colon = input.lastIndexOf(QLatin1Char(':'));
        if (colon > 0 && input.indexOf(QLatin1Char(':')) == colon) {
            bool ok = false;
            parsedPort = input.mid(colon + 1).toInt(&ok);
            if (!ok)
                return false;
            parsedHost = input.left(colon);
        } else {
            parsedHost = input;
        }
    }
    if (parsedHost.isEmpty() || parsedPort <= 0 || parsedPort > 65535)
        return false;
    if (host)
        *host = parsedHost;
    if (port)
        *port = static_cast<quint16>(parsedPort);
    return true;
}

QByteArray ServerPing::varInt(int value)
{
    QByteArray out;
    quint32 v = static_cast<quint32>(value);
    do {
        quint8 byte = v & 0x7F;
        v >>= 7;
        if (v != 0)
            byte |= 0x80;
        out.append(static_cast<char>(byte));
    } while (v != 0);
    return out;
}

bool ServerPing::readVarInt(const QByteArray &data, int *offset, int *value)
{
    int result = 0;
    int shift = 0;
    while (*offset < data.size() && shift < 35) {
        const quint8 byte = static_cast<quint8>(data.at((*offset)++));
        result |= (byte & 0x7F) << shift;
        if ((byte & 0x80) == 0) {
            *value = result;
            return true;
        }
        shift += 7;
    }
    return false;
}

QByteArray ServerPing::packet(int id, const QByteArray &payload)
{
    const QByteArray body = varInt(id) + payload;
    return varInt(body.size()) + body;
}

QString ServerPing::motdText(const QJsonValue &description)
{
    return stripFormatting(flattenDescription(description));
}

void ServerPing::ping(const QString &address)
{
    cancel();
    m_address = address.trimmed();
    m_buffer.clear();
    m_done = false;

    QVariantMap base;
    base.insert(QStringLiteral("address"), m_address);
    base.insert(QStringLiteral("online"), false);
    if (!parseAddress(m_address, &m_host, &m_port)) {
        m_done = true;
        base.insert(QStringLiteral("error"), tr("Invalid server address."));
        emit finished(m_address, base);
        return;
    }

    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, [this] {
        QByteArray payload;
        const QByteArray hostBytes = m_host.toUtf8();
        payload += varInt(47); // protocol version: any value is accepted for status
        payload += varInt(hostBytes.size());
        payload += hostBytes;
        payload += static_cast<char>((m_port >> 8) & 0xFF);
        payload += static_cast<char>(m_port & 0xFF);
        payload += varInt(1); // next state: status
        QByteArray data = packet(0, payload);
        data += packet(0, QByteArray()); // status request
        m_timer.restart();
        m_socket->write(data);
    });
    connect(m_socket, &QTcpSocket::readyRead, this, &ServerPing::handleReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, [this] {
        if (!m_done)
            fail(tr("The server closed the connection."));
    });
    connect(m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (!m_done)
            fail(m_socket ? m_socket->errorString() : tr("The connection failed."));
    });
    m_timeout->start(kTimeoutMs);
    m_socket->connectToHost(m_host, m_port);
}

void ServerPing::cancel()
{
    m_timeout->stop();
    m_done = true;
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
}

void ServerPing::handleReadyRead()
{
    if (!m_socket || m_done)
        return;
    m_buffer += m_socket->readAll();

    int offset = 0;
    int length = 0;
    if (!readVarInt(m_buffer, &offset, &length))
        return;
    if (length <= 0 || length > 1024 * 1024) {
        fail(tr("The server sent an invalid response."));
        return;
    }
    if (m_buffer.size() < offset + length)
        return;
    const QByteArray body = m_buffer.mid(offset, length);
    int bodyOffset = 0;
    int packetId = 0;
    if (!readVarInt(body, &bodyOffset, &packetId) || packetId != 0) {
        fail(tr("The server sent an invalid response."));
        return;
    }
    int jsonLength = 0;
    if (!readVarInt(body, &bodyOffset, &jsonLength) || jsonLength < 0
        || bodyOffset + jsonLength > body.size()) {
        fail(tr("The server sent an invalid response."));
        return;
    }
    QJsonParseError parseError{};
    const QJsonDocument document =
        QJsonDocument::fromJson(body.mid(bodyOffset, jsonLength), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        fail(tr("The server sent an invalid status response."));
        return;
    }
    const QJsonObject root = document.object();
    const QJsonObject players = root.value(QStringLiteral("players")).toObject();
    const QJsonObject version = root.value(QStringLiteral("version")).toObject();
    QVariantMap status;
    status.insert(QStringLiteral("address"), m_address);
    status.insert(QStringLiteral("online"), true);
    status.insert(QStringLiteral("motd"), motdText(root.value(QStringLiteral("description"))));
    status.insert(QStringLiteral("version"), version.value(QStringLiteral("name")).toString());
    status.insert(QStringLiteral("protocol"),
                   static_cast<int>(version.value(QStringLiteral("protocol")).toDouble()));
    status.insert(QStringLiteral("playersOnline"),
                   static_cast<int>(players.value(QStringLiteral("online")).toDouble()));
    status.insert(QStringLiteral("playersMax"),
                   static_cast<int>(players.value(QStringLiteral("max")).toDouble()));
    status.insert(QStringLiteral("latency"),
                   static_cast<int>(qMax<qint64>(0, m_timer.elapsed())));
    finish(true, status);
}

void ServerPing::finish(bool online, const QVariantMap &extra)
{
    if (m_done)
        return;
    m_done = true;
    m_timeout->stop();
    QVariantMap status = extra;
    status.insert(QStringLiteral("address"), m_address);
    status.insert(QStringLiteral("online"), online);
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    emit finished(m_address, status);
}

void ServerPing::fail(const QString &error)
{
    if (m_done)
        return;
    QVariantMap status;
    status.insert(QStringLiteral("error"), error);
    finish(false, status);
}
