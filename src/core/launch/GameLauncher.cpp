#include "core/launch/GameLauncher.h"
#include "core/launch/GameLog.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QTimer>

#include <csignal>
#if defined(Q_OS_UNIX)
#include <unistd.h>
#include <signal.h>
#endif
#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace {

// A healthy game reports 0. On Unix a game asked to stop through SIGTERM
// reports 128+15=143 (the JVM runs its shutdown hooks first) or dies of the
// signal, which Qt surfaces as a crashed exit with the signal number as the
// code. Both cases are orderly shutdowns, not crashes. On Windows
// QProcess::terminate() posts a close request: the JVM runs its shutdown
// hooks and exits with 0 or 1; a console control event of the JVM surfaces
// as the status code 0xC000013A.
bool isOrderlyExit(int exitCode, QProcess::ExitStatus status, bool stopRequested)
{
#if defined(Q_OS_WIN)
    if (stopRequested) {
        if (status == QProcess::NormalExit && (exitCode == 0 || exitCode == 1))
            return true;
        if (exitCode == 3221225786) // STATUS_CONTROL_C_EXIT
            return true;
    }
    return status == QProcess::NormalExit && exitCode == 0;
#else
    Q_UNUSED(stopRequested);
    if (exitCode == 128 + SIGTERM)
        return true;
    if (status == QProcess::CrashExit && exitCode == SIGTERM)
        return true;
    return status == QProcess::NormalExit && exitCode == 0;
#endif
}

} // namespace

namespace {
constexpr int kMaxLogCharacters = 400000;
}

GameLauncher::GameLauncher(QObject *parent)
    : QObject(parent)
    , m_killTimer(new QTimer(this))
{
    m_killTimer->setSingleShot(true);
    connect(m_killTimer, &QTimer::timeout, this, [this] {
        if (m_process.state() != QProcess::NotRunning) {
            appendLog(tr("The game did not exit in time; terminating it."));
            m_process.kill();
            cleanupProcessTree();
        }
    });

    m_process.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_process, &QProcess::started, this, [this] {
        m_launching = false;
        setRunning(true);
        setState(tr("Running (PID %1)").arg(m_process.processId()));
        appendLog(tr("Minecraft started."));
        qInfo().noquote() << tr("Minecraft process started (PID %1).")
                                 .arg(m_process.processId());
    });
    connect(&m_process, &QProcess::readyReadStandardOutput, this, [this] {
        const QStringList parsed = m_outputParser.feed(m_process.readAllStandardOutput());
        if (!parsed.isEmpty())
            appendLog(parsed.join(QLatin1Char('\n')));
    });
    connect(&m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int exitCode, QProcess::ExitStatus status) {
                m_launching = false;
                m_processGrouped = false;
                m_killTimer->stop();
                m_exitCode = exitCode;
                // A nonzero exit code is an orderly termination of a broken
                // run, but it is not a normal exit; a stop the user asked
                // for is an orderly exit, though.
                const bool normal = isOrderlyExit(exitCode, status, m_stopRequested);
                m_normalExit = normal;
                setRunning(false);
                // The last buffered output (an unfinished XML event for
                // example) belongs in front of the exit line.
                const QStringList pending = m_outputParser.feed(QByteArray());
                if (!pending.isEmpty())
                    appendLog(pending.join(QLatin1Char('\n')));
                setState(normal ? tr("Exited with code %1").arg(exitCode)
                                : tr("Crashed (exit code %1)").arg(exitCode));
                appendLog(tr("Minecraft process exited with code %1 (%2).")
                              .arg(exitCode)
                              .arg(normal ? tr("normal exit") : tr("crash")));
                qInfo().noquote()
                    << tr("Minecraft process exited (exit code %1, %2).")
                           .arg(exitCode)
                           .arg(normal ? tr("normal exit") : tr("crash"));
                if (m_logFile.isOpen()) {
                    m_logFile.flush();
                    m_logFile.close();
                }
                emit finished(exitCode, normal);
            });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            failStart(tr("The Java process could not be started: %1").arg(m_process.errorString()));
        else if (error == QProcess::Crashed && !m_running)
            appendLog(tr("The Java process crashed."));
    });
}

