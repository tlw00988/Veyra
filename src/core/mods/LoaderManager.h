#pragma once

#include "core/minecraft/DownloadManager.h"
#include "core/mods/LoaderProfile.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QVariantList>

class QNetworkAccessManager;
class QNetworkReply;
class QProcess;

// Installs the Fabric, Quilt, Forge or NeoForge mod loader into an instance
// and manages the loader profile used when the game is launched.
//
// Fabric and Quilt publish a launch profile that is merged into the vanilla
// version. Forge and NeoForge ship an installer that has to be executed; it
// creates its own version JSON which inherits the vanilla version.
class LoaderManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    // The progress of the installation. A negative value means that the
    // progress is not known yet.
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString progressText READ progressText NOTIFY progressChanged)
    // The loader that is installed or installed right now.
    Q_PROPERTY(QString type READ type NOTIFY typeChanged)
    // The log of the official installer, it explains a failed installation.
    Q_PROPERTY(QString installerLog READ installerLog NOTIFY installerLogChanged)
    Q_PROPERTY(bool installerLogAvailable READ installerLogAvailable
                   NOTIFY installerLogChanged)
    Q_PROPERTY(QString installerLogPath READ installerLogPath NOTIFY installerLogChanged)

public:
    explicit LoaderManager(QObject *parent = nullptr);
    ~LoaderManager() override;

    // Loads the available loader versions for a Minecraft version.
    void loadVersions(const QString &type, const QString &gameVersion);

    // Installs the loader into the instance. For Forge and NeoForge the
    // official installer is executed, which needs a Java runtime.
    void install(const QString &type, const QString &gameVersion, const QString &loaderVersion,
                 const QString &instanceId, const QString &gameDir,
                 const QString &javaPath = QString());

    void cancel();
    void pause();
    void resume();
    bool isPaused() const;
    qint64 bytesPerSecond() const;
    qint64 etaSeconds() const;
    void removeLoader(const QString &instanceId);
    // The game directory of the instance, used to find the installer log.
    void setGameDir(const QString &gameDir) { m_gameDir = gameDir; }
    // The proxy that the installer uses (empty: the proxy of the environment).
    void setProxyUrl(const QString &url) { m_proxyUrl = url; }

    QString type() const { return m_type; }
    QString loaderVersion() const { return m_loaderVersion; }
    QString gameVersion() const { return m_gameVersion; }
    // The version JSON that has to be launched. It differs from the Minecraft
    // version for Forge and NeoForge.
    QString launchVersionId() const { return m_launchVersionId; }
    bool isBusy() const { return m_busy; }
    bool isRunning() const { return m_busy; }
    QString status() const { return m_status; }
    QString error() const { return m_error; }
    double progress() const { return m_progress; }
    QString progressText() const { return m_progressText; }
    QString installerLog() const;
    bool installerLogAvailable() const
    {
        return !m_installerLogPath.isEmpty() && m_installerLogFailed;
    }
    QString installerLogPath() const { return m_installerLogPath; }

    static QString profilePath(const QString &instanceId);
    static LoaderProfile loadProfile(const QString &instanceId);

    // The URL of the official installer of a loader version.
    static QString installerUrl(const QString &type, const QString &loaderVersion);
    // The library downloads described by the install_profile.json packed into
    // a Forge/NeoForge installer. The installer checks <gameDir>/libraries
    // first and skips every file it finds there, so pre-fetching them through
    // the mirrors lets the installer run without downloading from the official
    // maven hosts itself.
    static QVector<DownloadRequest> installerLibraryRequests(const QByteArray &installProfile,
                                                             const QString &gameDir,
                                                             QString *error = nullptr);
    // Parses a maven-metadata.xml and returns the versions that belong to a
    // Minecraft version.
    static QVariantList parseMavenVersions(const QByteArray &xml, const QString &type,
                                           const QString &gameVersion);
    // The Minecraft version a NeoForge version belongs to ("21.1.90" -> 1.21.1).
    static QString minecraftVersionOfNeoForge(const QString &loaderVersion);

signals:
    void busyChanged();
    void statusChanged();
    void errorChanged();
    void progressChanged();
    void typeChanged();
    void installerLogChanged();
    void versionsReady(const QString &type, const QVariantList &versions);
    void logMessage(const QString &message);
    void finished(const QString &instanceId);
    void failed(const QString &error);
    void canceled();

private:
    void fetchProfile(const QString &type, const QString &gameVersion,
                      const QString &loaderVersion);
    void fetchMissingHashes();
    void startLibraryDownloads();
    void onDownloadFinished();

    void downloadInstaller(const QString &type, const QString &loaderVersion);
    void onInstallerDownloaded(const QString &installerPath);
    // Downloads the libraries of the installer profile before the installer
    // runs; falls back to letting the installer fetch them itself when the
    // profile cannot be read.
    void prefetchInstallerLibraries(const QString &installerPath);
    void runInstaller(const QString &installerPath);
    void onInstallerFinished(int exitCode);
    void writeLauncherProfile(const QString &gameDir);
    // Moves the version and the libraries of the installer into the shared
    // store.
    void moveInstallerResults();
    bool mergeLibraries(const QString &source, const QString &target);

    void setStatus(const QString &status);
    void setError(const QString &error);
    void setProgress(double value, const QString &text);
    void fail(const QString &error);

    QNetworkAccessManager m_network;
    DownloadManager *m_downloads = nullptr;
    QNetworkReply *m_reply = nullptr;
    QProcess *m_installerProcess = nullptr;

    QString m_type;
    QString m_gameVersion;
    QString m_loaderVersion;
    QString m_instanceId;
    QString m_gameDir;
    QString m_javaPath;
    QString m_launchVersionId;
    LoaderProfile m_profile;
    QString m_status;
    QString m_error;
    double m_progress = 0.0;
    QString m_progressText;
    QString m_installerLogPath;
    bool m_installerLogFailed = false;
    QString m_proxyUrl;
    bool m_busy = false;
    bool m_cancelRequested = false;
    int m_outstandingHashes = 0;
};
