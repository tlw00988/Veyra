#include "core/auth/YggdrasilAuth.h"

#include "core/mods/AuthlibInjector.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDesktopServices>
#include <QHostAddress>
#include <QDesktopServices>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>

namespace {

// Joins the API root and a path of the Yggdrasil API.
QUrl apiUrl(const QString &base, const QString &path)
{
    QString root = base;
    while (root.endsWith(QLatin1Char('/')))
        root.chop(1);
    return QUrl(root + (path.startsWith(QLatin1Char('/')) ? path : QLatin1Char('/') + path));
}

QString randomToken()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString errorMessage(QNetworkReply *reply)
{
    if (!reply)
        return {};
    const QByteArray body = reply->readAll();
    const QJsonObject object = QJsonDocument::fromJson(body).object();
    const QString message = object.value(QStringLiteral("errorMessage")).toString();
    if (!message.isEmpty())
        return message;
    const QString error = object.value(QStringLiteral("error")).toString();
    if (!error.isEmpty())
        return error;
    const QString detail = object.value(QStringLiteral("message")).toString();
    if (!detail.isEmpty())
        return detail;
    return reply->errorString();
}



} // namespace

QDateTime YggdrasilSession::expiryOf(const QString &token)
{
    const QJsonObject claims = YggdrasilAuth::decodeIdToken(token);
    if (claims.isEmpty())
        return {};
    const qint64 exp = static_cast<qint64>(claims.value(QStringLiteral("exp")).toDouble());
    if (exp <= 0)
        return {};
    return QDateTime::fromSecsSinceEpoch(exp);
}

QString YggdrasilSession::userProperties() const
{
    if (textures.isEmpty())
        return QStringLiteral("{}");
    QJsonObject properties;
    properties.insert(QStringLiteral("textures"), textures);
    return QString::fromUtf8(QJsonDocument(properties).toJson(QJsonDocument::Compact));
}

YggdrasilAuth::YggdrasilAuth(QObject *parent)
    : QObject(parent)
{
}

YggdrasilAuth::~YggdrasilAuth()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
}

QJsonObject YggdrasilAuth::decodeIdToken(const QString &token)
{
    const QStringList parts = token.split(QLatin1Char('.'));
    if (parts.size() < 2)
        return {};
    QByteArray payload = parts.at(1).toUtf8();
    payload.replace('-', '+');
    payload.replace('_', '/');
    payload.append(QByteArray((4 - payload.size() % 4) % 4, '='));
    const QByteArray decoded = QByteArray::fromBase64(payload);
    return QJsonDocument::fromJson(decoded).object();
}

QString YggdrasilAuth::oauthBase()
{
    return QStringLiteral("https://open.littleskin.cn");
}

QString YggdrasilAuth::normalizeServerUrl(const QString &input)
{
    QString value = input.trimmed();
    if (value.isEmpty())
        return {};
    if (!value.contains(QLatin1String("://")))
        value = QStringLiteral("https://") + value;
    while (value.endsWith(QLatin1Char('/')))
        value.chop(1);
    if (value.isEmpty())
        return {};
    // The API address indicator of authlib-injector: a host without a path
    // points at the Yggdrasil API of the server.
    const QUrl url(value);
    if (url.path().isEmpty() || url.path() == QLatin1String("/"))
        return value + QStringLiteral("/api/yggdrasil");
    return value;
}

void YggdrasilAuth::setStatus(const QString &status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged(status);
}

void YggdrasilAuth::finishWithError(const QString &error)
{
    m_busy = false;
    stopDevicePolling();
    closeCallbackServer();
    setStatus(error);
    emit failed(error);
}

void YggdrasilAuth::stopDevicePolling()
{
    if (m_pollTimer) {
        m_pollTimer->stop();
        m_pollTimer->deleteLater();
        m_pollTimer = nullptr;
    }
    m_deviceCode.clear();
    m_pollInFlight = false;
}

