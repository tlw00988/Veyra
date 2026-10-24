#pragma once

#include <QNetworkAccessManager>
#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>

class QNetworkAccessManager;
class QNetworkReply;
class QTcpServer;
class QTimer;

// The result of a Yggdrasil (authlib-injector compatible) sign in.
struct YggdrasilSession
{
    QString serverUrl;    // the API root, e.g. https://littleskin.cn/api/yggdrasil
    QString accessToken;  // the Minecraft token of the Yggdrasil API
    QString clientToken;
    QString uuid;         // with dashes
    QString name;
    QString textures;     // the base64 encoded "textures" property
    // The OAuth token of the authorisation code flow. It is used to get a new
    // Minecraft token, because not every Yggdrasil server implements the
    // "authserver/refresh" endpoint of the protocol. The client credentials
    // belong to it: without them a stored session cannot be renewed after a
    // restart of the launcher.
    QString oauthRefreshToken;
    QString oauthClientId;
    QString oauthClientSecret;

    bool isValid() const { return !serverUrl.isEmpty() && !accessToken.isEmpty()
                                && !uuid.isEmpty() && !name.isEmpty(); }
    // The moment the Minecraft token expires, if it can be read from the token.
    QDateTime expiresAt() const { return expiryOf(accessToken); }
    // Reads the expiry out of a JSON web token.
    static QDateTime expiryOf(const QString &token);
    // The value of the --userProperties argument.
    QString userProperties() const;
};

// Sign in against a Yggdrasil server (LittleSkin and every other server that
// speaks the authlib-injector protocol).
//
// Two flows are supported:
//  * the classic one with a user name and a password
//    (POST {api}/authserver/authenticate), and
//  * the OAuth device code flow of LittleSkin
//    (https://open.littleskin.cn/oauth/device_code), which does not need the
//    password in the launcher.
class YggdrasilAuth : public QObject
{
    Q_OBJECT

public:
    explicit YggdrasilAuth(QObject *parent = nullptr);
    ~YggdrasilAuth() override;

    // The classic sign in with a user name and a password.
    void loginWithPassword(const QString &serverUrl, const QString &userName,
                           const QString &password);

    // The OAuth device code flow (LittleSkin). The user opens the verification
    // uri and confirms the code.
    void beginDeviceCode(const QString &clientId, const QString &scope = QString());

    // The OAuth authorization code flow: the launcher opens the browser and
    // waits for the redirect to the local callback.
    void beginAuthorizationCode(const QString &clientId, const QString &clientSecret,
                                const QString &redirectUri, const QString &scope = QString());

    // Picks the character of a third party account after the sign in.
    void selectProfile(const QString &uuid);

    // Renews the token of a stored session.
    void refresh(const YggdrasilSession &session);

    void cancel();

    bool isBusy() const { return m_busy; }
    QString status() const { return m_status; }

    // Completes a user name such as "littleskin.cn" into the API root.
    static QString normalizeServerUrl(const QString &input);
    // The OAuth host of LittleSkin.
    static QString oauthBase();
    // Decodes the claims of an ID token (the signature is not checked, the
    // token was issued by the server the user authorised).
    static QJsonObject decodeIdToken(const QString &token);

signals:
    void succeeded(const YggdrasilSession &session);
    void failed(const QString &error);
    void statusChanged(const QString &status);
    void deviceCodeReady(const QString &userCode, const QString &verificationUri,
                         const QString &completeUri, int expiresIn);
    // The characters of the account: the user has to pick one.
    void profilesReady(const QVariantList &profiles);
    // The browser has been opened for the authorisation.
    void browserOpened(const QString &url);

private:
    void setStatus(const QString &status);
    void finishWithError(const QString &error);
    void authenticate(const QUrl &apiRoot, const QString &userName, const QString &password);
    void fetchProfile(const QUrl &apiRoot, const QString &accessToken,
                      const QString &clientToken, const QString &uuid, const QString &name);
    void fetchDeviceCode();
    void pollDeviceToken();
    void exchangeForMinecraftToken(const QString &oauthToken, const QString &uuid,
                                   int attempt = 0);
    void renewWithOAuth(const YggdrasilSession &session, int attempt = 0);
    void openBrowser(const QString &url);
    void onCallback();
    void exchangeCode(const QString &code);
    void requestProfiles(const QString &oauthToken, int attempt = 0);
    void applySession(const QString &serverUrl, const QString &accessToken,
                      const QString &clientToken, const QString &uuid, const QString &name,
                      const QString &textures, const QString &oauthRefreshToken = QString(),
                      const QString &oauthClientId = QString(),
                      const QString &oauthClientSecret = QString());
    // Stops the device code polling; the timer must not keep firing with a
    // device code that has already been exchanged.
    void stopDevicePolling();
    // Closes the local callback server of the authorisation code flow.
    void closeCallbackServer();
    QNetworkReply *postJson(const QUrl &url, const QJsonObject &body,
                             const QString &bearer = QString());
    QNetworkReply *postForm(const QUrl &url, const QList<QPair<QString, QString>> &fields,
                            const QString &bearer = QString());
    QNetworkReply *get(const QUrl &url, const QString &bearer = QString());
    void readProfileProperties(const QUrl &apiRoot, const QString &uuid, const QString &name);

    QNetworkAccessManager m_network;
    QNetworkReply *m_reply = nullptr;
    QTimer *m_pollTimer = nullptr;
    // A poll request is only sent when the previous one has answered.
    bool m_pollInFlight = false;
    QTcpServer *m_callbackServer = nullptr;
    QTimer *m_callbackTimeout = nullptr;
    QString m_clientSecret;
    QString m_redirectUri;
    QString m_oauthToken;
    QString m_refreshToken;
    QString m_oauthRefreshToken;
    QStringList m_availableProfiles;
    bool m_busy = false;
    bool m_cancelRequested = false;
    QString m_status;
    QString m_clientId;
    QString m_deviceCode;
    QString m_scope;
    int m_pollInterval = 5;
};