GameLauncher::~GameLauncher()
{
    if (m_process.state() != QProcess::NotRunning) {
        m_process.terminate();
        if (!m_process.waitForFinished(2000)) {
            m_process.kill();
            m_process.waitForFinished(1000);
        }
        cleanupProcessTree();
    }
    if (m_logFile.isOpen())
        m_logFile.close();
}

bool GameLauncher::isRunning() const
{
    return m_running;
}

int GameLauncher::exitCode() const
{
    return m_exitCode;
}

bool GameLauncher::isNormalExit() const
{
    return m_normalExit;
}

QString GameLauncher::stateText() const
{
    return m_stateText;
}

QString GameLauncher::logText() const
{
    return m_logText;
}

QString GameLauncher::commandPreview() const
{
    return m_commandPreview;
}

qint64 GameLauncher::processId() const
{
    return m_running ? m_process.processId() : 0;
}

QString GameLauncher::lastError() const
{
    return m_lastError;
}

QString GameLauncher::logFilePath() const
{
    return m_logFilePath;
}

void GameLauncher::openLogFile(const QString &path)
{
    if (path.isEmpty())
        return;
    // The launch() below reuses an already open log file of this run.
    if (m_logFile.isOpen() && m_logFile.fileName() == path)
        return;
    if (m_logFile.isOpen())
        m_logFile.close();
    QDir().mkpath(QFileInfo(path).absolutePath());
    m_logFilePath = path;
    m_logFile.setFileName(path);
    if (m_logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        m_logFile.write(QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8()
                        + "\nVeyra Launcher\n");
        m_logFile.flush();
    }
}

void GameLauncher::logSystem(const QString &text)
{
    if (text.isEmpty())
        return;
    const QString line = QStringLiteral("[%1] %2")
                             .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")),
                                  text);
    appendLog(line);
}

