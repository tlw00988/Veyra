#include "core/launch/CrashReports.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>

namespace {

struct Entry {
    QFileInfo info;
    QString path;
};

QStringList sortedPaths(const QString &dirPath, const QStringList &nameFilters)
{
    QDir dir(dirPath);
    QFileInfoList list = dir.entryInfoList(nameFilters, QDir::Files | QDir::Readable, QDir::Time);
    QStringList result;
    for (const QFileInfo &info : list)
        result.append(info.absoluteFilePath());
    return result;
}

} // namespace

namespace CrashReports {

QStringList logFiles(const QString &gameDir)
{
    if (gameDir.isEmpty())
        return {};
    const QString logs = QDir(gameDir).filePath(QStringLiteral("logs"));
    if (!QFileInfo(logs).isDir())
        return {};
    QStringList result;
    const QStringList filters = { QStringLiteral("*.log"), QStringLiteral("*.txt"),
                                  QStringLiteral("*.log.gz") };
    const QFileInfoList entries = QDir(logs).entryInfoList(
        filters, QDir::Files | QDir::Readable, QDir::Time);
    for (const QFileInfo &info : entries)
        result.append(info.absoluteFilePath());
    return result;
}

QStringList recentCrashReports(const QString &gameDir, int limit)
{
    if (gameDir.isEmpty())
        return {};
    QStringList candidates;
    const QString crashDir = QDir(gameDir).filePath(QStringLiteral("crash-reports"));
    QDir dir(crashDir);
    const QFileInfoList files = dir.entryInfoList(
        { QStringLiteral("*.txt"), QStringLiteral("*.log") },
        QDir::Files | QDir::Readable, QDir::Time);
    for (const QFileInfo &info : files) {
        if (info.fileName().contains(QStringLiteral("crash"), Qt::CaseInsensitive)
            || crashDir == info.absolutePath())
            candidates.append(info.absoluteFilePath());
    }
    // Some mod loaders write crash dumps straight into logs/.
    const QString logs = QDir(gameDir).filePath(QStringLiteral("logs"));
    const QFileInfoList logCrashes = QDir(logs).entryInfoList(
        { QStringLiteral("*crash*"), QStringLiteral("fml-client-latest.log") },
        QDir::Files | QDir::Readable, QDir::Time);
    for (const QFileInfo &info : logCrashes) {
        if (!candidates.contains(info.absoluteFilePath()))
            candidates.append(info.absoluteFilePath());
    }
    std::sort(candidates.begin(), candidates.end(), [](const QString &a, const QString &b) {
        return QFileInfo(a).lastModified() > QFileInfo(b).lastModified();
    });
    if (limit > 0 && candidates.size() > limit)
        candidates = candidates.mid(0, limit);
    return candidates;
}

QString readText(const QString &path, int maxBytes)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    if (file.size() > maxBytes) {
        file.seek(file.size() - maxBytes);
        QByteArray data = file.readAll();
        const int newline = data.indexOf('\n');
        if (newline >= 0 && newline < 4096)
            data = data.mid(newline + 1);
        return QString::fromUtf8(data);
    }
    return QString::fromUtf8(file.readAll());
}

bool isCrashLine(const QString &line)
{
    static const QRegularExpression re(QStringLiteral(
        "Exception|Error|FATAL|fatal|crash|Crash|Caused by:|at [A-Za-z0-9_.$]+\\("));
    return re.match(line).hasMatch();
}

QStringList crashHighlights(const QString &text)
{
    QStringList result;
    const QStringList lines = text.split(QLatin1Char('\n'));
    static const QRegularExpression interesting(QStringLiteral(
        "Caused by:|Exception|FATAL|crash-reports|Description:|A singleplayer|"
        "Minecraft Version:|Java Version:|Mod Version:|Mod File:|Failure message:|"
        "The game crashed|OutOfMemoryError|NoClassDefFoundError|UnsatisfiedLinkError|"
        "ModResolutionException"));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        if (!interesting.match(line).hasMatch())
            continue;
        if (result.contains(line))
            continue;
        result.append(line.left(240));
        if (result.size() >= 12)
            break;
    }
    return result;
}

QString displayName(const QString &path)
{
    const QFileInfo info(path);
    const QString parent = info.dir().dirName();
    if (parent == QLatin1String("logs"))
        return info.fileName();
    return parent + QLatin1Char('/') + info.fileName();
}

} // namespace CrashReports
