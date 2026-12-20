#pragma once

#include <QScrollArea>

class AppController;
class AppButton;
class AppCard;
class EmptyState;
class MessageBanner;
class PageHeader;
class QComboBox;
class QLabel;
class QLineEdit;
class QVBoxLayout;

class DatapacksPage : public QScrollArea
{
    Q_OBJECT
public:
    explicit DatapacksPage(AppController *app, QWidget *parent = nullptr);
    void retranslateUi();
    void rebuildResultsLayout();

signals:
    void navigateRequested(const QString &pageName);

private:
    void refresh();
    void rebuildUpdates();
    void rebuildInstalled();
    void rebuildRecommended();
    void rebuildResults();
    QWidget *makeProjectRow(const QVariantMap &data, bool alt, QWidget *parent);

    AppController *m_app = nullptr;
    PageHeader *m_header = nullptr;
    MessageBanner *m_runningBanner = nullptr;
    AppCard *m_instanceCard = nullptr;
    QLabel *m_instanceName = nullptr;
    AppButton *m_importButton = nullptr;
    AppButton *m_folderButton = nullptr;
    QLabel *m_worldTitle = nullptr;
    QLabel *m_worldDesc = nullptr;
    QComboBox *m_worldCombo = nullptr;
    AppButton *m_renameWorldButton = nullptr;
    AppButton *m_deleteWorldButton = nullptr;
    AppButton *m_backupWorldButton = nullptr;
    AppButton *m_restoreWorldButton = nullptr;
    AppButton *m_importWorldButton = nullptr;
    AppCard *m_worldCard = nullptr;
    AppCard *m_packsCard = nullptr;
    QLabel *m_packsTitle = nullptr;
    QVBoxLayout *m_packsLayout = nullptr;
    AppCard *m_recommendedCard = nullptr;
    QLabel *m_recommendedTitle = nullptr;
    QLabel *m_recommendedSubtitle = nullptr;
    QVBoxLayout *m_recommendedLayout = nullptr;
    AppCard *m_searchCard = nullptr;
    QLineEdit *m_searchField = nullptr;
    AppButton *m_searchButton = nullptr;
    AppCard *m_resultsCard = nullptr;
    QLabel *m_resultsTitle = nullptr;
    QVBoxLayout *m_resultsLayout = nullptr;
    AppCard *m_updatesCard = nullptr;
    QLabel *m_updatesTitle = nullptr;
    AppButton *m_updatesButton = nullptr;
    QLabel *m_updatesStatus = nullptr;
    QVBoxLayout *m_updatesLayout = nullptr;
    EmptyState *m_empty = nullptr;
};
