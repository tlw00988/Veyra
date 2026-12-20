#pragma once

#include <QScrollArea>
#include <QVariantList>

class AppController;
class AppButton;
class AppCard;
class AppDialog;
class DownloadProgress;
class ElidedLabel;
class EmptyState;
class MessageBanner;
class PageHeader;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QSpinBox;
class QVBoxLayout;

class InstancesPage : public QScrollArea
{
    Q_OBJECT
public:
    explicit InstancesPage(AppController *app, QWidget *parent = nullptr);
    void retranslateUi();
    void openDialog(const QString &name);
    void openInstallDialog();
    void openInstallDialogWith(const QString &arg);

signals:
    void navigateRequested(const QString &pageName);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void refresh();
    void refreshInstanceList();
    void refreshDetails();
    void refreshLog();
    void refreshTaskCard();
    void rebuildInstallDialog();
    void refreshInstallDialog();
    void rebuildInnerDialogs();
    void refreshModpackPreview();
    void refreshDiagnosis();

    QString typeLabel(const QString &type) const;

    AppController *m_app = nullptr;
    QVariantList m_installOptions;
    QVariantList m_installLoaderVersions;
    QString m_removeId;
    QString m_removeName;

    PageHeader *m_header = nullptr;
    AppButton *m_importModpackButton = nullptr;
    AppButton *m_importInstanceButton = nullptr;
    AppButton *m_installButton = nullptr;

    MessageBanner *m_launchBanner = nullptr;

    QFrame *m_taskCard = nullptr;
    class IconLabel *m_taskIcon = nullptr;
    QLabel *m_taskTitle = nullptr;
    QLabel *m_taskPercent = nullptr;
    QProgressBar *m_taskProgress = nullptr;
    QLabel *m_taskDetail = nullptr;
    AppButton *m_taskCancel = nullptr;
    AppButton *m_taskRetry = nullptr;

    DownloadProgress *m_loaderDownload = nullptr;
    DownloadProgress *m_modpackDownload = nullptr;
    DownloadProgress *m_transferDownload = nullptr;

    AppCard *m_emptyCard = nullptr;
    EmptyState *m_emptyState = nullptr;
    QWidget *m_splitRow = nullptr;
    QLineEdit *m_instanceSearch = nullptr;
    QComboBox *m_instanceSort = nullptr;
    QComboBox *m_instanceTagFilter = nullptr;
    QListWidget *m_instanceList = nullptr;
    QScrollArea *m_detailScroll = nullptr;
    QWidget *m_detailContent = nullptr;
    QVBoxLayout *m_detailLayout = nullptr;

    AppCard *m_detailCard = nullptr;
    QLabel *m_activeName = nullptr;
    class StatusPill *m_activeTypePill = nullptr;
    QLabel *m_activeMeta = nullptr;
    ElidedLabel *m_activeDir = nullptr;
    QLabel *m_launchingLabel = nullptr;
    AppButton *m_stopButton = nullptr;
    AppButton *m_playButton = nullptr;
    AppButton *m_jumpButton = nullptr;
    AppButton *m_openFolderButton = nullptr;
    AppButton *m_logsButton = nullptr;
    AppButton *m_renameButton = nullptr;
    AppButton *m_duplicateButton = nullptr;
    AppButton *m_exportButton = nullptr;
    AppButton *m_exportMrpackButton = nullptr;
    AppButton *m_removeButton = nullptr;
    AppButton *m_rollbackButton = nullptr;
    QLabel *m_rollbackStatus = nullptr;
    QLabel *m_tagsLabel = nullptr;
    QLineEdit *m_tagsField = nullptr;
    AppButton *m_saveTagsButton = nullptr;
    AppButton *m_resourceButton = nullptr;
    AppButton *m_shaderButton = nullptr;

    AppCard *m_prereqCard = nullptr;
    QLabel *m_prereqTitle = nullptr;
    class IconLabel *m_prereqJavaIcon = nullptr;
    QLabel *m_javaSummary = nullptr;
    QLabel *m_javaDetail = nullptr;
    class StatusPill *m_javaPill = nullptr;
    AppButton *m_javaManage = nullptr;
    class IconLabel *m_prereqAccountIcon = nullptr;
    QLabel *m_accountName = nullptr;
    QLabel *m_accountDetail = nullptr;
    class StatusPill *m_accountPill = nullptr;
    AppButton *m_accountManage = nullptr;

    AppCard *m_logCard = nullptr;
    QLabel *m_logTitle = nullptr;
    class StatusPill *m_logPill = nullptr;
    QComboBox *m_logLevelBox = nullptr;
    AppButton *m_copyLogButton = nullptr;
    AppButton *m_clearLogButton = nullptr;
    AppButton *m_openLogFileButton = nullptr;
    QPlainTextEdit *m_logView = nullptr;
    QLabel *m_commandPreview = nullptr;
    QComboBox *m_logSourceCombo = nullptr;
    QLineEdit *m_logSearch = nullptr;
    AppButton *m_uploadLogButton = nullptr;
    QLabel *m_uploadLogResult = nullptr;
    QFrame *m_diagnosisCard = nullptr;
    QVBoxLayout *m_diagnosisLayout = nullptr;

