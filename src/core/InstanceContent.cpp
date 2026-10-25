#include "core/InstanceContent.h"

#include "core/minecraft/ZipExtractor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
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

} // namespace InstanceContent
