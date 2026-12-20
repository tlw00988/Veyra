#pragma once

#include "core/modrinth/ModrinthTypes.h"

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QVariantList>

class DownloadManager;
class ModrinthApi;

// Installs Modrinth mods into an instance and keeps a small index of what is
// installed. Files are verified against the SHA-1/SHA-512 hashes published by
// Modrinth before they are moved into place.
class ModManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    // The progress of the installation. A negative value means that the
    // progress is not known yet.
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString progressText READ progressText NOTIFY progressChanged)

public:
    explicit ModManager(QObject *parent = nullptr);
    ~ModManager() override;

    void setApi(ModrinthApi *api);

    // Installs the given version and its required dependencies into the
    // instance game directory. gameVersion and loaders resolve dependencies
    // that only name a project into the newest compatible version.
    void install(const QString &instanceId, const QString &gameDir,
                 const ModrinthVersion &version, const QString &gameVersion,
                 const QStringList &loaders,
                 const QStringList &includeOptionalProjects = QStringList());

    void cancel();
    void pause();
    void resume();
    bool isPaused() const;
    qint64 bytesPerSecond() const;
    qint64 etaSeconds() const;
    void remove(const QString &instanceId, const QString &gameDir,
                const QString &fileName);


    static QVariantList installedMods(const QString &instanceId, const QString &gameDir);
    static bool importLocalFile(const QString &instanceId, const QString &gameDir,
                                const QString &sourcePath, QString *error = nullptr);

    // Disabling a mod renames its file to "<name>.disabled" so the loader no
    // longer picks it up, without deleting the file or its index entry.
    static bool setModEnabled(const QString &gameDir, const QString &fileName, bool enabled);
    static int setAllModsEnabled(const QString &instanceId, const QString &gameDir, bool enabled);

    // Checks the enabled mods of an instance for missing required dependencies
    // and declared incompatibilities. Each row has the keys "kind"
    // ("missing" or "conflict"), "projectId", "title" and "other".
    static QVariantList modNotices(const QString &instanceId, const QString &gameDir);

    // A flat, preorder dependency tree of the installed mods. Each row has
    // "projectId", "title", "fileName", "versionId", "depth", "relation"
    // ("root", "required", "optional" or "incompatible"), "installed",
    // "enabled" and "missing". Missing dependencies are included as rows so
    // the UI can show and offer to install them.
    static QVariantList dependencyTree(const QString &instanceId, const QString &gameDir);

    bool isBusy() const { return m_busy; }
    QString status() const { return m_status; }
    QString error() const { return m_error; }
    double progress() const { return m_progress; }
    QString progressText() const { return m_progressText; }

    static QString modsDirectory(const QString &gameDir);
    // The index of the installed mods of an instance (shared with the modpack
    // importer).
    static QJsonObject loadIndex(const QString &instanceId);
    static bool saveIndex(const QString &instanceId, const QJsonObject &index);
    static void upsertIndexEntry(const QString &instanceId, const QString &gameDir,
                                 const QVariantMap &entry);
    static QVariantMap modToMap(const QString &fileName, const QString &title,
                                const QString &projectId, const QString &versionId,
                                const QString &versionNumber, const QString &sha1,
                                qint64 size, qint64 installedAt);

signals:
    void busyChanged();
    void statusChanged();
    void errorChanged();
    void progressChanged();
    void installedChanged();
    void logMessage(const QString &message);
    void finished(const QString &instanceId);
    void failed(const QString &error);
    void canceled();

private:
    struct PendingMod
    {
        ModrinthFile file;
        ModrinthVersion version;
    };

    void enqueueVersion(const ModrinthVersion &version);
    void cleanupPendingFiles();
    bool isSafeFileName(const QString &fileName) const;
    void resolveDependencies();
    void onVersionFinished(const ModrinthVersion &version);
    void onProjectVersionsFinished(const QString &projectId,
                                   const QVector<ModrinthVersion> &versions);
    void onApiFailed(const QString &error, const QString &request);
    bool installedProject(const QString &projectId) const;
    void startDownloads();
    void onDownloadFinished();
    void finish();
    void fail(const QString &error);
    void setStatus(const QString &status);
    void setError(const QString &error);
    void setProgress(double value, const QString &text);

    static QString indexPath(const QString &instanceId);
    static bool verifySha512(const QString &path, const QString &expected);

    ModrinthApi *m_api = nullptr;
    DownloadManager *m_downloads = nullptr;
    QString m_instanceId;
    QString m_gameDir;
    // Used to resolve project-level dependencies into a compatible version.
    QString m_gameVersion;
    QStringList m_loaders;
    QVector<PendingMod> m_pending;
    QVector<ModrinthVersion> m_resolutionQueue;
    QSet<QString> m_visited;
    QSet<QString> m_requestedVersions;
    // Project-level dependency lookups in progress and the projects already
    // resolved or installed.
    QSet<QString> m_pendingProjects;
    QSet<QString> m_resolvedProjects;
    QStringList m_incompatible;
    int m_outstandingFetches = 0;
    bool m_busy = false;
    bool m_cancelRequested = false;
    QString m_status;
    QString m_error;
    double m_progress = 0.0;
    QString m_progressText;
    QJsonObject m_index;
    QStringList m_includeOptionalProjects;
};
