#pragma once

#include "core/minecraft/DownloadManager.h"
#include "core/minecraft/VersionManifest.h"
#include "core/minecraft/VersionMeta.h"

#include <QObject>
#include <QString>

class VersionInstaller : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString stage READ stage NOTIFY stageChanged)
    Q_PROPERTY(QString detail READ detail NOTIFY detailChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)

public:
    explicit VersionInstaller(QObject *parent = nullptr);
    ~VersionInstaller() override;

    void install(const VersionSummary &summary, const QString &instanceId);
    // An already installed version is missing files: verifies every file
    // against its SHA-1 and re-downloads (and re-extracts) only what is
    // really gone. When the metadata is valid it is reused; otherwise it is
    // fetched fresh from the summary (a missing or corrupted version JSON).
    void repair(const VersionSummary &summary, const QString &instanceId,
                const VersionMeta &meta);
    void cancel();
    void pause();
    void resume();
    bool isPaused() const;
    qint64 bytesPerSecond() const;
    qint64 etaSeconds() const;

    QString stage() const;
    QString detail() const;
    double progress() const;
    bool isRunning() const;

    int requiredJavaMajor() const;

signals:
    void stageChanged();
    void detailChanged();
    void progressChanged();
    void runningChanged();
    void logMessage(const QString &message);
    void finished(const QString &instanceId);
    void failed(const QString &error);
    void canceled();

private:
    enum class Stage {
        Idle,
        VersionMetadata,
        Libraries,
        Assets,
        Natives,
        Finished,
        Failed,
        Canceled,
    };

    void startMetadataDownload();
    void onDownloadsFinished();
    void startLibrariesDownload();
    void startAssetsDownload();
    void extractNatives();
    void copyLegacyAssets();

    void startStage(const QVector<DownloadRequest> &requests, Stage stage,
                    const QString &title, const QString &detail);
    void setStage(Stage stage, const QString &title, const QString &detail);
    void setProgress(double value);
    void setDetail(const QString &detail);
    void fail(const QString &error);
    void finishSuccessfully();
    void updateDownloadProgress(int completed, int total, qint64 received, qint64 bytesTotal);

    double stageBase(Stage stage) const;
    double stageSpan(Stage stage) const;

    VersionSummary m_summary;
    VersionMeta m_meta;
    QJsonObject m_assetIndexObject;
    QString m_instanceId;
    // The shared game data.
    QString m_versionsDir;
    QString m_librariesDir;
    QString m_assetsDir;
    DownloadManager *m_downloads = nullptr;
    Stage m_stage = Stage::Idle;
    QString m_stageText;
    QString m_detail;
    double m_progress = 0.0;
    bool m_cancelRequested = false;
    bool m_running = false;
    int m_requiredJava = 8;
};
