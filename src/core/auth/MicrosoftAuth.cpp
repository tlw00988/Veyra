#include "core/auth/MicrosoftAuth.h"

#include "core/auth/AuthEndpoints.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrlQuery>

namespace {

QByteArray formBody(const QList<QPair<QString, QString>> &values)
{
    QUrlQuery query;
    for (const auto &[key, value] : values)
        query.addQueryItem(key, value);
    return query.toString(QUrl::FullyEncoded).toUtf8();
}

QString displayClaimsField(const QJsonObject &object, const QString &field)
{
    const QJsonArray xui = object.value(QStringLiteral("DisplayClaims"))
                               .toObject()
                               .value(QStringLiteral("xui"))
                               .toArray();
    if (xui.isEmpty())
        return {};
    return xui.first().toObject().value(field).toString();
}

} // namespace

MicrosoftAuth::MicrosoftAuth(QObject *parent)
    : QObject(parent)
    , m_pollTimer(new QTimer(this))
{
    m_network.setTransferTimeout(30000);
    m_pollTimer->setSingleShot(true);
    connect(m_pollTimer, &QTimer::timeout, this, [this] {
        if (m_state == State::WaitingForUser || m_state == State::PollingToken)
            pollToken();
    });
}

MicrosoftAuth::~MicrosoftAuth()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
}

bool MicrosoftAuth::isBusy() const
{
    return m_state != State::Idle;
}

QString MicrosoftAuth::status() const
{
    return m_status;
}

void MicrosoftAuth::beginDeviceCode(const QString &clientId, const QString &tenant)
{
    if (isBusy())
        return;

    m_clientId = clientId.trimmed();
    m_tenant = AuthEndpoints::NormalizeTenant(tenant);
    m_cancelRequested = false;
    m_cancelEmitted = false;
    m_refreshToken.clear();
    m_deviceCode.clear();

    if (m_clientId.isEmpty()) {
        finishWithError(tr("Microsoft sign-in is not configured. Set an Azure application client ID "
                           "in Settings or via VEYRA_MS_CLIENT_ID."));
        return;
    }

    setState(State::RequestingDeviceCode, tr("Requesting a Microsoft sign-in code…"));
    requestDeviceCode();
}

void MicrosoftAuth::refresh(const QString &clientId, const QString &refreshToken,
                            const QString &tenant)
{
    if (isBusy())
        return;
    if (refreshToken.isEmpty()) {
        finishWithError(tr("No stored Microsoft session is available."));
        return;
    }

    m_clientId = clientId.trimmed();
    m_tenant = AuthEndpoints::NormalizeTenant(tenant);
    m_refreshToken = refreshToken;
    m_cancelRequested = false;
    m_cancelEmitted = false;

    if (m_clientId.isEmpty()) {
        finishWithError(tr("Microsoft sign-in is not configured. Set an Azure application client ID "
                           "in Settings or via VEYRA_MS_CLIENT_ID."));
        return;
    }

    setState(State::RefreshingToken, tr("Renewing the Microsoft session…"));

    const QByteArray body = formBody({
        {QStringLiteral("client_id"), m_clientId},
        {QStringLiteral("grant_type"), QStringLiteral("refresh_token")},
        {QStringLiteral("refresh_token"), refreshToken},
        {QStringLiteral("scope"), AuthEndpoints::Scope},
    });

    postForm(QUrl(AuthEndpoints::TokenUrl(m_tenant)), body,
             [this](int status, const QJsonObject &object, const QString &networkError) {
                 if (m_cancelRequested)
                     return;
                 if (status < 200 || status >= 300) {
                     const QString error = object.value(QStringLiteral("error")).toString();
                     if (error == QLatin1String("invalid_grant"))
                         finishWithError(tr("Your Microsoft session has expired. Please sign in again."));
                     else if (!networkError.isEmpty())
                         finishWithError(tr("Could not renew the Microsoft session: %1").arg(networkError));
                     else
                         finishWithError(oauthError(object));
                     return;
                 }

                 const QString accessToken =
                     object.value(QStringLiteral("access_token")).toString();
                 const QString newRefresh =
                     object.value(QStringLiteral("refresh_token")).toString();
                 if (!newRefresh.isEmpty())
                     m_refreshToken = newRefresh;
                 if (accessToken.isEmpty()) {
                     finishWithError(tr("Microsoft did not return an access token."));
                     return;
                 }

                 setState(State::AuthenticatingXbox,
                          tr("Authenticating with Xbox Live…"));
                 authenticateXbox(accessToken);
             });
}

