#include "core/JavaDetector.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>

namespace {

QString cleanValue(const QString &line)
{
    const int equals = line.indexOf(QLatin1Char('='));
    if (equals < 0)
        return {};
    return line.mid(equals + 1).trimmed();
}

QString majorFromVersion(const QString &version)
{
    if (version.isEmpty())
        return {};
    if (version.startsWith(QLatin1String("1."))) {
        const QStringList parts = version.split(QLatin1Char('.'));
        return parts.size() >= 2 ? parts.at(1) : QString();
    }
    QString major;
    for (const QChar c : version) {
        if (c.isDigit())
            major.append(c);
        else
            break;
    }
    return major;
}

} // namespace

QString JavaInfo::label() const
{
    if (!valid)
        return path;
    QString result = QStringLiteral("Java %1").arg(version);
    if (!vendor.isEmpty())
        result += QStringLiteral(" · ") + vendor;
    return result;
}

JavaDetector::JavaDetector(QObject *parent)
    : QObject(parent)
    , m_timeout(new QTimer(this))
{
    m_timeout->setSingleShot(true);
    m_timeout->setInterval(7000);
    connect(m_timeout, &QTimer::timeout, this, [this] {
        if (!m_process)
            return;
        m_process->kill();
        m_process->setProperty("timedOut", true);
    });
}

JavaDetector::~JavaDetector()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(1000);
        delete m_process;
    }
}

QVariantList JavaDetector::installations() const
{
    return m_variantResults;
}

bool JavaDetector::isDetecting() const
{
    return m_detecting;
}

QString JavaDetector::error() const
{
    return m_error;
}

int JavaDetector::progress() const
{
    return m_index;
}

int JavaDetector::progressTotal() const
{
    return m_candidates.size();
}

void JavaDetector::addCandidate(const QString &path)
{
    if (path.isEmpty())
        return;
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || !info.isExecutable())
        return;
    const QString canonical = info.canonicalFilePath().isEmpty() ? info.absoluteFilePath()
                                                                 : info.canonicalFilePath();
    for (const QString &existing : m_candidates) {
        const QFileInfo existingInfo(existing);
        const QString existingCanonical =
            existingInfo.canonicalFilePath().isEmpty() ? existingInfo.absoluteFilePath()
                                                       : existingInfo.canonicalFilePath();
        if (existingCanonical == canonical)
            return;
    }
    m_candidates.append(info.absoluteFilePath());
}

void JavaDetector::detect(const QString &preferredPath)
{
    if (m_detecting)
        return;

    m_candidates.clear();
    m_results.clear();
    m_variantResults.clear();
    m_index = 0;
    setError({});

    if (!preferredPath.isEmpty())
        addCandidate(preferredPath);

    const QString pathExecutable = QStandardPaths::findExecutable(QStringLiteral("java"));
    if (!pathExecutable.isEmpty())
        addCandidate(pathExecutable);

#if defined(Q_OS_WIN)
    const QString javaBinary = QStringLiteral("bin/java.exe");

    const QString javaHome = QProcessEnvironment::systemEnvironment()
                                 .value(QStringLiteral("JAVA_HOME"));
    if (!javaHome.isEmpty())
        addCandidate(QDir(javaHome).filePath(javaBinary));

    // IntelliJ IDEA downloads runtimes into ~/.jdks on every platform.
    addCandidate(QDir(QDir::home().filePath(QStringLiteral(".jdks"))).filePath(javaBinary));

    // The Windows registry is the authoritative source: every JDK and JRE
    // installer (Oracle, Adoptium, Microsoft, Zulu, Corretto) registers a
    // JavaHome value below SOFTWARE\JavaSoft. Both registry views are read:
    // 32-bit runtimes on 64-bit Windows live in the 32-bit view.
    const QStringList javaSoftTrees = {
        QStringLiteral("JDK"),
        QStringLiteral("Java Development Kit"),
        QStringLiteral("Java Runtime Environment"),
        QStringLiteral("JRE"),
    };
    const QList<QSettings::Format> registryViews = {QSettings::Registry64Format,
                                                    QSettings::Registry32Format};
    const QStringList registryHives = {QStringLiteral("HKEY_LOCAL_MACHINE"),
                                       QStringLiteral("HKEY_CURRENT_USER")};
    for (QSettings::Format view : registryViews) {
        for (const QString &hive : registryHives) {
            for (const QString &tree : javaSoftTrees) {
                const QSettings registry(
                    hive + QStringLiteral("\\SOFTWARE\\JavaSoft\\") + tree, view);
                for (const QString &group : registry.childGroups()) {
                    const QString home = registry.value(group + QStringLiteral("/JavaHome"))
                                             .toString();
                    if (!home.isEmpty())
                        addCandidate(QDir(home).filePath(javaBinary));
                }
            }
        }
    }

    // Runtimes that install without registry entries: every vendor uses its
    // own folder below the two Program Files directories.
    const QStringList programFilesRoots = {qEnvironmentVariable("ProgramFiles"),
                                           qEnvironmentVariable("ProgramFiles(x86)")};
    const QStringList vendors = {
        QStringLiteral("Java"),
        QStringLiteral("Eclipse Adoptium"),
        QStringLiteral("Microsoft"),
        QStringLiteral("Zulu"),
        QStringLiteral("Amazon Corretto"),
        QStringLiteral("BellSoft"),
        QStringLiteral("Semeru"),
    };
    for (const QString &programFiles : programFilesRoots) {
        if (programFiles.isEmpty())
            continue;
        for (const QString &vendor : vendors) {
            const QDir vendorDir(QDir(programFiles).filePath(vendor));
            if (!vendorDir.exists())
                continue;
            const QFileInfoList entries =
                vendorDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
            for (const QFileInfo &entry : entries)
                addCandidate(QDir(entry.absoluteFilePath()).filePath(javaBinary));
        }
    }
#else
    const QString javaBinary = QStringLiteral("bin/java");

    const QString javaHome = QProcessEnvironment::systemEnvironment()
                                 .value(QStringLiteral("JAVA_HOME"));
    if (!javaHome.isEmpty())
        addCandidate(QDir(javaHome).filePath(javaBinary));

    const QStringList roots = {
        QStringLiteral("/usr/lib/jvm"),
        QDir::home().filePath(QStringLiteral(".jdks")),
        QStringLiteral("/usr/java"),
    };
    for (const QString &root : roots) {
        const QDir directory(root);
        if (!directory.exists())
            continue;
        const QFileInfoList entries =
            directory.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &entry : entries)
            addCandidate(QDir(entry.absoluteFilePath()).filePath(javaBinary));
    }
