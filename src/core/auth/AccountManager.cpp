#include "core/auth/AccountManager.h"

#include "core/JsonUtil.h"
#include "core/Paths.h"
#include "core/auth/OfflineSession.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFile>
#include <QTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QHttpMultiPart>
#include <QHttpPart>
#include <QBuffer>

QJsonObject StoredAccount::toJson() const
{
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("type"), type},
        {QStringLiteral("name"), name},
        {QStringLiteral("uuid"), uuid},
        {QStringLiteral("refreshToken"), refreshToken},
        {QStringLiteral("minecraftAccessToken"), minecraftAccessToken},
        {QStringLiteral("minecraftExpiresAt"), minecraftExpiresAt},
        {QStringLiteral("xuid"), xuid},
        {QStringLiteral("clientId"), clientId},
        {QStringLiteral("serverUrl"), serverUrl},
        {QStringLiteral("clientToken"), clientToken},
        {QStringLiteral("textures"), textures},
        {QStringLiteral("oauthRefreshToken"), oauthRefreshToken},
        {QStringLiteral("oauthClientId"), oauthClientId},
        {QStringLiteral("oauthClientSecret"), oauthClientSecret},
        {QStringLiteral("ownsMinecraft"), ownsMinecraft},
        {QStringLiteral("lastVerified"), lastVerified},
    };
}

StoredAccount StoredAccount::fromJson(const QJsonObject &object)
{
    StoredAccount account;
    account.uuid = object.value(QStringLiteral("uuid")).toString();
    account.name = object.value(QStringLiteral("name")).toString();
    account.refreshToken = object.value(QStringLiteral("refreshToken")).toString();
    account.minecraftAccessToken = object.value(QStringLiteral("minecraftAccessToken")).toString();
    account.minecraftExpiresAt = object.value(QStringLiteral("minecraftExpiresAt")).toString();
    account.xuid = object.value(QStringLiteral("xuid")).toString();
    account.clientId = object.value(QStringLiteral("clientId")).toString();
    account.serverUrl = object.value(QStringLiteral("serverUrl")).toString();
    account.clientToken = object.value(QStringLiteral("clientToken")).toString();
    account.textures = object.value(QStringLiteral("textures")).toString();
    account.oauthRefreshToken = object.value(QStringLiteral("oauthRefreshToken")).toString();
    account.oauthClientId = object.value(QStringLiteral("oauthClientId")).toString();
    account.oauthClientSecret = object.value(QStringLiteral("oauthClientSecret")).toString();
    account.ownsMinecraft = object.value(QStringLiteral("ownsMinecraft")).toBool(false);
    account.lastVerified = object.value(QStringLiteral("lastVerified")).toString();

    const bool offline = object.value(QStringLiteral("offline")).toBool(false);
    account.type = object.value(QStringLiteral("type")).toString();
    if (account.type.isEmpty())
        account.type = offline ? QStringLiteral("offline") : QStringLiteral("microsoft");

    account.id = object.value(QStringLiteral("id")).toString();
    if (account.id.isEmpty())
        account.id = account.type == QLatin1String("offline")
            ? QStringLiteral("offline:") + account.uuid
            : account.uuid;
    return account;
}

