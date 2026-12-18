#pragma once

#include "core/auth/MicrosoftAuth.h"
#include "core/auth/YggdrasilAuth.h"
#include "core/mods/AuthlibInjector.h"

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVariantList>

// A stored account. Microsoft accounts carry a refresh token, offline
// accounts only carry a name and the derived offline UUID.
struct StoredAccount
{
    QString id;
    QString type;        // "microsoft", "offline" or "yggdrasil"
    QString name;
    QString uuid;
    QString refreshToken;
    QString minecraftAccessToken;
    QString minecraftExpiresAt;
    QString xuid;
    QString clientId;
    // The Yggdrasil server of a third party account.
    QString serverUrl;
    QString clientToken;
    QString textures;
    // The OAuth refresh token of the authorisation code flow and the client
    // credentials that belong to it; without them a stored session cannot be
    // renewed after a restart of the launcher.
    QString oauthRefreshToken;
    QString oauthClientId;
    QString oauthClientSecret;
    bool ownsMinecraft = false;
    QString lastVerified;

    bool isOffline() const { return type == QLatin1String("offline"); }
    bool isThirdParty() const { return type == QLatin1String("yggdrasil"); }
    bool isValid() const { return !id.isEmpty() && !name.isEmpty() && !uuid.isEmpty(); }

    QJsonObject toJson() const;
    static StoredAccount fromJson(const QJsonObject &object);
};

class AccountManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool signedIn READ signedIn NOTIFY accountChanged)
    Q_PROPERTY(QString playerName READ playerName NOTIFY accountChanged)
    Q_PROPERTY(QString playerUuid READ playerUuid NOTIFY accountChanged)
    Q_PROPERTY(bool ownsMinecraft READ ownsMinecraft NOTIFY accountChanged)
    Q_PROPERTY(bool offlineMode READ offlineMode NOTIFY accountChanged)
    Q_PROPERTY(bool canPlay READ canPlay NOTIFY accountChanged)
    Q_PROPERTY(QString accountType READ accountType NOTIFY accountChanged)
    Q_PROPERTY(QVariantList accounts READ accounts NOTIFY accountChanged)
    Q_PROPERTY(int accountCount READ accountCount NOTIFY accountChanged)
    Q_PROPERTY(bool signingIn READ signingIn NOTIFY signingInChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool awaitingDeviceCode READ awaitingDeviceCode NOTIFY deviceCodeChanged)
    Q_PROPERTY(QString userCode READ userCode NOTIFY deviceCodeChanged)
    Q_PROPERTY(QString verificationUri READ verificationUri NOTIFY deviceCodeChanged)
    Q_PROPERTY(QString deviceCodeMessage READ deviceCodeMessage NOTIFY deviceCodeChanged)
    Q_PROPERTY(bool clientIdConfigured READ clientIdConfigured WRITE setClientIdConfigured
                   NOTIFY clientIdConfiguredChanged)
    Q_PROPERTY(bool thirdPartySignIn READ thirdPartySignIn NOTIFY deviceCodeChanged)
    Q_PROPERTY(QVariantList yggdrasilProfiles READ yggdrasilProfiles
                   NOTIFY yggdrasilProfilesChanged)
    Q_PROPERTY(bool injectorDownloading READ injectorDownloading
                   NOTIFY injectorProgressChanged)
    Q_PROPERTY(bool injectorVisible READ injectorVisible NOTIFY injectorProgressChanged)
    Q_PROPERTY(double injectorProgress READ injectorProgress
                   NOTIFY injectorProgressChanged)
    Q_PROPERTY(qint64 injectorBytesReceived READ injectorBytesReceived
                   NOTIFY injectorProgressChanged)
    Q_PROPERTY(qint64 injectorBytesTotal READ injectorBytesTotal
                   NOTIFY injectorProgressChanged)
    Q_PROPERTY(QString avatarUrl READ avatarUrl NOTIFY accountChanged)
    Q_PROPERTY(QString skinUrl READ skinUrl NOTIFY accountChanged)
    Q_PROPERTY(QString capeUrl READ capeUrl NOTIFY accountChanged)
    Q_PROPERTY(bool slimSkin READ slimSkin NOTIFY accountChanged)
    Q_PROPERTY(bool skinActionRunning READ skinActionRunning NOTIFY actionStatusChanged)
    Q_PROPERTY(QString actionStatus READ actionStatus NOTIFY actionStatusChanged)
    Q_PROPERTY(QString actionError READ actionError NOTIFY actionStatusChanged)

