#include "core/minecraft/ZipWriter.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QtEndian>

#include <zlib.h>

namespace {

void appendU16(QByteArray *target, quint16 value)
{
    target->append(char(value & 0xFF));
    target->append(char((value >> 8) & 0xFF));
}

void appendU32(QByteArray *target, quint32 value)
{
    target->append(char(value & 0xFF));
    target->append(char((value >> 8) & 0xFF));
    target->append(char((value >> 16) & 0xFF));
    target->append(char((value >> 24) & 0xFF));
}

// Deflates the data with the raw deflate format that ZIP expects.
QByteArray deflateRaw(const QByteArray &data, bool *ok)
{
    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8,
                     Z_DEFAULT_STRATEGY)
        != Z_OK) {
        *ok = false;
        return {};
    }
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    stream.avail_in = static_cast<uInt>(data.size());

    QByteArray output;
    output.resize(data.size() + data.size() / 100 + 64);
    stream.next_out = reinterpret_cast<Bytef *>(output.data());
    stream.avail_out = static_cast<uInt>(output.size());

    const int result = deflate(&stream, Z_FINISH);
    deflateEnd(&stream);
    if (result != Z_STREAM_END) {
        *ok = false;
        return {};
    }
    output.resize(static_cast<int>(stream.total_out));
    *ok = true;
    return output;
}

quint32 crc32Of(const QByteArray &data)
{
    return static_cast<quint32>(
        crc32(0L, reinterpret_cast<const Bytef *>(data.constData()),
              static_cast<uInt>(data.size())));
}

} // namespace

namespace ZipWriter {

bool write(const QString &archivePath, const QString &sourceDir,
           const QStringList &relativePaths, QString *error,
           const ProgressCallback &progress)
{
    QFile archive(archivePath);
    if (!archive.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("Cannot create %1: %2").arg(archivePath, archive.errorString());
        return false;
    }

    qint64 totalBytes = 0;
    for (const QString &relative : relativePaths)
        totalBytes += QFileInfo(QDir(sourceDir).filePath(relative)).size();

    QByteArray central;
    quint32 offset = 0;
    qint64 written = 0;
    quint32 entryCount = 0;
    const auto writeBlock = [&archive, &archivePath, error](const QByteArray &block) -> bool {
        if (archive.write(block) == block.size())
            return true;
        if (error)
            *error = QStringLiteral("Cannot write %1: %2").arg(archivePath,
                                                                archive.errorString());
        return false;
    };

    for (const QString &relative : relativePaths) {
        const QString absolute = QDir(sourceDir).filePath(relative);
        QFileInfo info(absolute);
        if (!info.isFile())
            continue;

        QFile input(absolute);
        if (!input.open(QIODevice::ReadOnly)) {
            if (error)
                *error = QStringLiteral("Cannot read %1: %2").arg(absolute, input.errorString());
            return false;
        }
        const QByteArray data = input.readAll();
        input.close();

        bool ok = false;
        const QByteArray compressed = deflateRaw(data, &ok);
        if (!ok) {
            if (error)
                *error = QStringLiteral("Cannot compress %1.").arg(relative);
            return false;
        }
        // Store the file uncompressed when the compression did not help.
        const bool useDeflate = compressed.size() < data.size();
        const QByteArray &payload = useDeflate ? compressed : data;
        const quint16 method = useDeflate ? 8 : 0;
        const quint32 crc = crc32Of(data);

        const QByteArray name = relative.toUtf8();

        QByteArray local;
        local.append(QByteArray::fromHex("504b0304"));
        appendU16(&local, 20);                                   // version needed
        appendU16(&local, 0);                                    // flags
        appendU16(&local, method);
        appendU16(&local, 0);                                    // time
        appendU16(&local, 0);                                    // date
        appendU32(&local, crc);
        appendU32(&local, static_cast<quint32>(payload.size()));
        appendU32(&local, static_cast<quint32>(data.size()));
        appendU16(&local, static_cast<quint16>(name.size()));
        appendU16(&local, 0);                                    // extra length
        local.append(name);
        local.append(payload);
        if (!writeBlock(local))
            return false;

        central.append(QByteArray::fromHex("504b0102"));
        appendU16(&central, 20);                                 // version made by
        appendU16(&central, 20);                                 // version needed
        appendU16(&central, 0);                                  // flags
        appendU16(&central, method);
        appendU16(&central, 0);                                  // time
        appendU16(&central, 0);                                  // date
        appendU32(&central, crc);
        appendU32(&central, static_cast<quint32>(payload.size()));
        appendU32(&central, static_cast<quint32>(data.size()));
        appendU16(&central, static_cast<quint16>(name.size()));
        appendU16(&central, 0);                                  // extra length
        appendU16(&central, 0);                                  // comment length
        appendU16(&central, 0);                                  // disk number
        appendU16(&central, 0);                                  // internal attributes
        appendU32(&central, 0);                                  // external attributes
        appendU32(&central, offset);                             // local header offset
        central.append(name);

        offset += static_cast<quint32>(local.size());
        written += data.size();
        ++entryCount;

        if (progress && !progress(relative, written, totalBytes)) {
            if (error)
                *error = QStringLiteral("The export was canceled.");
            return false;
        }
    }

    // The end of the central directory counts the entries that were actually
    // written, not the entries that were requested.
    if (entryCount > 0xFFFF) {
        if (error)
            *error = QStringLiteral("Too many files for a ZIP archive.");
        return false;
    }

    QByteArray eocd;
    eocd.append(QByteArray::fromHex("504b0506"));
    appendU16(&eocd, 0);
    appendU16(&eocd, 0);
    appendU16(&eocd, static_cast<quint16>(entryCount));
    appendU16(&eocd, static_cast<quint16>(entryCount));
    appendU32(&eocd, static_cast<quint32>(central.size()));
    appendU32(&eocd, offset);
    appendU16(&eocd, 0);

    if (!writeBlock(central) || !writeBlock(eocd))
        return false;
    archive.close();
    if (archive.error() != QFileDevice::NoError) {
        if (error)
            *error = QStringLiteral("Cannot write %1: %2").arg(archivePath, archive.errorString());
        return false;
    }
    return true;
}

bool writeDirectory(const QString &archivePath, const QString &sourceDir, QString *error,
                    const ProgressCallback &progress)
{
    const QDir root(sourceDir);
    if (!root.exists()) {
        if (error)
            *error = QStringLiteral("The directory %1 does not exist.").arg(sourceDir);
        return false;
    }

    // Every file below the source directory, at any depth: the game data of
    // an instance (worlds, nested configurations) lives in deep trees.
    QStringList files;
    QDirIterator it(sourceDir, QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        files.append(root.relativeFilePath(it.filePath()));
    }
    files.sort();

    return write(archivePath, sourceDir, files, error, progress);
}

} // namespace ZipWriter