void YggdrasilAuth::closeCallbackServer()
{
    if (m_callbackTimeout) {
        m_callbackTimeout->stop();
        m_callbackTimeout->deleteLater();
        m_callbackTimeout = nullptr;
    }
    if (m_callbackServer) {
        m_callbackServer->close();
        m_callbackServer->deleteLater();
        m_callbackServer = nullptr;
    }
}

void YggdrasilAuth::cancel()
{
    if (!m_busy)
        return;
    m_cancelRequested = true;
    stopDevicePolling();
    closeCallbackServer();
    if (m_reply) {
        m_reply->abort();
        return;
    }
    finishWithError(tr("The sign in was canceled."));
}

QNetworkReply *YggdrasilAuth::postJson(const QUrl &url, const QJsonObject &body,
                                        const QString &bearer)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));
    request.setRawHeader("Accept", "application/json");
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/json"));
    if (!bearer.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + bearer.toUtf8());
    return m_network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
}

QNetworkReply *YggdrasilAuth::postForm(const QUrl &url,
                                        const QList<QPair<QString, QString>> &fields,
                                        const QString &bearer)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));
    request.setRawHeader("Accept", "application/json");
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/x-www-form-urlencoded"));
    if (!bearer.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + bearer.toUtf8());

    QUrlQuery query;
    for (const auto &field : fields)
        query.addQueryItem(field.first, field.second);
    return m_network.post(request, query.toString(QUrl::FullyEncoded).toUtf8());
}

QNetworkReply *YggdrasilAuth::get(const QUrl &url, const QString &bearer)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));
    request.setRawHeader("Accept", "application/json");
    if (!bearer.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + bearer.toUtf8());
    return m_network.get(request);
}

void YggdrasilAuth::loginWithPassword(const QString &serverUrl, const QString &userName,
                                       const QString &password)
{
    if (m_busy)
        return;
    const QString apiRoot = normalizeServerUrl(serverUrl);
    if (apiRoot.isEmpty()) {
        finishWithError(tr("The address of the authentication server is missing."));
        return;
    }
    if (userName.trimmed().isEmpty() || password.isEmpty()) {
        finishWithError(tr("Please enter the user name and the password."));
        return;
    }

    m_busy = true;
    m_cancelRequested = false;
    // The OAuth state of a previous sign in must not leak into this one.
    m_oauthToken.clear();
    m_refreshToken.clear();
    m_oauthRefreshToken.clear();
    m_clientId.clear();
    m_clientSecret.clear();
    setStatus(tr("Signing in to %1…").arg(apiRoot));
    authenticate(QUrl(apiRoot), userName.trimmed(), password);
}

void YggdrasilAuth::authenticate(const QUrl &apiRoot, const QString &userName,
                                 const QString &password)
{
    const QString clientToken = randomToken();
    const QJsonObject body{
        {QStringLiteral("agent"),
         QJsonObject{{QStringLiteral("name"), QStringLiteral("Minecraft")},
                     {QStringLiteral("version"), 1}}},
        {QStringLiteral("username"), userName},
        {QStringLiteral("password"), password},
        {QStringLiteral("clientToken"), clientToken},
        {QStringLiteral("requestUser"), true},
    };

    m_reply = postJson(apiUrl(apiRoot.toString(), QStringLiteral("authserver/authenticate")), body);
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, apiRoot, clientToken] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();

        if (m_cancelRequested) {
            finishWithError(tr("The sign in was canceled."));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300) {
            finishWithError(tr("The authentication server rejected the sign in: %1")
                                .arg(errorMessage(reply)));
            return;
        }

        const QJsonObject object = QJsonDocument::fromJson(reply->readAll()).object();
        const QString accessToken = object.value(QStringLiteral("accessToken")).toString();
        const QJsonObject selected = object.value(QStringLiteral("selectedProfile")).toObject();
        QString uuid = selected.value(QStringLiteral("id")).toString();
        QString name = selected.value(QStringLiteral("name")).toString();

        if (accessToken.isEmpty() || uuid.isEmpty()) {
            // The server did not select a profile: take the first one.
            const QJsonArray profiles = object.value(QStringLiteral("availableProfiles")).toArray();
            if (profiles.isEmpty()) {
                finishWithError(tr("The authentication server did not return a profile."));
                return;
            }
            uuid = profiles.first().toObject().value(QStringLiteral("id")).toString();
            name = profiles.first().toObject().value(QStringLiteral("name")).toString();
        }

        setStatus(tr("Loading the profile of %1…").arg(name));
        fetchProfile(apiRoot, accessToken, clientToken, uuid, name);
    });
}

