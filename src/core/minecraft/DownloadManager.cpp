#include "core/Mirrors.h"
#include "core/minecraft/DownloadManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTimer>
#include <QtConcurrent>

#include <algorithm>
#include <numeric>

namespace {
constexpr int kProgressIntervalMs = 120;
constexpr int kRetryDelayMs = 900;
int g_defaultConcurrency = 6;

bool isRetryableHttpStatus(int status)
{
    return status >= 500 || status == 408 || status == 429;
}
} // namespace

DownloadManager::DownloadManager(QObject *parent)
    : QObject(parent)
    , m_progressTimer(new QElapsedTimer)
{
    m_concurrency = qBound(1, g_defaultConcurrency, 16);
    m_verificationPool.setMaxThreadCount(2);
    m_network.setTransferTimeout(60000);
    m_progressTimer->start();
    m_speedTimer.start();
}

DownloadManager::~DownloadManager()
{
    m_cancelled = true;
    m_queue.clear();
    const auto replies = m_active.keys();
    for (QNetworkReply *reply : replies) {
        ActiveDownload *active = m_active.take(reply);
        reply->abort();
        reply->deleteLater();
        if (active) {
            if (active->file) {
                active->file->close();
                delete active->file;
            }
            delete active;
        }
    }
    m_verificationPool.waitForDone();
    delete m_progressTimer;
}

void DownloadManager::setConcurrency(int value)
{
    m_concurrency = qBound(1, value, 16);
}

void DownloadManager::setMaxAttempts(int value)
{
    m_maxAttempts = qBound(1, value, 10);
}

void DownloadManager::setDefaultConcurrency(int value)
{
    g_defaultConcurrency = qBound(1, value, 16);
}

int DownloadManager::defaultConcurrency()
{
    return qBound(1, g_defaultConcurrency, 16);
}

void DownloadManager::enqueue(const QVector<DownloadRequest> &requests)
{
    QSet<QString> destinations;
    for (const Item &item : m_items)
        destinations.insert(item.request.destination);

    for (const DownloadRequest &request : requests) {
        if (request.url.isEmpty() || request.destination.isEmpty())
            continue;
        if (destinations.contains(request.destination))
            continue;

        DownloadRequest normalized = request;
        for (const QString &mirror : Mirrors::mirrorUrls(normalized.url)) {
            if (mirror != normalized.url && !normalized.mirrors.contains(mirror))
                normalized.mirrors.append(mirror);
        }

        Item item;
        item.request = normalized;
        m_items.append(item);
        m_queue.enqueue(m_items.size() - 1);
        destinations.insert(request.destination);
        if (request.size > 0)
            m_bytesTotal += request.size;
    }
    m_total = m_items.size();
}

void DownloadManager::start()
{
    if (m_started)
        return;
    m_started = true;
    emitProgress(true);
    if (m_total == 0) {
        m_finishedEmitted = true;
        emit finished();
        return;
    }
    schedule();
}

void DownloadManager::pause()
{
    if (m_cancelled || m_failed || !m_started)
        return;
    m_paused = true;
    m_cancelled = true;
    m_queue.clear();
    const auto replies = m_active.keys();
    for (QNetworkReply *reply : replies)
        reply->abort();
    finishIfDone();
}

void DownloadManager::resume()
{
    if (!m_paused || !m_cancelled || m_failed || !m_active.isEmpty())
        return;
    m_paused = false;
    m_cancelled = false;
    m_finishedEmitted = false;
    m_slots = 0;
    m_queue.clear();
    for (int i = 0; i < m_items.size(); ++i) {
        if (!m_items.at(i).done && !m_items.at(i).canceled)
            m_queue.enqueue(i);
    }
    if (m_queue.isEmpty()) {
        m_cancelled = true;
        finishIfDone();
        return;
    }
    emitProgress(true);
    schedule();
}

void DownloadManager::cancel()
{
    if (m_cancelled || m_failed)
        return;
    m_cancelled = true;
    m_queue.clear();
    for (int i = 0; i < m_items.size(); ++i)
        QFile::remove(partialPath(i));
    const auto replies = m_active.keys();
    for (QNetworkReply *reply : replies)
        reply->abort();
    finishIfDone();
}

