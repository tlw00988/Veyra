#pragma once

#include <QObject>
#include <QString>
#include <QSet>
#include <QStringList>
#include <QVector>

class DownloadManager;

// A file of a Modrinth modpack (.mrpack).
struct ModpackFile
{
    QString path;        // path relative to the game directory, e.g. "mods/sodium.jar"
    QString sha1;
    QString sha512;
    qint64 size = 0;
    QStringList downloads;
    QString clientEnvironment; // "required", "optional" or "unsupported"

    bool isValid() const { return !path.isEmpty() && !downloads.isEmpty(); }
    bool appliesToClient() const { return clientEnvironment != QLatin1String("unsupported"); }
};

// The contents of a .mrpack archive.
struct ModpackInfo
{
    QString archivePath;
    QString name;
    QString summary;
    QString versionId;
    QString minecraftVersion;
    QString loaderType;     // "fabric", "quilt", "forge", "neoforge" or empty
    QString loaderVersion;
    QVector<ModpackFile> files;
    bool hasOverrides = false;
    bool hasClientOverrides = false;

    bool isValid() const { return !minecraftVersion.isEmpty(); }
    bool isEmpty() const { return minecraftVersion.isEmpty() && files.isEmpty(); }
    qint64 totalSize() const;
};

// Imports Modrinth modpacks. The modpack format is fully described here:
// https://docs.modrinth.com/modpacks.html
class ModpackInstaller : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString progressText READ progressText NOTIFY progressChanged)

public:
    explicit ModpackInstaller(QObject *parent = nullptr);
    ~ModpackInstaller() override;

    // Reads modrinth.index.json and the archive layout.
    static bool inspect(const QString &archivePath, ModpackInfo *info, QString *error);

    // Downloads all files of the pack into the game directory and applies the
    // overrides.
    void install(const ModpackInfo &info, const QString &instanceId, const QString &gameDir);
    void cancel();

    bool isRunning() const { return m_running; }
    QString status() const { return m_status; }
    QString error() const { return m_error; }
    double progress() const { return m_progress; }
    QString progressText() const { return m_progressText; }

    // Copies the overrides of the pack into the game directory.
    static bool applyOverrides(const ModpackInfo &info, const QString &gameDir,
                               QString *error);

signals:
    void runningChanged();
    void statusChanged();
    void errorChanged();
    void progressChanged();
    void logMessage(const QString &message);
    void finished(const QString &instanceId);
    void failed(const QString &error);

private:
    void startDownloads();
    void onDownloadsFinished();
    void finish();
    void fail(const QString &error);
    void setStatus(const QString &status);
    void setError(const QString &error);
    void setProgress(double value);
    void setProgressText(const QString &text);

    DownloadManager *m_downloads = nullptr;
    ModpackInfo m_info;
    QString m_instanceId;
    QString m_gameDir;
    // The destinations of this import and the ones that already existed
    // before it; a failed import removes only the files it downloaded.
    QStringList m_fileDestinations;
    QSet<QString> m_preexistingFiles;
    bool m_running = false;
    bool m_cancelRequested = false;
    QString m_status;
    QString m_error;
    double m_progress = 0.0;
    QString m_progressText;
};