void YggdrasilAuth::fetchProfile(const QUrl &apiRoot, const QString &accessToken,
                                  const QString &clientToken, const QString &uuid,
                                  const QString &name)
{
    m_reply = get(apiUrl(apiRoot.toString(),
                          QStringLiteral("sessionserver/session/minecraft/profile/") + uuid),
                  accessToken);
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, apiRoot, accessToken, clientToken, uuid, name] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (m_cancelRequested) {
            finishWithError(tr("The sign in was canceled."));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300) {
            // The profile is optional: continue without the textures. The
            // OAuth refresh token survives a failed profile request, the
            // account stays renewable.
            applySession(apiRoot.toString(), accessToken, clientToken, uuid, name, QString(),
                         m_oauthRefreshToken, m_clientId, m_clientSecret);
            return;
        }
        const QJsonObject object = QJsonDocument::fromJson(reply->readAll()).object();
        QString textures;
        const QJsonArray properties = object.value(QStringLiteral("properties")).toArray();
        for (const QJsonValue &value : properties) {
            const QJsonObject property = value.toObject();
            if (property.value(QStringLiteral("name")).toString() == QLatin1String("textures")) {
                textures = property.value(QStringLiteral("value")).toString();
                break;
            }
        }
        applySession(apiRoot.toString(), accessToken, clientToken, uuid, name, textures,
                     m_oauthRefreshToken, m_clientId, m_clientSecret);
    });
}

void YggdrasilAuth::applySession(const QString &serverUrl, const QString &accessToken,
                                  const QString &clientToken, const QString &uuid,
                                  const QString &name, const QString &textures,
                                  const QString &oauthRefreshToken,
                                  const QString &oauthClientId,
                                  const QString &oauthClientSecret)
{
    YggdrasilSession session;
    session.serverUrl = serverUrl;
    session.accessToken = accessToken;
    session.clientToken = clientToken;
    session.uuid = uuid;
    session.name = name;
    session.textures = textures;
    session.oauthRefreshToken = oauthRefreshToken;
    session.oauthClientId = oauthClientId;
    session.oauthClientSecret = oauthClientSecret;

    m_busy = false;
    setStatus(tr("Signed in as %1.").arg(name));
    emit succeeded(session);
}

void YggdrasilAuth::beginDeviceCode(const QString &clientId, const QString &scope)
{
    if (m_busy)
        return;
    if (clientId.trimmed().isEmpty()) {
        finishWithError(tr("The client ID of the OAuth application is missing."));
        return;
    }

    m_busy = true;
    m_cancelRequested = false;
    m_clientId = clientId.trimmed();
    // The device code flow has no client secret; the OAuth state of a
    // previous sign in must not leak into this one.
    m_clientSecret.clear();
    m_oauthToken.clear();
    m_refreshToken.clear();
    m_oauthRefreshToken.clear();
    m_scope = scope.isEmpty()
        ? QStringLiteral("openid Yggdrasil.PlayerProfiles.Select Yggdrasil.MinecraftToken.Create "
                         "Yggdrasil.Server.Join offline_access")
        : scope;
    setStatus(tr("Requesting an authorisation code…"));
    fetchDeviceCode();
}