AccountManager::AccountManager(QObject *parent)
    : QObject(parent)
    , m_auth(new MicrosoftAuth(this))
    , m_yggdrasil(new YggdrasilAuth(this))
    , m_injector(new AuthlibInjector(this))
{
    connect(m_auth, &MicrosoftAuth::statusChanged, this, [this](const QString &status) {
        setStatus(status);
    });
    connect(m_auth, &MicrosoftAuth::busyChanged, this, [this] {
        emit signingInChanged();
    });
    connect(m_auth, &MicrosoftAuth::deviceCodeReady, this,
            [this](const QString &userCode, const QString &verificationUri,
                   const QString &message, int) {
                m_userCode = userCode;
                m_verificationUri = verificationUri;
                m_deviceCodeMessage = message;
                m_awaitingDeviceCode = true;
                emit deviceCodeChanged();
            });
    connect(m_auth, &MicrosoftAuth::succeeded, this, &AccountManager::onAuthSucceeded);
    connect(m_yggdrasil, &YggdrasilAuth::succeeded, this, &AccountManager::onYggdrasilSucceeded);
    connect(m_yggdrasil, &YggdrasilAuth::failed, this, [this](const QString &error) {
        setError(error);
        setStatus(error);
        emit accountChanged();
        // A launch that waits for this session must not hang.
        if (m_purpose == Purpose::Launch) {
            m_purpose = Purpose::None;
            emit launchPreparationFailed(error);
        }
    });
    connect(m_yggdrasil, &YggdrasilAuth::statusChanged, this, [this](const QString &status) {
        setStatus(status);
    });
    connect(m_yggdrasil, &YggdrasilAuth::profilesReady, this,
            [this](const QVariantList &profiles) {
                m_yggdrasilProfiles = profiles;
                emit yggdrasilProfilesChanged();
            });
    connect(m_yggdrasil, &YggdrasilAuth::browserOpened, this, [this](const QString &url) {
        setStatus(tr("The browser was opened for the authorisation."));
    });
    connect(m_yggdrasil, &YggdrasilAuth::deviceCodeReady, this,
            [this](const QString &userCode, const QString &verificationUri,
                   const QString &completeUri, int expiresIn) {
                m_userCode = userCode;
                m_verificationUri = completeUri.isEmpty() ? verificationUri : completeUri;
                m_deviceCodeMessage = verificationUri;
                m_awaitingDeviceCode = true;
                emit deviceCodeChanged();
            });
    connect(m_injector, &AuthlibInjector::ready, this, [this](const QString &path) {
        m_injectorPath = path;
        m_injectorFinished = true;
        emit injectorProgressChanged();
        emit accountChanged();
        // Hide the progress a moment later.
        QTimer::singleShot(4000, this, [this] {
            m_injectorReceived = 0;
            m_injectorTotal = 0;
            m_injectorFinished = false;
            emit injectorProgressChanged();
        });
    });
    connect(m_injector, &AuthlibInjector::failed, this, [this](const QString &error) {
        m_injectorReceived = 0;
        m_injectorTotal = 0;
        m_injectorFinished = false;
        emit injectorProgressChanged();
    });
    connect(m_injector, &AuthlibInjector::failed, this, [this](const QString &error) {
        // The game can still be started, only the skin of the third party
        // account is missing then.
        emit accountChanged();
    });
    connect(m_injector, &AuthlibInjector::logMessage, this, [this](const QString &message) {
        setStatus(message);
    });
    connect(m_injector, &AuthlibInjector::progress, this,
            [this](qint64 received, qint64 total) {
                m_injectorReceived = received;
                m_injectorTotal = total;
                m_injectorFinished = false;
                emit injectorProgressChanged();
            });
    connect(m_auth, &MicrosoftAuth::failed, this, &AccountManager::onAuthFailed);
    connect(m_auth, &MicrosoftAuth::canceled, this, [this] {
        m_awaitingDeviceCode = false;
        m_purpose = Purpose::None;
        emit deviceCodeChanged();
        setStatus(tr("Sign-in canceled."));
    });

    load();

    // A third party account needs the authlib-injector; download it in the
    // background when it is not in the cache yet.
    const StoredAccount *account = currentAccount();
    if (account && account->isThirdParty()) {
        m_injectorPath = AuthlibInjector::cachedPath();
        m_injector->ensure(account->serverUrl);
    }
}

bool AccountManager::signedIn() const
{
    return currentAccount() != nullptr;
}

QString AccountManager::playerName() const
{
    const StoredAccount *account = currentAccount();
    return account ? account->name : QString();
}

QString AccountManager::playerUuid() const
{
    const StoredAccount *account = currentAccount();
    return account ? account->uuid : QString();
}

bool AccountManager::ownsMinecraft() const
{
    const StoredAccount *account = currentAccount();
    return account && account->ownsMinecraft;
}

bool AccountManager::offlineMode() const
{
    const StoredAccount *account = currentAccount();
    return account && account->isOffline();
}

bool AccountManager::canPlay() const
{
    const StoredAccount *account = currentAccount();
    if (!account)
        return false;
    // A local session and a third party session may start the game, a
    // Microsoft session only with a verified Java Edition entitlement.
    if (account->isOffline() || account->isThirdParty())
        return true;
    return account->ownsMinecraft;
}

QString AccountManager::accountType() const
{
    const StoredAccount *account = currentAccount();
    if (!account)
        return {};
    if (account->isOffline())
        return tr("Offline");
    if (account->isThirdParty())
        return tr("Yggdrasil");
    return tr("Microsoft");
}

bool AccountManager::thirdPartyAccount() const
{
    const StoredAccount *account = currentAccount();
    return account && account->isThirdParty();
}

int AccountManager::accountCount() const
{
    return m_accounts.size();
}

QVariantList AccountManager::accounts() const
{
    QVariantList result;
    for (const StoredAccount &account : m_accounts) {
        QVariantMap map;
        map.insert(QStringLiteral("id"), account.id);
        map.insert(QStringLiteral("name"), account.name);
        map.insert(QStringLiteral("uuid"), account.uuid);
        map.insert(QStringLiteral("type"), account.isOffline()  ? tr("Offline")
                                  : account.isThirdParty() ? tr("Yggdrasil")
                                                          : tr("Microsoft"));
        map.insert(QStringLiteral("offline"), account.isOffline());
        map.insert(QStringLiteral("thirdParty"), account.isThirdParty());
        map.insert(QStringLiteral("ownsMinecraft"), account.ownsMinecraft);
        map.insert(QStringLiteral("selected"), account.id == m_selectedId);
        map.insert(QStringLiteral("lastVerified"), account.lastVerified);
        // Accounts of different kinds can have the same name, so the list
        // shows what tells them apart.
        map.insert(QStringLiteral("uuidShort"), account.uuid.left(8));
        map.insert(QStringLiteral("server"), account.serverUrl);
        result.append(map);
    }
    return result;
}

