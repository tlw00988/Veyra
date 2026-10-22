#pragma once

#include <QString>

namespace AuthEndpoints {

// The tenant segment of the Microsoft identity platform. "consumers" only
// accepts personal Microsoft accounts, "common" accepts personal and
// organisational accounts, a GUID restricts the flow to a single directory.
inline QString NormalizeTenant(const QString &tenant)
{
    const QString trimmed = tenant.trimmed();
    if (trimmed.isEmpty())
        return QStringLiteral("consumers");
    return trimmed;
}

inline QString DeviceCodeUrl(const QString &tenant = QStringLiteral("consumers"))
{
    return QStringLiteral("https://login.microsoftonline.com/%1/oauth2/v2.0/devicecode")
        .arg(NormalizeTenant(tenant));
}

inline QString TokenUrl(const QString &tenant = QStringLiteral("consumers"))
{
    return QStringLiteral("https://login.microsoftonline.com/%1/oauth2/v2.0/token")
        .arg(NormalizeTenant(tenant));
}

inline const QString XboxUserAuth =
    QStringLiteral("https://user.auth.xboxlive.com/user/authenticate");
inline const QString XboxXsts =
    QStringLiteral("https://xsts.auth.xboxlive.com/xsts/authorize");
inline const QString MinecraftLogin =
    QStringLiteral("https://api.minecraftservices.com/authentication/login_with_xbox");
inline const QString MinecraftEntitlements =
    QStringLiteral("https://api.minecraftservices.com/entitlements/mcstore");
inline const QString MinecraftProfile =
    QStringLiteral("https://api.minecraftservices.com/minecraft/profile");

inline const QString Scope = QStringLiteral("XboxLive.signin offline_access");
inline const QString DeviceCodeGrant =
    QStringLiteral("urn:ietf:params:oauth:grant-type:device_code");

} // namespace AuthEndpoints