#endif

    if (m_candidates.isEmpty()) {
        setError(tr("No Java executable was found in PATH, JAVA_HOME, or the usual system directories."));
        m_variantResults.clear();
        emit installationsChanged();
        emit progressChanged();
        qInfo().noquote() << QStringLiteral("Java detection found no runtime.");
        emit detectionFinished();
        return;
    }

    m_detecting = true;
    emit detectingChanged();
    emit progressChanged();
    emit installationsChanged();
    startNext();
}

void JavaDetector::startNext()
{
    if (m_index >= m_candidates.size()) {
        finishDetection();
        return;
    }

    const QString path = m_candidates.at(m_index);
    probe(path);
}

void JavaDetector::probe(const QString &path)
{
    m_process = new QProcess(this);
    m_process->setProgram(path);
    m_process->setArguments({QStringLiteral("-XshowSettings:properties"),
                             QStringLiteral("-version")});
    m_process->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, path](int exitCode, QProcess::ExitStatus status) {
                // Qt also emits finished after FailedToStart; that probe was
                // already handled by errorOccurred and the detector has moved
                // on to the next candidate. The late signal belongs to the
                // old process and must not consume the new one.
                QProcess *process = qobject_cast<QProcess *>(sender());
                if (!process || process != m_process)
                    return;
                m_process = nullptr;
                m_timeout->stop();
                const QByteArray output = process->readAll();
                const QString error = process->errorString();
                const bool timedOut = process->property("timedOut").toBool();
                process->deleteLater();

                JavaInfo info;
                if (timedOut) {
                    info.path = path;
                    info.error = tr("Java did not respond within the timeout.");
                } else if (status != QProcess::NormalExit) {
                    info.path = path;
                    info.error = tr("Java crashed while reporting its version.");
                } else {
                    info = parseOutput(path, output, exitCode, error);
                }
                m_results.append(info);

                QVariantMap map;
                map.insert(QStringLiteral("path"), info.path);
                map.insert(QStringLiteral("version"), info.version);
                map.insert(QStringLiteral("major"), info.majorVersion);
                map.insert(QStringLiteral("vendor"), info.vendor);
                map.insert(QStringLiteral("architecture"), info.architecture);
                map.insert(QStringLiteral("valid"), info.valid);
                map.insert(QStringLiteral("error"), info.error);
                map.insert(QStringLiteral("label"), info.label());
                m_variantResults.append(map);

                ++m_index;
                emit progressChanged();
                emit installationsChanged();
                startNext();
            });

    connect(m_process, &QProcess::errorOccurred, this, [this, path](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_process)
            return;
        QProcess *process = m_process;
        m_process = nullptr;
        m_timeout->stop();
        const QString processError = process->errorString();
        process->deleteLater();

        JavaInfo info;
        info.path = path;
        info.error = tr("Cannot execute Java: %1").arg(processError);
        m_results.append(info);

        QVariantMap map;
        map.insert(QStringLiteral("path"), info.path);
        map.insert(QStringLiteral("version"), info.version);
        map.insert(QStringLiteral("major"), info.majorVersion);
        map.insert(QStringLiteral("vendor"), info.vendor);
        map.insert(QStringLiteral("architecture"), info.architecture);
        map.insert(QStringLiteral("valid"), false);
        map.insert(QStringLiteral("error"), info.error);
        map.insert(QStringLiteral("label"), info.label());
        m_variantResults.append(map);

        ++m_index;
        emit progressChanged();
        emit installationsChanged();
        startNext();
    });

    m_process->start();
    m_timeout->start();
}