bool AccountManager::signingIn() const
{
    return m_auth->isBusy();
}

QString AccountManager::status() const
{
    return m_status;
}

QString AccountManager::error() const
{
    return m_error;
}

bool AccountManager::awaitingDeviceCode() const
{
    return m_awaitingDeviceCode;
}

QString AccountManager::userCode() const
{
    return m_userCode;
}

QString AccountManager::verificationUri() const
{
    return m_verificationUri;
}

QString AccountManager::deviceCodeMessage() const
{
    return m_deviceCodeMessage;
}

bool AccountManager::clientIdConfigured() const
{
    return m_clientIdConfigured;
}

void AccountManager::setClientIdConfigured(bool configured)
{
    if (configured == m_clientIdConfigured)
        return;
    m_clientIdConfigured = configured;
    if (!configured && m_status.isEmpty())
        setStatus(tr("Microsoft sign-in is not configured."));
    emit clientIdConfiguredChanged();
}

QString AccountManager::refreshToken() const
{
    const StoredAccount *account = currentAccount();
    return account ? account->refreshToken : QString();
}

QString AccountManager::minecraftAccessToken() const
{
    const StoredAccount *account = currentAccount();
    return account ? account->minecraftAccessToken : QString();
}

QDateTime AccountManager::minecraftExpiresAt() const
{
    const StoredAccount *account = currentAccount();
    if (!account)
        return {};
    return QDateTime::fromString(account->minecraftExpiresAt, Qt::ISODate);
}

void AccountManager::signIn(const QString &clientId, const QString &tenant)
{
    if (m_auth->isBusy())
        return;

    setError({});
    m_purpose = Purpose::Interactive;
    m_awaitingDeviceCode = false;
    m_userCode.clear();
    m_verificationUri.clear();
    m_deviceCodeMessage.clear();
    emit deviceCodeChanged();

    if (clientId.trimmed().isEmpty()) {
        const QString message = tr("Microsoft sign-in is not configured. Add an Azure application "
                                   "client ID in Settings first.");
        setError(message);
        setStatus(message);
        m_purpose = Purpose::None;
        return;
    }

    m_auth->beginDeviceCode(clientId, tenant);
}

void AccountManager::signInOffline(const QString &name)
{
    if (m_auth->isBusy())
        return;
    if (!OfflineSession::isValidName(name)) {
        setError(tr("A player name must be 1 to 16 characters long and must not contain spaces."));
        setStatus(tr("The offline player name is not valid."));
        return;
    }

    m_auth->cancel();
    m_awaitingDeviceCode = false;
    m_userCode.clear();
    m_verificationUri.clear();
    m_deviceCodeMessage.clear();
    emit deviceCodeChanged();

    const AuthResult result = OfflineSession::makeResult(name);

    StoredAccount account;
    account.id = QStringLiteral("offline:") + result.playerUuid;
    account.type = QStringLiteral("offline");
    account.name = result.playerName;
    account.uuid = result.playerUuid;
    account.ownsMinecraft = false;
    account.lastVerified = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    upsertAccount(account, true);

    setError({});
    refreshStatus();
    emit accountChanged();
}

void AccountManager::signInYggdrasil(const QString &serverUrl, const QString &userName,
                                     const QString &password)
{
    if (m_auth->isBusy() || m_yggdrasil->isBusy())
        return;
    setError({});
    m_yggdrasil->loginWithPassword(serverUrl, userName, password);
}

void AccountManager::signInYggdrasilOauth(const QString &serverUrl, const QString &clientId)
{
    if (m_auth->isBusy() || m_yggdrasil->isBusy())
        return;
    setError({});
    // The device code flow is the one of LittleSkin; the address of another
    // server cannot be honoured here and is not silently ignored.
    const QString normalized = YggdrasilAuth::normalizeServerUrl(serverUrl);
    if (!normalized.isEmpty() && QUrl(normalized).host() != QLatin1String("littleskin.cn")
        && QUrl(normalized).host() != QLatin1String("open.littleskin.cn")) {
        setError(tr("The sign in without a password only works with LittleSkin; use the user "
                    "name and the password for %1.").arg(QUrl(normalized).host()));
        return;
    }
    m_thirdPartySignIn = true;
    m_yggdrasil->beginDeviceCode(clientId);
}

void AccountManager::signInYggdrasilOauthCode(const QString &clientId,
                                              const QString &clientSecret,
                                              const QString &redirectUri)
{
    if (m_auth->isBusy() || m_yggdrasil->isBusy())
        return;
    setError({});
    m_thirdPartySignIn = true;
    m_yggdrasilProfiles.clear();
    emit yggdrasilProfilesChanged();
    m_yggdrasil->beginAuthorizationCode(clientId, clientSecret, redirectUri);
}

void AccountManager::selectYggdrasilProfile(const QString &uuid)
{
    m_yggdrasilProfiles.clear();
    emit yggdrasilProfilesChanged();
    m_yggdrasil->selectProfile(uuid);
}

