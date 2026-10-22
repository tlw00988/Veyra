#pragma once

#include <QObject>
#include <QVariantList>
#include <QVector>

class QProcess;
class QTimer;

struct JavaInfo
{
    QString path;
    QString version;
    QString vendor;
    QString architecture;
    int majorVersion = 0;
    bool valid = false;
    QString error;

    QString label() const;
};

class JavaDetector : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList installations READ installations NOTIFY installationsChanged)
    Q_PROPERTY(bool detecting READ isDetecting NOTIFY detectingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(int progressTotal READ progressTotal NOTIFY progressChanged)

public:
    explicit JavaDetector(QObject *parent = nullptr);
    ~JavaDetector() override;

    QVariantList installations() const;
    bool isDetecting() const;
    QString error() const;
    int progress() const;
    int progressTotal() const;

    Q_INVOKABLE void detect(const QString &preferredPath = {});
    Q_INVOKABLE QVariantMap findForMajor(int majorVersion) const;
    Q_INVOKABLE QString pathForMajor(int majorVersion) const;
    Q_INVOKABLE QVariantMap findForPath(const QString &path) const;

    const QVector<JavaInfo> &detected() const { return m_results; }

    static int parseMajorVersion(const QString &version);
    static JavaInfo parseOutput(const QString &path, const QByteArray &output, int exitCode,
                                const QString &processError = {});

signals:
    void installationsChanged();
    void detectingChanged();
    void errorChanged();
    void progressChanged();
    void detectionFinished();

private:
    void startNext();
    void finishDetection();
    void probe(const QString &path);
    void addCandidate(const QString &path);
    void setError(const QString &error);

    QVector<QString> m_candidates;
    QVector<JavaInfo> m_results;
    QVariantList m_variantResults;
    QProcess *m_process = nullptr;
    QTimer *m_timeout = nullptr;
    int m_index = 0;
    bool m_detecting = false;
    QString m_error;
};
