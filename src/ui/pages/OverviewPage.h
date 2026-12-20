#pragma once

#include <QScrollArea>

class AppController;
class AppCard;
class AppButton;
class ElidedLabel;
class EmptyState;
class DownloadProgress;
class IconLabel;
class MessageBanner;
class PageHeader;
class QLabel;
class StatusPill;

class OverviewPage : public QScrollArea
{
    Q_OBJECT
public:
    explicit OverviewPage(AppController *app, QWidget *parent = nullptr);
    void retranslateUi();

signals:
    void navigateRequested(const QString &pageName);

private:
    QString typeLabel(const QString &type) const;
    void refresh();

    AppController *m_app = nullptr;

    PageHeader *m_header = nullptr;
    MessageBanner *m_launchBanner = nullptr;
    MessageBanner *m_installBanner = nullptr;
    DownloadProgress *m_download = nullptr;
    AppCard *m_emptyCard = nullptr;
    EmptyState *m_emptyState = nullptr;
    AppCard *m_activeCard = nullptr;
    IconLabel *m_activeIcon = nullptr;
    QLabel *m_activeName = nullptr;
    StatusPill *m_activePill = nullptr;
    QLabel *m_activeMeta = nullptr;
    ElidedLabel *m_activePath = nullptr;
    QLabel *m_launchingLabel = nullptr;
    AppButton *m_stopButton = nullptr;
    AppButton *m_playButton = nullptr;
    AppButton *m_folderButton = nullptr;

    QWidget *m_summaryRow = nullptr;
    IconLabel *m_javaIcon = nullptr;
    QLabel *m_javaTitle = nullptr;
    ElidedLabel *m_javaSummary = nullptr;
    QLabel *m_javaDetail = nullptr;
    StatusPill *m_javaPill = nullptr;
    AppButton *m_javaSettingsButton = nullptr;
    AppButton *m_detectButton = nullptr;

    IconLabel *m_accountIcon = nullptr;
    QLabel *m_accountTitle = nullptr;
    ElidedLabel *m_accountName = nullptr;
    ElidedLabel *m_accountDetail = nullptr;
    StatusPill *m_accountPill = nullptr;
    AppButton *m_accountSettingsButton = nullptr;
    AppButton *m_signInButton = nullptr;

    AppCard *m_dataCard = nullptr;
    IconLabel *m_dataIcon = nullptr;
    QLabel *m_dataTitle = nullptr;
    ElidedLabel *m_dataSummary = nullptr;
    AppButton *m_openDataButton = nullptr;
    ElidedLabel *m_statusLabel = nullptr;
};