void AccountManager::onYggdrasilSucceeded(const YggdrasilSession &session)
{
    StoredAccount account;
    account.type = QStringLiteral("yggdrasil");
    account.id = QStringLiteral("yggdrasil:%1#%2").arg(session.serverUrl, session.uuid);
    account.name = session.name;
    account.uuid = session.uuid;
    account.serverUrl = session.serverUrl;
    account.minecraftAccessToken = session.accessToken;
    account.minecraftAccessToken = session.accessToken;
    account.clientToken = session.clientToken;
    account.textures = session.textures;
    account.oauthRefreshToken = session.oauthRefreshToken;
    account.oauthClientId = session.oauthClientId;
    account.oauthClientSecret = session.oauthClientSecret;
    account.minecraftExpiresAt = session.expiresAt().toUTC().toString(Qt::ISODate);
    account.ownsMinecraft = false;
    account.lastVerified = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    upsertAccount(account, true);

    qInfo().noquote() << QStringLiteral("Yggdrasil session ready for %1 (%2).")
                             .arg(session.name, session.serverUrl);

    m_thirdPartySignIn = false;
    m_awaitingDeviceCode = false;
    m_yggdrasilProfiles.clear();
    emit deviceCodeChanged();
    emit yggdrasilProfilesChanged();

    // The authlib-injector redirects the session server of the game.
    m_injector->ensure(session.serverUrl);

    const Purpose purpose = m_purpose;
    m_purpose = Purpose::None;
    setError({});
    refreshStatus();
    emit accountChanged();
    reloadTextures();

    // A session that was renewed before a launch continues with it.
    if (purpose == Purpose::Launch) {
        emit credentialsReady(storedResult());
    } else if (purpose == Purpose::Refresh) {
        setStatus(tr("Session renewed for %1.").arg(session.name));
    }
}

void AccountManager::cancelSignIn()
{
    if (m_thirdPartySignIn) {
        m_thirdPartySignIn = false;
        m_yggdrasil->cancel();
        m_awaitingDeviceCode = false;
        emit deviceCodeChanged();
    }
    if (!m_auth->isBusy())
        return;
    m_auth->cancel();
    m_awaitingDeviceCode = false;
    emit deviceCodeChanged();
}

void AccountManager::signOut()
{
    if (m_auth->isBusy())
        m_auth->cancel();

    if (m_selectedId.isEmpty()) {
        setStatus(tr("Signed out."));
        return;
    }
    removeAccount(m_selectedId);
    setError({});
    setStatus(tr("Signed out."));
}

void AccountManager::refreshAccount(const QString &clientId, const QString &tenant)
{
    if (m_auth->isBusy() || m_yggdrasil->isBusy())
        return;
    const StoredAccount *account = currentAccount();
    if (!account) {
        setError(tr("There is no stored session to renew."));
        setStatus(tr("There is no stored session to renew."));
        return;
    }
    if (account->isOffline()) {
        setError({});
        setStatus(tr("An offline session needs no renewal."));
        return;
    }
    if (account->isThirdParty()) {
        YggdrasilSession session;
        session.serverUrl = account->serverUrl;
        session.accessToken = account->minecraftAccessToken;
        session.clientToken = account->clientToken;
        session.uuid = account->uuid;
        session.name = account->name;
        session.textures = account->textures;
        session.oauthRefreshToken = account->oauthRefreshToken;
        session.oauthClientId = account->oauthClientId;
        session.oauthClientSecret = account->oauthClientSecret;
        setError({});
        m_purpose = Purpose::Refresh;
        setStatus(tr("Renewing the session of %1…").arg(account->name));
        m_yggdrasil->refresh(session);
        return;
    }
    if (account->refreshToken.isEmpty()) {
        setError(tr("There is no stored Microsoft session to renew."));
        return;
    }
    setError({});
    m_purpose = Purpose::Refresh;
    m_auth->refresh(account->clientId.isEmpty() ? clientId : account->clientId,
                    account->refreshToken, tenant);
}

void AccountManager::refreshStatus()
{
    const StoredAccount *account = currentAccount();
    if (!account) {
        setStatus(tr("Signed out."));
        return;
    }
    if (account->isOffline())
        setStatus(tr("Playing offline as %1.").arg(account->name));
    else if (account->isThirdParty())
        setStatus(tr("Signed in at %1 as %2.").arg(account->serverUrl, account->name));
    else
        setStatus(tr("Signed in as %1.").arg(account->name));
}

void AccountManager::refreshTexts()
{
    // The status text was built before the translation was loaded.
    if (signedIn())
        refreshStatus();
    emit accountChanged();
}

void AccountManager::selectAccount(const QString &id)
{
    if (indexOfAccount(id) < 0)
        return;
    setSelected(id);
    refreshStatus();
    emit accountChanged();

    // A third party account needs the authlib-injector for the skin.
    const StoredAccount *account = currentAccount();
    if (account && account->isThirdParty())
        m_injector->ensure(account->serverUrl);
}