void YggdrasilAuth::fetchDeviceCode()
{
    const QUrl url = apiUrl(oauthBase(), QStringLiteral("oauth/device_code"));
    m_reply = postForm(url, {{QStringLiteral("client_id"), m_clientId},
                              {QStringLiteral("scope"), m_scope}});
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (m_cancelRequested) {
            finishWithError(tr("The sign in was canceled."));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300) {
            finishWithError(tr("The authorisation server rejected the request: %1")
                                .arg(errorMessage(reply)));
            return;
        }
        const QJsonObject object = QJsonDocument::fromJson(reply->readAll()).object();
        m_deviceCode = object.value(QStringLiteral("device_code")).toString();
        const QString userCode = object.value(QStringLiteral("user_code")).toString();
        const QString verification =
            object.value(QStringLiteral("verification_uri")).toString();
        const QString complete =
            object.value(QStringLiteral("verification_uri_complete")).toString();
        m_pollInterval = qMax(1, object.value(QStringLiteral("interval")).toInt(5));

        if (m_deviceCode.isEmpty() || userCode.isEmpty()) {
            finishWithError(tr("The authorisation server did not return a code."));
            return;
        }

        emit deviceCodeReady(userCode, verification, complete,
                             object.value(QStringLiteral("expires_in")).toInt(300));
        setStatus(tr("Waiting for you to authorise the sign in…"));

        if (!m_pollTimer) {
            m_pollTimer = new QTimer(this);
            connect(m_pollTimer, &QTimer::timeout, this, &YggdrasilAuth::pollDeviceToken);
        }
        m_pollTimer->start(m_pollInterval * 1000);
        pollDeviceToken();
    });
}

void YggdrasilAuth::pollDeviceToken()
{
    if (!m_busy || m_deviceCode.isEmpty())
        return;
    // A slow server must not make the requests pile up: the next poll is
    // only sent once this one has answered.
    if (m_pollInFlight)
        return;
    m_pollInFlight = true;
    const QUrl url = apiUrl(oauthBase(), QStringLiteral("oauth/token"));
    m_reply = postForm(url, {{QStringLiteral("grant_type"),
                               QStringLiteral("urn:ietf:params:oauth:grant-type:device_code")},
                              {QStringLiteral("client_id"), m_clientId},
                              {QStringLiteral("device_code"), m_deviceCode}});
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        m_pollInFlight = false;
        if (m_cancelRequested) {
            finishWithError(tr("The sign in was canceled."));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject object = QJsonDocument::fromJson(reply->readAll()).object();
        if (status < 200 || status >= 300) {
            const QString error = object.value(QStringLiteral("error")).toString();
            if (error == QLatin1String("authorization_pending"))
                return; // keep polling
            if (error == QLatin1String("slow_down")) {
                if (m_pollTimer)
                    m_pollTimer->start(m_pollInterval * 2000);
                return;
            }
            finishWithError(tr("The authorisation failed: %1")
                                .arg(error.isEmpty() ? errorMessage(reply) : error));
            return;
        }

        const QString accessToken = object.value(QStringLiteral("access_token")).toString();
        const QString idToken = object.value(QStringLiteral("id_token")).toString();
        m_oauthRefreshToken = object.value(QStringLiteral("refresh_token")).toString();
        if (accessToken.isEmpty()) {
            finishWithError(tr("The authorisation server did not return a token."));
            return;
        }

        // The selected character is part of the ID token.
        const QJsonObject claims = decodeIdToken(idToken);
        const QJsonObject profile = claims.value(QStringLiteral("selectedProfile")).toObject();
        const QString uuid = profile.value(QStringLiteral("id")).toString();
        if (uuid.isEmpty()) {
            finishWithError(tr("The authorisation did not include a character. Please select "
                               "one during the authorisation."));
            return;
        }
        // The device code has been exchanged: the polling stops here, a
        // repeated request with the consumed code would fail and kill the
        // sign in that is still in progress.
        stopDevicePolling();
        exchangeForMinecraftToken(accessToken, uuid);
    });
}

