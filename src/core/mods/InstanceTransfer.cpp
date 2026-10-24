#include "core/mods/InstanceTransfer.h"

#include "core/InstanceManager.h"
#include "core/Paths.h"
#include "core/Format.h"
#include "core/minecraft/ZipExtractor.h"
#include "core/minecraft/ZipWriter.h"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QThread>
#include <QThreadPool>
#include <QUuid>

namespace {

QStringList collectFiles(const QString &directory)
{
    QStringList files;
    const QDir root(directory);
    const QFileInfoList entries =
        root.entryInfoList(QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name);
    for (const QFileInfo &entry : entries)
        files.append(entry.fileName());
    return files;
}

bool copyDirectory(const QString &source, const QString &destination, QString *error,
                   const std::function<bool(const QString &, qint64, qint64)> &progress = {},
                   const QStringList &skip = {})
{
    const QDir sourceDir(source);
    if (!sourceDir.exists()) {
        if (error)
            *error = QObject::tr("The instance directory does not exist.");
        return false;
    }
    if (!QDir().mkpath(destination)) {
        if (error)
            *error = QObject::tr("Cannot create %1.").arg(destination);
        return false;
    }

    QFileInfoList entries =
        sourceDir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden,
                                QDir::Name);
    // The shared directories are not copied, the new instance uses the same
    // shared store.
    entries.erase(std::remove_if(entries.begin(), entries.end(),
                                  [&skip](const QFileInfo &info) {
                                      return skip.contains(info.fileName());
                                  }),
                  entries.end());
    qint64 total = 0;
    for (const QFileInfo &entry : entries) {
        if (entry.isFile())
            total += entry.size();
    }

    qint64 copied = 0;
    for (const QFileInfo &entry : entries) {
        const QString target = QDir(destination).filePath(entry.fileName());
        if (entry.isDir()) {
            QString subError;
            if (!copyDirectory(entry.absoluteFilePath(), target, &subError, progress)) {
                if (error)
                    *error = subError;
                return false;
            }
            continue;
        }
        if (!QFile::copy(entry.absoluteFilePath(), target)) {
            if (error)
                *error = QObject::tr("Cannot copy %1.").arg(entry.fileName());
            return false;
        }
        copied += entry.size();
        if (progress && !progress(entry.fileName(), copied, total)) {
            if (error)
                *error = QObject::tr("The operation was canceled.");
            return false;
        }
    }
    return true;
}

} // namespace

InstanceTransfer::InstanceTransfer(QObject *parent)
    : QObject(parent)
{
}

InstanceTransfer::~InstanceTransfer() = default;

void InstanceTransfer::exportInstance(const QString &instanceId, const QString &archivePath)
{
    if (m_running)
        return;

    m_running = true;
    setStatus(tr("Exporting the instance…"));
    setProgress(0.0);
    emit runningChanged();

    QThreadPool::globalInstance()->start([this, instanceId, archivePath] {
        const QString instanceDir = Paths::instanceDir(instanceId);
        const QString gameDir = Paths::gameDirOfInstance(instanceId);
        if (!QFileInfo::exists(gameDir)) {
            fail(tr("The instance directory is missing."));
            return;
        }

        // The archive contains the game directory and the metadata of the
        // instance.
        const QString staging = QDir(Paths::cacheDir()).filePath(QStringLiteral("export/") + instanceId);
        QDir().mkpath(staging);
        QString error;
        if (!copyDirectory(gameDir, staging, &error)) {
            QDir(staging).removeRecursively();
            fail(error);
            return;
        }
        for (const QString &name : {QStringLiteral("instance.json"), QStringLiteral("mods.json"),
                                    QStringLiteral("loader.json")}) {
            const QString source = QDir(instanceDir).filePath(name);
            if (QFileInfo::exists(source))
                QFile::copy(source, QDir(staging).filePath(name));
        }

        const QStringList files = collectFiles(staging);
        bool ok = false;
        ok = ZipWriter::writeDirectory(archivePath, staging, &error,
                                        [this](const QString &, qint64 written, qint64 total) {
                                            if (total > 0)
                                                setProgress(double(written) / double(total));
                                            setProgressText(Format::download(0, 0, written, total));
                                            return true;
                                        });
        QDir(staging).removeRecursively();

        if (!ok) {
            fail(error.isEmpty() ? tr("The instance could not be exported.") : error);
            return;
        }
        finish(instanceId);
    });
}