void MicrosoftAuth::cancel()
{
    if (!isBusy())
        return;
    m_cancelRequested = true;

    if (m_cancelEmitted)
        return;
    m_cancelEmitted = true;

    m_pollTimer->stop();
    abortReply();
    m_state = State::Idle;
    m_status = tr("Sign-in canceled.");
    emit statusChanged(m_status);
    emit busyChanged();
    emit canceled();
}

void MicrosoftAuth::requestDeviceCode()
{
    const QByteArray body = formBody({
        {QStringLiteral("client_id"), m_clientId},
        {QStringLiteral("scope"), AuthEndpoints::Scope},
    });

    postForm(QUrl(AuthEndpoints::DeviceCodeUrl(m_tenant)), body,
             [this](int status, const QJsonObject &object, const QString &networkError) {
                 if (m_cancelRequested)
                     return;

                 if (status < 200 || status >= 300) {
                     if (!object.isEmpty() && object.contains(QStringLiteral("error")))
                         finishWithError(oauthError(object));
                     else if (!networkError.isEmpty())
                         finishWithError(tr("Could not contact Microsoft: %1").arg(networkError));
                     else
                         finishWithError(oauthError(object));
                     return;
                 }

                 m_deviceCode = object.value(QStringLiteral("device_code")).toString();
                 m_userCode = object.value(QStringLiteral("user_code")).toString();
                 m_verificationUri =
                     object.value(QStringLiteral("verification_uri")).toString();
                 m_deviceCodeMessage = object.value(QStringLiteral("message")).toString();
                 const int expiresIn = object.value(QStringLiteral("expires_in")).toInt();
                 m_pollIntervalSeconds =
                     qMax(1, object.value(QStringLiteral("interval")).toInt(5));
                 m_deviceCodeExpiresAt = QDateTime::currentDateTime().addSecs(expiresIn);

                 if (m_deviceCode.isEmpty() || m_userCode.isEmpty()
                     || m_verificationUri.isEmpty()) {
                     finishWithError(tr("Microsoft returned an incomplete device code response."));
                     return;
                 }

                 setState(State::WaitingForUser, tr("Waiting for you to authorize the sign-in in a browser…"));
                 emit deviceCodeReady(m_userCode, m_verificationUri, m_deviceCodeMessage, expiresIn);
                 schedulePoll();
             });
}

void MicrosoftAuth::pollToken()
{
    if (m_cancelRequested)
        return;
    if (QDateTime::currentDateTime() > m_deviceCodeExpiresAt) {
        finishWithError(tr("The Microsoft sign-in code expired. Please start again."));
        return;
    }
    if (m_deviceCode.isEmpty())
        return;

    setState(State::PollingToken, tr("Waiting for Microsoft sign-in confirmation…"));

    const QByteArray body = formBody({
        {QStringLiteral("client_id"), m_clientId},
        {QStringLiteral("grant_type"), AuthEndpoints::DeviceCodeGrant},
        {QStringLiteral("device_code"), m_deviceCode},
    });

    postForm(QUrl(AuthEndpoints::TokenUrl(m_tenant)), body,
             [this](int status, const QJsonObject &object, const QString &networkError) {
                 if (m_cancelRequested)
                     return;

                 if (status >= 200 && status < 300) {
                     handleTokenResponse(object);
                     return;
                 }

                 const QString error = object.value(QStringLiteral("error")).toString();
                 if (error == QLatin1String("authorization_pending")) {
                     schedulePoll();
                     return;
                 }
                 if (error == QLatin1String("slow_down")) {
                     m_pollIntervalSeconds += 5;
                     schedulePoll();
                     return;
                 }
                 if (error == QLatin1String("authorization_declined")
                     || error == QLatin1String("access_denied")) {
                     finishWithError(tr("The Microsoft sign-in request was declined."));
                     return;
                 }
                 if (error == QLatin1String("expired_token")
                     || error == QLatin1String("code_expired")) {
                     finishWithError(tr("The Microsoft sign-in code expired. Please start again."));
                     return;
                 }
                 if (!networkError.isEmpty()) {
                     finishWithError(tr("Could not contact Microsoft: %1").arg(networkError));
                     return;
                 }
                 finishWithError(oauthError(object));
             });
}