void YggdrasilAuth::exchangeForMinecraftToken(const QString &oauthToken,
                                               const QString &uuid, int attempt)
{
    // A retry timer may fire after the flow has ended or was canceled.
    if (!m_busy || m_cancelRequested)
        return;
    setStatus(tr("Requesting the Minecraft token…"));
    const QUrl url(QStringLiteral("https://littleskin.cn/api/yggdrasil/authserver/oauth"));
    m_reply = postJson(url, QJsonObject{{QStringLiteral("uuid"), uuid}}, oauthToken);
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, oauthToken, uuid, attempt] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (m_cancelRequested) {
            finishWithError(tr("The sign in was canceled."));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300) {
            if ((status == 401 || status == 403) && attempt < 4) {
                const int delay = 1500 * (attempt + 1);
                setStatus(tr("Waiting for the authentication server…"));
                QTimer::singleShot(delay, this, [this, oauthToken, uuid, attempt] {
                    if (m_cancelRequested || !m_busy)
                        return;
                    exchangeForMinecraftToken(oauthToken, uuid, attempt + 1);
                });
                return;
            }
            finishWithError(tr("The Minecraft token could not be requested: %1")
                                .arg(errorMessage(reply)));
            return;
        }
        const QJsonObject object = QJsonDocument::fromJson(reply->readAll()).object();
        const QString accessToken = object.value(QStringLiteral("accessToken")).toString();
        const QString clientToken = object.value(QStringLiteral("clientToken")).toString();
        const QJsonObject selected = object.value(QStringLiteral("selectedProfile")).toObject();
        const QString uuid = selected.value(QStringLiteral("id")).toString();
        const QString name = selected.value(QStringLiteral("name")).toString();
        if (accessToken.isEmpty() || uuid.isEmpty()) {
            finishWithError(tr("The authorisation server did not return a Minecraft token."));
            return;
        }
        const QUrl apiRoot(QStringLiteral("https://littleskin.cn/api/yggdrasil"));
        fetchProfile(apiRoot, accessToken, clientToken, uuid, name);
    });
}

void YggdrasilAuth::refresh(const YggdrasilSession &session)
{
    if (m_busy)
        return;
    if (!session.isValid()) {
        finishWithError(tr("The stored session is incomplete."));
        return;
    }

    // A token that is still valid is used as it is.
    const QDateTime expiry = session.expiresAt();
    if (expiry.isValid() && expiry > QDateTime::currentDateTimeUtc().addSecs(120)) {
        applySession(session.serverUrl, session.accessToken, session.clientToken, session.uuid,
                     session.name, session.textures, session.oauthRefreshToken,
                     session.oauthClientId, session.oauthClientSecret);
        return;
    }

    m_busy = true;
    m_cancelRequested = false;
    setStatus(tr("Renewing the session…"));

    // The protocol defines POST with a JSON body for the refresh endpoint.
    const QJsonObject body{
        {QStringLiteral("accessToken"), session.accessToken},
        {QStringLiteral("clientToken"), session.clientToken},
    };
    m_reply = postJson(apiUrl(session.serverUrl, QStringLiteral("authserver/refresh")), body);
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, session] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (m_cancelRequested) {
            finishWithError(tr("The session renewal was canceled."));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300) {
            // Not every server implements the refresh endpoint of the protocol
            // (LittleSkin does not); the OAuth token is renewed instead. A
            // server that rejects the POST shape (405) counts as "not
            // implemented" as well.
            if ((status == 404 || status == 405) && !session.oauthRefreshToken.isEmpty()) {
                renewWithOAuth(session);
                return;
            }
            finishWithError(tr("The session could not be renewed: %1").arg(errorMessage(reply)));
            return;
        }
        const QJsonObject object = QJsonDocument::fromJson(reply->readAll()).object();
        const QString accessToken = object.value(QStringLiteral("accessToken")).toString();
        if (accessToken.isEmpty()) {
            finishWithError(tr("The authentication server did not return a new token."));
            return;
        }
        applySession(session.serverUrl, accessToken, session.clientToken, session.uuid,
                     session.name, session.textures, session.oauthRefreshToken,
                     session.oauthClientId, session.oauthClientSecret);
    });
}

