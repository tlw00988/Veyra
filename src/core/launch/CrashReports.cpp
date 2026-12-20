#include "core/launch/CrashReports.h"

#include <QCoreApplication>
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

QVariantList diagnose(const QString &text)
{
    QVariantList result;
    if (text.trimmed().isEmpty())
        return result;

    auto translate = [](const char *source) {
        return QCoreApplication::translate("CrashReports", source);
    };
    auto add = [&result](const QString &id, const QString &title, const QString &detail,
                         const QString &action, const QString &severity = QStringLiteral("critical")) {
        for (const QVariant &existing : std::as_const(result)) {
            if (existing.toMap().value(QStringLiteral("id")).toString() == id)
                return;
        }
        result.append(QVariantMap {
            { QStringLiteral("id"), id },
            { QStringLiteral("title"), title },
            { QStringLiteral("detail"), detail },
            { QStringLiteral("action"), action },
            { QStringLiteral("severity"), severity },
        });
    };

    const auto has = [&text](const QString &pattern) {
        return text.contains(QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption));
    };

    if (has(QStringLiteral("OutOfMemoryError|Java heap space|GC overhead limit exceeded|"
                           "insufficient memory for the Java Runtime|Metaspace"))) {
        add(QStringLiteral("out_of_memory"),
            translate("The game ran out of memory"),
            translate("Increase the memory of the instance in its launch settings, close other "
                      "programs or remove some large mods and shader packs."),
            QStringLiteral("memory"));
    }

    if (has(QStringLiteral(R"(UnsupportedClassVersionError|compiled by a more recent version of the Java Runtime|class file version [0-9]+\.[0-9]+)"))) {
        add(QStringLiteral("java_version"),
            translate("The installed Java version is not compatible"),
            translate("Install the Java version that this Minecraft version expects and select "
                      "it in Settings."),
            QStringLiteral("java"));
    }

    if (has(QStringLiteral("ModResolutionException|Missing or unsupported mandatory "
                           "dependencies|Which is missing|requires .* which is missing|"
                           "Missing dependencies:"))) {
        add(QStringLiteral("missing_dependency"),
            translate("A mod dependency is missing"),
            translate("Install the missing dependencies on the Mods page or remove the mod that "
                      "requires them."),
            QStringLiteral("mods"));
    }

    if (has(QStringLiteral("Duplicate mods found|duplicate mod|two mods with the same id"))) {
        add(QStringLiteral("duplicate_mod"),
            translate("Duplicate mods were loaded"),
            translate("Remove the duplicate copy from the mods folder; the game cannot decide "
                      "which version to load."),
            QStringLiteral("mods"));
    }

    if (has(QStringLiteral("Incompatible mods found|incompatible mod|mod .* conflicts with|"
                           "Mod file .* needs"))) {
        add(QStringLiteral("mod_conflict"),
            translate("Mods are incompatible with each other"),
            translate("Remove or update one of the conflicting mods; the report names the two "
                      "mods in its description."),
            QStringLiteral("mods"));
    }

    if (has(QStringLiteral("MixinTransformerError|Mixin apply failed|InvalidMixin|"
                           "Critical injection failure|ClassTransformError|"
                           "MixinPrepareError|ASM ClassReader failed"))) {
        add(QStringLiteral("mixin"),
            translate("A mod failed to patch the game (Mixin)"),
            translate("Update or remove the mod named in the stack trace; a mod built for "
                      "another Minecraft or loader version causes this crash."),
            QStringLiteral("mods"));
    }

    if (has(QStringLiteral("NoSuchMethodError|NoSuchFieldError|NoClassDefFoundError|"
                           "AbstractMethodError|LinkageError"))) {
        add(QStringLiteral("loader_mismatch"),
            translate("A mod does not match the game or loader version"),
            translate("Check that the mods were built for this Minecraft and loader version and "
                      "remove the one that fails to link."),
            QStringLiteral("mods"),
            QStringLiteral("warning"));
    }

    if (has(QStringLiteral("GLFW error|Pixel format not accelerated|Failed to create window|"
                           "OpenGL.*(failed|error|unsupported)|EXCEPTION_ACCESS_VIOLATION|"
                           "UnsatisfiedLinkError.*lwjgl"))) {
        add(QStringLiteral("graphics"),
            translate("The graphics driver or OpenGL failed"),
            translate("Update the graphics driver, disable shader packs temporarily and try "
                      "lowering the window or rendering settings."),
            QStringLiteral("shaders"),
            QStringLiteral("warning"));
    }

    if (has(QStringLiteral(R"(Failed to load world|Level\.dat|Region file|region/.*\.mca|Corrupt.*(chunk|world|region))"))) {
        add(QStringLiteral("world"),
            translate("A world or region file could not be read"),
            translate("Restore the world from a backup; do not overwrite the affected world "
                      "with new saves before making a copy."),
            QStringLiteral("backup"),
            QStringLiteral("warning"));
    }

    if (has(QStringLiteral("AccessDeniedException|No space left on device|"
                           "Read-only file system|Cannot write to|Disk write failed"))) {
        add(QStringLiteral("filesystem"),
            translate("A file could not be written"),
            translate("Check the free disk space and the write permissions of the game "
                      "directory, then try again."),
            QStringLiteral("filesystem"),
            QStringLiteral("warning"));
    }

    if (has(QStringLiteral("ModLoadingException|Failed to configure mod|"
                           "Error during mod loading|LoadingFailedException"))) {
        add(QStringLiteral("mod_error"),
            translate("A mod failed while loading"),
            translate("Read the crash report for the mod named in the failure message and update "
                      "or remove it."),
            QStringLiteral("mods"),
            QStringLiteral("warning"));
    }

    if (result.isEmpty()
        && has(QStringLiteral("The game crashed|crash-reports|FATAL|Exception"))) {
        add(QStringLiteral("unknown_crash"),
            translate("The game crashed"),
            translate("Open the newest crash report or log under Instances and look for the "
                      "first exception; the lines above it name the mod or subsystem involved."),
            QStringLiteral("logs"),
            QStringLiteral("warning"));
    }
    return result;
}

} // namespace CrashReports
