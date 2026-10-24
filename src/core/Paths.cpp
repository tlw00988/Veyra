#include "core/Paths.h"

#include "core/JsonUtil.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace {

#if defined(Q_OS_WIN)
// The PCL/HMCL convention: a launcher that sits in a writable folder keeps
// all of its data next to the executable (portable installation); from a
// read-only location such as Program Files it falls back to AppData.
QString portableRoot()
{
    static const QString cached = [] {
        const QString exeDir = QCoreApplication::applicationDirPath();
        if (exeDir.isEmpty())
            return QString();
        QTemporaryFile probe(exeDir + QStringLiteral("/veyra-XXXXXX.probe"));
        // Writing the probe creates and removes the file; a directory that
        // does not allow that gets the per-user directories instead.
        return probe.open() ? exeDir : QString();
    }();
    return cached;
}
#endif

// Removes the characters that may not appear in a directory name.
QString cleanName(const QString &name)
{
    QString cleaned = name.trimmed();
    cleaned.replace(QLatin1Char('/'), QLatin1Char('_'));
    cleaned.replace(QLatin1Char('\\'), QLatin1Char('_'));
    cleaned.replace(QLatin1Char(':'), QLatin1Char('_'));
    while (cleaned.endsWith(QLatin1Char('.')) || cleaned.endsWith(QLatin1Char(' ')))
        cleaned.chop(1);
    if (cleaned.isEmpty() || cleaned == QLatin1String("."))
        cleaned = QStringLiteral("instance");
    return cleaned;
}

} // namespace

namespace Paths {

QString dataDir()
{
    // The environment variables win over everything (development, tests).
    const QString fromEnv = qEnvironmentVariable("VEYRA_DATA_DIR");
    if (!fromEnv.isEmpty())
        return QDir::cleanPath(fromEnv);
#if defined(Q_OS_WIN)
    if (!portableRoot().isEmpty())
        return QDir(portableRoot()).filePath(QStringLiteral("data"));
#endif
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

QString configDir()
{
    const QString fromEnv = qEnvironmentVariable("VEYRA_CONFIG_DIR");
    if (!fromEnv.isEmpty())
        return QDir::cleanPath(fromEnv);
#if defined(Q_OS_WIN)
    if (!portableRoot().isEmpty())
        return QDir(dataDir()).filePath(QStringLiteral("config"));
#endif
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
}

QString cacheDir()
{
    const QString fromEnv = qEnvironmentVariable("VEYRA_CACHE_DIR");
    if (!fromEnv.isEmpty())
        return QDir::cleanPath(fromEnv);
    return QDir(dataDir()).filePath(QStringLiteral("cache"));
}

QString logDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("logs"));
}

QString instancesDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("instances"));
}

QString runtimeDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("runtimes"));
}

QString assetsDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("assets"));
}

QString librariesDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("libraries"));
}

QString versionsDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("versions"));
}

QString instanceDir(const QString &id)
{
    return QDir(instancesDir()).filePath(id);
}

QString gameDirForName(const QString &name)
{
    return QDir(versionsDir()).filePath(cleanName(name));
}

QString gameDirOfInstance(const QString &id)
{
    const QString path = QDir(instanceDir(id)).filePath(QStringLiteral("instance.json"));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    const QString gameDir = object.value(QStringLiteral("gameDir")).toString();
    if (!gameDir.isEmpty())
        return gameDir;
    const QString name = object.value(QStringLiteral("name")).toString();
    return name.isEmpty() ? QString() : gameDirForName(name);
}

QString uniqueGameDirName(const QString &name, const QString &exceptPath)
{
    const QString cleaned = cleanName(name);
    QString candidate = cleaned;
    int counter = 2;
    // A version directory must not be used for an instance.
    while (QFileInfo::exists(QDir(versionsDir()).filePath(candidate))
           && QDir::cleanPath(QDir(versionsDir()).filePath(candidate))
                  != QDir::cleanPath(exceptPath)) {
        candidate = QStringLiteral("%1 (%2)").arg(cleaned).arg(counter++);
    }
    return candidate;
}

void ensureDir(const QString &path)
{
    QDir().mkpath(path);
}

bool ensureGameDirs(QString *error)
{
    bool complete = true;
    for (const QString &path : {assetsDir(), librariesDir(), versionsDir()}) {
        if (!QDir().mkpath(path)) {
            if (error)
                *error = QStringLiteral("Cannot create the directory %1.").arg(path);
            complete = false;
        }
    }
    return complete;
}

QString ensureDataDirs()
{
    const QString root = dataDir();
    if (root.isEmpty())
        return {};
    ensureDir(root);
    ensureDir(configDir());
    ensureDir(cacheDir());
    ensureDir(logDir());
    ensureDir(instancesDir());
    ensureDir(runtimeDir());
    ensureGameDirs();
    return root;
}

} // namespace Paths
