#pragma once

#include "core/launch/GameLog.h"
#include "core/launch/LaunchBuilder.h"

#include <QFile>
#include <QObject>
#include <QProcess>
#include <QString>

class QTimer;

class GameLauncher : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(int exitCode READ exitCode NOTIFY finished)
    Q_PROPERTY(bool normalExit READ isNormalExit NOTIFY finished)
    Q_PROPERTY(QString stateText READ stateText NOTIFY stateTextChanged)
    Q_PROPERTY(QString logText READ logText NOTIFY logTextChanged)
    Q_PROPERTY(QString commandPreview READ commandPreview NOTIFY commandPreviewChanged)
    Q_PROPERTY(qint64 processId READ processId NOTIFY runningChanged)

public:
    explicit GameLauncher(QObject *parent = nullptr);
    ~GameLauncher() override;

    bool isRunning() const;
    int exitCode() const;
    bool isNormalExit() const;
    QString stateText() const;
    QString logText() const;
    QString commandPreview() const;
    qint64 processId() const;

    bool launch(const LaunchPlan &plan, const QString &logFilePath);
    // Writes the pre-launch stages of the app (checks, repairs, session)
    // into the launch log, so the log shows how the game was prepared and
    // not only the game process itself.
    void openLogFile(const QString &path);
    void logSystem(const QString &text);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void clearLog();

    QString lastError() const;
    QString logFilePath() const;

signals:
    void runningChanged();
    void stateTextChanged();
    void logTextChanged();
    void commandPreviewChanged();
    void finished(int exitCode, bool normalExit);
    void startFailed(const QString &error);

private:
    void appendLog(const QString &text, bool toFileOnly = false);
    void setState(const QString &state);
    void setRunning(bool running);
    void failStart(const QString &error);
    void cleanupProcessTree();

    QProcess m_process;
    QFile m_logFile;
    QString m_logFilePath;
    QString m_logText;
    // The parser of the game output: the log4j XML of the game becomes
    // readable lines before it lands in the log.
    GameLog::LogStreamParser m_outputParser;
    QString m_stateText;
    QString m_commandPreview;
    QString m_lastError;
    QTimer *m_killTimer = nullptr;
    int m_exitCode = 0;
    bool m_normalExit = false;
    bool m_running = false;
    bool m_launching = false;
    bool m_startFailed = false;
    // The user asked for the stop; the exit code of an asked-for stop means
    // something different than the same code of a spontaneous exit.
    bool m_stopRequested = false;
    bool m_processGrouped = false;
    bool m_desktopOptimized = false;
};
