#pragma once

#include <QString>
#include <QStringList>

#include <functional>

namespace ZipWriter {

// Writes the files of a directory into a ZIP archive. The callback can report
// the progress and cancel the operation.
using ProgressCallback = std::function<bool(const QString &relativePath, qint64 bytesWritten,
                                            qint64 totalBytes)>;

// Creates a ZIP archive with the given files. The paths are relative to the
// source directory.
bool write(const QString &archivePath, const QString &sourceDir,
           const QStringList &relativePaths, QString *error,
           const ProgressCallback &progress = {});

// Creates a ZIP archive with all files of a directory.
bool writeDirectory(const QString &archivePath, const QString &sourceDir, QString *error,
                    const ProgressCallback &progress = {});

} // namespace ZipWriter
