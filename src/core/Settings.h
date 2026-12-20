#pragma once

#include <QObject>
#include <QVariantList>
#include <QSettings>
#include <QString>

class Settings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int memoryMb READ memoryMb WRITE setMemoryMb NOTIFY memoryMbChanged)
    Q_PROPERTY(QString javaPath READ javaPath WRITE setJavaPath NOTIFY javaPathChanged)
    Q_PROPERTY(QString clientId READ clientId WRITE setClientId NOTIFY clientIdChanged)
    Q_PROPERTY(QString effectiveClientId READ effectiveClientId NOTIFY effectiveClientIdChanged)
    Q_PROPERTY(bool clientIdFromEnvironment READ clientIdFromEnvironment NOTIFY effectiveClientIdChanged)
    Q_PROPERTY(bool showSnapshots READ showSnapshots WRITE setShowSnapshots NOTIFY showSnapshotsChanged)
    Q_PROPERTY(QString lastInstanceId READ lastInstanceId WRITE setLastInstanceId NOTIFY lastInstanceIdChanged)
    Q_PROPERTY(QString lastPage READ lastPage WRITE setLastPage NOTIFY lastPageChanged)
    Q_PROPERTY(QString uiLanguage READ uiLanguage WRITE setUiLanguage NOTIFY uiLanguageChanged)
    Q_PROPERTY(QString thirdPartyClientId READ thirdPartyClientId WRITE setThirdPartyClientId
                   NOTIFY thirdPartyClientIdChanged)
    Q_PROPERTY(QString thirdPartyClientSecret READ thirdPartyClientSecret
                   WRITE setThirdPartyClientSecret NOTIFY thirdPartyClientSecretChanged)
    Q_PROPERTY(QString thirdPartyRedirectUri READ thirdPartyRedirectUri
                   WRITE setThirdPartyRedirectUri NOTIFY thirdPartyRedirectUriChanged)
    Q_PROPERTY(QString proxyUrl READ proxyUrl WRITE setProxyUrl NOTIFY proxyUrlChanged)
    Q_PROPERTY(QString customJvmArgs READ customJvmArgs WRITE setCustomJvmArgs
                   NOTIFY customJvmArgsChanged)
    Q_PROPERTY(QString customGameArgs READ customGameArgs WRITE setCustomGameArgs
                   NOTIFY customGameArgsChanged)
    Q_PROPERTY(int downloadConcurrency READ downloadConcurrency WRITE setDownloadConcurrency
                   NOTIFY downloadConcurrencyChanged)
    Q_PROPERTY(bool minimizeToTray READ minimizeToTray WRITE setMinimizeToTray
                   NOTIFY desktopSettingsChanged)
    Q_PROPERTY(bool notificationsEnabled READ notificationsEnabled WRITE setNotificationsEnabled
                   NOTIFY desktopSettingsChanged)
    Q_PROPERTY(bool taskbarProgress READ taskbarProgress WRITE setTaskbarProgress
                   NOTIFY desktopSettingsChanged)
    Q_PROPERTY(bool gameWindowOptimizations READ gameWindowOptimizations
                   WRITE setGameWindowOptimizations NOTIFY desktopSettingsChanged)
    Q_PROPERTY(bool scheduledModUpdates READ scheduledModUpdates WRITE setScheduledModUpdates
                   NOTIFY updateSettingsChanged)
    Q_PROPERTY(int modUpdateIntervalHours READ modUpdateIntervalHours
                   WRITE setModUpdateIntervalHours NOTIFY updateSettingsChanged)
    Q_PROPERTY(QStringList favoriteServers READ favoriteServers NOTIFY favoriteServersChanged)
    // Named multiplayer servers of the server manager: rows of {name, address}.
    Q_PROPERTY(QVariantList servers READ servers NOTIFY serversChanged)
    Q_PROPERTY(QString dataDir READ dataDir CONSTANT)
    Q_PROPERTY(QString configDir READ configDir CONSTANT)