bool AccountManager::removeAccount(const QString &id)
{
    const int index = indexOfAccount(id);
    if (index < 0)
        return false;

    m_accounts.remove(index);
    if (m_selectedId == id) {
        m_selectedId = m_accounts.isEmpty() ? QString() : m_accounts.first().id;
    }

    QString saveError;
    if (!save(&saveError))
        setError(saveError);
    refreshStatus();
    emit accountChanged();
    return true;
}

QString AccountManager::launchValidationError() const
{
    const StoredAccount *account = currentAccount();
    if (!account)
        return tr("Sign in before launching Minecraft.");
    if (account->isOffline())
        return {};
    if (account->isThirdParty()) {
        if (account->serverUrl.trimmed().isEmpty())
            return tr("The third party account has no authentication server.");
        if (account->minecraftAccessToken.isEmpty()
            && account->oauthRefreshToken.isEmpty()
            && account->refreshToken.isEmpty())
            return tr("The third party session has expired. Sign in again.");
        return {};
    }
    if (!account->ownsMinecraft)
        return tr("Minecraft: Java Edition ownership has not been verified for this account.");
    if (account->refreshToken.isEmpty() && account->minecraftAccessToken.isEmpty())
        return tr("The stored Microsoft session is empty. Sign in again.");
    return {};
}

void AccountManager::prepareLaunch(const QString &clientId, const QString &tenant)
{
    if (m_auth->isBusy()) {
        emit launchPreparationFailed(tr("Another authentication operation is already running."));
        return;
    }
    const StoredAccount *account = currentAccount();
    if (!account) {
        emit launchPreparationFailed(tr("Sign in before launching the game."));
        return;
    }
    if (account->isOffline()) {
        // A local session needs no token and no ownership check.
        emit credentialsReady(storedResult());
        return;
    }
    if (account->isThirdParty()) {
        // A third party session is renewed with the Yggdrasil API. A sign in
        // that is still running swallows the request without an answer; the
        // launch has to fail visibly instead of waiting forever.
        if (m_yggdrasil->isBusy()) {
            emit launchPreparationFailed(
                tr("Another authentication operation is already running."));
            return;
        }
        YggdrasilSession session;
        session.serverUrl = account->serverUrl;
        session.accessToken = account->minecraftAccessToken;
        session.clientToken = account->clientToken;
        session.uuid = account->uuid;
        session.name = account->name;
        session.textures = account->textures;
        session.oauthRefreshToken = account->oauthRefreshToken;
        session.oauthClientId = account->oauthClientId;
        session.oauthClientSecret = account->oauthClientSecret;
        m_purpose = Purpose::Launch;
        m_yggdrasil->refresh(session);
        return;
    }
    if (!account->ownsMinecraft) {
        emit launchPreparationFailed(tr("This account's Minecraft: Java Edition ownership could not "
                                        "be verified."));
        return;
    }

    const QDateTime expiresAt = minecraftExpiresAt();
    if (!minecraftAccessToken().isEmpty()
        && expiresAt.isValid()
        && expiresAt > QDateTime::currentDateTime().addSecs(120)) {
        emit credentialsReady(storedResult());
        return;
    }

    setError({});
    m_purpose = Purpose::Launch;
    m_status = tr("Renewing the Minecraft session…");
    emit statusChanged();
    m_auth->refresh(account->clientId.isEmpty() ? clientId : account->clientId,
                    account->refreshToken, tenant);
}

void AccountManager::onAuthSucceeded(const AuthResult &result)
{
    m_awaitingDeviceCode = false;
    m_userCode.clear();
    m_verificationUri.clear();
    m_deviceCodeMessage.clear();
    emit deviceCodeChanged();

    const Purpose purpose = m_purpose;
    m_purpose = Purpose::None;
    applyResult(result);

    // The terminal INFO line: the session content itself never lands here.
    qInfo().noquote() << QStringLiteral("Microsoft session ready for %1.")
                             .arg(result.playerName);

    if (purpose == Purpose::Launch) {
        emit credentialsReady(result);
    } else if (purpose == Purpose::Interactive) {
        setStatus(tr("Signed in as %1.").arg(result.playerName));
    } else {
        setStatus(tr("Session renewed for %1.").arg(result.playerName));
    }
}

void AccountManager::onAuthFailed(const QString &error)
{
    m_awaitingDeviceCode = false;
    m_userCode.clear();
    m_verificationUri.clear();
    m_deviceCodeMessage.clear();
    emit deviceCodeChanged();

    const Purpose purpose = m_purpose;
    m_purpose = Purpose::None;
    setError(error);
    setStatus(error);

    qWarning().noquote() << QStringLiteral("Sign-in failed: %1").arg(error);

    if (purpose == Purpose::Launch)
        emit launchPreparationFailed(error);
}

