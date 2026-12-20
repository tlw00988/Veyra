#include "core/InstanceContent.h"

#include "core/Paths.h"
#include "core/minecraft/ZipExtractor.h"
#include "core/minecraft/ZipWriter.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDirIterator>
#include <QJsonArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <optional>
#include <QTextStream>

namespace {

constexpr auto kOptionsFile = "options.txt";
constexpr auto kPackListKey = "resourcePacks:";
constexpr auto kFilePrefix = "file/";

QString optionsPath(const QString &gameDir)
{
    return QDir(gameDir).filePath(QString::fromLatin1(kOptionsFile));
}

QString packsPath(const QString &gameDir, const QString &subdir)
{
    return QDir(gameDir).filePath(subdir);
}

// Java-properties style escaping for a string inside the options.txt list:
// a JSON string literal that is also readable by the game's Properties
// parser (non-ASCII as \uXXXX, since the file is ISO-8859-1 for it).
QString escapeEntry(const QString &value)
{
    QString result;
    for (const QChar c : value) {
        const char16_t u = c.unicode();
        if (c == QLatin1Char('\\'))
            result += QLatin1String("\\\\");
        else if (c == QLatin1Char('"'))
            result += QLatin1String("\\\"");
        else if (u < 0x20 || u > 0x7e)
            result += QStringLiteral("\\u") + QString::number(u, 16).rightJustified(4, QLatin1Char('0'));
        else
            result += c;
    }
    return result;
}

QString serializePackList(const QJsonArray &packs)
{
    QString result = QStringLiteral("[");
    bool first = true;
    for (const QJsonValue &value : packs) {
        if (!first)
            result += QLatin1Char(',');
        first = false;
        result += QLatin1Char('"') + escapeEntry(value.toString()) + QLatin1Char('"');
    }
    return result + QLatin1Char(']');
}

QString entryForFile(const QString &file, bool directory)
{
    return directory ? file : QString::fromLatin1(kFilePrefix) + file;
}

// Reads the pack.mcmeta of a pack (a zip or a plain folder).
void readPackMeta(const QString &packPath, bool directory, QString *description, int *format)
{
    QByteArray meta;
    if (directory) {
        QFile file(QDir(packPath).filePath(QStringLiteral("pack.mcmeta")));
        if (file.open(QIODevice::ReadOnly))
            meta = file.readAll();
    } else {
        QString error;
        ZipExtractor::readEntry(packPath, QStringLiteral("pack.mcmeta"), &meta, &error);
    }
    if (meta.isEmpty())
        return;

    const QJsonObject pack = QJsonDocument::fromJson(meta).object()
                                 .value(QStringLiteral("pack")).toObject();
    const QJsonValue descriptionValue = pack.value(QStringLiteral("description"));
    if (descriptionValue.isString())
        *description = descriptionValue.toString();
    else if (descriptionValue.isObject())
        *description = descriptionValue.toObject().value(QStringLiteral("text")).toString();
    *format = pack.value(QStringLiteral("pack_format")).toInt();
}

} // namespace

