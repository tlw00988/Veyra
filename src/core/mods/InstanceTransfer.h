#pragma once

#include <QObject>
#include <QString>

// Heavy instance operations (export, import, duplicate) that run outside the
// user interface thread.
class InstanceTransfer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString progressText READ progressText NOTIFY progressChanged)

public:
    explicit InstanceTransfer(QObject *parent = nullptr);
    ~InstanceTransfer() override;

    // Writes the instance (game directory, manifest, mods and loader) into a
    // ZIP archive.
    void exportInstance(const QString &instanceId, const QString &archivePath);

    // Restores an instance from an archive that was created by the export.
    void importInstance(const QString &archivePath, const QString &name);

    // Copies an instance into a new one.
    void duplicateInstance(const QString &instanceId, const QString &name);

    bool isRunning() const { return m_running; }
    QString status() const { return m_status; }
    double progress() const { return m_progress; }
    QString progressText() const { return m_progressText; }

signals:
    void runningChanged();
    void statusChanged();
    void progressChanged();
    void logMessage(const QString &message);
    void finished(const QString &instanceId);
    void failed(const QString &error);

private:
    void setStatus(const QString &status);
    void setProgress(double value);
    void setProgressText(const QString &text);
    void finish(const QString &instanceId);
    void fail(const QString &error);

    bool m_running = false;
    QString m_status;
    double m_progress = 0.0;
    QString m_progressText;
};
