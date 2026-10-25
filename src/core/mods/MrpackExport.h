#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

// Writes a Modrinth modpack (.mrpack) from an instance. The mods that are
// known to Modrinth (their version id is in the mod index) are exported as
// download references in modrinth.index.json — the pack stays small and the
// files are hash-verified on import. Only what Modrinth cannot serve (the
// configuration, the local packs, mods without a project) is packed into
// overrides/.
namespace MrpackExport {

struct FileEntry
{
    // The path inside the pack, e.g. "mods/sodium-0.6.jar".
    QString path;
    QString url;
    QString sha1;
    QString sha512;
    qint64 size = 0;
};

// The modrinth.index.json of the pack.
QByteArray buildIndexJson(const QString &name, const QString &versionId,
                          const QString &minecraftVersion, const QString &loaderType,
                          const QString &loaderVersion, const QVector<FileEntry> &files);

// The game-directory entries that become overrides: everything except the
// personal data (saves, logs, statistics) and the mods that are exported as
// download references (their files must not be packed twice).
QStringList collectOverridePaths(const QString &gameDir,
                                 const QStringList &downloadedModFiles);

// Writes the archive: modrinth.index.json plus the override files below
// overrides/. Synchronous — the overrides of a pack are small.
bool write(const QString &archivePath, const QByteArray &indexJson,
           const QString &gameDir, const QStringList &overridePaths, QString *error);

} // namespace MrpackExport