void MicrosoftAuth::schedulePoll()
{
    m_pollTimer->start(m_pollIntervalSeconds * 1000);
}

void MicrosoftAuth::handleTokenResponse(const QJsonObject &object)
{
    const QString accessToken = object.value(QStringLiteral("access_token")).toString();
    const QString refreshToken = object.value(QStringLiteral("refresh_token")).toString();
    if (accessToken.isEmpty()) {
        finishWithError(tr("Microsoft did not return an access token."));
        return;
    }
    if (!refreshToken.isEmpty())
        m_refreshToken = refreshToken;

    setState(State::AuthenticatingXbox, tr("Authenticating with Xbox Live…"));
    authenticateXbox(accessToken);
}

void MicrosoftAuth::authenticateXbox(const QString &microsoftAccessToken)
{
    const QJsonObject body{
        {QStringLiteral("Properties"),
         QJsonObject{
             {QStringLiteral("AuthMethod"), QStringLiteral("RPS")},
             {QStringLiteral("SiteName"), QStringLiteral("user.auth.xboxlive.com")},
             {QStringLiteral("RpsTicket"),
              QStringLiteral("d=") + microsoftAccessToken},
         }},
        {QStringLiteral("RelyingParty"), QStringLiteral("http://auth.xboxlive.com")},
        {QStringLiteral("TokenType"), QStringLiteral("JWT")},
    };

    postJson(QUrl(AuthEndpoints::XboxUserAuth), body, {},
             [this](int status, const QJsonObject &object, const QString &networkError) {
                 if (m_cancelRequested)
                     return;
                 if (status < 200 || status >= 300) {
                     // The response body of an HTTP error carries the specific
                     // reason (an XErr code for example); it wins over the
                     // generic network error string.
                     if (!object.isEmpty())
                         finishWithError(xboxError(object, status));
                     else if (!networkError.isEmpty())
                         finishWithError(tr("Xbox Live authentication failed: %1").arg(networkError));
                     else
                         finishWithError(xboxError(object, status));
                     return;
                 }

                 const QString token = object.value(QStringLiteral("Token")).toString();
                 const QString userHash = displayClaimsField(object, QStringLiteral("uhs"));
                 if (token.isEmpty() || userHash.isEmpty()) {
                     finishWithError(tr("Xbox Live returned an incomplete authentication response."));
                     return;
                 }

                 setState(State::AuthenticatingXsts, tr("Authorizing with Xbox Live…"));
                 authenticateXsts(token, userHash);
             });
}

