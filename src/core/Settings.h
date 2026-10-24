#pragma once

#include <QObject>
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
    Q_PROPERTY(QString dataDir READ dataDir CONSTANT)
    Q_PROPERTY(QString configDir READ configDir CONSTANT)

public:
    explicit Settings(QObject *parent = nullptr);

    int memoryMb() const;
    void setMemoryMb(int value);

    // The memory that could currently be handed out (Linux MemAvailable:
    // free plus reclaimable caches), 0 when it cannot be determined.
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
    void thirdPartyClientIdChanged();
    void thirdPartyClientSecretChanged();
    void thirdPartyRedirectUriChanged();

private:
    QSettings m_store;
};
