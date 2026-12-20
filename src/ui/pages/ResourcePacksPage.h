#pragma once

#include <QScrollArea>

class AppController;
class AppCard;
class AppButton;
class ElidedLabel;
class EmptyState;
class MessageBanner;
class PageHeader;
class QCheckBox;
class QLabel;
class QVBoxLayout;
class QWidget;

class ResourcePacksPage : public QScrollArea
{
    Q_OBJECT
public:
    explicit ResourcePacksPage(AppController *app, QWidget *parent = nullptr);
    void retranslateUi();

signals:
    void navigateRequested(const QString &pageName);

private:
    void refresh();
    void rebuildUpdates();
    void rebuildRows();

    AppController *m_app = nullptr;
    PageHeader *m_header = nullptr;
    MessageBanner *m_runningBanner = nullptr;
    AppCard *m_instanceCard = nullptr;
    QLabel *m_instanceName = nullptr;
    AppButton *m_importButton = nullptr;
    AppButton *m_folderButton = nullptr;
    AppCard *m_packsCard = nullptr;
    QLabel *m_packsTitle = nullptr;
    QVBoxLayout *m_rowsLayout = nullptr;
    AppCard *m_updatesCard = nullptr;
    QLabel *m_updatesTitle = nullptr;
    AppButton *m_updatesButton = nullptr;
    QLabel *m_updatesStatus = nullptr;
    QVBoxLayout *m_updatesLayout = nullptr;
    EmptyState *m_empty = nullptr;
};