namespace InstanceContent {

// Strict read: a missing line yields an empty array; a resourcePacks line
// whose value is not valid JSON yields nullopt — the caller must then leave
// the file alone instead of overwriting the game's data with a guess.
std::optional<QJsonArray> readEnabledPackListStrict(const QString &gameDir)
{
    QFile file(optionsPath(gameDir));
    if (!file.open(QIODevice::ReadOnly))
        return QJsonArray();
    QTextStream stream(&file);
    while (!stream.atEnd()) {
        const QString line = stream.readLine();
        if (!line.startsWith(QLatin1String(kPackListKey)))
            continue;
        const QJsonDocument document =
            QJsonDocument::fromJson(line.mid(QString::fromLatin1(kPackListKey).size()).toUtf8());
        if (!document.isArray())
            return std::nullopt;
        return document.array();
    }
    return QJsonArray();
}

bool writeEnabledPackList(const QString &gameDir, const QJsonArray &packs)
{
    QFile in(optionsPath(gameDir));
    QStringList lines;
    if (in.open(QIODevice::ReadOnly)) {
        QTextStream stream(&in);
        while (!stream.atEnd())
            lines.append(stream.readLine());
        in.close();
    }

    const QString replacement = QLatin1String(kPackListKey) + serializePackList(packs);
    bool replaced = false;
    for (QString &line : lines) {
        if (line.startsWith(QLatin1String(kPackListKey))) {
            line = replacement;
            replaced = true;
            break;
        }
    }
    if (!replaced)
        lines.append(replacement);

    QSaveFile out(optionsPath(gameDir));
    if (!out.open(QIODevice::WriteOnly))
        return false;
    for (const QString &line : lines)
        out.write(line.toUtf8() + "\n");
    return out.commit();
}

QJsonArray readEnabledPackList(const QString &gameDir)
{
    const std::optional<QJsonArray> packs = readEnabledPackListStrict(gameDir);
    return packs.value_or(QJsonArray());
}

QVector<ResourcePackInfo> resourcePacks(const QString &gameDir)
{
    const QJsonArray enabled = readEnabledPackList(gameDir);
    const QStringList enabledEntries = [enabled] {
        QStringList entries;
        for (const QJsonValue &value : enabled)
            entries.append(value.toString());
        return entries;
    }();

    QVector<ResourcePackInfo> result;
    const QDir dir(QDir(gameDir).filePath(QStringLiteral("resourcepacks")));
    const QFileInfoList entries =
        dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable,
                          QDir::Name | QDir::DirsFirst);
    for (const QFileInfo &entry : entries) {
        ResourcePackInfo info;
        info.file = entry.fileName();
        info.directory = entry.isDir();
        info.entry = entryForFile(info.file, info.directory);

        const QString match = enabledEntries.contains(info.entry)
            ? info.entry
            : (enabledEntries.contains(info.file) ? info.file : QString());
        info.enabled = !match.isEmpty();

        readPackMeta(entry.absoluteFilePath(), info.directory, &info.description,
                     &info.packFormat);
        result.append(info);
    }
    return result;
}

QVector<PlainPackInfo> plainPacks(const QString &gameDir, const QString &subdir)
{
    QVector<PlainPackInfo> result;
    const QDir dir(packsPath(gameDir, subdir));
    const QFileInfoList entries =
        dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable,
                          QDir::Name | QDir::DirsFirst);
    for (const QFileInfo &entry : entries) {
        PlainPackInfo info;
        info.file = entry.fileName();
        info.directory = entry.isDir();
        readPackMeta(entry.absoluteFilePath(), info.directory, &info.description,
                     &info.packFormat);
        result.append(info);
    }
    return result;
}

bool setResourcePackEnabled(const QString &gameDir, const QString &file, bool enabled)
{
    const QVector<ResourcePackInfo> packs = resourcePacks(gameDir);
    QString entry;
    for (const ResourcePackInfo &info : packs) {
        if (info.file == file)
            entry = info.entry;
    }
    if (entry.isEmpty())
        return false;

    const std::optional<QJsonArray> current = readEnabledPackListStrict(gameDir);
    if (!current)
        return false; // the game's file is malformed; do not overwrite it
    QJsonArray list = *current;
    for (int i = list.size() - 1; i >= 0; --i) {
        const QString value = list.at(i).toString();
        if (value == entry || value == file)
            list.removeAt(i);
    }
    if (enabled)
        list.append(entry);
    return writeEnabledPackList(gameDir, list);
}

bool moveResourcePack(const QString &gameDir, const QString &file, int offset)
{
    const QVector<ResourcePackInfo> packs = resourcePacks(gameDir);
    QString entry;
    for (const ResourcePackInfo &info : packs) {
        if (info.file == file)
            entry = info.enabled ? info.entry : entry;
    }
    if (entry.isEmpty())
        return false; // a disabled pack has no place in the order

    const std::optional<QJsonArray> current = readEnabledPackListStrict(gameDir);
    if (!current)
        return false;
    QJsonArray list = *current;
    int index = -1;
    for (int i = 0; i < list.size(); ++i) {
        const QString value = list.at(i).toString();
        if (value == entry || value == file) {
            index = i;
            break;
        }
    }
    if (index < 0)
        return false;

    const int target = qBound(0, index + offset, list.size() - 1);
    if (target == index)
        return false;
    const QJsonValue moved = list.takeAt(index);
    list.insert(target, moved);
    return writeEnabledPackList(gameDir, list);
}