void DownloadManager::cancelItem(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    Item &item = m_items[index];
    if (item.done || item.canceled)
        return;
    item.canceled = true;
    QFile::remove(partialPath(index));

    // Remove it from the waiting queue.
    QQueue<int> filtered;
    while (!m_queue.isEmpty()) {
        const int queued = m_queue.dequeue();
        if (queued != index)
            filtered.enqueue(queued);
    }
    m_queue = filtered;

    bool active = false;
    for (auto it = m_active.cbegin(); it != m_active.cend(); ++it) {
        if (it.value()->itemIndex == index) {
            active = true;
            it.key()->abort();
            break;
        }
    }
    if (!active) {
        ++m_itemCanceledCount;
        emit itemCanceled(index);
        emitProgress(true);
        schedule();
    }
    finishIfDone();
}

QString DownloadManager::partialPath(int index) const
{
    if (index < 0 || index >= m_items.size())
        return {};
    return m_items.at(index).request.destination + QStringLiteral(".veyra-part");
}

bool DownloadManager::itemDone(int index) const
{
    return index >= 0 && index < m_items.size() && m_items.at(index).done;
}

bool DownloadManager::itemCanceled(int index) const
{
    return index >= 0 && index < m_items.size() && m_items.at(index).canceled;
}

bool DownloadManager::isRunning() const
{
    return m_started && !m_cancelled && !m_failed && !m_finishedEmitted;
}

int DownloadManager::totalCount() const
{
    return m_total;
}

int DownloadManager::completedCount() const
{
    return m_completed;
}

qint64 DownloadManager::bytesTotal() const
{
    return m_bytesTotal;
}

qint64 DownloadManager::bytesReceived() const
{
    qint64 received = m_bytesCompleted;
    for (const ActiveDownload *active : std::as_const(m_active)) {
        // Only the items whose size is part of the total count towards the
        // received bytes; a transfer of unknown size would otherwise push the
        // progress above one hundred percent until it completes.
        const int index = active->itemIndex;
        if (index < 0 || index >= m_items.size())
            continue;
        const Item &item = m_items.at(index);
        if (item.request.size > 0 || item.totalAdded)
            received += item.progressed;
    }
    return received;
}

void DownloadManager::schedule()
{
    if (!m_started || m_cancelled || m_failed)
        return;

    while (m_slots < m_concurrency && !m_queue.isEmpty()) {
        const int index = m_queue.dequeue();
        if (index < 0 || index >= m_items.size() || m_items.at(index).done
            || m_items.at(index).canceled)
            continue;

        ++m_slots;
        if (QFileInfo::exists(m_items.at(index).request.destination))
            startVerification(index);
        else
            startNetwork(index);
    }
    finishIfDone();
}

void DownloadManager::startVerification(int index)
{
    const DownloadRequest request = m_items.at(index).request;
    auto *watcher = new QFutureWatcher<VerifyResult>(this);
    connect(watcher, &QFutureWatcher<VerifyResult>::finished, this, [this, watcher, index] {
        const VerifyResult result = watcher->result();
        watcher->deleteLater();

        if (m_cancelled || m_failed) {
            --m_slots;
            finishIfDone();
            return;
        }

        if (m_items.at(index).canceled) {
            --m_slots;
            emit itemCanceled(index);
            schedule();
            finishIfDone();
            return;
        }

        if (result.valid) {
            const qint64 actualSize = QFileInfo(m_items.at(index).request.destination).size();
            --m_slots;
            emit itemFinished(index, true);
            finishItem(index, actualSize);
            schedule();
            return;
        }

        // A stale or corrupted file must never be reused.
        QFile::remove(m_items.at(index).request.destination);
        startNetwork(index);
    });

    watcher->setFuture(QtConcurrent::run(&m_verificationPool, [request] {
        return verifyFile(request);
    }));
}

DownloadManager::VerifyResult DownloadManager::verifyFile(const DownloadRequest &request)
{
    VerifyResult result;
    QFileInfo info(request.destination);
    if (!info.exists() || !info.isFile()) {
        result.error = QStringLiteral("File is missing.");
        return result;
    }
    if (request.size >= 0 && info.size() != request.size) {
        result.error = QStringLiteral("Size mismatch.");
        return result;
    }
    if (request.sha1.isEmpty()) {
        result.valid = true;
        return result;
    }

    QFile file(request.destination);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Cannot read existing file.");
        return result;
    }

    QCryptographicHash hash(QCryptographicHash::Sha1);
    if (!hash.addData(&file)) {
        result.error = QStringLiteral("Cannot hash existing file.");
        return result;
    }
    const QString actual = QString::fromLatin1(hash.result().toHex());
    result.valid = actual.compare(request.sha1, Qt::CaseInsensitive) == 0;
    if (!result.valid)
        result.error = QStringLiteral("SHA-1 mismatch.");
    return result;
}

