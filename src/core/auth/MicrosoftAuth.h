#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>

class QNetworkReply;
class QTimer;

struct AuthResult
{
    QString refreshToken;
    QString minecraftAccessToken;
    QDateTime minecraftExpiresAt;
    QString playerName;
    QString playerUuid;
    QString xuid;
    QString clientId;
    bool ownsMinecraft = false;
    // A local session: the game runs without any online service. It never
    // owns game content, so online features stay unavailable.
    bool offline = false;
    // A third party session (Yggdrasil / authlib-injector).
    bool thirdParty = false;
    // The value of the --userProperties argument (the textures of a third
    // party account).
    QString userProperties;
    // The API root of the authentication server.
    QString serverUrl;
    // The authlib-injector that redirects the session server of the game.
    QString injectorPath;

    bool isValid() const
    {
        if (offline)
            return !playerName.isEmpty() && !playerUuid.isEmpty();
        if (thirdParty)
            return !minecraftAccessToken.isEmpty() && !playerUuid.isEmpty()
                && !playerName.isEmpty();
        return ownsMinecraft && !minecraftAccessToken.isEmpty() && !playerUuid.isEmpty();
    }
};

Q_DECLARE_METATYPE(AuthResult)

class MicrosoftAuth : public QObject
{
    Q_OBJECT

public:
    explicit MicrosoftAuth(QObject *parent = nullptr);
    ~MicrosoftAuth() override;

    void beginDeviceCode(const QString &clientId, const QString &tenant = QString());
    void refresh(const QString &clientId, const QString &refreshToken,
                 const QString &tenant = QString());
    void cancel();

    bool isBusy() const;
    QString status() const;

signals:
    void busyChanged();
    void statusChanged(const QString &status);
    void deviceCodeReady(const QString &userCode, const QString &verificationUri,
                         const QString &message, int expiresIn);
    void succeeded(const AuthResult &result);
    void failed(const QString &error);
    void canceled();

private:
    enum class State {
        Idle,
        RequestingDeviceCode,
        WaitingForUser,
        PollingToken,
        AuthenticatingXbox,
        AuthenticatingXsts,
        AuthenticatingMinecraft,
        CheckingOwnership,
        RefreshingToken,
    };

    void setState(State state, const QString &status);
    void requestDeviceCode();
    void pollToken();
    void schedulePoll();
    void handleTokenResponse(const QJsonObject &object);
    void authenticateXbox(const QString &microsoftAccessToken);
    void authenticateXsts(const QString &xboxToken, const QString &userHash);
    void authenticateMinecraft(const QString &xstsToken, const QString &userHash,
                               const QString &xuid);
    void checkOwnership(const QString &minecraftToken, const QDateTime &expiresAt,
                        const QString &xuid);
    void loadProfile(const QString &minecraftToken, const QDateTime &expiresAt,
                     const QString &xuid);
    void finishWithError(const QString &error);
    void finishWithCancel();

    QNetworkReply *postForm(const QUrl &url, const QByteArray &body,
                            const std::function<void(int, const QJsonObject &, const QString &)> &handler);
    QNetworkReply *postJson(const QUrl &url, const QJsonObject &body, const QString &bearer,
                            const std::function<void(int, const QJsonObject &, const QString &)> &handler);
    QNetworkReply *getJson(const QUrl &url, const QString &bearer,
                           const std::function<void(int, const QJsonObject &, const QString &)> &handler);
    void abortReply();

    static QString oauthError(const QJsonObject &object);
    static QString xboxError(const QJsonObject &object, int status);
    // Turns the answer of a Minecraft service into a message that says whether
    // the account lacks the entitlement or the client ID is not allow listed.
    static QString minecraftServiceError(int status, const QJsonObject &object,
                                         const QString &stage);

    QNetworkAccessManager m_network;
    QTimer *m_pollTimer = nullptr;
    QNetworkReply *m_reply = nullptr;
    State m_state = State::Idle;
    QString m_status;
    QString m_clientId;
    QString m_tenant = QStringLiteral("consumers");
    QString m_deviceCode;
    QString m_refreshToken;

    QString m_userCode;
    QString m_verificationUri;
    QString m_deviceCodeMessage;
    int m_pollIntervalSeconds = 5;
    QDateTime m_deviceCodeExpiresAt;
    bool m_cancelRequested = false;
    bool m_cancelEmitted = false;
};