QStringList worlds(const QString &gameDir)
{
    const QDir dir(QDir(gameDir).filePath(QStringLiteral("saves")));
    QStringList result;
    for (const QFileInfo &entry :
         dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        result.append(entry.fileName());
    return result;
}

QVector<DatapackInfo> datapacks(const QString &gameDir, const QString &world)
{
    const QDir dir(QDir(QDir(gameDir).filePath(QStringLiteral("saves")))
                       .filePath(QDir(world).filePath(QStringLiteral("datapacks"))));
    QVector<DatapackInfo> result;
    for (const QFileInfo &entry :
         dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable,
                           QDir::Name | QDir::DirsFirst)) {
        if (entry.fileName() == QLatin1String("disabled") && entry.isDir())
            continue; // collected below
        DatapackInfo info;
        info.file = entry.fileName();
        info.enabled = true;
        result.append(info);
    }
    const QDir disabledDir(QDir(dir.absolutePath()).filePath(QStringLiteral("disabled")));
    for (const QFileInfo &entry :
         disabledDir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
                                   QDir::Name | QDir::DirsFirst)) {
        DatapackInfo info;
        info.file = QStringLiteral("disabled/") + entry.fileName();
        info.enabled = false;
        result.append(info);
    }
    return result;
}

bool importPack(const QString &gameDir, const QString &subdir, const QString &sourcePath)
{
    const QFileInfo source(sourcePath);
    if (!source.isFile() || source.size() == 0)
        return false;
    const QString target = QDir(packsPath(gameDir, subdir)).filePath(source.fileName());
    if (QFileInfo::exists(target))
        return false; // never overwrite silently; the UI asks to remove first
    QDir().mkpath(packsPath(gameDir, subdir));
    return QFile::copy(source.absoluteFilePath(), target);
}

bool removePack(const QString &gameDir, const QString &subdir, const QString &file)
{
    const QString absolute = QDir(packsPath(gameDir, subdir)).filePath(file);
    const QFileInfo info(absolute);
    if (!info.exists())
        return false;
    const bool ok = info.isDir() ? QDir(absolute).removeRecursively() : QFile::remove(absolute);
    if (!ok)
        return false;

    if (subdir == QLatin1String("resourcepacks")) {
        const QString entry = entryForFile(file, info.isDir());
        const std::optional<QJsonArray> current = readEnabledPackListStrict(gameDir);
        if (current) {
            QJsonArray list = *current;
            for (int i = list.size() - 1; i >= 0; --i) {
                const QString value = list.at(i).toString();
                if (value == entry || value == file)
                    list.removeAt(i);
            }
            writeEnabledPackList(gameDir, list);
        }
    }
    return true;
}


QString extractPackPreview(const QString &gameDir, const QString &subdir, const QString &file)
{
    if (gameDir.isEmpty() || file.isEmpty())
        return {};
    const QDir dir(QDir(gameDir).filePath(subdir));
    const QFileInfo info(dir.filePath(file));
    if (!info.exists())
        return {};
    QByteArray image;
    if (info.isDir()) {
        QFile f(QDir(info.absoluteFilePath()).filePath(QStringLiteral("pack.png")));
        if (f.open(QIODevice::ReadOnly))
            image = f.readAll();
    } else {
        QString error;
        ZipExtractor::readEntry(info.absoluteFilePath(), QStringLiteral("pack.png"), &image, &error);
    }
    if (image.isEmpty())
        return {};

    const QString key = QCryptographicHash::hash(info.absoluteFilePath().toUtf8(),
                                                  QCryptographicHash::Sha1).toHex();
    const QString cacheDir = QDir(Paths::cacheDir()).filePath(QStringLiteral("pack-previews"));
    QDir().mkpath(cacheDir);
    const QString target = QDir(cacheDir).filePath(key
                                                   + QStringLiteral(".png"));
    QFile out(target);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return {};
    if (out.write(image) != image.size())
        return {};
    out.close();
    return target;
}

namespace {
QString shaderConfigPath(const QString &gameDir, const QString &file)
{
    return QDir(QDir(gameDir).filePath(QStringLiteral("shaderpacks")))
        .filePath(file + QStringLiteral(".txt"));
}

QString readOptionValue(const QString &gameDir, const QString &key)
{
    QFile file(optionsPath(gameDir));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QTextStream stream(&file);
    while (!stream.atEnd()) {
        const QString line = stream.readLine();
        if (line.startsWith(key))
            return line.mid(key.size());
    }
    return {};
}
} // namespace