void DownloadManager::startNetwork(int index)
{
    if (m_cancelled || m_failed)
        return;
    if (index < 0 || index >= m_items.size() || m_items.at(index).canceled) {
        --m_slots;
        schedule();
        return;
    }

    Item &item = m_items[index];
    ++item.attempts;

    QStringList urls;
    if (!item.request.url.isEmpty())
        urls.append(item.request.url);
    for (const QString &mirror : item.request.mirrors) {
        if (!mirror.isEmpty() && !urls.contains(mirror))
            urls.append(mirror);
    }
    if (urls.isEmpty()) {
        --m_slots;
        failItem(index, tr("No download URL was given."), false);
        return;
    }
    // First attempt uses the primary URL, retries rotate through the mirrors
    // (or repeat the primary when there are no mirrors).
    item.urlIndex = (item.attempts - 1) % urls.size();
    const QString url = urls.at(item.urlIndex);

    QDir().mkpath(QFileInfo(item.request.destination).absolutePath());
    const QString partPath = partialPath(index);

    qint64 resumeOffset = 0;
    if (QFileInfo::exists(partPath)) {
        const qint64 partSize = QFileInfo(partPath).size();
        // A .veyra-part left by an earlier run (or by pause()) is resumed as
        // well; a complete or oversized part is discarded.
        const bool canResume = partSize > 0
            && (item.request.size < 0 || partSize < item.request.size);
        if (canResume)
            resumeOffset = partSize;
        else
            QFile::remove(partPath);
    }

    auto *file = new QFile(partPath);
    const QIODevice::OpenMode mode = resumeOffset > 0
        ? (QIODevice::WriteOnly | QIODevice::Append)
        : (QIODevice::WriteOnly | QIODevice::Truncate);
    if (!file->open(mode)) {
        const QString error = tr("Cannot write %1: %2")
                                  .arg(item.request.destination, file->errorString());
        delete file;
        QFile::remove(partPath);
        --m_slots;
        failItem(index, error, false);
        return;
    }

    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));
    if (resumeOffset > 0)
        request.setRawHeader("Range", QByteArrayLiteral("bytes=")
                                         + QByteArray::number(resumeOffset) + '-');

    QNetworkReply *reply = m_network.get(request);
    auto *active = new ActiveDownload;
    active->reply = reply;
    active->file = file;
    active->itemIndex = index;
    active->resumed = resumeOffset > 0;
    active->resumeOffset = resumeOffset;
    active->received = resumeOffset;
    item.progressed = qMax(item.progressed, resumeOffset);

    if (resumeOffset > 0) {
        // The running SHA-1 includes the already downloaded prefix.
        QFile prefix(partPath);
        if (prefix.open(QIODevice::ReadOnly)) {
            prefix.seek(0);
            qint64 remaining = resumeOffset;
            while (remaining > 0) {
                const QByteArray chunk = prefix.read(qMin<qint64>(remaining, 1 << 20));
                if (chunk.isEmpty())
                    break;
                active->hash.addData(chunk);
                remaining -= chunk.size();
            }
        }
    }

    m_active.insert(reply, active);

    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        onNetworkReadyRead(reply);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        onNetworkFinished(reply);
    });
}

void DownloadManager::onNetworkReadyRead(QNetworkReply *reply)
{
    ActiveDownload *active = m_active.value(reply);
    if (!active || !active->file)
        return;

    // The size of a file is often not known in advance, the content length of
    // the reply is then used for the total.
    if (active->itemIndex >= 0 && active->itemIndex < m_items.size()) {
        Item &item = m_items[active->itemIndex];
        if (item.request.size <= 0 && !item.totalAdded) {
            const qint64 length =
                reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
            if (length > 0) {
                m_bytesTotal += length;
                item.totalAdded = true;
            }
        }
    }

    // A server that ignores the Range header answers 200 with the whole
    // file; restart the partial file and the hash from zero.
    if (active->resumed) {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 200) {
            active->file->close();
            active->file->open(QIODevice::WriteOnly | QIODevice::Truncate);
            active->resumed = false;
            active->resumeOffset = 0;
            active->received = 0;
            active->hash.reset();
            if (active->itemIndex >= 0 && active->itemIndex < m_items.size())
                m_items[active->itemIndex].progressed = 0;
        } else {
            active->resumed = false; // only handle once
        }
    }

    const QByteArray data = reply->readAll();
    if (data.isEmpty())
        return;

    active->hash.addData(data);
    if (active->file->write(data) != data.size()) {
        active->localError = tr("Disk write failed: %1").arg(active->file->errorString());
        reply->abort();
        return;
    }
    active->received += data.size();
    if (active->itemIndex >= 0 && active->itemIndex < m_items.size())
        m_items[active->itemIndex].progressed =
            qMax(m_items[active->itemIndex].progressed, active->received);
    emitProgress();
}