void AccountManager::applyResult(const AuthResult &result)
{
    StoredAccount account;
    account.id = result.playerUuid;
    account.type = QStringLiteral("microsoft");
    account.name = result.playerName;
    account.uuid = result.playerUuid;
    account.refreshToken = result.refreshToken;
    account.minecraftAccessToken = result.minecraftAccessToken;
    account.minecraftExpiresAt = result.minecraftExpiresAt.toUTC().toString(Qt::ISODate);
    account.xuid = result.xuid;
    account.clientId = result.clientId;
    account.ownsMinecraft = result.ownsMinecraft;
    account.lastVerified = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    upsertAccount(account, true);
    reloadTextures();
}

AuthResult AccountManager::storedResult() const
{
    AuthResult result;
    const StoredAccount *account = currentAccount();
    if (!account)
        return result;

    if (account->isOffline()) {
        result.offline = true;
        result.playerName = account->name;
        result.playerUuid = account->uuid;
        result.minecraftAccessToken = QStringLiteral("0");
        result.ownsMinecraft = false;
        return result;
    }

    if (account->isThirdParty()) {
        result.thirdParty = true;
        result.playerName = account->name;
        result.playerUuid = account->uuid;
        result.minecraftAccessToken = account->minecraftAccessToken;
        result.serverUrl = account->serverUrl;
        result.injectorPath = m_injectorPath.isEmpty() ? AuthlibInjector::cachedPath()
                                                       : m_injectorPath;
        result.userProperties = YggdrasilSession{}.userProperties();
        if (!account->textures.isEmpty()) {
            QJsonObject properties;
            properties.insert(QStringLiteral("textures"), account->textures);
            result.userProperties =
                QString::fromUtf8(QJsonDocument(properties).toJson(QJsonDocument::Compact));
        }
        return result;
    }

    result.refreshToken = account->refreshToken;
    result.minecraftAccessToken = account->minecraftAccessToken;
    result.minecraftExpiresAt = QDateTime::fromString(account->minecraftExpiresAt, Qt::ISODate);
    result.playerName = account->name;
    result.playerUuid = account->uuid;
    result.xuid = account->xuid;
    result.clientId = account->clientId;
    result.ownsMinecraft = account->ownsMinecraft;
    return result;
}

const StoredAccount *AccountManager::currentAccount() const
{
    if (m_selectedId.isEmpty())
        return nullptr;
    const int index = indexOfAccount(m_selectedId);
    return index < 0 ? nullptr : &m_accounts.at(index);
}

StoredAccount *AccountManager::currentAccount()
{
    return const_cast<StoredAccount *>(
        static_cast<const AccountManager *>(this)->currentAccount());
}

int AccountManager::indexOfAccount(const QString &id) const
{
    for (int i = 0; i < m_accounts.size(); ++i) {
        if (m_accounts.at(i).id == id)
            return i;
    }
    return -1;
}

void AccountManager::upsertAccount(const StoredAccount &account, bool select)
{
    const int index = indexOfAccount(account.id);
    if (index >= 0)
        m_accounts[index] = account;
    else
        m_accounts.append(account);

    if (select)
        m_selectedId = account.id;

    QString saveError;
    if (!save(&saveError))
        setError(saveError);
    emit accountChanged();
}

void AccountManager::setSelected(const QString &id)
{
    if (m_selectedId == id)
        return;
    m_selectedId = id;
    refreshStatus();
    emit accountChanged();
}

QString AccountManager::storePath() const
{
    return QDir(Paths::configDir()).filePath(QStringLiteral("accounts.json"));
}

void AccountManager::load()
{
    QJsonObject root;
    QString readError;
    if (!JsonUtil::readObject(storePath(), &root, &readError))
        return;

    QJsonArray entries;
    const int formatVersion = root.value(QStringLiteral("formatVersion")).toInt(1);
    const bool legacyFormat = formatVersion < 2;
    if (formatVersion >= 2) {
        entries = root.value(QStringLiteral("accounts")).toArray();
        m_selectedId = root.value(QStringLiteral("selectedId")).toString();
    } else {
        // Version 1 stored a single account.
        const QJsonObject account = root.value(QStringLiteral("account")).toObject();
        if (!account.isEmpty())
            entries.append(account);
    }

    for (const QJsonValue &value : entries) {
        const QJsonObject object = value.toObject();
        StoredAccount account = StoredAccount::fromJson(object);
        if (!account.isValid())
            continue;
        // A Microsoft account needs a refresh token, a third party account
        // its Minecraft token; a local session needs nothing.
        if (account.type == QLatin1String("microsoft") && account.refreshToken.isEmpty())
            continue;
        if (account.type == QLatin1String("yggdrasil")
            && account.minecraftAccessToken.isEmpty()) {
            continue;
        }
        m_accounts.append(account);
    }

    if (m_selectedId.isEmpty() || indexOfAccount(m_selectedId) < 0) {
        m_selectedId = m_accounts.isEmpty() ? QString() : m_accounts.first().id;
    }

    if (signedIn())
        refreshStatus();

    // Migrate the old single account store to the new format.
    if (legacyFormat && !m_accounts.isEmpty()) {
        QString writeError;
        if (!save(&writeError))
            setError(writeError);
    }
}

