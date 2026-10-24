#pragma once

#include <QString>

namespace Paths {

// All launcher-owned data lives below these directories.
// VEYRA_DATA_DIR / VEYRA_CONFIG_DIR exist for development and automated tests.
//
// On Windows the launcher is portable by default (the PCL/HMCL convention):
// when the directory of the executable is writable, the data lives below it
// in <exe>/data; from a read-only location it moves to the per-user AppData.
//
// The layout follows the one of the official launcher:
//
//   <data>/assets/       the resource objects and the asset indexes
//   <data>/libraries/    the libraries of every installed version
//   <data>/versions/     the version jars and the instances
//   <data>/instances/    the metadata of the instances
//
// An instance is a directory in the versions folder that holds the data of the
// game itself (the mods, the worlds, the configuration). The assets, the
// libraries and the version jars are shared and are passed to the game with
// the launch arguments, so an instance does not contain them.
QString dataDir();
QString configDir();
QString cacheDir();
QString logDir();
QString instancesDir();
QString runtimeDir();

// The game data that every instance shares.
QString assetsDir();
QString librariesDir();
QString versionsDir();

// The metadata of an instance.
QString instanceDir(const QString &id);

// The directory of an instance inside the versions folder. The name is the
// name of the instance, cleaned up so that it can be used as a directory.
QString gameDirForName(const QString &name);

// The game directory of an instance, read from its metadata.
QString gameDirOfInstance(const QString &id);

// A directory name that is not used yet. The directory exceptPath is
// ignored, it belongs to the instance itself.
QString uniqueGameDirName(const QString &name, const QString &exceptPath = QString());

// Creates the shared game directories.
bool ensureGameDirs(QString *error = nullptr);

QString ensureDataDirs();
void ensureDir(const QString &path);

} // namespace Paths