void DownloadManager::onNetworkFinished(QNetworkReply *reply)
{
    ActiveDownload *active = m_active.value(reply);
    if (!active)
        return;

    // Flush bytes that may still be buffered. An aborted reply is already
    // closed, reading from it would only produce warnings.
    const bool aborted = reply->error() == QNetworkReply::OperationCanceledError;
    if (active->resumed) {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 200) {
            active->file->close();
            active->file->open(QIODevice::WriteOnly | QIODevice::Truncate);
            active->resumed = false;
            active->resumeOffset = 0;
            active->received = 0;
            active->hash.reset();
            if (active->itemIndex >= 0 && active->itemIndex < m_items.size())
                m_items[active->itemIndex].progressed = 0;
        } else {
            active->resumed = false;
        }
    }
    if (active->file && !aborted) {
        const QByteArray remaining = reply->readAll();
        if (!remaining.isEmpty()) {
            active->hash.addData(remaining);
            if (active->file->write(remaining) != remaining.size() && active->localError.isEmpty())
                active->localError = tr("Disk write failed: %1").arg(active->file->errorString());
            active->received += remaining.size();
            if (active->itemIndex >= 0 && active->itemIndex < m_items.size())
                m_items[active->itemIndex].progressed =
                    qMax(m_items[active->itemIndex].progressed, active->received);
        }
    }

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString networkErrorText = reply->errorString();
    const bool wasCancelled = m_cancelled;
    const int itemIndex = active->itemIndex;

    if (itemIndex < 0 || itemIndex >= m_items.size()) {
        cleanupDownload(reply);
        --m_slots;
        finishIfDone();
        return;
    }

    if (m_items.at(itemIndex).canceled) {
        const QString partPath = partialPath(itemIndex);
        cleanupDownload(reply);
        QFile::remove(partPath);
        --m_slots;
        ++m_itemCanceledCount;
        emit itemCanceled(itemIndex);
        emitProgress(true);
        schedule();
        finishIfDone();
        return;
    }

    const DownloadRequest &request = m_items.at(itemIndex).request;
    QString failure;
    bool retryable = true;

    if (!active->localError.isEmpty()) {
        failure = active->localError;
        retryable = false;
    } else if (wasCancelled) {
        failure = tr("Download canceled.");
        retryable = false;
    } else if (networkError != QNetworkReply::NoError) {
        failure = tr("Network error while downloading %1: %2")
                      .arg(QUrl(request.url).fileName(), networkErrorText);
        retryable = networkError != QNetworkReply::AuthenticationRequiredError
            && networkError != QNetworkReply::ProtocolInvalidOperationError
            && (networkError != QNetworkReply::ContentNotFoundError
                || !request.mirrors.isEmpty());
    } else if (status < 200 || status >= 300) {
        failure = tr("Server returned HTTP %1 for %2").arg(status).arg(QUrl(request.url).fileName());
        retryable = isRetryableHttpStatus(status) || !request.mirrors.isEmpty();
    } else if (request.size >= 0 && active->received != request.size) {
        failure = tr("Size mismatch for %1: expected %2 bytes, received %3")
                      .arg(QUrl(request.url).fileName())
                      .arg(request.size)
                      .arg(active->received);
    } else if (!request.sha1.isEmpty()) {
        const QString actual = QString::fromLatin1(active->hash.result().toHex());
        if (actual.compare(request.sha1, Qt::CaseInsensitive) != 0) {
            failure = tr("SHA-1 mismatch for %1").arg(QUrl(request.url).fileName());
        }
    }

    const QString partPath = partialPath(itemIndex);
    if (failure.isEmpty()) {
        active->file->close();
        QFile::remove(request.destination);
        if (!QFile::rename(partPath, request.destination)) {
            failure = tr("Could not finalize %1").arg(request.destination);
            retryable = false;
        }
    } else {
        active->file->close();
    }

    const qint64 actualSize = active->received;
    const bool localError_empty = active->localError.isEmpty();
    cleanupDownload(reply);
    --m_slots;

    const Item &failedItem = m_items.at(itemIndex);
    const bool partHasData = QFileInfo(partPath).exists()
        && QFileInfo(partPath).size() > 0;
    const bool resumeUseful = failure.isEmpty() ? false
        : (m_paused)
            ? partHasData
            : (localError_empty && !wasCancelled
               && (networkError != QNetworkReply::NoError || status < 200 || status >= 300)
               && failedItem.attempts < m_maxAttempts && actualSize > 0
               && (request.size < 0 || actualSize < request.size));
    if (!resumeUseful)
        QFile::remove(partPath);
    else
        m_items[itemIndex].progressed = actualSize;

    if (failure.isEmpty()) {
        emit itemFinished(itemIndex, true);
        finishItem(itemIndex, actualSize);
        schedule();
        return;
    }

    if (wasCancelled) {
        finishIfDone();
        return;
    }

    QFile::remove(request.destination);
    emit itemFinished(itemIndex, false);
    failItem(itemIndex, failure, retryable);
}

