#include "core/minecraft/ZipExtractor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileInfo>
#include <QtEndian>

#include <zlib.h>

#include <functional>

namespace {

constexpr quint32 kEndOfCentralDirectory = 0x06054b50;
constexpr quint32 kCentralDirectoryHeader = 0x02014b50;
constexpr quint32 kLocalFileHeader = 0x04034b50;

quint16 readU16(const QByteArray &data, qsizetype offset)
{
    if (offset + 2 > data.size())
        return 0;
    return qFromLittleEndian<quint16>(reinterpret_cast<const uchar *>(data.constData() + offset));
}

quint32 readU32(const QByteArray &data, qsizetype offset)
{
    if (offset + 4 > data.size())
        return 0;
    return qFromLittleEndian<quint32>(reinterpret_cast<const uchar *>(data.constData() + offset));
}

bool safeEntryPath(const QString &name, QString *clean)
{
    if (name.isEmpty())
        return false;
    QString normalized = name;
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (normalized.startsWith(QLatin1Char('/')) || normalized.startsWith(QLatin1String("../")))
        return false;
    // A Windows drive letter makes the cleaned path absolute on Windows;
    // QDir::filePath() would return it unchanged instead of placing it below
    // the destination directory.
    if (normalized.size() >= 2 && normalized.at(1) == QLatin1Char(':')
        && normalized.at(0).isLetter())
        return false;
    const QString result = QDir::cleanPath(normalized);
    if (result == QLatin1String("..") || result.startsWith(QLatin1String("../"))
        || result.contains(QLatin1String("/../"))) {
        return false;
    }
    *clean = result;
    return true;
}

struct Entry
{
    QString name;      // cleaned path inside the archive
    QByteArray bytes;  // uncompressed content
};

// Walks the central directory and hands every entry to the callback. The
// callback returns false to stop the iteration.
bool forEachEntry(const QString &archivePath, bool skipMetaInf,
                  const std::function<bool(const Entry &, QString *)> &callback,
                  QString *error)
{
    QFile archive(archivePath);
    if (!archive.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("Cannot open %1: %2").arg(archivePath, archive.errorString());
        return false;
    }

    const qint64 archiveSize = archive.size();
    if (archiveSize < 22) {
        if (error)
            *error = QStringLiteral("%1 is not a valid ZIP archive.").arg(archivePath);
        return false;
    }

    const qint64 tailSize = qMin<qint64>(archiveSize, 65557);
    archive.seek(archiveSize - tailSize);
    const QByteArray tail = archive.read(tailSize);
    qsizetype eocd = -1;
    for (qsizetype i = tail.size() - 22; i >= 0; --i) {
        if (readU32(tail, i) == kEndOfCentralDirectory) {
            eocd = i;
            break;
        }
    }
    if (eocd < 0) {
        if (error)
            *error = QStringLiteral("ZIP central directory not found in %1.").arg(archivePath);
        return false;
    }

    const quint16 entryCount = readU16(tail, eocd + 10);
    const quint32 centralOffset = readU32(tail, eocd + 16);
    if (centralOffset >= static_cast<quint32>(archiveSize)) {
        if (error)
            *error = QStringLiteral("Invalid ZIP central directory in %1.").arg(archivePath);
        return false;
    }

    qint64 centralPosition = centralOffset;
    for (quint16 i = 0; i < entryCount; ++i) {
        archive.seek(centralPosition);
        const QByteArray header = archive.read(46);
        if (header.size() != 46 || readU32(header, 0) != kCentralDirectoryHeader) {
            if (error)
                *error = QStringLiteral("Corrupt ZIP entry in %1.").arg(archivePath);
            return false;
        }

        const quint16 flags = readU16(header, 8);
        const quint16 method = readU16(header, 10);
        const quint32 expectedCrc = readU32(header, 16);
        const quint32 compressedSize = readU32(header, 20);
        const quint32 uncompressedSize = readU32(header, 24);
        const quint16 nameLength = readU16(header, 28);
        const quint16 extraLength = readU16(header, 30);
        const quint16 commentLength = readU16(header, 32);
        const quint32 localOffset = readU32(header, 42);
        const QByteArray nameBytes = archive.read(nameLength);
        centralPosition += 46 + nameLength + extraLength + commentLength;
        archive.seek(archive.pos() + extraLength + commentLength);

        const QString rawName = QString::fromUtf8(nameBytes);
        QString cleanName;
        if (!safeEntryPath(rawName, &cleanName)) {
            if (error)
                *error = QStringLiteral("Unsafe ZIP entry '%1' in %2.").arg(rawName, archivePath);
            return false;
        }
        // QDir::cleanPath removes trailing separators, so test the raw name.
        if (rawName.endsWith(QLatin1Char('/')) || rawName.endsWith(QLatin1Char('\\')))
            continue;
        if (skipMetaInf && (cleanName == QLatin1String("META-INF")
                            || cleanName.startsWith(QLatin1String("META-INF/")))) {
            continue;
        }
        if (flags & 0x0001) {
            if (error)
                *error = QStringLiteral("Encrypted ZIP entries are not supported: %1")
                             .arg(archivePath);
            return false;
        }

        QByteArray compressed;
        if (compressedSize > static_cast<quint32>(archiveSize)) {
            if (error)
                *error = QStringLiteral("Corrupt ZIP entry size in %1.").arg(archivePath);
            return false;
        }

        if (localOffset + 30 > static_cast<quint32>(archiveSize)) {
            if (error)
                *error = QStringLiteral("Corrupt ZIP local header in %1.").arg(archivePath);
            return false;
        }
        archive.seek(localOffset);
        const QByteArray localHeader = archive.read(30);
        if (localHeader.size() != 30 || readU32(localHeader, 0) != kLocalFileHeader) {
            if (error)
                *error = QStringLiteral("Corrupt ZIP local header in %1.").arg(archivePath);
            return false;
        }
        const quint16 localNameLength = readU16(localHeader, 26);
        const quint16 localExtraLength = readU16(localHeader, 28);
        const qint64 dataOffset = localOffset + 30 + localNameLength + localExtraLength;
        archive.seek(dataOffset);
        compressed = archive.read(compressedSize);

        if (compressed.size() != static_cast<int>(compressedSize)) {
            if (error)
                *error = QStringLiteral("Truncated ZIP entry '%1' in %2.").arg(rawName, archivePath);
            return false;
        }

        QByteArray output;
        if (method == 0) {
            output = compressed;
        } else if (method == 8) {
            output.resize(uncompressedSize);
            z_stream stream{};
            stream.next_in = reinterpret_cast<Bytef *>(compressed.data());
            stream.avail_in = static_cast<uInt>(compressed.size());
            stream.next_out = reinterpret_cast<Bytef *>(output.data());
            stream.avail_out = static_cast<uInt>(output.size());

            if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
                if (error)
                    *error = QStringLiteral("Cannot initialize zlib for %1.").arg(archivePath);
                return false;
            }
            const int result = inflate(&stream, Z_FINISH);
            inflateEnd(&stream);
            if (result != Z_STREAM_END) {
                if (error)
                    *error = QStringLiteral("Cannot decompress '%1' in %2.").arg(rawName, archivePath);
                return false;
            }
            output.resize(static_cast<int>(stream.total_out));
        } else {
            if (error)
                *error = QStringLiteral("Unsupported ZIP compression method %1 in %2.")
                             .arg(method)
                             .arg(archivePath);
            return false;
        }

        if (output.size() != static_cast<int>(uncompressedSize)) {
            if (error)
                *error = QStringLiteral("Size mismatch for '%1' in %2.").arg(rawName, archivePath);
            return false;
        }
        if (crc32(0L, reinterpret_cast<const Bytef *>(output.constData()),
                  static_cast<uInt>(output.size()))
            != expectedCrc) {
            if (error)
                *error = QStringLiteral("CRC mismatch for '%1' in %2.").arg(rawName, archivePath);
            return false;
        }

        Entry entry;
        entry.name = cleanName;
        entry.bytes = output;
        if (!callback(entry, error))
            return false;
    }

