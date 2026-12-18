#include "core/Settings.h"

#include "core/Paths.h"

#include <QDir>
#include <QFile>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace {
constexpr int kDefaultMemoryMb = 4096;
constexpr int kMinMemoryMb = 512;
constexpr int kMaxMemoryMb = 65536;
} // namespace

Settings::Settings(QObject *parent)
    : QObject(parent)
    , m_store(QDir(Paths::configDir()).filePath(QStringLiteral("settings.ini")),
              QSettings::IniFormat)
{
}

int Settings::memoryMb() const
{
    const QVariant stored = m_store.value(QStringLiteral("performance/memoryMb"));
    const int value = stored.toInt();
    // A value the user set wins; without one the heap is derived from the
    // memory that is available right now (the PCL/HMCL style of automatic
    // allocation): an idle machine hands out more than a busy one.
    if (stored.isValid() && value > 0)
        return value;
    return autoMemoryMb(availableRamBytes());
}

qint64 Settings::availableRamBytes()
{
#if defined(Q_OS_WIN)
    // ullAvailPhys is what the system could hand out right now, the same
    // idea as Linux MemAvailable (free plus reclaimable).
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (!GlobalMemoryStatusEx(&status))
        return 0;
    return status.ullAvailPhys;
#else
    // MemAvailable is what the kernel could hand out without swapping:
    // the free memory plus the reclaimable caches.
    QFile memInfo(QStringLiteral("/proc/meminfo"));
    if (!memInfo.open(QIODevice::ReadOnly))
        return 0;
    const QStringList lines = QString::fromLatin1(memInfo.readAll())
                                  .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        if (!line.startsWith(QLatin1String("MemAvailable:")))
            continue;
        // "MemAvailable:  12345678 kB"
        const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.size() < 2)
            return 0;
        bool ok = false;
        const qint64 kb = parts.at(1).toLongLong(&ok);
        if (!ok || kb <= 0)
            return 0;
        return kb * 1024;
    }
    return 0;
#endif
}

int Settings::autoMemoryMb(qint64 availableBytes)
{
    // Three quarters of what the machine could currently hand out, with a
    // floor that keeps small packs running and a cap above which no
    // modpack needs a larger default (raise it by hand for exceptions).
    if (availableBytes <= 0)
        return kDefaultMemoryMb;
    const qint64 availableMb = availableBytes / (1024 * 1024);
    return static_cast<int>(qBound<qint64>(qint64(1024), availableMb * 3 / 4,
                                           qint64(8192)));
}

int Settings::clampMemoryToAvailable(int configuredMb, qint64 availableBytes)
{
    if (availableBytes <= 0)
        return configuredMb;
    // The system and the non-heap parts of the JVM (metaspace, direct
    // buffers, native libraries) need room as well.
    const qint64 availableMb = availableBytes / (1024 * 1024) - 1024;
    if (availableMb >= configuredMb)
        return configuredMb;
    return static_cast<int>(qMax<qint64>(1024, availableMb));
}

void Settings::setMemoryMb(int value)
{
    const int clamped = qBound(kMinMemoryMb, value, kMaxMemoryMb);
    if (clamped == memoryMb())
        return;
    m_store.setValue(QStringLiteral("performance/memoryMb"), clamped);
    m_store.sync();
    emit memoryMbChanged();
}

QString Settings::javaPath() const
{
    return m_store.value(QStringLiteral("java/path")).toString();
}

void Settings::setJavaPath(const QString &path)
{
    const QString cleaned = QDir::cleanPath(path.trimmed());
    if (cleaned == javaPath())
        return;
    m_store.setValue(QStringLiteral("java/path"), cleaned);
    m_store.sync();
    emit javaPathChanged();
}

QString Settings::clientId() const
{
    return m_store.value(QStringLiteral("auth/clientId")).toString().trimmed();
}

void Settings::setClientId(const QString &id)
{
    const QString cleaned = id.trimmed();
    if (cleaned == clientId())
        return;
    m_store.setValue(QStringLiteral("auth/clientId"), cleaned);
    m_store.sync();
    emit clientIdChanged();
    emit effectiveClientIdChanged();
}

QString Settings::effectiveClientId() const
{
    const QString fromEnv = qEnvironmentVariable("VEYRA_MS_CLIENT_ID").trimmed();
    return fromEnv.isEmpty() ? clientId() : fromEnv;
}

bool Settings::clientIdFromEnvironment() const
{
    return !qEnvironmentVariable("VEYRA_MS_CLIENT_ID").trimmed().isEmpty();
}

QString Settings::tenant() const
{
    const QString fromEnv = qEnvironmentVariable("VEYRA_MS_TENANT").trimmed();
    if (!fromEnv.isEmpty())
        return fromEnv;
    return m_store.value(QStringLiteral("auth/tenant"), QStringLiteral("consumers"))
        .toString()
        .trimmed();
}