void MicrosoftAuth::authenticateXsts(const QString &xboxToken, const QString &userHash)
{
    const QJsonObject body{
        {QStringLiteral("Properties"),
         QJsonObject{
             {QStringLiteral("SandboxId"), QStringLiteral("RETAIL")},
             {QStringLiteral("UserTokens"), QJsonArray{xboxToken}},
         }},
        {QStringLiteral("RelyingParty"),
         QStringLiteral("rp://api.minecraftservices.com/")},
        {QStringLiteral("TokenType"), QStringLiteral("JWT")},
    };

    postJson(QUrl(AuthEndpoints::XboxXsts), body, {},
             [this, userHash](int status, const QJsonObject &object, const QString &networkError) {
                 if (m_cancelRequested)
                     return;
                 if (status < 200 || status >= 300) {
                     if (!object.isEmpty() && object.contains(QStringLiteral("XErr")))
                         finishWithError(xboxError(object, status));
                     else if (!networkError.isEmpty())
                         finishWithError(tr("Xbox Live authorization failed: %1").arg(networkError));
                     else
                         finishWithError(xboxError(object, status));
                     return;
                 }

                 const QString token = object.value(QStringLiteral("Token")).toString();
                 const QString xstsUserHash = displayClaimsField(object, QStringLiteral("uhs"));
                 const QString xuid = displayClaimsField(object, QStringLiteral("xid"));
                 if (token.isEmpty()) {
                     finishWithError(tr("Xbox Live returned an incomplete authorization response."));
                     return;
                 }

                 setState(State::AuthenticatingMinecraft,
                          tr("Signing in to Minecraft services…"));
                 authenticateMinecraft(token,
                                       xstsUserHash.isEmpty() ? userHash : xstsUserHash,
                                       xuid);
             });
}

void MicrosoftAuth::authenticateMinecraft(const QString &xstsToken, const QString &userHash,
                                           const QString &xuid)
{
    const QJsonObject body{
        {QStringLiteral("identityToken"),
         QStringLiteral("XBL3.0 x=") + userHash + QLatin1Char(';') + xstsToken},
    };

    postJson(QUrl(AuthEndpoints::MinecraftLogin), body, {},
             [this, xuid](int status, const QJsonObject &object, const QString &networkError) {
                 if (m_cancelRequested)
                     return;
                 if (status < 200 || status >= 300) {
                     if (!object.isEmpty())
                         finishWithError(minecraftServiceError(
                             status, object, tr("the sign in")));
                     else if (!networkError.isEmpty())
                         finishWithError(tr("Could not sign in to Minecraft services: %1")
                                             .arg(networkError));
                     else
                         finishWithError(minecraftServiceError(
                             status, object, tr("the sign in")));
                     return;
                 }

                 const QString token = object.value(QStringLiteral("access_token")).toString();
                 const int expiresIn = object.value(QStringLiteral("expires_in")).toInt();
                 if (token.isEmpty()) {
                     finishWithError(tr("Minecraft services did not return an access token."));
                     return;
                 }

                 const QDateTime expiresAt =
                     QDateTime::currentDateTime().addSecs(qMax(0, expiresIn - 60));
                 setState(State::CheckingOwnership,
                          tr("Verifying Minecraft: Java Edition ownership…"));
                 checkOwnership(token, expiresAt, xuid);
             });
}

void MicrosoftAuth::checkOwnership(const QString &minecraftToken, const QDateTime &expiresAt,
                                   const QString &xuid)
{
    getJson(QUrl(AuthEndpoints::MinecraftEntitlements), minecraftToken,
            [this, minecraftToken, expiresAt, xuid](int status, const QJsonObject &object,
                                                    const QString &networkError) {
                if (m_cancelRequested)
                    return;
                if (status < 200 || status >= 300) {
                    if (!object.isEmpty())
                        finishWithError(minecraftServiceError(
                            status, object, tr("the ownership check")));
                    else if (!networkError.isEmpty())
                        finishWithError(tr("Could not verify Minecraft ownership: %1")
                                            .arg(networkError));
                    else
                        finishWithError(minecraftServiceError(
                            status, object, tr("the ownership check")));
                    return;
                }

                bool ownsJava = false;
                const QJsonArray items = object.value(QStringLiteral("items")).toArray();
                for (const QJsonValue &item : items) {
                    const QString name = item.toObject().value(QStringLiteral("name")).toString();
                    if (name == QLatin1String("product_minecraft")
                        || name == QLatin1String("game_minecraft")) {
                        ownsJava = true;
                        break;
                    }
                }

                if (!ownsJava) {
                    finishWithError(tr("This Microsoft account does not own Minecraft: Java "
                                       "Edition: the account has no product_minecraft "
                                       "entitlement."));
                    return;
                }

                loadProfile(minecraftToken, expiresAt, xuid);
            });
}