public:
    explicit AccountManager(QObject *parent = nullptr);

    bool signedIn() const;
    QString playerName() const;
    QString playerUuid() const;
    bool ownsMinecraft() const;
    bool offlineMode() const;
    bool canPlay() const;
    QString accountType() const;
    bool thirdPartyAccount() const;
    QVariantList accounts() const;
    int accountCount() const;
    bool signingIn() const;
    QString status() const;
    QString error() const;
    bool awaitingDeviceCode() const;
    QString userCode() const;
    QString verificationUri() const;
    QString deviceCodeMessage() const;
    bool clientIdConfigured() const;
    void setClientIdConfigured(bool configured);
    // True while a third party (Yggdrasil) sign in is running.
    bool thirdPartySignIn() const { return m_thirdPartySignIn; }
    // The characters of a third party account that the user has to choose from.
    QVariantList yggdrasilProfiles() const { return m_yggdrasilProfiles; }
    // The download of the authlib-injector.
    bool injectorDownloading() const { return m_injectorTotal > 0 && m_injectorReceived < m_injectorTotal; }
    // The card stays visible a moment after the download.
    bool injectorVisible() const { return m_injectorTotal > 0; }
    double injectorProgress() const
    {
        return m_injectorTotal > 0 ? double(m_injectorReceived) / double(m_injectorTotal) : 0.0;
    }
    qint64 injectorBytesReceived() const { return m_injectorReceived; }
    qint64 injectorBytesTotal() const { return m_injectorTotal; }
    QString avatarUrl() const;
    QString skinUrl() const;
    QString capeUrl() const;
    bool slimSkin() const { return m_slimSkin; }
    bool skinActionRunning() const { return m_skinReply != nullptr; }
    QString actionStatus() const { return m_actionStatus; }
    QString actionError() const { return m_actionError; }

    Q_INVOKABLE void signIn(const QString &clientId, const QString &tenant = QString());
    Q_INVOKABLE void signInOffline(const QString &name);
    Q_INVOKABLE void signInYggdrasil(const QString &serverUrl, const QString &userName,
                                     const QString &password);
    Q_INVOKABLE void signInYggdrasilOauth(const QString &serverUrl, const QString &clientId);
    Q_INVOKABLE void signInYggdrasilOauthCode(const QString &clientId,
                                              const QString &clientSecret,
                                              const QString &redirectUri);
    Q_INVOKABLE void selectYggdrasilProfile(const QString &uuid);
    Q_INVOKABLE void cancelSignIn();
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void refreshAccount(const QString &clientId, const QString &tenant = QString());
    Q_INVOKABLE void selectAccount(const QString &id);
    // Rebuilds the texts after the language changed.
    void refreshTexts();
    // Updates the status text for the account that is selected now.
    void refreshStatus();
    Q_INVOKABLE bool removeAccount(const QString &id);
    // Skin/cape preview and management of the selected account.
    Q_INVOKABLE void reloadTextures();
    Q_INVOKABLE void uploadSkin(const QUrl &file, bool slim);
    Q_INVOKABLE void uploadCape(const QUrl &file);
    Q_INVOKABLE void clearCape();
    // Validates the selected account and its stored credentials before a
    // launch starts. Returns an empty string when the account can be used.
    QString launchValidationError() const;
    // Starts a fresh third-party sign in for the selected account.
    Q_INVOKABLE void reloginThirdParty(const QString &clientId = QString());

    // Used by AppController before launching. Tokens are never exposed to the UI.
    void prepareLaunch(const QString &clientId, const QString &tenant = QString());

    // The session of the account that is selected now.
    AuthResult storedResult() const;

    QString refreshToken() const;
    QString minecraftAccessToken() const;
    QDateTime minecraftExpiresAt() const;

signals:
    void accountChanged();
    void signingInChanged();
    void statusChanged();
    void errorChanged();
    void deviceCodeChanged();
    void yggdrasilProfilesChanged();
    void injectorProgressChanged();
    void clientIdConfiguredChanged();
    void actionStatusChanged();
    void credentialsReady(const AuthResult &result);
    void launchPreparationFailed(const QString &error);

private:
    enum class Purpose { None, Interactive, Refresh, Launch };

    QString storePath() const;
    void load();
    bool save(QString *error = nullptr);
    void applyResult(const AuthResult &result);
    void onAuthSucceeded(const AuthResult &result);
    void onAuthFailed(const QString &error);
    void onYggdrasilSucceeded(const YggdrasilSession &session);
    void setError(const QString &error);
    void setStatus(const QString &status);
    void parseTextures(const QString &base64);
    void setActionStatus(const QString &status, const QString &error = QString());
    void finishSkinAction(QNetworkReply *reply, const QString &successMessage);

    const StoredAccount *currentAccount() const;
    StoredAccount *currentAccount();
    int indexOfAccount(const QString &id) const;
    void upsertAccount(const StoredAccount &account, bool select);
    void setSelected(const QString &id);

    MicrosoftAuth *m_auth = nullptr;
    YggdrasilAuth *m_yggdrasil = nullptr;
    AuthlibInjector *m_injector = nullptr;
    QString m_injectorPath;
    qint64 m_injectorReceived = 0;
    qint64 m_injectorTotal = 0;
    bool m_injectorFinished = false;
    Purpose m_purpose = Purpose::None;
    QVector<StoredAccount> m_accounts;
    QString m_selectedId;
    QString m_status;
    QString m_error;
    bool m_awaitingDeviceCode = false;
    bool m_thirdPartySignIn = false;
    QVariantList m_yggdrasilProfiles;
    bool m_clientIdConfigured = false;
    QString m_userCode;
    QString m_verificationUri;
    QString m_deviceCodeMessage;
    QNetworkAccessManager m_skinNetwork;
    QNetworkReply *m_skinReply = nullptr;
    QString m_texturesSkin;
    QString m_texturesCape;
    QString m_texturesAccountId;
    bool m_slimSkin = false;
    QString m_actionStatus;
    QString m_actionError;
};
