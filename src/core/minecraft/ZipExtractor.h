#pragma once

#include <QByteArray>
#include <QString>

namespace ZipExtractor {

// Extracts a ZIP archive into destinationDir. Rejects absolute paths and
// entries escaping the destination. Verifies size and CRC-32 of each entry.
bool extract(const QString &archivePath, const QString &destinationDir, QString *error,
             bool skipMetaInf = true);

// Extracts only the entries below prefix (for example "overrides/") into
// destinationDir. The prefix is stripped from the target paths.
bool extractSubdirectory(const QString &archivePath, const QString &prefix,
                          const QString &destinationDir, QString *error,
                          bool skipMetaInf = true);

// Lists the names of all entries in a ZIP archive.
bool listEntries(const QString &archivePath, QStringList *names, QString *error);

// Reads a single entry from a ZIP archive.
bool readEntry(const QString &archivePath, const QString &entryName, QByteArray *out,
               QString *error);

} // namespace ZipExtractor