void YggdrasilAuth::beginAuthorizationCode(const QString &clientId,
                                           const QString &clientSecret,
                                           const QString &redirectUri,
                                           const QString &scope)
{
    if (m_busy)
        return;
    if (clientId.trimmed().isEmpty() || clientSecret.trimmed().isEmpty()) {
        finishWithError(tr("The client ID and the client secret of the OAuth application are "
                           "missing."));
        return;
    }
    const QUrl redirect(redirectUri.trimmed());
    if (!redirect.isValid() || redirect.host().isEmpty()) {
        finishWithError(tr("The callback address is not valid."));
        return;
    }

    m_busy = true;
    m_cancelRequested = false;
    m_clientId = clientId.trimmed();
    m_clientSecret = clientSecret.trimmed();
    m_redirectUri = redirect.toString();
    m_oauthToken.clear();
    m_refreshToken.clear();
    m_oauthRefreshToken.clear();
    m_scope = scope.isEmpty()
        ? QStringLiteral("openid Yggdrasil.PlayerProfiles.Read Yggdrasil.MinecraftToken.Create "
                         "Yggdrasil.Server.Join offline_access")
        : scope;

    // The local server receives the redirect of the browser.
    if (m_callbackServer) {
        m_callbackServer->close();
        m_callbackServer->deleteLater();
        m_callbackServer = nullptr;
    }
    m_callbackServer = new QTcpServer(this);
    quint16 port = redirect.port(18080);
    // The port of the loopback address does not have to match the registered
    // one exactly, so a free port is used when the configured one is busy.
    bool listening = false;
    for (int attempt = 0; attempt < 20; ++attempt) {
        if (m_callbackServer->listen(QHostAddress(redirect.host()), port)) {
            listening = true;
            break;
        }
        ++port;
    }
    if (!listening) {
        const QString error = m_callbackServer->errorString();
        m_callbackServer->deleteLater();
        m_callbackServer = nullptr;
        finishWithError(tr("The callback address %1 could not be opened: %2")
                            .arg(m_redirectUri, error));
        return;
    }
    connect(m_callbackServer, &QTcpServer::newConnection, this, &YggdrasilAuth::onCallback);
    // The flow does not wait forever: the user might never come back from
    // the browser.
    m_callbackTimeout = new QTimer(this);
    m_callbackTimeout->setSingleShot(true);
    connect(m_callbackTimeout, &QTimer::timeout, this, [this] {
        if (!m_busy)
            return;
        finishWithError(tr("The authorisation was not completed in time. Please start again."));
    });
    m_callbackTimeout->start(10 * 60 * 1000);
    if (port != redirect.port(18080)) {
        QUrl updated = redirect;
        updated.setPort(port);
        m_redirectUri = updated.toString();
    }
    connect(m_callbackServer, &QTcpServer::newConnection, this, &YggdrasilAuth::onCallback);

    QUrl authorize(QUrl(QStringLiteral("https://littleskin.cn/oauth/authorize")));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("client_id"), m_clientId);
    query.addQueryItem(QStringLiteral("redirect_uri"), m_redirectUri);
    query.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    query.addQueryItem(QStringLiteral("scope"), m_scope);
    authorize.setQuery(query);

    setStatus(tr("Waiting for the authorisation in the browser…"));
    openBrowser(authorize.toString());
    emit browserOpened(authorize.toString());
}

void YggdrasilAuth::openBrowser(const QString &url)
{
    QDesktopServices::openUrl(QUrl(url));
}