void Settings::setTenant(const QString &tenant)
{
    const QString cleaned = tenant.trimmed();
    if (cleaned.isEmpty() || cleaned == Settings::tenant())
        return;
    m_store.setValue(QStringLiteral("auth/tenant"), cleaned);
    m_store.sync();
}

bool Settings::showSnapshots() const
{
    return m_store.value(QStringLiteral("versions/showSnapshots"), false).toBool();
}

void Settings::setShowSnapshots(bool value)
{
    if (value == showSnapshots())
        return;
    m_store.setValue(QStringLiteral("versions/showSnapshots"), value);
    m_store.sync();
    emit showSnapshotsChanged();
}

QString Settings::lastInstanceId() const
{
    return m_store.value(QStringLiteral("state/lastInstanceId")).toString();
}

void Settings::setLastInstanceId(const QString &id)
{
    if (id == lastInstanceId())
        return;
    m_store.setValue(QStringLiteral("state/lastInstanceId"), id);
    m_store.sync();
    emit lastInstanceIdChanged();
}

QString Settings::lastPage() const
{
    const QString page = m_store.value(QStringLiteral("state/lastPage"), QStringLiteral("overview")).toString();
    static const QStringList allowed = {
        QStringLiteral("overview"), QStringLiteral("instances"), QStringLiteral("mods"),
        QStringLiteral("resourcepacks"), QStringLiteral("datapacks"),
        QStringLiteral("shaderpacks"),
        QStringLiteral("accounts"), QStringLiteral("settings")
    };
    return allowed.contains(page) ? page : QStringLiteral("overview");
}

QString Settings::uiLanguage() const
{
    return m_store.value(QStringLiteral("ui/language"), QStringLiteral("auto")).toString();
}

void Settings::setUiLanguage(const QString &language)
{
    const QString cleaned = language.trimmed();
    if (cleaned.isEmpty() || cleaned == uiLanguage())
        return;
    m_store.setValue(QStringLiteral("ui/language"), cleaned);
    m_store.sync();
    emit uiLanguageChanged();
}

QString Settings::proxyUrl() const
{
    return m_store.value(QStringLiteral("network/proxy")).toString();
}

void Settings::setProxyUrl(const QString &url)
{
    const QString cleaned = url.trimmed();
    if (cleaned == proxyUrl())
        return;
    m_store.setValue(QStringLiteral("network/proxy"), cleaned);
    m_store.sync();
    emit proxyUrlChanged();
}

QString Settings::thirdPartyClientId() const
{
    return m_store.value(QStringLiteral("auth/thirdPartyClientId")).toString();
}

void Settings::setThirdPartyClientId(const QString &value)
{
    const QString cleaned = value.trimmed();
    if (cleaned == thirdPartyClientId())
        return;
    m_store.setValue(QStringLiteral("auth/thirdPartyClientId"), cleaned);
    m_store.sync();
    emit thirdPartyClientIdChanged();
}

QString Settings::thirdPartyClientSecret() const
{
    return m_store.value(QStringLiteral("auth/thirdPartyClientSecret")).toString();
}

void Settings::setThirdPartyClientSecret(const QString &value)
{
    const QString cleaned = value.trimmed();
    if (cleaned == thirdPartyClientSecret())
        return;
    m_store.setValue(QStringLiteral("auth/thirdPartyClientSecret"), cleaned);
    m_store.sync();
    emit thirdPartyClientSecretChanged();
}

QString Settings::thirdPartyRedirectUri() const
{
    return m_store.value(QStringLiteral("auth/thirdPartyRedirectUri"),
                         QStringLiteral("http://127.0.0.1:18080/callback")).toString();
}

void Settings::setThirdPartyRedirectUri(const QString &value)
{
    const QString cleaned = value.trimmed();
    if (cleaned.isEmpty() || cleaned == thirdPartyRedirectUri())
        return;
    m_store.setValue(QStringLiteral("auth/thirdPartyRedirectUri"), cleaned);
    m_store.sync();
    emit thirdPartyRedirectUriChanged();
}

void Settings::setLastPage(const QString &page)
{
    if (page == lastPage())
        return;
    m_store.setValue(QStringLiteral("state/lastPage"), page);
    m_store.sync();
    emit lastPageChanged();
}

QString Settings::customJvmArgs() const
{
    return m_store.value(QStringLiteral("launch/jvmArgs")).toString();
}

void Settings::setCustomJvmArgs(const QString &value)
{
    const QString cleaned = value.trimmed();
    if (cleaned == customJvmArgs())
        return;
    m_store.setValue(QStringLiteral("launch/jvmArgs"), cleaned);
    m_store.sync();
    emit customJvmArgsChanged();
}

QString Settings::customGameArgs() const
{
    return m_store.value(QStringLiteral("launch/gameArgs")).toString();
}