void DownloadManager::finishItem(int index, qint64 actualSize)
{
    if (index < 0 || index >= m_items.size() || m_items.at(index).done)
        return;

    Item &item = m_items[index];
    item.done = true;
    item.actualSize = actualSize;
    ++m_completed;
    m_bytesCompleted += actualSize > 0 ? actualSize : qMax<qint64>(item.request.size, 0);
    // Files whose size was not known before are added to the total, otherwise
    // the progress would be larger than one hundred percent.
    if (item.request.size <= 0 && !item.totalAdded && actualSize > 0) {
        m_bytesTotal += actualSize;
        item.totalAdded = true;
    }
    emitProgress(true);
}

void DownloadManager::failItem(int index, const QString &error, bool retryable)
{
    if (index < 0 || index >= m_items.size())
        return;

    Item &item = m_items[index];
    // A batch that has already failed must not arm retry timers: the failure
    // signal would be delayed by every aborted in-flight transfer.
    if (retryable && item.attempts < m_maxAttempts && !m_cancelled && !m_failed) {
        const int delay = kRetryDelayMs * item.attempts;
        ++m_retryTimers;
        QTimer::singleShot(delay, this, [this, index] {
            --m_retryTimers;
            if (m_cancelled || m_failed) {
                finishIfDone();
                return;
            }
            m_queue.prepend(index);
            schedule();
        });
        schedule();
        return;
    }

    failAll(error);
}

void DownloadManager::failAll(const QString &error)
{
    if (m_failed)
        return;
    m_failed = true;
    m_error = error;
    m_queue.clear();
    for (int i = 0; i < m_items.size(); ++i)
        QFile::remove(partialPath(i));
    const auto replies = m_active.keys();
    for (QNetworkReply *reply : replies)
        reply->abort();
    finishIfDone();
}

void DownloadManager::cleanupDownload(QNetworkReply *reply)
{
    ActiveDownload *active = m_active.take(reply);
    if (!active)
        return;
    if (active->file) {
        active->file->close();
        delete active->file;
    }
    reply->deleteLater();
    delete active;
}

void DownloadManager::emitProgress(bool force)
{
    if (!force && m_progressTimer->elapsed() < kProgressIntervalMs)
        return;
    m_progressTimer->restart();
    const qint64 received = bytesReceived();
    const qint64 elapsedMs = m_speedTimer.restart();
    const qint64 delta = received - m_lastSampleBytes;
    m_lastSampleBytes = received;
    if (delta > 0 && elapsedMs > 0) {
        const qint64 instant = delta * 1000 / elapsedMs;
        // Smooth the number a little so the label does not flicker.
        m_bytesPerSecond = m_bytesPerSecond <= 0 ? instant
                                                 : (m_bytesPerSecond * 2 + instant) / 3;
    } else if (delta == 0) {
        m_bytesPerSecond = 0;
        m_etaSeconds = -1;
    }
    if (m_bytesPerSecond > 0 && m_bytesTotal > received)
        m_etaSeconds = (m_bytesTotal - received) / m_bytesPerSecond;
    else
        m_etaSeconds = (m_bytesTotal > 0 && received >= m_bytesTotal) ? 0 : -1;
    emit progress(m_completed, m_total, received, m_bytesTotal);
}

void DownloadManager::finishIfDone()
{
    if (m_slots > 0 || m_retryTimers > 0)
        return;

    if (m_cancelled) {
        if (!m_finishedEmitted) {
            m_finishedEmitted = true;
            emitProgress(true);
            if (m_paused)
                emit paused();
            else
                emit canceled();
        }
        return;
    }

    if (m_failed) {
        if (!m_finishedEmitted) {
            m_finishedEmitted = true;
            emitProgress(true);
            emit failed(m_error);
        }
        return;
    }

    if (m_started && m_completed + m_itemCanceledCount == m_total && !m_finishedEmitted) {
        m_finishedEmitted = true;
        emitProgress(true);
        emit finished();
    }
}