QVector<ShaderPackInfo> shaderPacks(const QString &gameDir)
{
    const QString enabledValue = readOptionValue(gameDir, QStringLiteral("shaderPack:"));
    QVector<ShaderPackInfo> result;
    for (const PlainPackInfo &plain : plainPacks(gameDir, QStringLiteral("shaderpacks"))) {
        ShaderPackInfo info;
        info.file = plain.file;
        info.directory = plain.directory;
        info.description = plain.description;
        info.packFormat = plain.packFormat;
        info.enabled = !enabledValue.isEmpty() && enabledValue != QLatin1String("(off)")
            && (enabledValue == plain.file || enabledValue == plain.file + QStringLiteral(".zip"));
        info.hasConfig = QFileInfo::exists(shaderConfigPath(gameDir, plain.file));
        result.append(info);
    }
    return result;
}

bool setShaderPackEnabled(const QString &gameDir, const QString &file, bool enabled)
{
    if (enabled) {
        bool known = false;
        for (const PlainPackInfo &info : plainPacks(gameDir, QStringLiteral("shaderpacks"))) {
            if (info.file == file) {
                known = true;
                break;
            }
        }
        if (!known)
            return false;
    }
    QFile in(optionsPath(gameDir));
    QStringList lines;
    if (in.open(QIODevice::ReadOnly)) {
        QTextStream stream(&in);
        while (!stream.atEnd())
            lines.append(stream.readLine());
        in.close();
    }
    const QString value = enabled ? file : QStringLiteral("(off)");
    const QString replacement = QStringLiteral("shaderPack:") + value;
    bool replaced = false;
    for (QString &line : lines) {
        if (line.startsWith(QStringLiteral("shaderPack:"))) {
            line = replacement;
            replaced = true;
            break;
        }
    }
    if (!replaced)
        lines.append(replacement);
    QSaveFile out(optionsPath(gameDir));
    if (!out.open(QIODevice::WriteOnly))
        return false;
    for (const QString &line : lines)
        out.write(line.toUtf8() + "\n");
    return out.commit();
}

QString shaderPackConfig(const QString &gameDir, const QString &file)
{
    QFile f(shaderConfigPath(gameDir, file));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll());
}

bool writeShaderPackConfig(const QString &gameDir, const QString &file,
                           const QString &content)
{
    QDir().mkpath(QDir(gameDir).filePath(QStringLiteral("shaderpacks")));
    QSaveFile out(shaderConfigPath(gameDir, file));
    if (!out.open(QIODevice::WriteOnly))
        return false;
    out.write(content.toUtf8());
    return out.commit();
}

namespace {
bool validWorldName(const QString &name)
{
    return !name.isEmpty() && name != QLatin1String(".") && name != QLatin1String("..")
        && !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\'));
}

QString savesDir(const QString &gameDir)
{
    return QDir(gameDir).filePath(QStringLiteral("saves"));
}
} // namespace

bool renameWorld(const QString &gameDir, const QString &world, const QString &newName)
{
    const QString trimmed = newName.trimmed();
    if (!validWorldName(trimmed) || trimmed == world)
        return false;
    const QDir saves(savesDir(gameDir));
    const QString source = saves.filePath(world);
    const QString target = saves.filePath(trimmed);
    if (!QFileInfo::exists(source) || QFileInfo::exists(target))
        return false;
    return QDir().rename(source, target);
}

bool deleteWorld(const QString &gameDir, const QString &world)
{
    if (!validWorldName(world))
        return false;
    const QString path = QDir(savesDir(gameDir)).filePath(world);
    if (!QFileInfo::exists(path))
        return false;
    return QDir(path).removeRecursively();
}

bool backupWorld(const QString &gameDir, const QString &world, const QString &archivePath,
                 QString *error)
{
    const QDir saves(savesDir(gameDir));
    const QString worldPath = saves.filePath(world);
    if (!validWorldName(world) || !QFileInfo(worldPath).isDir()) {
        if (error)
            *error = QStringLiteral("The world does not exist.");
        return false;
    }
    if (archivePath.isEmpty()) {
        if (error)
            *error = QStringLiteral("No archive path was given.");
        return false;
    }
    QStringList files;
    QDirIterator it(worldPath, QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        files.append(world + QLatin1Char('/') + QDir(worldPath).relativeFilePath(it.filePath()));
    }
    files.sort();
    QDir().mkpath(QFileInfo(archivePath).absolutePath());
    return ZipWriter::write(archivePath, saves.absolutePath(), files, error);
}

