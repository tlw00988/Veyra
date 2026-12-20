#pragma once

#include <QScrollArea>
#include <QSet>

class AppController;
class AppButton;
class AppCard;
class AppDialog;
class DownloadProgress;
class EmptyState;
class MessageBanner;
class PageHeader;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QTextBrowser;
class QTextEdit;
class QVBoxLayout;

class ModsPage : public QScrollArea
{
    Q_OBJECT
public:
    explicit ModsPage(AppController *app, QWidget *parent = nullptr);
    void retranslateUi();
    void openDialog(const QString &name);

signals:
    void navigateRequested(const QString &pageName);

private:
    void refresh();
    void refreshTransient();
    void updateLoaderLog();
    void rebuildRecommended();
    void rebuildResults();
    void rebuildInstalled();
    void rebuildDependencyTree();
    void updateBatchButtons();
    void rebuildModpackSection();
    void rebuildLoaderVersions();
    void refreshDetails();
    void refreshPlan();
    void selectLoader(const QString &type);
    void openLoaderLog();
    void openDetailsDialog();

    AppController *m_app = nullptr;
    QString m_loaderType = QStringLiteral("fabric");
    bool m_loaderPickerOpen = false;

    PageHeader *m_header = nullptr;
    MessageBanner *m_noInstanceBanner = nullptr;
    MessageBanner *m_errorBanner = nullptr;
    MessageBanner *m_statusBanner = nullptr;
    MessageBanner *m_noticesBanner = nullptr;
    QLabel *m_loaderHint = nullptr;
    QWidget *m_loaderLogRow = nullptr;
    QLabel *m_loaderLogHint = nullptr;
    AppButton *m_loaderLogButton = nullptr;
    DownloadProgress *m_download = nullptr;

    AppCard *m_instanceCard = nullptr;
    QLabel *m_instanceTitle = nullptr;
    QLabel *m_instanceSubtitle = nullptr;
    class StatusPill *m_loaderPill = nullptr;
    QWidget *m_loaderPickerRow = nullptr;
    QWidget *m_changeRow = nullptr;
    QLabel *m_loaderBusyLabel = nullptr;
    QWidget *m_loaderVersionRow = nullptr;
    QLabel *m_loaderVersionLabel = nullptr;
    QComboBox *m_loaderVersionBox = nullptr;
    AppButton *m_installLoaderButton = nullptr;

    AppCard *m_searchCard = nullptr;
    QLineEdit *m_searchField = nullptr;
    AppButton *m_searchButton = nullptr;

    AppCard *m_recommendedCard = nullptr;
    QLabel *m_recommendedTitle = nullptr;
    QLabel *m_recommendedSubtitle = nullptr;
    QVBoxLayout *m_recommendedLayout = nullptr;

    AppCard *m_resultsCard = nullptr;
    QLabel *m_resultsTitle = nullptr;
    QVBoxLayout *m_resultsLayout = nullptr;

    AppCard *m_treeCard = nullptr;
    QLabel *m_treeTitle = nullptr;
    QLabel *m_treeSubtitle = nullptr;
    QVBoxLayout *m_treeLayout = nullptr;

    AppCard *m_installedCard = nullptr;
    QLabel *m_installedTitle = nullptr;
    QLabel *m_installedCountLabel = nullptr;
    QLineEdit *m_installedSearchField = nullptr;
    QComboBox *m_installedStateBox = nullptr;
    QComboBox *m_installedSortBox = nullptr;
    AppButton *m_openModsFolderButton = nullptr;
    AppButton *m_importModButton = nullptr;
    AppButton *m_checkUpdatesButton = nullptr;
    AppButton *m_updateAllButton = nullptr;
    AppButton *m_enableAllButton = nullptr;
    AppButton *m_disableAllButton = nullptr;
    AppButton *m_batchEnableButton = nullptr;
    AppButton *m_batchDisableButton = nullptr;
    AppButton *m_batchRemoveButton = nullptr;
    AppButton *m_selectAllButton = nullptr;
    QLabel *m_selectionLabel = nullptr;
    QSet<QString> m_selectedModFiles;
    AppCard *m_modpackCard = nullptr;
    QLabel *m_modpackTitle = nullptr;
    QLineEdit *m_modpackSearchField = nullptr;
    AppButton *m_modpackSearchButton = nullptr;
    AppButton *m_modpackUpdatesButton = nullptr;
    QVBoxLayout *m_modpackUpdatesLayout = nullptr;
    QVBoxLayout *m_modpackResultsLayout = nullptr;
    QVBoxLayout *m_installedLayout = nullptr;

    EmptyState *m_empty = nullptr;

    AppDialog *m_loaderLogDialog = nullptr;
    QTextEdit *m_loaderLogEdit = nullptr;
    AppButton *m_loaderLogCopy = nullptr;
    AppButton *m_loaderLogClose = nullptr;

    AppDialog *m_detailsDialog = nullptr;
    QLabel *m_detailsTitle = nullptr;
    class ProjectIcon *m_detailsIcon = nullptr;
    QLabel *m_detailsAuthor = nullptr;
    QLabel *m_detailsStats = nullptr;
    QLabel *m_detailsDescription = nullptr;
    QWidget *m_detailsVersionRow = nullptr;
    QLabel *m_detailsVersionLabel = nullptr;
    QComboBox *m_detailsVersionBox = nullptr;
    AppButton *m_detailsInstallButton = nullptr;
    QWidget *m_detailsCategories = nullptr;
    QWidget *m_detailsGallery = nullptr;
    QTextBrowser *m_detailsBody = nullptr;
    AppButton *m_detailsIssues = nullptr;
    AppButton *m_detailsSource = nullptr;
    AppButton *m_detailsClose = nullptr;

    AppDialog *m_dependencyDialog = nullptr;
    QLabel *m_dependencyHint = nullptr;
    QVBoxLayout *m_dependencyLayout = nullptr;
    AppButton *m_dependencyCancel = nullptr;
    AppButton *m_dependencyInstall = nullptr;
    QList<QCheckBox *> m_planOptionalChecks;
};