    AppCard *m_launchSettingsCard = nullptr;
    QLabel *m_launchSettingsTitle = nullptr;
    QSpinBox *m_instanceMemorySpin = nullptr;
    QLineEdit *m_instanceJvmArgsField = nullptr;
    QLineEdit *m_instanceGameArgsField = nullptr;
    AppButton *m_saveLaunchSettingsButton = nullptr;
    QLabel *m_instanceMemoryLabel = nullptr;
    QLabel *m_instanceJvmArgsLabel = nullptr;
    QLabel *m_instanceGameArgsLabel = nullptr;

    // Install dialog.
    AppDialog *m_installDialog = nullptr;
    QLabel *m_installDescription = nullptr;
    QLineEdit *m_versionFilter = nullptr;
    AppButton *m_refreshVersionsButton = nullptr;
    class SettingRow *m_categoryRow = nullptr;
    QLabel *m_categoryTitle = nullptr;
    QLabel *m_categoryDescription = nullptr;
    QComboBox *m_categoryCombo = nullptr;
    class SettingRow *m_versionRow = nullptr;
    QLabel *m_versionTitle = nullptr;
    QLabel *m_versionDescription = nullptr;
    QComboBox *m_versionCombo = nullptr;
    QProgressBar *m_versionsBusy = nullptr;
    MessageBanner *m_versionsError = nullptr;
    class SettingRow *m_nameRow = nullptr;
    QLabel *m_nameTitle = nullptr;
    QLabel *m_nameDescription = nullptr;
    QLineEdit *m_nameField = nullptr;
    class SettingRow *m_loaderRow = nullptr;
    QLabel *m_loaderTitle = nullptr;
    QLabel *m_loaderDescription = nullptr;
    QComboBox *m_loaderCombo = nullptr;
    SettingRow *m_loaderVersionRow = nullptr;
    QLabel *m_loaderVersionTitle = nullptr;
    QLabel *m_loaderVersionDescription = nullptr;
    QComboBox *m_loaderVersionCombo = nullptr;
    QLabel *m_installHint = nullptr;
    AppButton *m_installCancel = nullptr;
    AppButton *m_installConfirm = nullptr;

    // Quick play dialog.
    AppDialog *m_quickPlayDialog = nullptr;
    QLabel *m_quickPlayDescription = nullptr;
    QLabel *m_quickPlayWorldTitle = nullptr;
    QLabel *m_quickPlayWorldDescription = nullptr;
    QLabel *m_quickPlayServerTitle = nullptr;
    QLabel *m_quickPlayServerDescription = nullptr;
    QLineEdit *m_quickPlayWorld = nullptr;
    QLineEdit *m_quickPlayServer = nullptr;
    AppButton *m_quickPlayCancel = nullptr;
    AppButton *m_quickPlayStart = nullptr;

    // Mrpack export dialog.
    AppDialog *m_mrpackDialog = nullptr;
    QLabel *m_mrpackDescription = nullptr;
    QLabel *m_mrpackNameTitle = nullptr;
    QLabel *m_mrpackNameDescription = nullptr;
    QLabel *m_mrpackVersionTitle = nullptr;
    QLabel *m_mrpackVersionDescription = nullptr;
    QLabel *m_mrpackFileTitle = nullptr;
    QLabel *m_mrpackFileDescription = nullptr;
    QLineEdit *m_mrpackNameField = nullptr;
    QLineEdit *m_mrpackVersionField = nullptr;
    QLineEdit *m_mrpackField = nullptr;
    AppButton *m_mrpackBrowse = nullptr;
    AppButton *m_mrpackCancel = nullptr;
    AppButton *m_mrpackExport = nullptr;

    // Remove dialog.
    AppDialog *m_removeDialog = nullptr;
    QLabel *m_removeText = nullptr;
    AppButton *m_removeCancel = nullptr;
    AppButton *m_removeConfirm = nullptr;

    // Modpack import dialog.
    AppDialog *m_modpackDialog = nullptr;
    QLabel *m_modpackDescription = nullptr;
    QLabel *m_modpackFileTitle = nullptr;
    QLabel *m_modpackFileDescription = nullptr;
    QLabel *m_modpackNameTitle = nullptr;
    QLabel *m_modpackNameDescription = nullptr;
    QLineEdit *m_modpackPath = nullptr;
    QLineEdit *m_modpackName = nullptr;
    AppButton *m_modpackBrowse = nullptr;
    QLabel *m_modpackPreview = nullptr;
    MessageBanner *m_modpackError = nullptr;
    AppButton *m_modpackCancel = nullptr;
    AppButton *m_modpackConfirm = nullptr;

    // Rename / duplicate / export / import dialogs.
    AppDialog *m_renameDialog = nullptr;
    QLineEdit *m_renameField = nullptr;
    AppButton *m_renameCancel = nullptr;
    AppButton *m_renameConfirm = nullptr;

    AppDialog *m_duplicateDialog = nullptr;
    QLineEdit *m_duplicateField = nullptr;
    AppButton *m_duplicateCancel = nullptr;
    AppButton *m_duplicateConfirm = nullptr;

    AppDialog *m_exportDialog = nullptr;
    QLineEdit *m_exportField = nullptr;
    AppButton *m_exportBrowse = nullptr;
    AppButton *m_exportCancel = nullptr;
    AppButton *m_exportConfirm = nullptr;

    AppDialog *m_importInstanceDialog = nullptr;
    QLineEdit *m_importInstanceField = nullptr;
    AppButton *m_importInstanceBrowse = nullptr;
    AppButton *m_importInstanceCancel = nullptr;
    AppButton *m_importInstanceConfirm = nullptr;
};