bool restoreWorld(const QString &gameDir, const QString &archivePath,
                  QString *restoredName, QString *error)
{
    QStringList entries;
    if (!ZipExtractor::listEntries(archivePath, &entries, error))
        return false;
    QString top;
    for (const QString &entry : entries) {
        const QString cleaned = QDir::cleanPath(entry);
        if (cleaned.startsWith(QLatin1String("../")) || cleaned == QLatin1String(".."))
            continue;
        const int slash = cleaned.indexOf(QLatin1Char('/'));
        if (slash <= 0)
            continue;
        const QString first = cleaned.left(slash);
        if (top.isEmpty())
            top = first;
        else if (top != first) {
            if (error)
                *error = QStringLiteral("The archive contains more than one top-level folder.");
            return false;
        }
    }
    const QString baseName = QFileInfo(archivePath).completeBaseName();
    QString worldName = top.isEmpty() ? baseName : top;
    if (!validWorldName(worldName)) {
        if (error)
            *error = QStringLiteral("The archive has no usable world name.");
        return false;
    }
    QDir saves(savesDir(gameDir));
    QDir().mkpath(saves.absolutePath());
    int suffix = 1;
    QString finalName = worldName;
    while (QFileInfo::exists(saves.filePath(finalName)))
        finalName = QStringLiteral("%1 (%2)").arg(worldName).arg(suffix++);
    if (top.isEmpty()) {
        const QString staging = saves.filePath(QStringLiteral(".veyra-restore-")
                                               + QString::number(QDateTime::currentMSecsSinceEpoch()));
        if (!ZipExtractor::extract(archivePath, staging, error))
            return false;
        if (!saves.rename(staging, finalName)) {
            QDir(staging).removeRecursively();
            if (error)
                *error = QStringLiteral("The world could not be moved into saves.");
            return false;
        }
    } else {
        // Rename the top-level folder inside the archive by extracting into a
        // staging directory first, so an existing world is never touched.
        const QString staging = saves.filePath(QStringLiteral(".veyra-restore-")
                                               + QString::number(QDateTime::currentMSecsSinceEpoch()));
        if (!ZipExtractor::extract(archivePath, staging, error)) {
            QDir(staging).removeRecursively();
            return false;
        }
        const QString restored = QDir(staging).filePath(worldName);
        if (!QFileInfo(restored).isDir() || !saves.rename(restored, finalName)) {
            QDir(staging).removeRecursively();
            if (error)
                *error = QStringLiteral("The world could not be restored.");
            return false;
        }
        QDir(staging).removeRecursively();
    }
    if (restoredName)
        *restoredName = finalName;
    return true;
}

bool importWorldFolder(const QString &gameDir, const QString &sourceDir,
                       QString *importedName, QString *error)
{
    const QFileInfo source(sourceDir);
    if (!source.isDir()) {
        if (error)
            *error = QStringLiteral("The world folder does not exist.");
        return false;
    }
    QDir saves(savesDir(gameDir));
    QDir().mkpath(saves.absolutePath());
    QString name = source.fileName();
    if (!validWorldName(name))
        name = QStringLiteral("World");
    int suffix = 1;
    QString finalName = name;
    while (QFileInfo::exists(saves.filePath(finalName)))
        finalName = QStringLiteral("%1 (%2)").arg(name).arg(suffix++);
    QDirIterator it(source.absoluteFilePath(),
                    QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden,
                    QDirIterator::Subdirectories);
    const QDir target(saves.filePath(finalName));
    if (!QDir().mkpath(target.absolutePath())) {
        if (error)
            *error = QStringLiteral("The world folder could not be copied.");
        return false;
    }
    while (it.hasNext()) {
        const QString path = it.next();
        const QString relative = QDir(source.absoluteFilePath()).relativeFilePath(path);
        const QString dest = target.filePath(relative);
        if (it.fileInfo().isDir())
            QDir().mkpath(dest);
        else if (!QFile::copy(path, dest)) {
            if (error)
                *error = QStringLiteral("The world folder could not be copied.");
            return false;
        }
    }
    if (importedName)
        *importedName = finalName;
    return true;
}