public:
    explicit Settings(QObject *parent = nullptr);

    int memoryMb() const;
    void setMemoryMb(int value);

    // The memory that could currently be handed out (Linux MemAvailable,
    // Windows GlobalMemoryStatusEx), 0 when it cannot be determined.
    static qint64 availableRamBytes();
    // The automatic heap size derived from the currently available memory:
    // three quarters of it, clamped to 1024..8192 MB. Falls back to 4096
    // when the amount is unknown. Recomputed on every read, so the value
    // follows the machine state at launch time (PCL/HMCL style).
    static int autoMemoryMb(qint64 availableBytes);
    // Shrinks a configured heap size to what is currently available (with
    // a reserve for the system and the non-heap parts of the JVM), never
    // above the configured value and never below 1024 MB. Unknown
    // availability leaves the configured value untouched.
    static int clampMemoryToAvailable(int configuredMb, qint64 availableBytes);

    QString javaPath() const;
    void setJavaPath(const QString &path);

    QString clientId() const;
    void setClientId(const QString &id);

    QString effectiveClientId() const;
    bool clientIdFromEnvironment() const;

    QString tenant() const;
    void setTenant(const QString &tenant);

    bool showSnapshots() const;
    void setShowSnapshots(bool value);

    QString lastInstanceId() const;
    void setLastInstanceId(const QString &id);

    QString lastPage() const;
    void setLastPage(const QString &page);

    // "auto" follows the system locale, otherwise a language name such as
    // "zh_CN" or "en".
    QString uiLanguage() const;
    void setUiLanguage(const QString &language);

    // The OAuth application of a third party (Yggdrasil) server.
    QString thirdPartyClientId() const;
    void setThirdPartyClientId(const QString &value);
    QString thirdPartyClientSecret() const;
    void setThirdPartyClientSecret(const QString &value);
    QString thirdPartyRedirectUri() const;
    void setThirdPartyRedirectUri(const QString &value);

    // The proxy for every download, empty when there is none.
    QString proxyUrl() const;
    void setProxyUrl(const QString &url);

    // Extra launch arguments (global defaults; an instance can override them).
    QString customJvmArgs() const;
    void setCustomJvmArgs(const QString &value);
    QString customGameArgs() const;
    void setCustomGameArgs(const QString &value);

    // 1..16 parallel file downloads.
    int downloadConcurrency() const;
    void setDownloadConcurrency(int value);

    // Desktop integration.
    bool minimizeToTray() const;
    void setMinimizeToTray(bool value);
    bool notificationsEnabled() const;
    void setNotificationsEnabled(bool value);
    bool taskbarProgress() const;
    void setTaskbarProgress(bool value);
    bool gameWindowOptimizations() const;
    void setGameWindowOptimizations(bool value);

    // Scheduled mod update checks.
    bool scheduledModUpdates() const;
    void setScheduledModUpdates(bool value);
    int modUpdateIntervalHours() const;
    void setModUpdateIntervalHours(int value);
    qint64 lastModUpdateCheck() const;
    void setLastModUpdateCheck(qint64 msecsSinceEpoch);

    // Favourite multiplayer servers shown in the Quick Play / launch UI.
    QStringList favoriteServers() const;
    void setFavoriteServers(const QStringList &servers);
    bool addFavoriteServer(const QString &server);
    bool removeFavoriteServer(const QString &server);

    // Server list manager: named entries with address.
    QVariantList servers() const;
    bool addServer(const QString &name, const QString &address);
    bool updateServer(int index, const QString &name, const QString &address);
    bool removeServer(int index);

    QString dataDir() const;
    QString configDir() const;

signals:
    void memoryMbChanged();
    void javaPathChanged();
    void clientIdChanged();
    void effectiveClientIdChanged();
    void showSnapshotsChanged();
    void lastInstanceIdChanged();
    void lastPageChanged();
    void uiLanguageChanged();
    void proxyUrlChanged();
    void customJvmArgsChanged();
    void customGameArgsChanged();
    void downloadConcurrencyChanged();
    void desktopSettingsChanged();
    void updateSettingsChanged();
    void favoriteServersChanged();
    void serversChanged();
    void thirdPartyClientIdChanged();
    void thirdPartyClientSecretChanged();
    void thirdPartyRedirectUriChanged();

private:
    void setServers(const QVariantList &servers);

    QSettings m_store;
};
