#pragma once

#include <QScrollArea>

class AppController;
class AppButton;
class AppCard;
class EmptyState;
class PageHeader;
class QLabel;
class QLineEdit;
class QVBoxLayout;
class AppDialog;
class QPlainTextEdit;

class ShaderPacksPage : public QScrollArea
{
    Q_OBJECT
public:
    explicit ShaderPacksPage(AppController *app, QWidget *parent = nullptr);
    void retranslateUi();

signals:
    void navigateRequested(const QString &pageName);

private:
    void refresh();
    void rebuildUpdates();
    void rebuildInstalled();
    void rebuildProjectList(QVBoxLayout *layout, QWidget *parent, const QVariantList &items);
    QWidget *makeProjectRow(const QVariantMap &data, bool alt, QWidget *parent);

    AppController *m_app = nullptr;
    PageHeader *m_header = nullptr;
    AppCard *m_instanceCard = nullptr;
    QLabel *m_instanceName = nullptr;
    AppButton *m_importButton = nullptr;
    AppButton *m_folderButton = nullptr;
    AppCard *m_installedCard = nullptr;
    QLabel *m_installedTitle = nullptr;
    QVBoxLayout *m_installedLayout = nullptr;
    QLabel *m_noInstalled = nullptr;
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
    AppDialog *m_configDialog = nullptr;
    QLabel *m_configTitle = nullptr;
    QPlainTextEdit *m_configEdit = nullptr;
    AppButton *m_configSave = nullptr;
    AppButton *m_configCancel = nullptr;
    QString m_configFile;
};