bool setDatapackEnabled(const QString &gameDir, const QString &world, const QString &file,
                        bool enabled)
{
    if (!validWorldName(world) || file.isEmpty())
        return false;
    const QDir datapackDir(QDir(savesDir(gameDir))
                               .filePath(world + QStringLiteral("/datapacks")));
    if (!datapackDir.exists())
        return false;
    const bool currentlyDisabled = file.startsWith(QStringLiteral("disabled/"));
    const QString plainName = currentlyDisabled ? file.mid(QStringLiteral("disabled/").size()) : file;
    if (plainName.isEmpty() || plainName.contains(QLatin1Char('/'))
        || plainName.contains(QLatin1Char('\\')))
        return false;
    if (enabled == !currentlyDisabled)
        return true;
    const QString source = currentlyDisabled
        ? QDir(datapackDir.filePath(QStringLiteral("disabled"))).filePath(plainName)
        : datapackDir.filePath(plainName);
    const QString target = enabled
        ? datapackDir.filePath(plainName)
        : QDir(datapackDir.filePath(QStringLiteral("disabled"))).filePath(plainName);
    if (!QFileInfo::exists(source))
        return false;
    if (!enabled)
        QDir().mkpath(datapackDir.filePath(QStringLiteral("disabled")));
    if (QFileInfo::exists(target))
        return false;
    return QDir().rename(source, target);
}


QString contentSourcesPath(const QString &gameDir)
{
    return QDir(gameDir).filePath(QStringLiteral(".veyra-content-sources.json"));
}

QVariantList contentSources(const QString &gameDir)
{
    QVariantList result;
    QFile file(contentSourcesPath(gameDir));
    if (!file.open(QIODevice::ReadOnly))
        return result;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    for (const QJsonValue &value : document.array()) {
        const QJsonObject object = value.toObject();
        const QString kind = object.value(QStringLiteral("kind")).toString();
        const QString rel = object.value(QStringLiteral("file")).toString();
        const QString projectId = object.value(QStringLiteral("projectId")).toString();
        if (kind.isEmpty() || rel.isEmpty() || projectId.isEmpty())
            continue;
        result.append(QVariantMap {
            { QStringLiteral("kind"), kind },
            { QStringLiteral("file"), rel },
            { QStringLiteral("projectId"), projectId },
            { QStringLiteral("versionId"), object.value(QStringLiteral("versionId")).toString() },
            { QStringLiteral("versionNumber"),
              object.value(QStringLiteral("versionNumber")).toString() },
        });
    }
    return result;
}

static bool writeContentSources(const QString &gameDir, const QVariantList &sources)
{
    QJsonArray array;
    for (const QVariant &value : sources) {
        const QVariantMap map = value.toMap();
        array.append(QJsonObject {
            { QStringLiteral("kind"), map.value(QStringLiteral("kind")).toString() },
            { QStringLiteral("file"), map.value(QStringLiteral("file")).toString() },
            { QStringLiteral("projectId"), map.value(QStringLiteral("projectId")).toString() },
            { QStringLiteral("versionId"), map.value(QStringLiteral("versionId")).toString() },
            { QStringLiteral("versionNumber"),
              map.value(QStringLiteral("versionNumber")).toString() },
        });
    }
    QDir().mkpath(gameDir);
    QSaveFile file(contentSourcesPath(gameDir));
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(array).toJson(QJsonDocument::Compact));
    return file.commit();
}

bool saveContentSource(const QString &gameDir, const ContentSource &source)
{
    if (gameDir.isEmpty() || source.kind.isEmpty() || source.file.isEmpty()
        || source.projectId.isEmpty())
        return false;
    QVariantList list = contentSources(gameDir);
    for (int i = list.size() - 1; i >= 0; --i) {
        const QVariantMap map = list.at(i).toMap();
        if (map.value(QStringLiteral("kind")).toString() == source.kind
            && map.value(QStringLiteral("file")).toString() == source.file)
            list.removeAt(i);
    }
    list.append(QVariantMap {
        { QStringLiteral("kind"), source.kind },
        { QStringLiteral("file"), source.file },
        { QStringLiteral("projectId"), source.projectId },
        { QStringLiteral("versionId"), source.versionId },
        { QStringLiteral("versionNumber"), source.versionNumber },
    });
    return writeContentSources(gameDir, list);
}

bool removeContentSource(const QString &gameDir, const QString &kind, const QString &file)
{
    QVariantList list = contentSources(gameDir);
    bool changed = false;
    for (int i = list.size() - 1; i >= 0; --i) {
        const QVariantMap map = list.at(i).toMap();
        if (map.value(QStringLiteral("kind")).toString() == kind
            && map.value(QStringLiteral("file")).toString() == file) {
            list.removeAt(i);
            changed = true;
        }
    }
    if (!changed)
        return true;
    return writeContentSources(gameDir, list);
}

} // namespace InstanceContent