bool GameLauncher::launch(const LaunchPlan &plan, const QString &logFilePath)
{
    if (m_running || m_launching) {
        m_lastError = tr("Minecraft is already running.");
        return false;
    }

    if (!plan.valid) {
        m_lastError = plan.error.isEmpty() ? tr("The launch configuration is invalid.") : plan.error;
        setState(tr("Launch failed"));
        emit startFailed(m_lastError);
        return false;
    }

    const QFileInfo java(plan.program);
    if (!java.exists() || !java.isFile() || !java.isExecutable()) {
        m_lastError = tr("The selected Java executable is not available: %1").arg(plan.program);
        setState(tr("Launch failed"));
        emit startFailed(m_lastError);
        return false;
    }

    const QFileInfo gameDir(plan.workingDirectory);
    if (!gameDir.exists() || !gameDir.isDir()) {
        m_lastError = tr("The game directory does not exist: %1").arg(plan.workingDirectory);
        setState(tr("Launch failed"));
        emit startFailed(m_lastError);
        return false;
    }

    if (!plan.clientJar.isEmpty() && !QFileInfo::exists(plan.clientJar)) {
        m_lastError = tr("The Minecraft client jar is missing: %1").arg(plan.clientJar);
        setState(tr("Launch failed"));
        emit startFailed(m_lastError);
        return false;
    }

    for (const QString &entry : plan.classpathEntries) {
        if (!QFileInfo::exists(entry)) {
            m_lastError = tr("A required library is missing: %1").arg(entry);
            setState(tr("Launch failed"));
            emit startFailed(m_lastError);
            return false;
        }
    }

    if (!QFileInfo(plan.nativesExtractionDirectory).isDir()) {
        m_lastError = tr("The natives directory is missing: %1")
                          .arg(plan.nativesExtractionDirectory);
        setState(tr("Launch failed"));
        emit startFailed(m_lastError);
        return false;
    }

    m_lastError.clear();
    m_exitCode = 0;
    m_normalExit = false;
    m_startFailed = false;
    m_stopRequested = false;
    m_launching = true;
    m_logText.clear();
    m_outputParser = GameLog::LogStreamParser();
    m_commandPreview = plan.redactedCommand();
    QString path = logFilePath;
    if (path.isEmpty()) {
        path = QDir(plan.workingDirectory)
                   .filePath(QStringLiteral("logs/veyra-launch.log"));
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (!(m_logFile.isOpen() && m_logFile.fileName() == path)) {
        // A fresh log of the game process itself; the pre-launch stages have
        // possibly opened the same file already (with their own header).
        if (m_logFile.isOpen())
            m_logFile.close();
        m_logFilePath = path;
        m_logFile.setFileName(path);
        if (m_logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            m_logFile.write(QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8()
                            + " Veyra Launcher\n");
            m_logFile.write(plan.redactedCommand().toUtf8() + "\n\n");
            m_logFile.flush();
        }
    }

    setState(tr("Starting…"));
    emit commandPreviewChanged();
    appendLog(tr("Launching Minecraft"));
    appendLog(plan.redactedCommand());

    m_desktopOptimized = plan.desktopOptimizations;
    m_processGrouped = false;
#if defined(Q_OS_WIN)
    if (plan.desktopOptimizations) {
        m_process.setCreateProcessArgumentsModifier(
            [](QProcess::CreateProcessArguments *arguments) {
                arguments->flags |= CREATE_NO_WINDOW;
                arguments->flags |= CREATE_NEW_PROCESS_GROUP;
            });
    }
#elif defined(Q_OS_UNIX)
    if (plan.desktopOptimizations) {
        m_process.setChildProcessModifier([] {
            ::setsid();
        });
        m_processGrouped = true;
    }
#endif
    m_process.setProgram(plan.program);
    m_process.setArguments(plan.arguments);
    m_process.setWorkingDirectory(plan.workingDirectory);
    m_process.setProcessEnvironment(plan.environment);
    m_process.start();
    return true;
}

void GameLauncher::cleanupProcessTree()
{
#if defined(Q_OS_UNIX)
    if (m_processGrouped) {
        const qint64 pid = m_process.processId();
        if (pid > 0)
            ::kill(-static_cast<pid_t>(pid), SIGKILL);
        m_processGrouped = false;
    }
#endif
}

void GameLauncher::stop()
{
    if (m_process.state() == QProcess::NotRunning)
        return;
    setState(tr("Stopping…"));
    appendLog(tr("Stopping Minecraft."));
    m_stopRequested = true;
    m_process.terminate();
    m_killTimer->start(10000);
}

void GameLauncher::clearLog()
{
    m_logText.clear();
    emit logTextChanged();
}

void GameLauncher::appendLog(const QString &text, bool toFileOnly)
{
    if (m_logFile.isOpen()) {
        m_logFile.write(text.toUtf8());
        if (!text.endsWith(QLatin1Char('\n')))
            m_logFile.write("\n");
        m_logFile.flush();
    }
    if (toFileOnly)
        return;

    m_logText += text;
    if (!m_logText.endsWith(QLatin1Char('\n')))
        m_logText += QLatin1Char('\n');
    if (m_logText.size() > kMaxLogCharacters)
        m_logText = m_logText.right(kMaxLogCharacters);
    emit logTextChanged();
}

void GameLauncher::setState(const QString &state)
{
    if (state == m_stateText)
        return;
    m_stateText = state;
    emit stateTextChanged();
}

void GameLauncher::setRunning(bool running)
{
    if (running == m_running)
        return;
    m_running = running;
    emit runningChanged();
}

void GameLauncher::failStart(const QString &error)
{
    if (m_startFailed)
        return;
    m_startFailed = true;
    m_launching = false;
    m_lastError = error;
    m_exitCode = 0;
    m_normalExit = false;
    setRunning(false);
    setState(tr("Launch failed"));
    appendLog(error);
    if (m_logFile.isOpen()) {
        m_logFile.flush();
        m_logFile.close();
    }
    emit startFailed(error);
}

