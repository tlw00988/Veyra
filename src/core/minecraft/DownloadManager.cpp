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

bool isRetryableHttpStatus(int status)
{
    return status >= 500 || status == 408 || status == 429;
}
} // namespace

DownloadManager::DownloadManager(QObject *parent)
    : QObject(parent)
    , m_progressTimer(new QElapsedTimer)
{
    m_verificationPool.setMaxThreadCount(2);
    m_network.setTransferTimeout(60000);
    m_progressTimer->start();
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
                active->file->cancelWriting();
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

        Item item;
        item.request = request;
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

void DownloadManager::cancel()
{
    if (m_cancelled || m_failed)
        return;
    m_cancelled = true;
    m_queue.clear();
    const auto replies = m_active.keys();
    for (QNetworkReply *reply : replies)
        reply->abort();
    finishIfDone();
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
        if (index < 0 || index >= m_items.size() || m_items.at(index).done)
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

        if (result.valid) {
            const qint64 actualSize = QFileInfo(m_items.at(index).request.destination).size();
            --m_slots;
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

    Item &item = m_items[index];
    ++item.attempts;

    QDir().mkpath(QFileInfo(item.request.destination).absolutePath());
    auto *file = new QSaveFile(item.request.destination);
    if (!file->open(QIODevice::WriteOnly)) {
        const QString error = tr("Cannot write %1: %2")
                                  .arg(item.request.destination, file->errorString());
        delete file;
        --m_slots;
        failItem(index, error, false);
        return;
    }

    QNetworkRequest request{QUrl(item.request.url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("VeyraLauncher/%1").arg(QStringLiteral(VEYRA_VERSION)));

    QNetworkReply *reply = m_network.get(request);
    auto *active = new ActiveDownload;
    active->reply = reply;
    active->file = file;
    active->itemIndex = index;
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
        retryable = networkError != QNetworkReply::ContentNotFoundError
            && networkError != QNetworkReply::AuthenticationRequiredError
            && networkError != QNetworkReply::ProtocolInvalidOperationError;
    } else if (status < 200 || status >= 300) {
        failure = tr("Server returned HTTP %1 for %2").arg(status).arg(QUrl(request.url).fileName());
        retryable = isRetryableHttpStatus(status);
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

    if (failure.isEmpty() && !active->file->commit()) {
        failure = tr("Could not finalize %1: %2")
                      .arg(request.destination, active->file->errorString());
        retryable = false;
    }

    const qint64 actualSize = active->received;
    cleanupDownload(reply);
    --m_slots;

    if (failure.isEmpty()) {
        finishItem(itemIndex, actualSize);
        schedule();
        return;
    }

    if (wasCancelled) {
        finishIfDone();
        return;
    }

    QFile::remove(request.destination);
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
        active->file->cancelWriting();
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
    emit progress(m_completed, m_total, bytesReceived(), m_bytesTotal);
}

void DownloadManager::finishIfDone()
{
    if (m_slots > 0 || m_retryTimers > 0)
        return;

    if (m_cancelled) {
        if (!m_finishedEmitted) {
            m_finishedEmitted = true;
            emitProgress(true);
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

    if (m_started && m_completed == m_total && !m_finishedEmitted) {
        m_finishedEmitted = true;
        emitProgress(true);
        emit finished();
    }
}
