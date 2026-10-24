#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QHash>
#include <QNetworkAccessManager>
#include <QString>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QThreadPool>
#include <QVector>

class QNetworkReply;
class QSaveFile;
class QTimer;
class QElapsedTimer;

struct DownloadRequest
{
    QString url;
    QString destination;
    QString sha1;
    qint64 size = -1;
};

// Concurrent, cancellable downloader with retries and SHA-1/size validation.
// Files are written through QSaveFile and only committed after validation.
class DownloadManager : public QObject
{
    Q_OBJECT

public:
    explicit DownloadManager(QObject *parent = nullptr);
    ~DownloadManager() override;

    void setConcurrency(int value);
    void setMaxAttempts(int value);

    void enqueue(const QVector<DownloadRequest> &requests);
    void start();
    void cancel();

    bool isRunning() const;
    int totalCount() const;
    int completedCount() const;
    qint64 bytesTotal() const;
    qint64 bytesReceived() const;

signals:
    void progress(int completed, int total, qint64 bytesReceived, qint64 bytesTotal);
    void finished();
    void failed(const QString &error);
    void canceled();

private:
    struct Item
    {
        DownloadRequest request;
        int attempts = 0;
        bool done = false;
        bool totalAdded = false;
        qint64 actualSize = 0;
        // The high-water mark of the bytes of this item; a retried transfer
        // never moves the reported progress backwards.
        qint64 progressed = 0;
    };

    struct ActiveDownload
    {
        QNetworkReply *reply = nullptr;
        QSaveFile *file = nullptr;
        int itemIndex = -1;
        QCryptographicHash hash{QCryptographicHash::Sha1};
        qint64 received = 0;
        QString localError;
    };

    struct VerifyResult
    {
        bool valid = false;
        QString error;
    };

    static VerifyResult verifyFile(const DownloadRequest &request);

    void schedule();
    void startVerification(int index);
    void startNetwork(int index);
    void onNetworkReadyRead(QNetworkReply *reply);
    void onNetworkFinished(QNetworkReply *reply);
    void finishItem(int index, qint64 actualSize);
    void failItem(int index, const QString &error, bool retryable);
    void failAll(const QString &error);
    void cleanupDownload(QNetworkReply *reply);
    void emitProgress(bool force = false);
    void finishIfDone();

    QNetworkAccessManager m_network;
    QThreadPool m_verificationPool;
    QVector<Item> m_items;
    QQueue<int> m_queue;
    QHash<QNetworkReply *, ActiveDownload *> m_active;

    int m_concurrency = 6;
    int m_maxAttempts = 3;
    int m_total = 0;
    int m_completed = 0;
    qint64 m_bytesTotal = 0;
    qint64 m_bytesCompleted = 0;
    int m_slots = 0;
    int m_retryTimers = 0;
    bool m_started = false;
    bool m_cancelled = false;
    bool m_failed = false;
    bool m_finishedEmitted = false;
    QString m_error;
    QElapsedTimer *m_progressTimer = nullptr;
};