    return true;
}

bool writeEntry(const QString &destinationDir, const QString &relativePath,
                const QByteArray &content, QString *error)
{
    const QString target = QDir(destinationDir).filePath(relativePath);
    QDir().mkpath(QFileInfo(target).absolutePath());

    // Never follow a symlink planted in the destination directory.
    const QFileInfo targetInfo(target);
    if (targetInfo.isSymLink()) {
        if (error)
            *error = QStringLiteral("Refusing to overwrite symlink %1.").arg(target);
        return false;
    }

    QFile outFile(target);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("Cannot write %1: %2").arg(target, outFile.errorString());
        return false;
    }
    if (outFile.write(content) != content.size()) {
        if (error)
            *error = QStringLiteral("Cannot write %1: %2").arg(target, outFile.errorString());
        return false;
    }
    return true;
}

} // namespace

namespace ZipExtractor {

bool extract(const QString &archivePath, const QString &destinationDir, QString *error,
             bool skipMetaInf)
{
    return forEachEntry(
        archivePath, skipMetaInf,
        [destinationDir, error](const Entry &entry, QString *innerError) {
            return writeEntry(destinationDir, entry.name, entry.bytes, innerError);
        },
        error);
}

bool extractSubdirectory(const QString &archivePath, const QString &prefix,
                          const QString &destinationDir, QString *error, bool skipMetaInf)
{
    QString normalized = prefix;
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (!normalized.endsWith(QLatin1Char('/')))
        normalized += QLatin1Char('/');

    return forEachEntry(
        archivePath, skipMetaInf,
        [normalized, destinationDir, error](const Entry &entry, QString *innerError) {
            if (!entry.name.startsWith(normalized))
                return true;
            const QString relative = entry.name.mid(normalized.size());
            if (relative.isEmpty())
                return true;
            return writeEntry(destinationDir, relative, entry.bytes, innerError);
        },
        error);
}

bool listEntries(const QString &archivePath, QStringList *names, QString *error)
{
    QStringList result;
    const bool ok = forEachEntry(
        archivePath, false,
        [&result](const Entry &entry, QString *) {
            result.append(entry.name);
            return true;
        },
        error);
    if (!ok)
        return false;
    if (names)
        *names = result;
    return true;
}

bool readEntry(const QString &archivePath, const QString &entryName, QByteArray *out,
               QString *error)
{
    bool found = false;
    QByteArray content;
    const QString wanted = QDir::cleanPath(entryName);

    const bool ok = forEachEntry(
        archivePath, false,
        [&found, &content, wanted](const Entry &entry, QString *) {
            if (entry.name == wanted) {
                found = true;
                content = entry.bytes;
                return false; // stop the iteration
            }
            return true;
        },
        error);
    if (found) {
        if (out)
            *out = content;
        return true;
    }
    if (!ok)
        return false;
    if (error)
        *error = QStringLiteral("'%1' is not part of %2.").arg(entryName, archivePath);
    return false;
}

} // namespace ZipExtractor