void InstanceTransfer::importInstance(const QString &archivePath, const QString &name)
{
    if (m_running)
        return;

    m_running = true;
    setStatus(tr("Importing the instance…"));
    setProgress(0.0);
    emit runningChanged();

    QThreadPool::globalInstance()->start([this, archivePath, name] {
        const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString instanceDir = Paths::instanceDir(id);
        const QString staging = QDir(Paths::cacheDir()).filePath(QStringLiteral("import/") + id);
        QDir().mkpath(staging);

        QString error;
        if (!ZipExtractor::extract(archivePath, staging, &error)) {
            QDir(staging).removeRecursively();
            fail(error.isEmpty() ? tr("The archive could not be read.") : error);
            return;
        }

        // The metadata of the exported instance decides the version.
        QJsonObject manifest;
        QFile manifestFile(QDir(staging).filePath(QStringLiteral("instance.json")));
        if (manifestFile.open(QIODevice::ReadOnly)) {
            manifest = QJsonDocument::fromJson(manifestFile.readAll()).object();
        }
        // The metadata files do not belong into the game directory: the mod
        // index and the loader profile are read from the metadata directory
        // of the new instance, nothing else knows about the copies.
        QFile::remove(QDir(staging).filePath(QStringLiteral("instance.json")));
        QDir().mkpath(Paths::instanceDir(id));
        for (const QString &name : {QStringLiteral("mods.json"),
                                    QStringLiteral("loader.json")}) {
            const QString source = QDir(staging).filePath(name);
            if (QFileInfo::exists(source))
                QFile::rename(source, QDir(Paths::instanceDir(id)).filePath(name));
        }

        const QString instanceName = name.trimmed().isEmpty()
            ? manifest.value(QStringLiteral("name")).toString()
            : name.trimmed();
        const QString gameDir =
            Paths::gameDirForName(Paths::uniqueGameDirName(instanceName));
        QDir().mkpath(gameDir);
        QString copyError;
        if (!copyDirectory(staging, gameDir, &copyError)) {
            QDir(staging).removeRecursively();
            fail(copyError);
            return;
        }
        QDir(staging).removeRecursively();

        const QString versionId = manifest.value(QStringLiteral("minecraftVersion")).toString();
        const QString versionType = manifest.value(QStringLiteral("versionType")).toString();
        const QString javaPath = manifest.value(QStringLiteral("javaPath")).toString();
        const QString loaderType = manifest.value(QStringLiteral("loaderType")).toString();
        const QString loaderVersion = manifest.value(QStringLiteral("loaderVersion")).toString();

        if (versionId.isEmpty()) {
            fail(tr("The archive does not contain a Minecraft version."));
            return;
        }

        // Write the manifest of the new instance.
        QJsonObject record = manifest;
        record.insert(QStringLiteral("id"), id);
        record.insert(QStringLiteral("name"),
                      instanceName.isEmpty() ? tr("Minecraft %1").arg(versionId) : instanceName);
        record.insert(QStringLiteral("gameDir"), gameDir);
        record.insert(QStringLiteral("javaPath"), javaPath);
        record.insert(QStringLiteral("loaderType"), loaderType);
        record.insert(QStringLiteral("loaderVersion"), loaderVersion);
        record.insert(QStringLiteral("launchVersionId"),
                      manifest.value(QStringLiteral("launchVersionId")).toString());
        record.insert(QStringLiteral("createdAt"),
                      static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
        record.insert(QStringLiteral("lastPlayedAt"), 0);

        QFile target(QDir(instanceDir).filePath(QStringLiteral("instance.json")));
        if (!target.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            fail(tr("Cannot store the instance manifest: %1").arg(target.errorString()));
            return;
        }
        target.write(QJsonDocument(record).toJson(QJsonDocument::Indented));
        target.close();

        setProgress(1.0);
        finish(id);
    });
}

void InstanceTransfer::duplicateInstance(const QString &instanceId, const QString &name)
{
    if (m_running)
        return;

    m_running = true;
    setStatus(tr("Copying the instance…"));
    setProgress(0.0);
    emit runningChanged();

    QThreadPool::globalInstance()->start([this, instanceId, name] {
        const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString source = Paths::gameDirOfInstance(instanceId);
        QDir().mkpath(Paths::instanceDir(id));

        // Copy the metadata of the instance.
        QJsonObject manifest;
        QFile manifestFile(QDir(Paths::instanceDir(instanceId))
                               .filePath(QStringLiteral("instance.json")));
        if (manifestFile.open(QIODevice::ReadOnly))
            manifest = QJsonDocument::fromJson(manifestFile.readAll()).object();

        const QString instanceName = name.trimmed().isEmpty()
            ? tr("%1 (copy)").arg(manifest.value(QStringLiteral("name")).toString())
            : name.trimmed();
        const QString destination =
            Paths::gameDirForName(Paths::uniqueGameDirName(instanceName));

        QString error;
        if (!copyDirectory(source, destination, &error,
                           [this](const QString &, qint64 written, qint64 total) {
                               if (total > 0)
                                   setProgress(double(written) / double(total));
                               setProgressText(Format::download(0, 0, written, total));
                               return true;
                           })) {
            QDir(destination).removeRecursively();
            fail(error);
            return;
        }

        manifest.insert(QStringLiteral("id"), id);
        manifest.insert(QStringLiteral("name"), instanceName);
        manifest.insert(QStringLiteral("gameDir"), destination);
        manifest.insert(QStringLiteral("createdAt"),
                        static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
        manifest.insert(QStringLiteral("lastPlayedAt"), 0);

        QFile target(QDir(Paths::instanceDir(id)).filePath(QStringLiteral("instance.json")));
        if (!target.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            fail(tr("Cannot store the instance manifest: %1").arg(target.errorString()));
            return;
        }
        target.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented));
        target.close();

        for (const QString &fileName : {QStringLiteral("mods.json"),
                                        QStringLiteral("loader.json")}) {
            const QString sourceFile = QDir(Paths::instanceDir(instanceId)).filePath(fileName);
            if (QFileInfo::exists(sourceFile))
                QFile::copy(sourceFile, QDir(Paths::instanceDir(id)).filePath(fileName));
        }

        setProgress(1.0);
        finish(id);
    });
}