void YggdrasilAuth::onCallback()
{
    QTcpServer *server = m_callbackServer;
    if (!server)
        return;
    QTcpSocket *socket = server->nextPendingConnection();
    if (!socket)
        return;

    connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
        const QByteArray request = socket->readAll();
        const int lineEnd = request.indexOf('\r');
        const QByteArray requestLine = request.left(lineEnd > 0 ? lineEnd : request.size());
        const QList<QByteArray> parts = requestLine.split(' ');
        if (parts.size() < 2)
            return;
        const QUrl target(QUrl::fromEncoded(parts.at(1)));
        const QUrlQuery query(target.query(QUrl::FullyEncoded));

        // Only the callback of the authorisation is interesting; every other
        // request (favicon.ico for example) is ignored.
        const QString expectedPath = QUrl(m_redirectUri).path();
        if (!expectedPath.isEmpty() && target.path() != expectedPath) {
            socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n"
                          "Connection: close\r\n\r\n");
            socket->flush();
            socket->disconnectFromHost();
            socket->deleteLater();
            return;
        }
        if (!query.hasQueryItem(QStringLiteral("code"))
            && !query.hasQueryItem(QStringLiteral("error"))) {
            socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n"
                          "Connection: close\r\n\r\n");
            socket->flush();
            socket->disconnectFromHost();
            socket->deleteLater();
            return;
        }

        const bool failed = query.hasQueryItem(QStringLiteral("error"));
        const QString code = query.queryItemValue(QStringLiteral("code"));
        const QString error = query.queryItemValue(QStringLiteral("error_description"));
        const QString errorType = query.queryItemValue(QStringLiteral("error"));

        const QByteArray body = failed
            ? QByteArray("<html><body><h1>Authorisation failed</h1><p>")
                  + error.toUtf8() + QByteArray("</p></body></html>")
            : QByteArray("<html><body><h1>Authorisation successful</h1>"
                         "<p>You can close this window and go back to Veyra.</p></body></html>");
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                      "Content-Length: " + QByteArray::number(body.size())
                      + "\r\nConnection: close\r\n\r\n" + body);
        socket->flush();
        socket->disconnectFromHost();
        socket->deleteLater();

        if (failed) {
            finishWithError(tr("The authorisation failed: %1")
                                .arg(error.isEmpty() ? errorType : error));
            return;
        }
        if (code.isEmpty()) {
            finishWithError(tr("The authorisation did not include a code."));
            return;
        }
        // The code was received: the local server has done its job, a second
        // callback (a browser refresh for example) must not trigger a second
        // token exchange.
        closeCallbackServer();
        exchangeCode(code);
    });
}

void YggdrasilAuth::exchangeCode(const QString &code)
{
    if (!m_busy)
        return;
    setStatus(tr("Requesting the access token…"));
    const QUrl url(QStringLiteral("https://littleskin.cn/oauth/token"));
    m_reply = postForm(url, {{QStringLiteral("grant_type"),
                               QStringLiteral("authorization_code")},
                              {QStringLiteral("client_id"), m_clientId},
                              {QStringLiteral("client_secret"), m_clientSecret},
                              {QStringLiteral("redirect_uri"), m_redirectUri},
                              {QStringLiteral("code"), code}});
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (m_cancelRequested) {
            finishWithError(tr("The sign in was canceled."));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject object = QJsonDocument::fromJson(reply->readAll()).object();
        if (status < 200 || status >= 300) {
            const QString description =
                object.value(QStringLiteral("error_description")).toString();
            const QString error = object.value(QStringLiteral("error")).toString();
            const QString detail = !description.isEmpty() ? description
                                    : !error.isEmpty()      ? error
                                                           : errorMessage(reply);
            finishWithError(tr("The authorisation failed (HTTP %1): %2")
                                .arg(status)
                                .arg(detail.isEmpty() ? tr("no reason given") : detail));
            return;
        }

        m_oauthToken = object.value(QStringLiteral("access_token")).toString();
        m_refreshToken = object.value(QStringLiteral("refresh_token")).toString();
        // The refresh token of the OAuth flow renews the Minecraft token on
        // servers that do not implement "authserver/refresh".
        m_oauthRefreshToken = m_refreshToken;
        if (m_oauthToken.isEmpty()) {
            finishWithError(tr("The authorisation server did not return a token."));
            return;
        }
        requestProfiles(m_oauthToken);
    });
}