void MicrosoftAuth::loadProfile(const QString &minecraftToken, const QDateTime &expiresAt,
                                const QString &xuid)
{
    getJson(QUrl(AuthEndpoints::MinecraftProfile), minecraftToken,
            [this, minecraftToken, expiresAt, xuid](int status, const QJsonObject &object,
                                                    const QString &networkError) {
                if (m_cancelRequested)
                    return;
                if (status == 404) {
                    finishWithError(tr("Minecraft: Java Edition is owned, but this account has no "
                                       "Java Edition profile."));
                    return;
                }
                if (status < 200 || status >= 300) {
                    if (!object.isEmpty())
                        finishWithError(minecraftServiceError(
                            status, object, tr("the profile request")));
                    else if (!networkError.isEmpty())
                        finishWithError(tr("Could not load the Minecraft profile: %1")
                                            .arg(networkError));
                    else
                        finishWithError(minecraftServiceError(
                            status, object, tr("the profile request")));
                    return;
                }

                const QString name = object.value(QStringLiteral("name")).toString();
                const QString uuid = object.value(QStringLiteral("id")).toString();
                if (name.isEmpty() || uuid.isEmpty()) {
                    finishWithError(tr("Minecraft returned an incomplete player profile."));
                    return;
                }

                AuthResult result;
                result.refreshToken = m_refreshToken;
                result.minecraftAccessToken = minecraftToken;
                result.minecraftExpiresAt = expiresAt;
                result.playerName = name;
                result.playerUuid = uuid;
                result.xuid = xuid;
                result.clientId = m_clientId;
                result.ownsMinecraft = true;

                m_pollTimer->stop();
                m_state = State::Idle;
                m_status = tr("Signed in as %1.").arg(name);
                m_deviceCode.clear();
                m_deviceCodeMessage.clear();
                emit statusChanged(m_status);
                emit busyChanged();
                emit succeeded(result);
            });
}

QNetworkReply *MicrosoftAuth::postForm(
    const QUrl &url, const QByteArray &body,
    const std::function<void(int, const QJsonObject &, const QString &)> &handler)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/x-www-form-urlencoded"));
    request.setRawHeader("Accept", "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply *reply = m_network.post(request, body);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, handler] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (m_cancelRequested)
            return;

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString networkError =
            reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(reply->readAll(), &parseError);
        const QJsonObject object = document.isObject() ? document.object() : QJsonObject{};
        handler(status, object, networkError);
    });
    return reply;
}

QNetworkReply *MicrosoftAuth::postJson(
    const QUrl &url, const QJsonObject &body, const QString &bearer,
    const std::function<void(int, const QJsonObject &, const QString &)> &handler)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Accept", "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    if (!bearer.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + bearer.toUtf8());

    QNetworkReply *reply =
        m_network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, handler] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (m_cancelRequested)
            return;

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString networkError =
            reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(reply->readAll(), &parseError);
        const QJsonObject object = document.isObject() ? document.object() : QJsonObject{};
        handler(status, object, networkError);
    });
    return reply;
}

QNetworkReply *MicrosoftAuth::getJson(
    const QUrl &url, const QString &bearer,
    const std::function<void(int, const QJsonObject &, const QString &)> &handler)
{
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    if (!bearer.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + bearer.toUtf8());

    QNetworkReply *reply = m_network.get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, handler] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (m_cancelRequested)
            return;

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString networkError =
            reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(reply->readAll(), &parseError);
        const QJsonObject object = document.isObject() ? document.object() : QJsonObject{};
        handler(status, object, networkError);
    });
    return reply;
}

void MicrosoftAuth::abortReply()
{
    if (!m_reply)
        return;
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    reply->disconnect(this);
    reply->abort();
    reply->deleteLater();
}

