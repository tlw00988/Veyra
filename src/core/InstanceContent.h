#pragma once

#include <QJsonArray>
#include <QVector>

#include <QString>
#include <QStringList>

// Management of the per-instance content that the game reads from plain
// files: resource packs (with their enabled state from options.txt) and the
// data packs of a world (their enable state lives in level.dat and is left
// to the game).
namespace InstanceContent {

struct ResourcePackInfo
{
    // The file (or directory) name inside resourcepacks/, e.g. "pack.zip".
    QString file;
    // The entry this pack is known as in the options.txt list: zips are
    // prefixed with "file/", directories use their plain name.
    QString entry;
    bool enabled = false;
    bool directory = false;
    // From the pack.mcmeta inside the pack; empty when none could be read.
    QString description;
    int packFormat = 0;
};

// The enabled packs, in options.txt order. The order is the application
// order: a later entry overrides an earlier one (in the game's resource
// pack screen the top of the list is the end of this array).
QJsonArray readEnabledPackList(const QString &gameDir);

// Writes the enabled list back to options.txt. Every other line of the
// file is preserved byte for byte; a malformed resourcePacks line is left
// untouched (returns false).
bool writeEnabledPackList(const QString &gameDir, const QJsonArray &packs);

QVector<ResourcePackInfo> resourcePacks(const QString &gameDir);

// A generic listing of a pack folder (shaderpacks for example) without any
// enabled state: name, whether it is a folder, and the pack.mcmeta contents.
struct PlainPackInfo
{
    QString file;
    bool directory = false;
    QString description;
    int packFormat = 0;
};

QVector<PlainPackInfo> plainPacks(const QString &gameDir, const QString &subdir);

bool setResourcePackEnabled(const QString &gameDir, const QString &file, bool enabled);

// offset +1 moves the pack one entry towards the end of the array (higher
// priority in the game), -1 towards the front.
bool moveResourcePack(const QString &gameDir, const QString &file, int offset);

// The worlds of an instance (the directories below saves/).
QStringList worlds(const QString &gameDir);

struct DatapackInfo
{
    QString file;
    bool enabled = true; // a datapack in the "disabled" folder is not active
};

// The data packs of a world: the entries of <world>/datapacks (enabled) and
// of its "disabled" sub folder (not enabled).
QVector<DatapackInfo> datapacks(const QString &gameDir, const QString &world);

// Copies a pack archive into <gameDir>/<subdir> ("resourcepacks" or
// "datapacks"). Returns false when the source does not exist or the copy
// fails.
bool importPack(const QString &gameDir, const QString &subdir, const QString &sourcePath);

// Deletes a pack file (or directory) below <gameDir>/<subdir>; a resource
// pack is also taken out of the options.txt list.
bool removePack(const QString &gameDir, const QString &subdir, const QString &file);

} // namespace InstanceContent
