#include "core/auth/OfflineSession.h"

#include <QCryptographicHash>

namespace OfflineSession {

bool isValidName(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || trimmed.length() > 16)
        return false;
    for (const QChar character : trimmed) {
        if (character.isSpace() || character == QLatin1Char('§'))
            return false;
    }
    return true;
}

QString uuidForName(const QString &name)
{
    const QByteArray input = QByteArray("OfflinePlayer:") + name.trimmed().toUtf8();
    QByteArray digest = QCryptographicHash::hash(input, QCryptographicHash::Md5);
    if (digest.size() != 16)
        return {};

    // Turn the MD5 digest into a version 3 (name based) UUID.
    digest[6] = static_cast<char>((digest.at(6) & 0x0F) | 0x30);
    digest[8] = static_cast<char>((digest.at(8) & 0x3F) | 0x80);

    const auto byte = [&digest](int index) {
        return QString::number(static_cast<quint8>(digest.at(index)), 16)
            .rightJustified(2, QLatin1Char('0'));
    };
    return byte(0) + byte(1) + byte(2) + byte(3) + QLatin1Char('-') + byte(4) + byte(5)
        + QLatin1Char('-') + byte(6) + byte(7) + QLatin1Char('-') + byte(8) + byte(9)
        + QLatin1Char('-') + byte(10) + byte(11) + byte(12) + byte(13) + byte(14)
        + byte(15);
}

AuthResult makeResult(const QString &name)
{
    AuthResult result;
    result.offline = true;
    result.playerName = name.trimmed();
    result.playerUuid = uuidForName(result.playerName);
    // The vanilla launcher used a placeholder token for local sessions.
    result.minecraftAccessToken = QStringLiteral("0");
    result.ownsMinecraft = false;
    return result;
}

} // namespace OfflineSession