void MicrosoftAuth::finishWithError(const QString &error)
{
    if (m_cancelRequested && m_cancelEmitted)
        return;

    m_pollTimer->stop();
    abortReply();
    m_state = State::Idle;
    m_status = error;
    emit statusChanged(m_status);
    emit busyChanged();
    emit failed(error);
}

void MicrosoftAuth::setState(State state, const QString &status)
{
    m_state = state;
    m_status = status;
    emit statusChanged(status);
    emit busyChanged();
}

QString MicrosoftAuth::minecraftServiceError(int status, const QJsonObject &object,
                                              const QString &stage)
{
    const QString error = object.value(QStringLiteral("error")).toString();
    const QString errorMessage = object.value(QStringLiteral("errorMessage")).toString();
    const QString combined = error + QLatin1Char(' ') + errorMessage;

    // Mojang only lets allow listed client IDs use its services. A new Azure
    // application is not on that list, which is reported as "Invalid app
    // registration".
    if (combined.contains(QLatin1String("invalid app registration"),
                          Qt::CaseInsensitive)
        || (status == 403 && error.compare(QLatin1String("Forbidden"),
                                           Qt::CaseInsensitive) == 0
            && errorMessage.contains(QLatin1String("allow list"),
                                     Qt::CaseInsensitive))) {
        return tr("Minecraft services rejected the application registration (HTTP %1). "
                  "The client ID of this launcher is not on Mojang's allow list, so the "
                  "Minecraft services refuse to work with it. The client ID has to be "
                  "approved by Minecraft: apply at https://aka.ms/AppRegInfo .")
            .arg(status);
    }

    if (status == 401) {
        return tr("Minecraft services rejected the Xbox Live session (HTTP %1). The account "
                  "does not own Minecraft: Java Edition or has no Java Edition profile.")
            .arg(status);
    }

    if (status == 403) {
        return tr("Minecraft services refused %1 (HTTP %2): %3")
            .arg(stage, QString::number(status),
                 error.isEmpty() ? errorMessage : error);
    }

    if (!error.isEmpty())
        return tr("Minecraft services refused %1 (HTTP %2): %3")
            .arg(stage, QString::number(status), error);
    if (!errorMessage.isEmpty())
        return tr("Minecraft services refused %1 (HTTP %2): %3")
            .arg(stage, QString::number(status), errorMessage);

    return tr("Minecraft services refused %1 (HTTP %2).").arg(stage).arg(status);
}

QString MicrosoftAuth::oauthError(const QJsonObject &object)
{
    const QString code = object.value(QStringLiteral("error")).toString();
    QString description = object.value(QStringLiteral("error_description")).toString();
    description = description.section(QLatin1Char('\n'), 0, 0).trimmed();
    if (description.size() > 320)
        description = description.left(320) + QStringLiteral("…");

    if (!description.isEmpty())
        return description;
    if (!code.isEmpty())
        return tr("Microsoft authentication failed (%1).").arg(code);
    return tr("Microsoft authentication failed. Check the client ID and your network "
              "connection.");
}

QString MicrosoftAuth::xboxError(const QJsonObject &object, int status)
{
    const qint64 xerr = static_cast<qint64>(object.value(QStringLiteral("XErr")).toDouble());
    switch (xerr) {
    case 2148916233:
        return tr("This Microsoft account has no Xbox profile. Create one at xbox.com and try "
                  "again.");
    case 2148916235:
        return tr("Xbox Live is not available in the country associated with this account.");
    case 2148916236:
    case 2148916237:
        return tr("Xbox Live requires adult verification for this account.");
    case 2148916238:
        return tr("This is a child account. An adult in the Microsoft family must grant "
                  "permission.");
    default:
        break;
    }

    if (!object.isEmpty())
        return tr("Xbox Live authorization failed (XErr %1).").arg(xerr);
    return tr("Xbox Live authorization failed (HTTP %1).").arg(status);
}
