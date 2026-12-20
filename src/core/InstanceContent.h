#pragma once

#include <QJsonArray>
#include <QVariantList>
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

// Path of the pack.png of a pack extracted into the cache directory (empty
// when the pack has no preview image).
QString extractPackPreview(const QString &gameDir, const QString &subdir,
                           const QString &file);

// Shader packs are listed like resource packs but their selection is a single
// entry in options.txt ("shaderPack:..."); their settings live in an optional
// <pack>.txt next to the pack.
struct ShaderPackInfo
{
    QString file;
    bool directory = false;
    QString description;
    int packFormat = 0;
    bool enabled = false;
    bool hasConfig = false;
};

QVector<ShaderPackInfo> shaderPacks(const QString &gameDir);
bool setShaderPackEnabled(const QString &gameDir, const QString &file, bool enabled);
QString shaderPackConfig(const QString &gameDir, const QString &file);
bool writeShaderPackConfig(const QString &gameDir, const QString &file,
                           const QString &content);

// The worlds of an instance (the directories below saves/).
QStringList worlds(const QString &gameDir);
bool renameWorld(const QString &gameDir, const QString &world, const QString &newName);
bool deleteWorld(const QString &gameDir, const QString &world);
// Packs a world directory into a zip archive; the entries are stored below
// "<world>/" so a restore can recover the name.
bool backupWorld(const QString &gameDir, const QString &world, const QString &archivePath,
                 QString *error = nullptr);
// Restores a world archive created by backupWorld (or any zip whose entries
// live below a single top-level directory). Refuses to overwrite an existing
// world.
bool restoreWorld(const QString &gameDir, const QString &archivePath,
                  QString *restoredName = nullptr, QString *error = nullptr);
bool importWorldFolder(const QString &gameDir, const QString &sourceDir,
                       QString *importedName = nullptr, QString *error = nullptr);

struct DatapackInfo
{
    QString file;
    bool enabled = true; // a datapack in the "disabled" folder is not active
};

// The data packs of a world: the entries of <world>/datapacks (enabled) and
// of its "disabled" sub folder (not enabled).
QVector<DatapackInfo> datapacks(const QString &gameDir, const QString &world);

// Moves a data pack between <world>/datapacks and its "disabled" folder.
// file is the name shown by datapacks(), including the "disabled/" prefix
// for a disabled pack.
bool setDatapackEnabled(const QString &gameDir, const QString &world, const QString &file,
                        bool enabled);

// Copies a pack archive into <gameDir>/<subdir> ("resourcepacks" or
// "datapacks"). Returns false when the source does not exist or the copy
// fails.
bool importPack(const QString &gameDir, const QString &subdir, const QString &sourcePath);

// Deletes a pack file (or directory) below <gameDir>/<subdir>; a resource
// pack is also taken out of the options.txt list.
bool removePack(const QString &gameDir, const QString &subdir, const QString &file);

// Modrinth source metadata of installed content packs (shader packs, data
// packs and resource packs). file is relative to the game directory, for
// example "shaderpacks/Complementary.zip" or
// "saves/World/datapacks/foo.zip".
struct ContentSource
{
    QString kind;        // "shader", "datapack" or "resourcepack"
    QString file;        // relative to gameDir
    QString projectId;
    QString versionId;
    QString versionNumber;
};

QVariantList contentSources(const QString &gameDir);
bool saveContentSource(const QString &gameDir, const ContentSource &source);
bool removeContentSource(const QString &gameDir, const QString &kind, const QString &file);

} // namespace InstanceContent