void JavaDetector::finishDetection()
{
    m_detecting = false;
    m_process = nullptr;

    const bool hasValid = std::any_of(m_results.cbegin(), m_results.cend(),
                                      [](const JavaInfo &info) { return info.valid; });
    if (!hasValid)
        setError(tr("Java was found, but none of the detected installations could be used."));
    else
        setError({});

    const int totalValid = std::count_if(m_results.cbegin(), m_results.cend(),
                                         [](const JavaInfo &info) { return info.valid; });
    qInfo().noquote() << QStringLiteral("Java detection finished: %1 usable of %2 candidate(s).")
                             .arg(totalValid)
                             .arg(m_results.size());

    emit detectingChanged();
    emit progressChanged();
    emit detectionFinished();
}

int JavaDetector::parseMajorVersion(const QString &version)
{
    return majorFromVersion(version).toInt();
}

JavaInfo JavaDetector::parseOutput(const QString &path, const QByteArray &output, int exitCode,
                                   const QString &processError)
{
    JavaInfo info;
    info.path = path;

    if (exitCode != 0) {
        info.error = processError.isEmpty()
            ? tr("Java exited with status %1.").arg(exitCode)
            : tr("Java exited with status %1: %2").arg(exitCode).arg(processError);
        return info;
    }

    const QString text = QString::fromLocal8Bit(output);
    const QStringList lines = text.split(QLatin1Char('\n'));

    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QLatin1String("java.version =")) && info.version.isEmpty())
            info.version = cleanValue(trimmed);
        else if (trimmed.startsWith(QLatin1String("java.vendor =")) && info.vendor.isEmpty())
            info.vendor = cleanValue(trimmed);
        else if (trimmed.startsWith(QLatin1String("os.arch =")) && info.architecture.isEmpty())
            info.architecture = cleanValue(trimmed);
    }

    if (info.version.isEmpty()) {
        // Fallback for implementations that only emit the version banner.
        for (const QString &line : lines) {
            const int firstQuote = line.indexOf(QLatin1Char('"'));
            const int lastQuote = line.lastIndexOf(QLatin1Char('"'));
            if (firstQuote >= 0 && lastQuote > firstQuote
                && line.contains(QLatin1String("version"))) {
                info.version = line.mid(firstQuote + 1, lastQuote - firstQuote - 1);
                break;
            }
        }
    }

    info.majorVersion = parseMajorVersion(info.version);
    if (info.version.isEmpty() || info.majorVersion <= 0) {
        info.error = tr("The Java version could not be determined.");
        return info;
    }

    info.valid = true;
    return info;
}

QVariantMap JavaDetector::findForMajor(int majorVersion) const
{
    const JavaInfo *best = nullptr;
    for (const JavaInfo &info : m_results) {
        if (!info.valid)
            continue;
        if (info.majorVersion == majorVersion) {
            best = &info;
            break;
        }
        if (!best) {
            best = &info;
            continue;
        }
        // Without an exact match, prefer the closest runtime that can still
        // run the target; if none suffices, the newest one below it.
        const bool bestFits = best->majorVersion >= majorVersion;
        const bool infoFits = info.majorVersion >= majorVersion;
        if (infoFits && (!bestFits || info.majorVersion < best->majorVersion))
            best = &info;
        else if (!infoFits && !bestFits && info.majorVersion > best->majorVersion)
            best = &info;
    }
    if (!best)
        return {};
    return findForPath(best->path);
}

QString JavaDetector::pathForMajor(int majorVersion) const
{
    for (const JavaInfo &info : m_results) {
        if (info.valid && info.majorVersion == majorVersion)
            return info.path;
    }
    return {};
}

QVariantMap JavaDetector::findForPath(const QString &path) const
{
    for (const JavaInfo &info : m_results) {
        if (!info.valid)
            continue;
        if (QFileInfo(info.path).absoluteFilePath() == QFileInfo(path).absoluteFilePath()
            || info.path == path) {
            return {
                {QStringLiteral("path"), info.path},
                {QStringLiteral("version"), info.version},
                {QStringLiteral("major"), info.majorVersion},
                {QStringLiteral("vendor"), info.vendor},
                {QStringLiteral("architecture"), info.architecture},
                {QStringLiteral("valid"), true},
                {QStringLiteral("label"), info.label()},
            };
        }
    }
    return {};
}

void JavaDetector::setError(const QString &error)
{
    if (error == m_error)
        return;
    m_error = error;
    emit errorChanged();
}