void Settings::setCustomGameArgs(const QString &value)
{
    const QString cleaned = value.trimmed();
    if (cleaned == customGameArgs())
        return;
    m_store.setValue(QStringLiteral("launch/gameArgs"), cleaned);
    m_store.sync();
    emit customGameArgsChanged();
}

int Settings::downloadConcurrency() const
{
    return qBound(1, m_store.value(QStringLiteral("downloads/concurrency"), 6).toInt(), 16);
}

void Settings::setDownloadConcurrency(int value)
{
    const int clamped = qBound(1, value, 16);
    if (clamped == downloadConcurrency())
        return;
    m_store.setValue(QStringLiteral("downloads/concurrency"), clamped);
    m_store.sync();
    emit downloadConcurrencyChanged();
}

bool Settings::minimizeToTray() const
{
    return m_store.value(QStringLiteral("desktop/minimizeToTray"), false).toBool();
}

void Settings::setMinimizeToTray(bool value)
{
    if (value == minimizeToTray())
        return;
    m_store.setValue(QStringLiteral("desktop/minimizeToTray"), value);
    m_store.sync();
    emit desktopSettingsChanged();
}

bool Settings::notificationsEnabled() const
{
    return m_store.value(QStringLiteral("desktop/notifications"), true).toBool();
}

void Settings::setNotificationsEnabled(bool value)
{
    if (value == notificationsEnabled())
        return;
    m_store.setValue(QStringLiteral("desktop/notifications"), value);
    m_store.sync();
    emit desktopSettingsChanged();
}

bool Settings::taskbarProgress() const
{
    return m_store.value(QStringLiteral("desktop/taskbarProgress"), true).toBool();
}

void Settings::setTaskbarProgress(bool value)
{
    if (value == taskbarProgress())
        return;
    m_store.setValue(QStringLiteral("desktop/taskbarProgress"), value);
    m_store.sync();
    emit desktopSettingsChanged();
}

bool Settings::gameWindowOptimizations() const
{
    return m_store.value(QStringLiteral("desktop/gameWindowOptimizations"), true).toBool();
}

void Settings::setGameWindowOptimizations(bool value)
{
    if (value == gameWindowOptimizations())
        return;
    m_store.setValue(QStringLiteral("desktop/gameWindowOptimizations"), value);
    m_store.sync();
    emit desktopSettingsChanged();
}

bool Settings::scheduledModUpdates() const
{
    return m_store.value(QStringLiteral("updates/scheduledMods"), false).toBool();
}

void Settings::setScheduledModUpdates(bool value)
{
    if (value == scheduledModUpdates())
        return;
    m_store.setValue(QStringLiteral("updates/scheduledMods"), value);
    m_store.sync();
    emit updateSettingsChanged();
}

int Settings::modUpdateIntervalHours() const
{
    return qBound(1, m_store.value(QStringLiteral("updates/intervalHours"), 24).toInt(), 168);
}

void Settings::setModUpdateIntervalHours(int value)
{
    const int clamped = qBound(1, value, 168);
    if (clamped == modUpdateIntervalHours())
        return;
    m_store.setValue(QStringLiteral("updates/intervalHours"), clamped);
    m_store.sync();
    emit updateSettingsChanged();
}

qint64 Settings::lastModUpdateCheck() const
{
    return m_store.value(QStringLiteral("updates/lastCheckMsecs"), 0).toLongLong();
}

void Settings::setLastModUpdateCheck(qint64 msecsSinceEpoch)
{
    if (msecsSinceEpoch == lastModUpdateCheck())
        return;
    m_store.setValue(QStringLiteral("updates/lastCheckMsecs"), msecsSinceEpoch);
    m_store.sync();
}

QStringList Settings::favoriteServers() const
{
    QStringList result = m_store.value(QStringLiteral("servers/favorites")).toStringList();
    result.removeAll(QString());
    result.removeDuplicates();
    return result;
}

void Settings::setFavoriteServers(const QStringList &servers)
{
    QStringList cleaned;
    for (const QString &server : servers) {
        const QString trimmed = server.trimmed();
        if (!trimmed.isEmpty() && !cleaned.contains(trimmed))
            cleaned.append(trimmed);
    }
    if (cleaned == favoriteServers())
        return;
    m_store.setValue(QStringLiteral("servers/favorites"), cleaned);
    m_store.sync();
    emit favoriteServersChanged();
}

bool Settings::addFavoriteServer(const QString &server)
{
    const QString trimmed = server.trimmed();
    if (trimmed.isEmpty())
        return false;
    QStringList list = favoriteServers();
    if (list.contains(trimmed))
        return false;
    list.append(trimmed);
    setFavoriteServers(list);
    return true;
}

bool Settings::removeFavoriteServer(const QString &server)
{
    QStringList list = favoriteServers();
    if (!list.removeOne(server.trimmed()))
        return false;
    setFavoriteServers(list);
    return true;
}

QString Settings::dataDir() const
{
    return Paths::dataDir();
}

QString Settings::configDir() const
{
    return Paths::configDir();
}