void InstanceTransfer::setStatus(const QString &status)
{
    // The export/import/copy runs on a pool thread; the state that the GUI
    // thread reads is only ever touched on the object's own thread.
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, status] { setStatus(status); },
                                  Qt::QueuedConnection);
        return;
    }
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void InstanceTransfer::setProgress(double value)
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, value] { setProgress(value); },
                                  Qt::QueuedConnection);
        return;
    }
    if (qFuzzyCompare(m_progress, value))
        return;
    m_progress = value;
    emit progressChanged();
}

void InstanceTransfer::setProgressText(const QString &text)
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, text] { setProgressText(text); },
                                  Qt::QueuedConnection);
        return;
    }
    if (m_progressText == text)
        return;
    m_progressText = text;
    emit progressChanged();
}

void InstanceTransfer::finish(const QString &instanceId)
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, instanceId] { finish(instanceId); },
                                  Qt::QueuedConnection);
        return;
    }
    m_running = false;
    setStatus(tr("Done."));
    emit runningChanged();
    emit finished(instanceId);
}

void InstanceTransfer::fail(const QString &error)
{
    if (QThread::currentThread() != thread()) {
        QMetaObject::invokeMethod(this, [this, error] { fail(error); },
                                  Qt::QueuedConnection);
        return;
    }
    m_running = false;
    setStatus({});
    emit runningChanged();
    emit failed(error);
}