bool AccountManager::save(QString *error)
{
    QJsonArray entries;
    for (const StoredAccount &account : m_accounts)
        entries.append(account.toJson());

    QJsonObject root;
    root.insert(QStringLiteral("formatVersion"), 2);
    root.insert(QStringLiteral("selectedId"), m_selectedId);
    root.insert(QStringLiteral("accounts"), entries);

    QDir().mkpath(Paths::configDir());
    return JsonUtil::writeObject(storePath(), root, error, true);
}

void AccountManager::setError(const QString &error)
{
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}

void AccountManager::setStatus(const QString &status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}


QString AccountManager::avatarUrl() const
{
    const StoredAccount *account = currentAccount();
    if (!account || account->isOffline() || account->uuid.isEmpty())
        return {};
    QString id = account->uuid;
    id.remove(QLatin1Char('-'));
    return QStringLiteral("https://crafatar.com/avatars/%1?overlay=1&size=128").arg(id);
}

QString AccountManager::skinUrl() const
{
    if (!m_texturesSkin.isEmpty())
        return m_texturesSkin;
    const StoredAccount *account = currentAccount();
    if (!account || account->isOffline())
        return {};
    if (!account->isThirdParty())
        return QStringLiteral("https://crafatar.com/skins/%1").arg(account->uuid);
    return {};
}

QString AccountManager::capeUrl() const
{
    if (!m_texturesCape.isEmpty())
        return m_texturesCape;
    const StoredAccount *account = currentAccount();
    if (account && !account->isOffline() && !account->isThirdParty())
        return QStringLiteral("https://crafatar.com/capes/%1").arg(account->uuid);
    return {};
}

void AccountManager::parseTextures(const QString &base64)
{
    m_texturesSkin.clear();
    m_texturesCape.clear();
    m_slimSkin = false;
    if (base64.isEmpty())
        return;
    const QByteArray data = QByteArray::fromBase64(base64.toLatin1());
    const QJsonObject root = QJsonDocument::fromJson(data).object();
    const QJsonObject textures = root.value(QStringLiteral("textures")).toObject();
    const QJsonObject skin = textures.value(QStringLiteral("SKIN")).toObject();
    if (!skin.isEmpty()) {
        m_texturesSkin = skin.value(QStringLiteral("url")).toString();
        const QJsonObject metadata = skin.value(QStringLiteral("metadata")).toObject();
        m_slimSkin = metadata.value(QStringLiteral("model")).toString() == QLatin1String("slim");
    }
    const QJsonObject cape = textures.value(QStringLiteral("CAPE")).toObject();
    m_texturesCape = cape.value(QStringLiteral("url")).toString();
}

void AccountManager::setActionStatus(const QString &status, const QString &error)
{
    if (m_actionStatus == status && m_actionError == error)
        return;
    m_actionStatus = status;
    m_actionError = error;
    emit actionStatusChanged();
}

void AccountManager::reloadTextures()
{
    const StoredAccount *account = currentAccount();
    m_texturesSkin.clear();
    m_texturesCape.clear();
    m_slimSkin = false;
    m_texturesAccountId = account ? account->id : QString();
    if (!account) {
        emit accountChanged();
        return;
    }
    if (account->isThirdParty()) {
        parseTextures(account->textures);
        emit accountChanged();
        return;
    }
    if (account->isOffline()) {
        emit accountChanged();
        return;
    }
    const QString uuid = account->uuid;
    emit accountChanged();
    if (uuid.isEmpty())
        return;
    QNetworkRequest request(QUrl(QStringLiteral("https://sessionserver.mojang.com/session/minecraft/profile/")
                                 + uuid));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply *reply = m_skinNetwork.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, uuid] {
        const QByteArray body = reply->readAll();
        reply->deleteLater();
        const StoredAccount *current = currentAccount();
        if (!current || current->uuid != uuid)
            return;
        if (reply->error() != QNetworkReply::NoError)
            return;
        const QJsonObject profile = QJsonDocument::fromJson(body).object();
        const QJsonArray properties = profile.value(QStringLiteral("properties")).toArray();
        for (const QJsonValue &value : properties) {
            const QJsonObject property = value.toObject();
            if (property.value(QStringLiteral("name")).toString() == QLatin1String("textures")) {
                parseTextures(property.value(QStringLiteral("value")).toString());
                break;
            }
        }
        emit accountChanged();
    });
}

void AccountManager::finishSkinAction(QNetworkReply *reply, const QString &successMessage)
{
    connect(reply, &QNetworkReply::finished, this, [this, reply, successMessage] {
        const QByteArray body = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError error = reply->error();
        const QString errorText = reply->errorString();
        reply->deleteLater();
        if (m_skinReply == reply)
            m_skinReply = nullptr;
        if (error != QNetworkReply::NoError || status >= 400) {
            QString detail = errorText;
            const QJsonObject object = QJsonDocument::fromJson(body).object();
            if (object.contains(QStringLiteral("errorMessage")))
                detail = object.value(QStringLiteral("errorMessage")).toString();
            else if (object.contains(QStringLiteral("error")))
                detail = object.value(QStringLiteral("error")).toString();
            setActionStatus({}, detail.isEmpty() ? tr("The request was rejected (HTTP %1).").arg(status)
                                                 : detail);
            emit actionStatusChanged();
            return;
        }
        setActionStatus(successMessage);
        reloadTextures();
    });
}