void YggdrasilAuth::requestProfiles(const QString &oauthToken, int attempt)
{
    // A retry timer may fire after the flow has ended or was canceled.
    if (!m_busy || m_cancelRequested)
        return;
    setStatus(tr("Loading the characters of the account…"));
    const QUrl url(QStringLiteral(
        "https://littleskin.cn/api/yggdrasil/sessionserver/session/minecraft/profile"));
    m_reply = get(url, oauthToken);
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, oauthToken, attempt] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (m_cancelRequested) {
            finishWithError(tr("The sign in was canceled."));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status < 200 || status >= 300) {
            // A fresh token is sometimes not accepted by the game services
            // right away; the store of the service catches up after a moment.
            if ((status == 401 || status == 403) && attempt < 4) {
                const int delay = 1500 * (attempt + 1);
                setStatus(tr("Waiting for the authentication server…"));
                QTimer::singleShot(delay, this, [this, oauthToken, attempt] {
                    if (m_cancelRequested || !m_busy)
                        return;
                    requestProfiles(oauthToken, attempt + 1);
                });
                return;
            }
            finishWithError(tr("The characters of the account could not be loaded: %1")
                                .arg(errorMessage(reply)));
            return;
        }

        QVariantList profiles;
        const QJsonArray array = QJsonDocument::fromJson(reply->readAll()).array();
        for (const QJsonValue &value : array) {
            const QJsonObject object = value.toObject();
            QVariantMap map;
            map.insert(QStringLiteral("id"), object.value(QStringLiteral("id")).toString());
            map.insert(QStringLiteral("name"), object.value(QStringLiteral("name")).toString());
            profiles.append(map);
        }
        if (profiles.isEmpty()) {
            finishWithError(tr("The account has no character."));
            return;
        }
        if (profiles.size() == 1) {
            selectProfile(profiles.first().toMap().value(QStringLiteral("id")).toString());
            return;
        }
        // The user has to choose the character.
        m_availableProfiles.clear();
        for (const QVariant &value : profiles)
            m_availableProfiles.append(value.toMap().value(QStringLiteral("id")).toString());
        setStatus(tr("Please choose a character…"));
        emit profilesReady(profiles);
    });
}

void YggdrasilAuth::selectProfile(const QString &uuid)
{
    if (m_oauthToken.isEmpty() || !m_busy) {
        finishWithError(tr("The sign in was not completed."));
        return;
    }
    exchangeForMinecraftToken(m_oauthToken, uuid);
}

void YggdrasilAuth::renewWithOAuth(const YggdrasilSession &session, int attempt)
{
    setStatus(tr("Renewing the authorisation…"));
    // The credentials of the stored session are used: the members only carry
    // them while the sign in that created the session is still running.
    QList<QPair<QString, QString>> fields{
        {QStringLiteral("grant_type"), QStringLiteral("refresh_token")},
        {QStringLiteral("refresh_token"), session.oauthRefreshToken},
    };
    if (!session.oauthClientId.isEmpty())
        fields.append({QStringLiteral("client_id"), session.oauthClientId});
    if (!session.oauthClientSecret.isEmpty())
        fields.append({QStringLiteral("client_secret"), session.oauthClientSecret});
    const QUrl url(QStringLiteral("https://littleskin.cn/oauth/token"));
    m_reply = postForm(url, fields);
    QNetworkReply *reply = m_reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, session, attempt] {
        if (m_reply == reply)
            m_reply = nullptr;
        reply->deleteLater();
        if (m_cancelRequested) {
            finishWithError(tr("The sign in was canceled."));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonObject object = QJsonDocument::fromJson(reply->readAll()).object();
        if (status < 200 || status >= 300) {
            finishWithError(tr("The authorisation could not be renewed: %1")
                                .arg(errorMessage(reply)));
            return;
        }
        const QString oauthToken = object.value(QStringLiteral("access_token")).toString();
        const QString refreshToken = object.value(QStringLiteral("refresh_token")).toString();
        if (oauthToken.isEmpty()) {
            finishWithError(tr("The authorisation server did not return a token."));
            return;
        }
        m_oauthRefreshToken = refreshToken.isEmpty() ? session.oauthRefreshToken : refreshToken;
        exchangeForMinecraftToken(oauthToken, session.uuid, attempt);
    });
}