void AccountManager::uploadSkin(const QUrl &file, bool slim)
{
    if (m_skinReply)
        return;
    const StoredAccount *account = currentAccount();
    if (!account || account->isOffline() || account->isThirdParty()) {
        setActionStatus({}, tr("Skins can only be uploaded for a Microsoft account."));
        return;
    }
    if (account->minecraftAccessToken.isEmpty()) {
        setActionStatus({}, tr("There is no valid Minecraft session to upload a skin."));
        return;
    }
    QFile *input = new QFile(file.toLocalFile());
    if (!input->exists() || !input->open(QIODevice::ReadOnly)) {
        delete input;
        setActionStatus({}, tr("The selected skin file cannot be read."));
        return;
    }
    auto *multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart variantPart;
    variantPart.setHeader(QNetworkRequest::ContentDispositionHeader,
                          QStringLiteral("form-data; name=\"variant\""));
    variantPart.setBody(slim ? QByteArrayLiteral("slim") : QByteArrayLiteral("classic"));
    multi->append(variantPart);
    QHttpPart filePart;
    filePart.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("image/png"));
    filePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                       QStringLiteral("form-data; name=\"file\"; filename=\"skin.png\""));
    input->setParent(multi);
    filePart.setBodyDevice(input);
    multi->append(filePart);

    QNetworkRequest request(QUrl(QStringLiteral("https://api.minecraftservices.com/minecraft/profile/skins")));
    request.setRawHeader("Authorization", QByteArrayLiteral("Bearer ")
                                              + account->minecraftAccessToken.toUtf8());
    setActionStatus(tr("Uploading the skin…"));
    m_skinReply = m_skinNetwork.put(request, multi);
    multi->setParent(m_skinReply);
    finishSkinAction(m_skinReply, tr("The skin was uploaded."));
}

void AccountManager::uploadCape(const QUrl &file)
{
    if (m_skinReply)
        return;
    const StoredAccount *account = currentAccount();
    if (!account || account->isOffline() || account->isThirdParty()) {
        setActionStatus({}, tr("Capes can only be managed for a Microsoft account."));
        return;
    }
    QFile *input = new QFile(file.toLocalFile());
    if (!input->exists() || !input->open(QIODevice::ReadOnly)) {
        delete input;
        setActionStatus({}, tr("The selected cape file cannot be read."));
        return;
    }
    auto *multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    QHttpPart filePart;
    filePart.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("image/png"));
    filePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                       QStringLiteral("form-data; name=\"file\"; filename=\"cape.png\""));
    input->setParent(multi);
    filePart.setBodyDevice(input);
    multi->append(filePart);
    QNetworkRequest request(QUrl(QStringLiteral("https://api.minecraftservices.com/minecraft/profile/capes")));
    request.setRawHeader("Authorization", QByteArrayLiteral("Bearer ")
                                              + account->minecraftAccessToken.toUtf8());
    setActionStatus(tr("Uploading the cape…"));
    m_skinReply = m_skinNetwork.put(request, multi);
    multi->setParent(m_skinReply);
    finishSkinAction(m_skinReply, tr("The cape was uploaded."));
}

void AccountManager::clearCape()
{
    if (m_skinReply)
        return;
    const StoredAccount *account = currentAccount();
    if (!account || account->isOffline() || account->isThirdParty()) {
        setActionStatus({}, tr("Capes can only be managed for a Microsoft account."));
        return;
    }
    QNetworkRequest request(QUrl(QStringLiteral("https://api.minecraftservices.com/minecraft/profile/capes/active")));
    request.setRawHeader("Authorization", QByteArrayLiteral("Bearer ")
                                              + account->minecraftAccessToken.toUtf8());
    setActionStatus(tr("Removing the cape…"));
    m_skinReply = m_skinNetwork.deleteResource(request);
    finishSkinAction(m_skinReply, tr("The cape was removed."));
}

void AccountManager::reloginThirdParty(const QString &clientId)
{
    const StoredAccount *account = currentAccount();
    if (!account || !account->isThirdParty()) {
        setError(tr("The selected account is not a third party account."));
        return;
    }
    const QString server = account->serverUrl;
    const QString configured = !clientId.isEmpty() ? clientId
                                                   : account->oauthClientId;
    if (!configured.isEmpty()) {
        signInYggdrasilOauth(server, configured);
    } else {
        setError(tr("No OAuth client ID is configured for this third party server."));
        setStatus(tr("No OAuth client ID is configured for this third party server."));
    }
}
