#include "ui/pages/InstancesPage.h"

#include "core/Format.h"
#include "core/InstanceManager.h"
#include "core/JavaDetector.h"
#include "core/launch/GameLauncher.h"
#include "core/mods/InstanceTransfer.h"
#include "core/mods/LoaderManager.h"
#include "core/mods/ModpackInstaller.h"
#include "core/minecraft/VersionCatalog.h"
#include "core/minecraft/VersionInstaller.h"
#include "core/auth/AccountManager.h"
#include "ui/AppController.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QProgressBar>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

InstancesPage::InstancesPage(AppController *app, QWidget *parent)
    : QScrollArea(parent)
    , m_app(app)
{
    setAcceptDrops(true);
    QVBoxLayout *layout = nullptr;
    QWidget *content = UiUtil::setupScrollPage(this, &layout);

    m_header = new PageHeader(QString(), QString(), content);
    m_importModpackButton = new AppButton(QString(), QStringLiteral("document-open"),
                                          QStringLiteral("secondary"), m_header);
    m_importInstanceButton = new AppButton(QString(), QStringLiteral("document-open"),
                                           QStringLiteral("secondary"), m_header);
    m_installButton = new AppButton(QString(), QStringLiteral("list-add"),
                                    QStringLiteral("primary"), m_header);
    m_header->addAction(m_importModpackButton);
    m_header->addAction(m_importInstanceButton);
    m_header->addAction(m_installButton);
    layout->addWidget(m_header);

    m_launchBanner = new MessageBanner(QStringLiteral("critical"), content);
    layout->addWidget(m_launchBanner);
    connect(m_launchBanner, &MessageBanner::actionClicked, this, [this] { m_app->openGameLog(); });

    // Installer task card.
    m_taskCard = new QFrame(content);
    m_taskCard->setObjectName(QStringLiteral("taskCard"));
    auto *taskLayout = new QVBoxLayout(m_taskCard);
    taskLayout->setContentsMargins(18, 18, 18, 18);
    taskLayout->setSpacing(8);
    auto *taskHeader = new QHBoxLayout;
    taskHeader->setSpacing(8);
    m_taskIcon = new IconLabel(QStringLiteral("download"), 18, QStringLiteral("accent"), m_taskCard);
    m_taskTitle = makeLabel(QString(), QStringLiteral("text"), QStringLiteral("demi"));
    m_taskPercent = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0);
    taskHeader->addWidget(m_taskIcon);
    taskHeader->addWidget(m_taskTitle, 1);
    taskHeader->addWidget(m_taskPercent);
    taskLayout->addLayout(taskHeader);
    m_taskProgress = new QProgressBar(m_taskCard);
    m_taskProgress->setTextVisible(false);
    m_taskProgress->setFixedHeight(8);
    m_taskProgress->setRange(0, 1000);
    taskLayout->addWidget(m_taskProgress);
    m_taskDetail = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    taskLayout->addWidget(m_taskDetail);
    auto *taskButtons = new QHBoxLayout;
    m_taskCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_taskCard);
    m_taskRetry = new AppButton(QString(), QStringLiteral("view-refresh"),
                                QStringLiteral("primary"), m_taskCard);
    taskButtons->addStretch(1);
    taskButtons->addWidget(m_taskCancel);
    taskButtons->addWidget(m_taskRetry);
    taskLayout->addLayout(taskButtons);
    layout->addWidget(m_taskCard);
    connect(m_taskCancel, &QPushButton::clicked, this, [this] { m_app->cancelInstall(); });
    connect(m_taskRetry, &QPushButton::clicked, this, [this] { m_app->retryInstall(); });

    m_loaderDownload = new DownloadProgress(content);
    m_modpackDownload = new DownloadProgress(content);
    m_transferDownload = new DownloadProgress(content);
    connect(m_loaderDownload, &DownloadProgress::pauseClicked, this, [this] {
        if (m_app->loaders()->isPaused())
            m_app->loaders()->resume();
        else
            m_app->loaders()->pause();
        refreshTaskCard();
    });
    connect(m_modpackDownload, &DownloadProgress::pauseClicked, this, [this] {
        if (m_app->modpacks()->isPaused())
            m_app->modpacks()->resume();
        else
            m_app->modpacks()->pause();
        refreshTaskCard();
    });
    layout->addWidget(m_loaderDownload);
    layout->addWidget(m_modpackDownload);
    layout->addWidget(m_transferDownload);
    connect(m_loaderDownload, &DownloadProgress::cancelClicked, this,
            [this] { m_app->cancelLoaderInstall(); });
    connect(m_modpackDownload, &DownloadProgress::cancelClicked, this,
            [this] { m_app->cancelModpackImport(); });

    m_emptyCard = new AppCard(content);
    m_emptyState = new EmptyState(QStringLiteral("applications-games"), m_emptyCard);
    m_emptyCard->body()->addWidget(m_emptyState);
    layout->addWidget(m_emptyCard);
    connect(m_emptyState, &EmptyState::actionClicked, this, &InstancesPage::openInstallDialog);

    // Split row: instance list + details.
    m_splitRow = new QWidget(content);
    auto *splitLayout = new QHBoxLayout(m_splitRow);
    splitLayout->setContentsMargins(0, 0, 0, 0);
    splitLayout->setSpacing(18);
    m_splitRow->setMinimumHeight(420);

    auto *listCard = new QFrame(m_splitRow);
    listCard->setObjectName(QStringLiteral("appCard"));
    listCard->setMinimumWidth(220);
    listCard->setMaximumWidth(300);
    listCard->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    auto *listCardLayout = new QVBoxLayout(listCard);
    listCardLayout->setContentsMargins(8, 8, 8, 8);
    listCardLayout->setSpacing(4);
    m_instanceSearch = new QLineEdit(listCard);
    m_instanceSearch->setClearButtonEnabled(true);
    listCardLayout->addWidget(m_instanceSearch);
    auto *instanceFilterRow = new QHBoxLayout;
    instanceFilterRow->setSpacing(4);
    m_instanceSort = new QComboBox(listCard);
    m_instanceTagFilter = new QComboBox(listCard);
    m_instanceSort->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_instanceTagFilter->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    instanceFilterRow->addWidget(m_instanceSort, 1);
    instanceFilterRow->addWidget(m_instanceTagFilter, 1);
    listCardLayout->addLayout(instanceFilterRow);
    m_instanceList = new QListWidget(listCard);
    m_instanceList->setSpacing(2);
    m_instanceList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_instanceList->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    listCardLayout->addWidget(m_instanceList);
    splitLayout->addWidget(listCard, 1);
    connect(m_instanceList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *current) {
        if (!current)
            return;
        const QString id = current->data(Qt::UserRole).toString();
        if (!id.isEmpty())
            QTimer::singleShot(0, this, [this, id] { m_app->selectInstance(id); });
    });

    m_detailScroll = new QScrollArea(m_splitRow);
    m_detailScroll->setWidgetResizable(true);
    m_detailScroll->setFrameShape(QFrame::NoFrame);
    m_detailScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_detailContent = new QWidget;
    m_detailContent->setObjectName(QStringLiteral("pageRoot"));
    m_detailLayout = new QVBoxLayout(m_detailContent);
    m_detailLayout->setContentsMargins(0, 0, 0, 0);
    m_detailLayout->setSpacing(18);
    m_detailScroll->setWidget(m_detailContent);
    splitLayout->addWidget(m_detailScroll, 3);
    layout->addWidget(m_splitRow, 1);

    // Detail card.
    m_detailCard = new AppCard(m_detailContent);
    auto *detailHead = new QHBoxLayout;
    detailHead->setSpacing(12);
    auto *detailTextCol = new QVBoxLayout;
    detailTextCol->setSpacing(3);
    auto *nameRow = new QHBoxLayout;
    nameRow->setSpacing(8);
    m_activeName = makeHeadingLabel(QString(), m_detailCard);
    m_activeName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_activeTypePill = new StatusPill(QString(), QStringLiteral("neutral"), QString(), m_detailCard);
    nameRow->addWidget(m_activeName, 1);
    nameRow->addWidget(m_activeTypePill);
    detailTextCol->addLayout(nameRow);
    m_activeMeta = makeLabel(QString(), QStringLiteral("muted"));
    m_activeMeta->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_activeDir = new ElidedLabel(QString(), Qt::ElideMiddle, m_detailCard);
    m_activeDir->setTone(QStringLiteral("faint"));
    QFont mono = m_activeDir->font();
    mono.setFamily(QStringLiteral("monospace"));
    m_activeDir->setFont(mono);
    detailTextCol->addWidget(m_activeMeta);
    detailTextCol->addWidget(m_activeDir);
    detailHead->addLayout(detailTextCol, 1);
    m_launchingLabel = makeLabel(QString(), QStringLiteral("muted"));
    detailHead->addWidget(m_launchingLabel);
    m_detailCard->body()->addLayout(detailHead);

    // Primary actions and quick pack shortcuts.
    auto *actionsWidget = new QWidget(m_detailCard);
    auto *actions = new FlowLayout(actionsWidget, 8, 8);
    m_playButton = new AppButton(QString(), QStringLiteral("media-playback-start"),
                                 QStringLiteral("primary"), actionsWidget);
    m_jumpButton = new AppButton(QString(), QString(), QStringLiteral("secondary"), actionsWidget);
    m_stopButton = new AppButton(QString(), QStringLiteral("media-playback-stop"),
                                 QStringLiteral("destructive"), actionsWidget);
    m_openFolderButton = new AppButton(QString(), QStringLiteral("folder-open"),
                                       QStringLiteral("secondary"), actionsWidget);
    m_logsButton = new AppButton(QString(), QStringLiteral("text-x-generic"),
                                 QStringLiteral("secondary"), actionsWidget);
    m_resourceButton = new AppButton(QString(), QStringLiteral("image-x-generic"),
                                     QStringLiteral("secondary"), actionsWidget);
    m_shaderButton = new AppButton(QString(), QStringLiteral("applications-graphics"),
                                   QStringLiteral("secondary"), actionsWidget);
    actions->addWidget(m_playButton);
    actions->addWidget(m_jumpButton);
    actions->addWidget(m_stopButton);
    actions->addWidget(m_openFolderButton);
    actions->addWidget(m_logsButton);
    actions->addWidget(m_resourceButton);
    actions->addWidget(m_shaderButton);
    m_detailCard->body()->addWidget(actionsWidget);

    // Instance management actions, kept visually quiet.
    auto *manageWidget = new QWidget(m_detailCard);
    auto *manage = new FlowLayout(manageWidget, 8, 8);
    m_renameButton = new AppButton(QString(), QStringLiteral("edit-rename"),
                                   QStringLiteral("quiet"), manageWidget);
    m_duplicateButton = new AppButton(QString(), QStringLiteral("edit-copy"),
                                      QStringLiteral("quiet"), manageWidget);
    m_exportButton = new AppButton(QString(), QStringLiteral("document-save"),
                                   QStringLiteral("quiet"), manageWidget);
    m_exportMrpackButton = new AppButton(QString(), QStringLiteral("document-save"),
                                         QStringLiteral("quiet"), manageWidget);
    m_removeButton = new AppButton(QString(), QStringLiteral("edit-delete"),
                                   QStringLiteral("destructive"), manageWidget);
    m_rollbackButton = new AppButton(QString(), QStringLiteral("edit-undo"),
                                     QStringLiteral("quiet"), manageWidget);
    manage->addWidget(m_renameButton);
    manage->addWidget(m_duplicateButton);
    manage->addWidget(m_exportButton);
    manage->addWidget(m_exportMrpackButton);
    manage->addWidget(m_rollbackButton);
    manage->addWidget(m_removeButton);
    m_detailCard->body()->addWidget(manageWidget);

    m_rollbackStatus = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true,
                                 m_detailCard);
    m_rollbackStatus->setVisible(false);
    m_detailCard->body()->addWidget(m_rollbackStatus);

    auto *tagsRow = new QHBoxLayout;
    tagsRow->setSpacing(8);
    m_tagsLabel = makeLabel(QString(), QStringLiteral("muted"));
    tagsRow->addWidget(m_tagsLabel);
    m_tagsField = new QLineEdit(m_detailCard);
    m_tagsField->setClearButtonEnabled(true);
    m_saveTagsButton = new AppButton(QString(), QString(), QStringLiteral("secondary"),
                                     m_detailCard);
    tagsRow->addWidget(m_tagsField, 1);
    tagsRow->addWidget(m_saveTagsButton);
    m_detailCard->body()->addLayout(tagsRow);
    connect(m_saveTagsButton, &QPushButton::clicked, this, [this] {
        const QString id = m_app->activeInstanceId();
        if (id.isEmpty())
            return;
        QStringList tags;
        QString text = m_tagsField->text();
        text.replace(QLatin1Char(';'), QLatin1Char(','));
        for (const QString &part : text.split(QLatin1Char(','))) {
            const QString tag = part.trimmed();
            if (!tag.isEmpty() && !tags.contains(tag))
                tags.append(tag);
        }
        m_app->instances()->setInstanceTags(id, tags);
        m_rollbackStatus->setText(tr("Tags saved."));
        m_rollbackStatus->setVisible(true);
    });

    connect(m_stopButton, &QPushButton::clicked, this, [this] { m_app->stopGame(); });
    connect(m_playButton, &QPushButton::clicked, this,
            [this] { m_app->playInstance(m_app->activeInstanceId()); });
    connect(m_jumpButton, &QPushButton::clicked, this, [this] {
        m_quickPlayWorld->clear();
        m_quickPlayServer->clear();
        m_quickPlayDialog->show();
    });
    connect(m_openFolderButton, &QPushButton::clicked, this,
            [this] { m_app->openInstanceFolder(m_app->activeInstanceId()); });
    connect(m_logsButton, &QPushButton::clicked, this,
            [this] { m_app->openInstanceLogFolder(m_app->activeInstanceId()); });
    connect(m_resourceButton, &QPushButton::clicked, this,
            [this] { m_app->openResourcePackFolder(m_app->activeInstanceId()); });
    connect(m_shaderButton, &QPushButton::clicked, this,
            [this] { m_app->openShaderPackFolder(m_app->activeInstanceId()); });
    connect(m_renameButton, &QPushButton::clicked, this, [this] {
        m_renameField->setText(m_app->activeInstance().value(QStringLiteral("name")).toString());
        refreshInstallDialog();
        m_renameDialog->show();
    });
    connect(m_duplicateButton, &QPushButton::clicked, this, [this] {
        m_duplicateField->setText(m_app->activeInstance().value(QStringLiteral("name")).toString()
                                  + QStringLiteral(" (copy)"));
        refreshInstallDialog();
        m_duplicateDialog->show();
    });
    connect(m_exportButton, &QPushButton::clicked, this, [this] {
        m_exportField->setText(m_app->activeInstance().value(QStringLiteral("name")).toString()
                                   + QStringLiteral(".veyra-instance.zip"));
        refreshInstallDialog();
        m_exportDialog->show();
    });
    connect(m_exportMrpackButton, &QPushButton::clicked, this, [this] {
        m_mrpackNameField->setText(m_app->activeInstance().value(QStringLiteral("name")).toString());
        m_mrpackVersionField->setText(QStringLiteral("1.0.0"));
        m_mrpackField->setText(m_app->activeInstance().value(QStringLiteral("name")).toString()
                                   + QStringLiteral(".mrpack"));
        refreshInstallDialog();
        m_mrpackDialog->show();
    });
    connect(m_removeButton, &QPushButton::clicked, this, [this] {
        m_removeId = m_app->activeInstanceId();
        m_removeName = m_app->activeInstance().value(QStringLiteral("name")).toString();
        m_removeText->setText(tr("“%1” and its game directory will be deleted permanently, including worlds, options and logs.")
                                  .arg(m_removeName));
        m_removeDialog->show();
    });
    connect(m_rollbackButton, &QPushButton::clicked, this, [this] {
        const QString id = m_app->activeInstanceId();
        if (id.isEmpty())
            return;
        const bool ok = m_app->rollbackModpack(id);
        m_rollbackStatus->setText(ok ? tr("The previous modpack version was restored.")
                                     : (m_app->modError().isEmpty()
                                            ? tr("The modpack could not be rolled back.")
                                            : m_app->modError()));
        m_rollbackStatus->setVisible(true);
        refreshDetails();
    });
    connect(m_instanceSearch, &QLineEdit::textChanged, this, &InstancesPage::refreshInstanceList);
    connect(m_instanceSort, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this] { refreshInstanceList(); });
    connect(m_instanceTagFilter, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this] { refreshInstanceList(); });
    m_detailLayout->addWidget(m_detailCard);

    // Prerequisites card.
    m_prereqCard = new AppCard(m_detailContent);
    m_prereqTitle = makeHeadingLabel(QString(), m_prereqCard);
    m_prereqCard->body()->addWidget(m_prereqTitle);
    auto *javaRow = new QHBoxLayout;
    javaRow->setSpacing(12);
    m_prereqJavaIcon = new IconLabel(QStringLiteral("utilities-terminal"), 20,
                                     QStringLiteral("warning"), m_prereqCard);
    javaRow->addWidget(m_prereqJavaIcon);
    auto *javaCol = new QVBoxLayout;
    javaCol->setSpacing(1);
    m_javaSummary = makeLabel(QString());
    m_javaSummary->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_javaDetail = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0);
    m_javaDetail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    javaCol->addWidget(m_javaSummary);
    javaCol->addWidget(m_javaDetail);
    javaRow->addLayout(javaCol, 1);
    m_javaPill = new StatusPill(QString(), QStringLiteral("warning"), QString(), m_prereqCard);
    m_javaManage = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_prereqCard);
    javaRow->addWidget(m_javaPill);
    javaRow->addWidget(m_javaManage);
    m_prereqCard->body()->addLayout(javaRow);
    connect(m_javaManage, &QPushButton::clicked, this,
            [this] { emit navigateRequested(QStringLiteral("settings")); });
    m_prereqCard->body()->addWidget(makeDivider(m_prereqCard));

    auto *accRow = new QHBoxLayout;
    accRow->setSpacing(12);
    m_prereqAccountIcon = new IconLabel(QStringLiteral("user-identity"), 20,
                                        QStringLiteral("warning"), m_prereqCard);
    accRow->addWidget(m_prereqAccountIcon);
    auto *accCol = new QVBoxLayout;
    accCol->setSpacing(1);
    m_accountName = makeLabel(QString());
    m_accountName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_accountDetail = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0);
    m_accountDetail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    accCol->addWidget(m_accountName);
    accCol->addWidget(m_accountDetail);
    accRow->addLayout(accCol, 1);
    m_accountPill = new StatusPill(QString(), QStringLiteral("warning"), QString(), m_prereqCard);
    m_accountManage = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_prereqCard);
    accRow->addWidget(m_accountPill);
    accRow->addWidget(m_accountManage);
    m_prereqCard->body()->addLayout(accRow);
    connect(m_accountManage, &QPushButton::clicked, this,
            [this] { emit navigateRequested(QStringLiteral("accounts")); });
    m_detailLayout->addWidget(m_prereqCard);

    // Per-instance launch settings card.
    m_launchSettingsCard = new AppCard(m_detailContent);
    m_launchSettingsTitle = makeHeadingLabel(QString(), m_launchSettingsCard);
    m_launchSettingsCard->body()->addWidget(m_launchSettingsTitle);
    auto *launchGrid = new QGridLayout;
    launchGrid->setHorizontalSpacing(12);
    launchGrid->setVerticalSpacing(8);
    m_instanceMemoryLabel = makeLabel(QString(), QStringLiteral("muted"));
    m_instanceMemorySpin = new QSpinBox(m_launchSettingsCard);
    m_instanceMemorySpin->setRange(0, 65536);
    m_instanceMemorySpin->setSingleStep(512);
    m_instanceMemorySpin->setSpecialValueText(tr("Use global setting"));
    m_instanceMemorySpin->setFixedWidth(180);
    m_instanceJvmArgsLabel = makeLabel(QString(), QStringLiteral("muted"));
    m_instanceJvmArgsField = new QLineEdit(m_launchSettingsCard);
    m_instanceGameArgsLabel = makeLabel(QString(), QStringLiteral("muted"));
    m_instanceGameArgsField = new QLineEdit(m_launchSettingsCard);
    m_saveLaunchSettingsButton = new AppButton(QString(), QStringLiteral("document-save"),
                                               QStringLiteral("secondary"), m_launchSettingsCard);
    launchGrid->addWidget(m_instanceMemoryLabel, 0, 0);
    launchGrid->addWidget(m_instanceMemorySpin, 0, 1);
    launchGrid->addWidget(m_instanceJvmArgsLabel, 1, 0);
    launchGrid->addWidget(m_instanceJvmArgsField, 1, 1);
    launchGrid->addWidget(m_instanceGameArgsLabel, 2, 0);
    launchGrid->addWidget(m_instanceGameArgsField, 2, 1);
    launchGrid->setColumnStretch(1, 1);
    m_launchSettingsCard->body()->addLayout(launchGrid);
    m_launchSettingsCard->body()->addWidget(m_saveLaunchSettingsButton, 0, Qt::AlignRight);
    m_detailLayout->addWidget(m_launchSettingsCard);
    connect(m_saveLaunchSettingsButton, &QPushButton::clicked, this, [this] {
        m_app->setInstanceLaunchSettings(m_app->activeInstanceId(),
                                         m_instanceMemorySpin->value(),
                                         m_instanceJvmArgsField->text(),
                                         m_instanceGameArgsField->text());
    });

    // Log card.
    m_logCard = new AppCard(m_detailContent);
    auto *logTitleRow = new QHBoxLayout;
    logTitleRow->setSpacing(8);
    m_logTitle = makeHeadingLabel(QString(), m_logCard);
    m_logPill = new StatusPill(QString(), QStringLiteral("neutral"), QString(), m_logCard);
    logTitleRow->addWidget(m_logTitle);
    logTitleRow->addWidget(m_logPill);
    logTitleRow->addStretch(1);
    m_logCard->body()->addLayout(logTitleRow);

    auto *logActionsWidget = new QWidget(m_logCard);
    auto *logHeader = new FlowLayout(logActionsWidget, 8, 8);
    m_logLevelBox = new QComboBox(logActionsWidget);
    m_logLevelBox->addItems({ QStringLiteral("ALL"), QStringLiteral("DEBUG"), QStringLiteral("INFO"),
                              QStringLiteral("WARN"), QStringLiteral("ERROR") });
    m_logLevelBox->setFixedWidth(110);
    m_logSourceCombo = new QComboBox(logActionsWidget);
    m_logSourceCombo->setMinimumWidth(190);
    m_logSearch = new QLineEdit(logActionsWidget);
    m_logSearch->setMinimumWidth(150);
    m_copyLogButton = new AppButton(QString(), QStringLiteral("edit-copy"),
                                    QStringLiteral("secondary"), logActionsWidget);
    m_clearLogButton = new AppButton(QString(), QString(), QStringLiteral("quiet"), logActionsWidget);
    m_uploadLogButton = new AppButton(QString(), QStringLiteral("document-send"),
                                      QStringLiteral("secondary"), logActionsWidget);
    m_openLogFileButton = new AppButton(QString(), QStringLiteral("document-open"),
                                        QStringLiteral("secondary"), logActionsWidget);
    logHeader->addWidget(m_logSourceCombo);
    logHeader->addWidget(m_logLevelBox);
    logHeader->addWidget(m_logSearch);
    logHeader->addWidget(m_copyLogButton);
    logHeader->addWidget(m_uploadLogButton);
    logHeader->addWidget(m_clearLogButton);
    logHeader->addWidget(m_openLogFileButton);
    m_logCard->body()->addWidget(logActionsWidget);
    m_uploadLogResult = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true, m_logCard);
    m_logCard->body()->addWidget(m_uploadLogResult);
    m_diagnosisCard = new QFrame(m_logCard);
    m_diagnosisCard->setObjectName(QStringLiteral("diagnosisCard"));
    m_diagnosisLayout = new QVBoxLayout(m_diagnosisCard);
    m_diagnosisLayout->setContentsMargins(10, 8, 10, 8);
    m_diagnosisLayout->setSpacing(6);
    m_diagnosisCard->setVisible(false);
    m_logCard->body()->addWidget(m_diagnosisCard);
    connect(m_logSourceCombo, &QComboBox::activated, this, [this](int index) {
        const QString path = m_logSourceCombo->itemData(index).toString();
        if (path.isEmpty()) {
            m_app->refreshLogBrowser();
            refreshLog();
        } else {
            m_app->openLogEntry(path);
        }
    });
    connect(m_logSearch, &QLineEdit::textChanged, this, [this] { refreshLog(); });
    connect(m_uploadLogButton, &QPushButton::clicked, this, [this] {
        if (m_logSourceCombo->currentIndex() > 0) {
            const QString path = m_logSourceCombo->currentData().toString();
            if (!path.isEmpty())
                m_app->openLogEntry(path);
        }
        m_app->uploadSelectedLog();
    });
    m_logView = new QPlainTextEdit(m_logCard);
    m_logView->setReadOnly(true);
    m_logView->setFixedHeight(210);
    m_logView->setLineWrapMode(QPlainTextEdit::NoWrap);
    QFont logFont = m_logView->font();
    logFont.setFamily(QStringLiteral("monospace"));
    m_logView->setFont(logFont);
    m_logCard->body()->addWidget(m_logView);
    m_commandPreview = makeMonoLabel(QString(), QStringLiteral("faint"), -1.0, m_logCard);
    m_commandPreview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_logCard->body()->addWidget(m_commandPreview);
    m_detailLayout->addWidget(m_logCard);
    m_detailLayout->addStretch(1);
    connect(m_logLevelBox, &QComboBox::activated, this,
            [this](int index) { m_app->setGameLogLevel(m_logLevelBox->itemText(index)); });
    connect(m_app, &AppController::selectedLogChanged, this, &InstancesPage::refreshLog);
    connect(m_app, &AppController::logBrowserChanged, this, &InstancesPage::refreshLog);
    connect(m_app, &AppController::logUploadChanged, this, [this] {
        if (!m_app->logUploadUrl().isEmpty())
            m_uploadLogResult->setText(tr("Log uploaded: %1").arg(m_app->logUploadUrl()));
        else if (!m_app->logUploadError().isEmpty())
            m_uploadLogResult->setText(m_app->logUploadError());
        else
            m_uploadLogResult->setText(m_app->logUploadRunning() ? tr("Uploading the log…") : QString());
    });
    connect(m_copyLogButton, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(m_logView->toPlainText());
    });
    connect(m_clearLogButton, &QPushButton::clicked, this, [this] { m_app->clearGameLog(); });
    connect(m_openLogFileButton, &QPushButton::clicked, this, [this] { m_app->openGameLogFile(); });

    // ---- Dialogs ----
    // Install dialog.
    m_installDialog = new AppDialog(QString(), this);
    m_installDialog->resize(600, 620);
    m_installDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_installDescription->setObjectName(QStringLiteral("installDialogDescription"));
    m_installDialog->addBodyWidget(m_installDescription);
    auto *filterRow = new QHBoxLayout;
    filterRow->setSpacing(8);
    m_versionFilter = new QLineEdit(m_installDialog);
    m_refreshVersionsButton = new AppButton(QString(), QStringLiteral("view-refresh"),
                                            QStringLiteral("secondary"), m_installDialog);
    filterRow->addWidget(m_versionFilter, 1);
    filterRow->addWidget(m_refreshVersionsButton);
    m_installDialog->body()->addLayout(filterRow);
    m_categoryRow = new SettingRow(QString(), QString(), m_installDialog);
    m_categoryTitle = m_categoryRow->findChildren<QLabel *>().value(0);
    m_categoryDescription = m_categoryRow->findChildren<QLabel *>().value(1);
    m_categoryCombo = new QComboBox(m_categoryRow);
    m_categoryCombo->setFixedWidth(270);
    m_categoryRow->addControl(m_categoryCombo);
    m_installDialog->body()->addWidget(m_categoryRow);
    m_versionRow = new SettingRow(QString(), QString(), m_installDialog);
    m_versionTitle = m_versionRow->findChildren<QLabel *>().value(0);
    m_versionDescription = m_versionRow->findChildren<QLabel *>().value(1);
    m_versionCombo = new QComboBox(m_versionRow);
    m_versionCombo->setFixedWidth(270);
    m_versionRow->addControl(m_versionCombo);
    m_installDialog->body()->addWidget(m_versionRow);
    m_versionsBusy = new QProgressBar(m_installDialog);
    m_versionsBusy->setRange(0, 0);
    m_versionsBusy->setTextVisible(false);
    m_versionsBusy->setFixedSize(120, 8);
    m_installDialog->body()->addWidget(m_versionsBusy, 0, Qt::AlignHCenter);
    m_versionsError = new MessageBanner(QStringLiteral("critical"), m_installDialog);
    m_installDialog->body()->addWidget(m_versionsError);
    connect(m_versionsError, &MessageBanner::actionClicked, this,
            [this] { m_app->refreshVersions(); });
    m_nameRow = new SettingRow(QString(), QString(), m_installDialog);
    m_nameTitle = m_nameRow->findChildren<QLabel *>().value(0);
    m_nameDescription = m_nameRow->findChildren<QLabel *>().value(1);
    m_nameField = new QLineEdit(m_nameRow);
    m_nameField->setFixedWidth(270);
    m_nameRow->addControl(m_nameField);
    m_installDialog->body()->addWidget(m_nameRow);
    m_loaderRow = new SettingRow(QString(), QString(), m_installDialog);
    m_loaderTitle = m_loaderRow->findChildren<QLabel *>().value(0);
    m_loaderDescription = m_loaderRow->findChildren<QLabel *>().value(1);
    m_loaderCombo = new QComboBox(m_loaderRow);
    m_loaderCombo->setFixedWidth(190);
    m_loaderCombo->addItem(QString(), QString());
    m_loaderCombo->addItem(QStringLiteral("Fabric"), QStringLiteral("fabric"));
    m_loaderCombo->addItem(QStringLiteral("Quilt"), QStringLiteral("quilt"));
    m_loaderCombo->addItem(QStringLiteral("Forge"), QStringLiteral("forge"));
    m_loaderCombo->addItem(QStringLiteral("NeoForge"), QStringLiteral("neoforge"));
    m_loaderRow->addControl(m_loaderCombo);
    m_installDialog->body()->addWidget(m_loaderRow);
    m_loaderVersionRow = new SettingRow(QString(), QString(), m_installDialog);
    m_loaderVersionTitle = m_loaderVersionRow->findChildren<QLabel *>().value(0);
    m_loaderVersionDescription = m_loaderVersionRow->findChildren<QLabel *>().value(1);
    m_loaderVersionCombo = new QComboBox(m_loaderVersionRow);
    m_loaderVersionCombo->setFixedWidth(190);
    m_loaderVersionRow->addControl(m_loaderVersionCombo);
    m_installDialog->body()->addWidget(m_loaderVersionRow);
    m_installHint = makeLabel(QString(), QStringLiteral("faint"), QString(), -1.0, true);
    m_installDialog->body()->addWidget(m_installHint);
    m_installDialog->footer()->addStretch(1);
    m_installCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_installDialog);
    m_installConfirm = new AppButton(QString(), QStringLiteral("download"),
                                     QStringLiteral("primary"), m_installDialog);
    m_installDialog->footer()->addWidget(m_installCancel);
    m_installDialog->footer()->addWidget(m_installConfirm);
    connect(m_installCancel, &QPushButton::clicked, m_installDialog, &QDialog::close);
    connect(m_refreshVersionsButton, &QPushButton::clicked, this, [this] { m_app->refreshVersions(); });
    connect(m_versionFilter, &QLineEdit::textChanged, this, &InstancesPage::rebuildInstallDialog);
    connect(m_categoryCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        rebuildInstallDialog();
    });
    connect(m_versionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        m_installLoaderVersions.clear();
        m_loaderVersionCombo->clear();
        m_loaderVersionCombo->setCurrentIndex(-1);
        const QString loaderType = m_loaderCombo->currentData().toString();
        const QString versionId = m_versionCombo->currentData().toString();
        if (!loaderType.isEmpty() && !versionId.isEmpty())
            m_app->loadInstallLoaderVersions(loaderType, versionId);
    });
    connect(m_loaderCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        m_installLoaderVersions.clear();
        m_loaderVersionCombo->clear();
        m_loaderVersionCombo->setCurrentIndex(-1);
        const QString loaderType = index > 0 ? m_loaderCombo->itemData(index).toString() : QString();
        const QString versionId = m_versionCombo->currentData().toString();
        if (!loaderType.isEmpty() && !versionId.isEmpty())
            m_app->loadInstallLoaderVersions(loaderType, versionId);
        refreshInstallDialog();
    });
    connect(m_installConfirm, &QPushButton::clicked, this, [this] {
        const QString version = m_versionCombo->currentData().toString();
        if (version.isEmpty())
            return;
        const QString loaderType = m_loaderCombo->currentData().toString();
        const QString loaderVersion = m_loaderVersionCombo->currentData().toString();
        m_installDialog->close();
        m_app->startInstall(version, m_nameField->text(), loaderType, loaderVersion);
    });

    // Quick play dialog.
    m_quickPlayDialog = new AppDialog(QString(), this);
    m_quickPlayDialog->resize(480, 340);
    m_quickPlayDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_quickPlayDialog->addBodyWidget(m_quickPlayDescription);
    auto *qpWorldRow = new SettingRow(QString(), QString(), m_quickPlayDialog);
    m_quickPlayWorldTitle = qpWorldRow->findChildren<QLabel *>().value(0);
    m_quickPlayWorldDescription = qpWorldRow->findChildren<QLabel *>().value(1);
    m_quickPlayWorld = new QLineEdit(qpWorldRow);
    m_quickPlayWorld->setFixedWidth(270);
    qpWorldRow->addControl(m_quickPlayWorld);
    m_quickPlayDialog->body()->addWidget(qpWorldRow);
    auto *qpServerRow = new SettingRow(QString(), QString(), m_quickPlayDialog);
    m_quickPlayServerTitle = qpServerRow->findChildren<QLabel *>().value(0);
    m_quickPlayServerDescription = qpServerRow->findChildren<QLabel *>().value(1);
    m_quickPlayServer = new QLineEdit(qpServerRow);
    m_quickPlayServer->setFixedWidth(270);
    m_quickPlayServer->setPlaceholderText(QStringLiteral("mc.example.com"));
    qpServerRow->addControl(m_quickPlayServer);
    m_quickPlayDialog->body()->addWidget(qpServerRow);
    m_quickPlayDialog->footer()->addStretch(1);
    m_quickPlayCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_quickPlayDialog);
    m_quickPlayStart = new AppButton(QString(), QString(), QStringLiteral("primary"), m_quickPlayDialog);
    m_quickPlayDialog->footer()->addWidget(m_quickPlayCancel);
    m_quickPlayDialog->footer()->addWidget(m_quickPlayStart);
    connect(m_quickPlayCancel, &QPushButton::clicked, m_quickPlayDialog, &QDialog::close);
    connect(m_quickPlayStart, &QPushButton::clicked, this, [this] {
        m_quickPlayDialog->close();
        m_app->playInstanceQuickPlay(m_app->activeInstanceId(),
                                     m_quickPlayWorld->text().trimmed(),
                                     m_quickPlayServer->text().trimmed());
    });

    // Mrpack dialog.
    m_mrpackDialog = new AppDialog(QString(), this);
    m_mrpackDialog->resize(540, 460);
    m_mrpackDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    m_mrpackDialog->addBodyWidget(m_mrpackDescription);
    auto *mrNameRow = new SettingRow(QString(), QString(), m_mrpackDialog);
    m_mrpackNameTitle = mrNameRow->findChildren<QLabel *>().value(0);
    m_mrpackNameDescription = mrNameRow->findChildren<QLabel *>().value(1);
    m_mrpackNameField = new QLineEdit(mrNameRow);
    m_mrpackNameField->setFixedWidth(270);
    mrNameRow->addControl(m_mrpackNameField);
    m_mrpackDialog->body()->addWidget(mrNameRow);
    auto *mrVerRow = new SettingRow(QString(), QString(), m_mrpackDialog);
    m_mrpackVersionTitle = mrVerRow->findChildren<QLabel *>().value(0);
    m_mrpackVersionDescription = mrVerRow->findChildren<QLabel *>().value(1);
    m_mrpackVersionField = new QLineEdit(mrVerRow);
    m_mrpackVersionField->setFixedWidth(270);
    mrVerRow->addControl(m_mrpackVersionField);
    m_mrpackDialog->body()->addWidget(mrVerRow);
    auto *mrFileRow = new SettingRow(QString(), QString(), m_mrpackDialog);
    m_mrpackFileTitle = mrFileRow->findChildren<QLabel *>().value(0);
    m_mrpackFileDescription = mrFileRow->findChildren<QLabel *>().value(1);
    auto *mrFileLayout = new QHBoxLayout;
    mrFileLayout->setSpacing(8);
    m_mrpackField = new QLineEdit(mrFileRow);
    m_mrpackField->setFixedWidth(320);
    m_mrpackBrowse = new AppButton(QString(), QStringLiteral("document-open"),
                                   QStringLiteral("secondary"), m_mrpackDialog);
    mrFileLayout->addWidget(m_mrpackField);
    mrFileLayout->addWidget(m_mrpackBrowse);
    mrFileRow->addControlLayout(mrFileLayout);
    m_mrpackDialog->body()->addWidget(mrFileRow);
    m_mrpackDialog->footer()->addStretch(1);
    m_mrpackCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_mrpackDialog);
    m_mrpackExport = new AppButton(QString(), QString(), QStringLiteral("primary"), m_mrpackDialog);
    m_mrpackDialog->footer()->addWidget(m_mrpackCancel);
    m_mrpackDialog->footer()->addWidget(m_mrpackExport);
    connect(m_mrpackCancel, &QPushButton::clicked, m_mrpackDialog, &QDialog::close);
    connect(m_mrpackBrowse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getSaveFileName(
            this, tr("Save the modpack"), QString(),
            tr("Modrinth modpack (*.mrpack)") + QStringLiteral(";;") + tr("All files (*)"));
        if (!path.isEmpty())
            m_mrpackField->setText(path);
    });
    connect(m_mrpackExport, &QPushButton::clicked, this, [this] {
        m_mrpackDialog->close();
        m_app->exportMrpack(m_app->activeInstanceId(), m_mrpackNameField->text().trimmed(),
                            m_mrpackVersionField->text().trimmed(),
                            m_app->localFile(QUrl(m_mrpackField->text().trimmed())));
    });

    // Remove dialog.
    m_removeDialog = new AppDialog(QString(), this);
    m_removeText = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_removeDialog->addBodyWidget(m_removeText);
    m_removeDialog->footer()->addStretch(1);
    m_removeCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_removeDialog);
    m_removeConfirm = new AppButton(QString(), QStringLiteral("edit-delete"),
                                    QStringLiteral("destructive"), m_removeDialog);
    m_removeDialog->footer()->addWidget(m_removeCancel);
    m_removeDialog->footer()->addWidget(m_removeConfirm);
    connect(m_removeCancel, &QPushButton::clicked, m_removeDialog, &QDialog::close);
    connect(m_removeConfirm, &QPushButton::clicked, this, [this] {
        const QString id = m_removeId;
        m_removeDialog->close();
        m_app->removeInstance(id);
    });

    // Modpack dialog.
    m_modpackDialog = new AppDialog(QString(), this);
    m_modpackDialog->resize(540, 420);
    m_modpackDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_modpackDialog->addBodyWidget(m_modpackDescription);
    auto *mpFileRow = new SettingRow(QString(), QString(), m_modpackDialog);
    m_modpackFileTitle = mpFileRow->findChildren<QLabel *>().value(0);
    m_modpackFileDescription = mpFileRow->findChildren<QLabel *>().value(1);
    m_modpackPath = new QLineEdit(mpFileRow);
    m_modpackPath->setFixedWidth(320);
    m_modpackPath->setPlaceholderText(QStringLiteral(".mrpack path"));
    mpFileRow->addControl(m_modpackPath);
    m_modpackDialog->body()->addWidget(mpFileRow);
    m_modpackPreview = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true,
                                 m_modpackDialog);
    m_modpackPreview->setVisible(false);
    m_modpackDialog->body()->addWidget(m_modpackPreview);
    auto *mpBrowseRow = new QHBoxLayout;
    m_modpackBrowse = new AppButton(QString(), QStringLiteral("document-open"),
                                    QStringLiteral("secondary"), m_modpackDialog);
    mpBrowseRow->addWidget(m_modpackBrowse);
    mpBrowseRow->addStretch(1);
    m_modpackDialog->body()->addLayout(mpBrowseRow);
    auto *mpNameRow = new SettingRow(QString(), QString(), m_modpackDialog);
    m_modpackNameTitle = mpNameRow->findChildren<QLabel *>().value(0);
    m_modpackNameDescription = mpNameRow->findChildren<QLabel *>().value(1);
    m_modpackName = new QLineEdit(mpNameRow);
    m_modpackName->setFixedWidth(260);
    m_modpackName->setPlaceholderText(tr("Modpack instance"));
    mpNameRow->addControl(m_modpackName);
    m_modpackDialog->body()->addWidget(mpNameRow);
    m_modpackError = new MessageBanner(QStringLiteral("critical"), m_modpackDialog);
    m_modpackDialog->body()->addWidget(m_modpackError);
    m_modpackDialog->footer()->addStretch(1);
    m_modpackCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_modpackDialog);
    m_modpackConfirm = new AppButton(QString(), QStringLiteral("document-import"),
                                     QStringLiteral("primary"), m_modpackDialog);
    m_modpackDialog->footer()->addWidget(m_modpackCancel);
    m_modpackDialog->footer()->addWidget(m_modpackConfirm);
    connect(m_modpackCancel, &QPushButton::clicked, m_modpackDialog, &QDialog::close);
    connect(m_modpackBrowse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Select a modpack"), QString(),
            tr("Modrinth modpack (*.mrpack)") + QStringLiteral(";;") + tr("All files (*)"));
        if (!path.isEmpty())
            m_modpackPath->setText(path);
    });
    connect(m_modpackConfirm, &QPushButton::clicked, this, [this] {
        m_modpackDialog->close();
        m_app->importModpack(m_modpackPath->text().trimmed(), m_modpackName->text().trimmed());
    });
    connect(m_modpackPath, &QLineEdit::textChanged, this, [this] {
        refreshModpackPreview();
        const QVariantMap info = m_app->inspectModpack(m_modpackPath->text().trimmed());
        m_modpackConfirm->setEnabled(info.value(QStringLiteral("valid")).toBool()
                                     && !m_app->installer()->isRunning()
                                     && !m_app->modpacks()->isRunning());
    });

    // Rename dialog.
    m_renameDialog = new AppDialog(QString(), this);
    m_renameField = new QLineEdit(m_renameDialog);
    m_renameField->setPlaceholderText(tr("Instance name"));
    m_renameDialog->addBodyWidget(m_renameField);
    m_renameDialog->footer()->addStretch(1);
    m_renameCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_renameDialog);
    m_renameConfirm = new AppButton(QString(), QString(), QStringLiteral("primary"), m_renameDialog);
    m_renameDialog->footer()->addWidget(m_renameCancel);
    m_renameDialog->footer()->addWidget(m_renameConfirm);
    connect(m_renameCancel, &QPushButton::clicked, m_renameDialog, &QDialog::close);
    connect(m_renameConfirm, &QPushButton::clicked, this, [this] {
        if (m_app->renameInstance(m_app->activeInstanceId(), m_renameField->text()))
            m_renameDialog->close();
    });

    // Duplicate dialog.
    m_duplicateDialog = new AppDialog(QString(), this);
    {
        QLabel *hint = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
        hint->setObjectName(QStringLiteral("duplicateHint"));
        m_duplicateDialog->addBodyWidget(hint);
    }
    m_duplicateField = new QLineEdit(m_duplicateDialog);
    m_duplicateField->setPlaceholderText(tr("Instance name"));
    m_duplicateDialog->addBodyWidget(m_duplicateField);
    m_duplicateDialog->footer()->addStretch(1);
    m_duplicateCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_duplicateDialog);
    m_duplicateConfirm = new AppButton(QString(), QString(), QStringLiteral("primary"), m_duplicateDialog);
    m_duplicateDialog->footer()->addWidget(m_duplicateCancel);
    m_duplicateDialog->footer()->addWidget(m_duplicateConfirm);
    connect(m_duplicateCancel, &QPushButton::clicked, m_duplicateDialog, &QDialog::close);
    connect(m_duplicateConfirm, &QPushButton::clicked, this, [this] {
        m_duplicateDialog->close();
        m_app->duplicateInstance(m_app->activeInstanceId(), m_duplicateField->text());
    });

    // Export dialog.
    m_exportDialog = new AppDialog(QString(), this);
    {
        QLabel *hint = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
        hint->setObjectName(QStringLiteral("exportHint"));
        m_exportDialog->addBodyWidget(hint);
    }
    m_exportField = new QLineEdit(m_exportDialog);
    m_exportField->setPlaceholderText(QStringLiteral("/path/to/instance.zip"));
    m_exportDialog->addBodyWidget(m_exportField);
    m_exportBrowse = new AppButton(QString(), QStringLiteral("document-open"),
                                   QStringLiteral("secondary"), m_exportDialog);
    m_exportDialog->footer()->addWidget(m_exportBrowse);
    m_exportDialog->footer()->addStretch(1);
    m_exportCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_exportDialog);
    m_exportConfirm = new AppButton(QString(), QString(), QStringLiteral("primary"), m_exportDialog);
    m_exportDialog->footer()->addWidget(m_exportCancel);
    m_exportDialog->footer()->addWidget(m_exportConfirm);
    connect(m_exportCancel, &QPushButton::clicked, m_exportDialog, &QDialog::close);
    connect(m_exportBrowse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getSaveFileName(
            this, tr("Save the instance"), QString(),
            tr("Veyra instance (*.veyra-instance.zip)") + QStringLiteral(";;") + tr("All files (*)"));
        if (!path.isEmpty())
            m_exportField->setText(path);
    });
    connect(m_exportConfirm, &QPushButton::clicked, this, [this] {
        m_exportDialog->close();
        m_app->exportInstance(m_app->activeInstanceId(), m_exportField->text().trimmed());
    });

    // Import instance dialog.
    m_importInstanceDialog = new AppDialog(QString(), this);
    m_importInstanceField = new QLineEdit(m_importInstanceDialog);
    m_importInstanceField->setPlaceholderText(QStringLiteral("/path/to/instance.veyra-instance.zip"));
    m_importInstanceDialog->addBodyWidget(m_importInstanceField);
    m_importInstanceDialog->footer()->addStretch(1);
    m_importInstanceBrowse = new AppButton(QString(), QStringLiteral("document-open"),
                                           QStringLiteral("secondary"), m_importInstanceDialog);
    m_importInstanceCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_importInstanceDialog);
    m_importInstanceConfirm = new AppButton(QString(), QString(), QStringLiteral("primary"), m_importInstanceDialog);
    m_importInstanceDialog->footer()->insertWidget(0, m_importInstanceBrowse);
    m_importInstanceDialog->footer()->addWidget(m_importInstanceCancel);
    m_importInstanceDialog->footer()->addWidget(m_importInstanceConfirm);
    connect(m_importInstanceCancel, &QPushButton::clicked, m_importInstanceDialog, &QDialog::close);
    connect(m_importInstanceBrowse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Select an instance archive"), QString(),
            tr("Veyra instance (*.veyra-instance.zip)") + QStringLiteral(";;") + tr("All files (*)"));
        if (!path.isEmpty())
            m_importInstanceField->setText(path);
    });
    connect(m_importInstanceConfirm, &QPushButton::clicked, this, [this] {
        m_importInstanceDialog->close();
        m_app->importInstance(m_importInstanceField->text().trimmed(), QString());
    });
    connect(m_renameField, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_renameConfirm->setEnabled(!text.trimmed().isEmpty());
    });
    connect(m_duplicateField, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_duplicateConfirm->setEnabled(!text.trimmed().isEmpty());
    });
    connect(m_exportField, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_exportConfirm->setEnabled(!text.trimmed().isEmpty()
                                    && !m_app->transfers()->isRunning());
    });
    connect(m_mrpackField, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_mrpackExport->setEnabled(!text.trimmed().isEmpty());
    });
    connect(m_importInstanceField, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_importInstanceConfirm->setEnabled(!text.trimmed().isEmpty()
                                            && !m_app->transfers()->isRunning());
    });

    // Connections for header buttons.
    connect(m_importModpackButton, &QPushButton::clicked, this, [this] { m_modpackDialog->show(); });
    connect(m_importInstanceButton, &QPushButton::clicked, this,
            [this] { m_importInstanceDialog->show(); });
    connect(m_installButton, &QPushButton::clicked, this, &InstancesPage::openInstallDialog);

    retranslateUi();

    connect(m_app, &AppController::activeInstanceChanged, this, &InstancesPage::refresh);
    connect(m_app, &AppController::modStatusChanged, this, &InstancesPage::refreshInstallDialog);
    connect(m_app, &AppController::activeInstanceJavaChanged, this, &InstancesPage::refresh);
    connect(m_app, &AppController::javaStatusChanged, this, &InstancesPage::refresh);
    connect(m_app, &AppController::launchErrorChanged, this, &InstancesPage::refresh);
    connect(m_app, &AppController::launchingChanged, this, &InstancesPage::refresh);
    connect(m_app, &AppController::gameRunningChanged, this, &InstancesPage::refresh);
    connect(m_app, &AppController::installErrorChanged, this, &InstancesPage::refresh);
    connect(m_app, &AppController::installCanceledChanged, this, &InstancesPage::refresh);
    connect(m_app, &AppController::gameLogTextChanged, this, &InstancesPage::refresh);
    connect(m_app, &AppController::gameLogLevelChanged, this, &InstancesPage::refresh);
    connect(m_app, &AppController::installLoaderVersionsChanged, this, [this] {
        m_installLoaderVersions = m_app->installLoaderVersions().mid(0, 25);
        QSignalBlocker blocker(m_loaderVersionCombo);
        m_loaderVersionCombo->clear();
        for (const QVariant &value : m_installLoaderVersions) {
            const QVariantMap entry = value.toMap();
            m_loaderVersionCombo->addItem(entry.value(QStringLiteral("version")).toString(),
                                          entry.value(QStringLiteral("version")).toString());
        }
        if (m_loaderVersionCombo->count() > 0)
            m_loaderVersionCombo->setCurrentIndex(0);
        m_loaderVersionCombo->setEnabled(!m_installLoaderVersions.isEmpty());
    });
    connect(m_app, &AppController::uiLanguageChanged, this, &InstancesPage::retranslateUi);
    connect(m_app->installer(), &VersionInstaller::runningChanged, this, &InstancesPage::refresh);
    connect(m_app->installer(), &VersionInstaller::stageChanged, this, &InstancesPage::refresh);
    connect(m_app->installer(), &VersionInstaller::detailChanged, this, &InstancesPage::refresh);
    connect(m_app->installer(), &VersionInstaller::progressChanged, this, &InstancesPage::refresh);
    connect(m_app->versions(), &VersionCatalog::versionsChanged, this, [this] {
        rebuildInstallDialog();
        refreshInstallDialog();
    });
    connect(m_app->versions(), &VersionCatalog::loadingChanged, this, &InstancesPage::refreshInstallDialog);
    connect(m_app->versions(), &VersionCatalog::errorChanged, this, &InstancesPage::refreshInstallDialog);
    connect(m_app->versions(), &VersionCatalog::latestChanged, this, &InstancesPage::refreshInstallDialog);
    connect(m_app->instances(), &InstanceManager::countChanged, this, &InstancesPage::refresh);
    connect(m_app->instances(), &QAbstractItemModel::modelReset, this, &InstancesPage::refresh);
    connect(m_app->accounts(), &AccountManager::accountChanged, this, &InstancesPage::refresh);
    connect(m_app->accounts(), &AccountManager::signingInChanged, this, &InstancesPage::refresh);
    connect(m_app->accounts(), &AccountManager::clientIdConfiguredChanged, this, &InstancesPage::refresh);
    connect(m_app->game(), &GameLauncher::runningChanged, this, &InstancesPage::refresh);
    connect(m_app->game(), &GameLauncher::logTextChanged, this, &InstancesPage::refreshLog);
    connect(m_app->game(), &GameLauncher::stateTextChanged, this, &InstancesPage::refresh);
    connect(m_app->game(), &GameLauncher::commandPreviewChanged, this, &InstancesPage::refresh);
    connect(m_app->loaders(), &LoaderManager::busyChanged, this, &InstancesPage::refresh);
    connect(m_app->loaders(), &LoaderManager::progressChanged, this, &InstancesPage::refresh);
    connect(m_app->loaders(), &LoaderManager::statusChanged, this, &InstancesPage::refresh);
    connect(m_app->loaders(), &LoaderManager::typeChanged, this, &InstancesPage::refresh);
    connect(m_app->modpacks(), &ModpackInstaller::runningChanged, this, &InstancesPage::refresh);
    connect(m_app->modpacks(), &ModpackInstaller::progressChanged, this, &InstancesPage::refresh);
    connect(m_app->modpacks(), &ModpackInstaller::statusChanged, this, &InstancesPage::refresh);
    connect(m_app->transfers(), &InstanceTransfer::runningChanged, this, &InstancesPage::refresh);
    connect(m_app->transfers(), &InstanceTransfer::progressChanged, this, &InstancesPage::refresh);
    connect(m_app->transfers(), &InstanceTransfer::statusChanged, this, &InstancesPage::refresh);

    refresh();
}

QString InstancesPage::typeLabel(const QString &type) const
{
    if (type == QLatin1String("release"))
        return tr("Release");
    if (type == QLatin1String("snapshot"))
        return tr("Snapshot");
    if (type == QLatin1String("old_beta"))
        return tr("Old Beta");
    if (type == QLatin1String("old_alpha"))
        return tr("Old Alpha");
    return type;
}

void InstancesPage::refreshModpackPreview()
{
    const QString path = m_modpackPath->text().trimmed();
    if (path.isEmpty()) {
        m_modpackPreview->setVisible(false);
        m_modpackPreview->clear();
        return;
    }
    const QVariantMap info = m_app->inspectModpack(path);
    if (!info.value(QStringLiteral("valid")).toBool()) {
        m_modpackPreview->setText(tr("Not a valid modpack: %1")
                                      .arg(info.value(QStringLiteral("error")).toString()));
        m_modpackPreview->setStyleSheet(
            QStringLiteral("color: %1;")
                .arg(UiUtil::roleColorName(QStringLiteral("critical"))));
        m_modpackPreview->setVisible(true);
        return;
    }
    QString loader = info.value(QStringLiteral("loaderType")).toString();
    if (!loader.isEmpty()) {
        const QString loaderVersion = info.value(QStringLiteral("loaderVersion")).toString();
        if (!loaderVersion.isEmpty())
            loader += QLatin1Char(' ') + loaderVersion;
    }
    QString text = tr("%1 %2 · Minecraft %3")
                       .arg(info.value(QStringLiteral("name")).toString(),
                            info.value(QStringLiteral("versionId")).toString(),
                            info.value(QStringLiteral("minecraftVersion")).toString());
    if (!loader.isEmpty())
        text += QStringLiteral(" · ") + loader;
    text += QLatin1Char('\n')
            + tr("%1 mod file(s) · %2 override(s) · %3")
                  .arg(info.value(QStringLiteral("modCount")).toInt())
                  .arg(info.value(QStringLiteral("overrideCount")).toInt())
                  .arg(Format::bytes(info.value(QStringLiteral("totalSize")).toLongLong()));
    const QString summary = info.value(QStringLiteral("summary")).toString();
    if (!summary.isEmpty())
        text += QLatin1Char('\n') + summary;
    m_modpackPreview->setText(text);
    m_modpackPreview->setStyleSheet(
        QStringLiteral("color: %1;").arg(UiUtil::roleColorName(QStringLiteral("muted"))));
    m_modpackPreview->setVisible(true);
}

void InstancesPage::refreshDiagnosis()
{
    UiUtil::clearLayout(m_diagnosisLayout);
    const QVariantList diagnosis = m_app->selectedLogDiagnosis();
    if (diagnosis.isEmpty()) {
        m_diagnosisCard->setVisible(false);
        return;
    }
    m_diagnosisCard->setStyleSheet(
        QStringLiteral("QFrame#diagnosisCard { background: %1; border: 1px solid %2; border-radius: 4px; }")
            .arg(UiUtil::roleColorName(QStringLiteral("surfaceAlt")),
                 UiUtil::roleColorName(QStringLiteral("border"))));
    m_diagnosisCard->setVisible(true);
    m_diagnosisLayout->addWidget(makeLabel(tr("Possible cause"), QStringLiteral("text"),
                                           QStringLiteral("demi"), -1.0, false, m_diagnosisCard));
    for (const QVariant &value : diagnosis) {
        const QVariantMap row = value.toMap();
        auto *line = new QHBoxLayout;
        line->setSpacing(8);
        const bool critical = row.value(QStringLiteral("severity")).toString()
                              == QLatin1String("critical");
        auto *icon = new IconLabel(critical ? QStringLiteral("dialog-error")
                                            : QStringLiteral("dialog-warning"),
                                   16,
                                   critical ? QStringLiteral("critical")
                                            : QStringLiteral("warning"),
                                   m_diagnosisCard);
        line->addWidget(icon, 0, Qt::AlignTop);
        auto *text = new QVBoxLayout;
        text->setSpacing(2);
        text->addWidget(makeLabel(row.value(QStringLiteral("title")).toString(),
                                  QStringLiteral("text"), QStringLiteral("demi"), -1.0, true,
                                  m_diagnosisCard));
        text->addWidget(makeLabel(row.value(QStringLiteral("detail")).toString(),
                                  QStringLiteral("muted"), QString(), -1.0, true,
                                  m_diagnosisCard));
        line->addLayout(text, 1);
        const QString action = row.value(QStringLiteral("action")).toString();
        if (!action.isEmpty()) {
            QString actionText;
            if (action == QLatin1String("memory"))
                actionText = tr("Launch settings");
            else if (action == QLatin1String("java"))
                actionText = tr("Java settings");
            else if (action == QLatin1String("mods"))
                actionText = tr("Open mods");
            else if (action == QLatin1String("shaders"))
                actionText = tr("Open shader packs");
            else if (action == QLatin1String("backup"))
                actionText = tr("Open data packs");
            else if (action == QLatin1String("filesystem"))
                actionText = tr("Open folder");
            if (!actionText.isEmpty()) {
                auto *button = new AppButton(actionText, QString(), QStringLiteral("secondary"),
                                             m_diagnosisCard);
                connect(button, &QPushButton::clicked, this, [this, action] {
                    if (action == QLatin1String("memory"))
                        m_launchSettingsCard->setFocus();
                    else if (action == QLatin1String("java"))
                        emit navigateRequested(QStringLiteral("settings"));
                    else if (action == QLatin1String("mods"))
                        emit navigateRequested(QStringLiteral("mods"));
                    else if (action == QLatin1String("shaders"))
                        emit navigateRequested(QStringLiteral("shaders"));
                    else if (action == QLatin1String("backup"))
                        emit navigateRequested(QStringLiteral("datapacks"));
                    else if (action == QLatin1String("filesystem"))
                        m_app->openInstanceFolder(m_app->activeInstanceId());
                });
                line->addWidget(button, 0, Qt::AlignTop);
            }
        }
        m_diagnosisLayout->addLayout(line);
    }
}

void InstancesPage::retranslateUi()
{
    m_header->setHeader(tr("Instances"),
                        tr("Install and manage isolated Minecraft: Java Edition game directories."));
    m_importModpackButton->setText(tr("Import modpack"));
    m_importInstanceButton->setText(tr("Import instance"));
    m_installButton->setText(tr("Install Minecraft"));
    m_taskCancel->setText(tr("Cancel"));
    m_taskRetry->setText(tr("Retry"));
    m_emptyState->setContent(QStringLiteral("applications-games"), tr("No instances installed"),
                             tr("Create an instance by downloading an official Minecraft version. Every instance gets its own libraries, assets and game directory."),
                             tr("Install Minecraft"));
    m_jumpButton->setText(tr("Jump into…"));
    m_openFolderButton->setText(tr("Open folder"));
    m_logsButton->setText(tr("Logs"));
    m_renameButton->setText(tr("Rename"));
    m_duplicateButton->setText(tr("Duplicate"));
    m_exportButton->setText(tr("Export"));
    m_exportMrpackButton->setText(tr("Export modpack…"));
    m_removeButton->setText(tr("Remove"));
    m_rollbackButton->setText(tr("Roll back modpack"));
    m_tagsLabel->setText(tr("Tags"));
    m_tagsField->setPlaceholderText(tr("Tags, separated by commas"));
    m_saveTagsButton->setText(tr("Save tags"));
    m_instanceSearch->setPlaceholderText(tr("Filter instances…"));
    {
        const QString sort = m_instanceSort->currentData().toString();
        m_instanceSort->blockSignals(true);
        m_instanceSort->clear();
        m_instanceSort->addItem(tr("Last played"), QStringLiteral("recent"));
        m_instanceSort->addItem(tr("Name (A–Z)"), QStringLiteral("name"));
        m_instanceSort->addItem(tr("Newest first"), QStringLiteral("created"));
        const int sortIndex = m_instanceSort->findData(
            sort.isEmpty() ? QStringLiteral("recent") : sort);
        m_instanceSort->setCurrentIndex(qMax(0, sortIndex));
        m_instanceSort->blockSignals(false);
    }
    m_resourceButton->setText(tr("Resource packs"));
    m_shaderButton->setText(tr("Shader packs"));
    m_prereqTitle->setText(tr("Launch prerequisites"));
    m_javaManage->setText(tr("Manage"));
    m_accountManage->setText(tr("Manage"));
    m_logTitle->setText(tr("Launch log"));
    m_copyLogButton->setText(tr("Copy"));
    m_clearLogButton->setText(tr("Clear"));
    m_openLogFileButton->setText(tr("Open log file"));
    m_uploadLogButton->setText(tr("Upload"));
    m_logSourceCombo->setToolTip(tr("Select the log or crash report to show"));
    m_logSearch->setPlaceholderText(tr("Filter the log…"));
    m_launchSettingsTitle->setText(tr("Launch settings for this instance"));
    m_instanceMemoryLabel->setText(tr("Memory"));
    m_instanceJvmArgsLabel->setText(tr("Extra JVM arguments"));
    m_instanceGameArgsLabel->setText(tr("Extra game arguments"));
    m_instanceMemorySpin->setSuffix(QStringLiteral(" MB"));
    m_instanceJvmArgsField->setPlaceholderText(tr("Inherit the global JVM arguments"));
    m_instanceGameArgsField->setPlaceholderText(tr("Inherit the global game arguments"));
    m_saveLaunchSettingsButton->setText(tr("Save launch settings"));

    m_installDialog->setTitle(tr("Install Minecraft"));
    m_installDescription->setText(
        tr("Veyra downloads the official client, libraries, assets and native libraries, then verifies them against Mojang's metadata."));
    m_versionFilter->setPlaceholderText(tr("Filter the list, e.g. '1.21' or 'a1.2'"));
    m_refreshVersionsButton->setText(tr("Refresh list"));
    m_categoryTitle->setText(tr("Version category"));
    m_categoryDescription->setText(tr("Releases, development snapshots, the old versions and the April fools ones."));
    m_versionTitle->setText(tr("Version"));
    m_nameTitle->setText(tr("Instance name"));
    m_nameDescription->setText(tr("Used only inside Veyra. The game files stay in a separate directory."));
    m_loaderTitle->setText(tr("Mod loader"));
    m_loaderDescription->setText(tr("Install a Fabric, Quilt, Forge or NeoForge loader into the new instance so that mods can be used."));
    m_loaderVersionTitle->setText(tr("Loader version"));
    m_loaderVersionDescription->setText(tr("The version of the loader. The newest stable release is used when nothing is selected."));
    m_installHint->setText(tr("Download size depends on the version. Assets are around 500 MB for recent releases."));
    m_installCancel->setText(tr("Cancel"));
    m_installConfirm->setText(tr("Install"));
    m_loaderCombo->setItemText(0, tr("None"));
    m_loaderCombo->setItemText(1, tr("Fabric"));
    m_loaderCombo->setItemText(2, tr("Quilt"));
    m_loaderCombo->setItemText(3, tr("Forge"));
    m_loaderCombo->setItemText(4, tr("NeoForge"));

    m_quickPlayDialog->setTitle(tr("Jump straight in"));
    m_quickPlayDescription->setText(
        tr("Skip the Minecraft title screen (1.20 and newer). Fill in one of the two fields; leave both empty for a normal launch."));
    m_quickPlayWorldTitle->setText(tr("World"));
    m_quickPlayWorldDescription->setText(
        tr("The folder name of the save below saves/, for example \"New World\"."));
    m_quickPlayWorld->setPlaceholderText(tr("Save folder name"));
    m_quickPlayServerTitle->setText(tr("Server address"));
    m_quickPlayServerDescription->setText(
        tr("Jump into a multiplayer server instead, for example mc.example.com."));
    m_quickPlayServer->setPlaceholderText(QStringLiteral("mc.example.com"));
    m_quickPlayCancel->setText(tr("Cancel"));
    m_quickPlayStart->setText(tr("Start"));

    m_mrpackDialog->setTitle(tr("Export as Modrinth modpack"));
    m_mrpackDescription->setText(
        tr("The mods that Modrinth knows are stored as downloads: the pack stays small and the files are hash-verified on import. Only the configuration and unknown mods are packed in. Worlds and logs never travel."));
    m_mrpackNameTitle->setText(tr("Pack name"));
    m_mrpackNameDescription->setText(tr("Shown in the Modrinth launcher and on import."));
    m_mrpackVersionTitle->setText(tr("Pack version"));
    m_mrpackVersionDescription->setText(tr("The version of the pack itself, not of Minecraft."));
    m_mrpackFileTitle->setText(tr("File"));
    m_mrpackFileDescription->setText(tr("Where the .mrpack is written."));
    m_mrpackBrowse->setText(tr("Browse…"));
    m_mrpackCancel->setText(tr("Cancel"));
    m_mrpackExport->setText(tr("Export"));

    m_removeDialog->setTitle(tr("Remove instance?"));
    if (m_removeDialog->isVisible()) {
        m_removeText->setText(tr("“%1” and its game directory will be deleted permanently, including worlds, options and logs.")
                                  .arg(m_removeName));
    }
    m_removeCancel->setText(tr("Cancel"));
    m_removeConfirm->setText(tr("Remove"));

    m_modpackDialog->setTitle(tr("Import a modpack"));
    m_modpackDescription->setText(
        tr("Modrinth modpacks (.mrpack) are imported with their Minecraft version, their mod loader and all mod files. The files are verified against the hashes of the pack."));
    m_modpackFileTitle->setText(tr("Modpack file"));
    m_modpackFileDescription->setText(tr("You can also drag a .mrpack file onto this page."));
    m_modpackPath->setPlaceholderText(tr(".mrpack path"));
    m_modpackNameTitle->setText(tr("Instance name"));
    m_modpackNameDescription->setText(tr("Leave empty to use the name of the modpack."));
    m_modpackName->setPlaceholderText(tr("Modpack instance"));
    m_modpackBrowse->setText(tr("Browse…"));
    refreshModpackPreview();
    m_modpackCancel->setText(tr("Cancel"));
    m_modpackConfirm->setText(tr("Import"));

    m_renameDialog->setTitle(tr("Rename instance"));
    m_renameField->setPlaceholderText(tr("Instance name"));
    m_renameCancel->setText(tr("Cancel"));
    m_renameConfirm->setText(tr("Rename"));

    m_duplicateDialog->setTitle(tr("Duplicate instance"));
    m_duplicateField->setPlaceholderText(tr("Instance name"));
    m_duplicateCancel->setText(tr("Cancel"));
    m_duplicateConfirm->setText(tr("Duplicate"));
    if (auto *hint = m_duplicateDialog->findChild<QLabel *>(QStringLiteral("duplicateHint")))
        hint->setText(tr("The game directory is copied, so the copy uses the same disk space as the original."));

    m_exportDialog->setTitle(tr("Export instance"));
    m_exportField->setPlaceholderText(tr("/path/to/instance.zip"));
    m_exportBrowse->setText(tr("Browse…"));
    m_exportCancel->setText(tr("Cancel"));
    m_exportConfirm->setText(tr("Export"));
    if (auto *hint = m_exportDialog->findChild<QLabel *>(QStringLiteral("exportHint")))
        hint->setText(tr("The game directory, the mods and the loader are written into a ZIP archive that can be imported again."));

    m_importInstanceDialog->setTitle(tr("Import instance"));
    m_importInstanceField->setPlaceholderText(tr("/path/to/instance.veyra-instance.zip"));
    m_importInstanceBrowse->setText(tr("Browse…"));
    m_importInstanceCancel->setText(tr("Cancel"));
    m_importInstanceConfirm->setText(tr("Import"));

    refresh();
}

void InstancesPage::openDialog(const QString &name)
{
    if (name == QLatin1String("install"))
        openInstallDialog();
    else if (name == QLatin1String("modpack"))
        m_modpackDialog->show();
    else if (name == QLatin1String("quickplay"))
        m_quickPlayDialog->show();
    else if (name == QLatin1String("mrpack")) {
        m_mrpackNameField->setText(m_app->activeInstance().value(QStringLiteral("name")).toString());
        m_mrpackVersionField->setText(QStringLiteral("1.0.0"));
        m_mrpackField->setText(m_app->activeInstance().value(QStringLiteral("name")).toString()
                                   + QStringLiteral(".mrpack"));
        refreshInstallDialog();
        m_mrpackDialog->show();
    }
}

void InstancesPage::openInstallDialog()
{
    m_app->ensureVersions();
    rebuildInstallDialog();
    refreshInstallDialog();
    m_installDialog->show();
}

void InstancesPage::openInstallDialogWith(const QString &arg)
{
    m_app->ensureVersions();
    rebuildInstallDialog();
    const QStringList keys = { QStringLiteral("release"), QStringLiteral("snapshot"),
                               QStringLiteral("old"), QStringLiteral("april") };
    const int category = keys.indexOf(arg);
    if (category >= 0) {
        m_categoryCombo->setCurrentIndex(category);
        m_loaderCombo->setCurrentIndex(0);
    } else {
        int loader = 0;
        for (int i = 0; i < m_loaderCombo->count(); ++i) {
            if (m_loaderCombo->itemData(i).toString() == arg) {
                loader = i;
                break;
            }
        }
        m_loaderCombo->setCurrentIndex(loader);
    }
    refreshInstallDialog();
    m_installDialog->show();
}

void InstancesPage::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        for (const QUrl &url : event->mimeData()->urls()) {
            if (url.isLocalFile() && url.toLocalFile().endsWith(QStringLiteral(".mrpack"))) {
                event->acceptProposedAction();
                return;
            }
        }
    }
    QScrollArea::dragEnterEvent(event);
}

void InstancesPage::dropEvent(QDropEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        for (const QUrl &url : event->mimeData()->urls()) {
            if (url.isLocalFile() && url.toLocalFile().endsWith(QStringLiteral(".mrpack"))) {
                m_modpackPath->setText(url.toLocalFile());
                m_modpackDialog->show();
                event->acceptProposedAction();
                return;
            }
        }
    }
    QScrollArea::dropEvent(event);
}

void InstancesPage::rebuildInstallDialog()
{
    const QString category = m_categoryCombo->currentData().toString().isEmpty()
                                 ? QStringLiteral("release")
                                 : m_categoryCombo->currentData().toString();
    const QString needle = m_versionFilter->text().trimmed().toLower();
    m_installOptions.clear();
    for (const QVariant &value : m_app->versions()->versions()) {
        const QVariantMap version = value.toMap();
        const QString id = version.value(QStringLiteral("id")).toString();
        const QString type = version.value(QStringLiteral("type")).toString();
        const bool isRelease = version.value(QStringLiteral("isRelease")).toBool();
        const bool isApril = version.value(QStringLiteral("isAprilFools")).toBool();
        if (category == QLatin1String("release") && !isRelease)
            continue;
        if (category == QLatin1String("snapshot") && (type != QLatin1String("snapshot") || isApril))
            continue;
        if (category == QLatin1String("old")
            && type != QLatin1String("old_beta") && type != QLatin1String("old_alpha"))
            continue;
        if (category == QLatin1String("april") && !isApril)
            continue;
        if (!needle.isEmpty() && !id.toLower().contains(needle)
            && !type.toLower().contains(needle))
            continue;
        m_installOptions.append(version);
    }
    const QString previousVersion = m_versionCombo->currentData().toString();
    QSignalBlocker blocker(m_versionCombo);
    m_versionCombo->clear();
    int selected = -1;
    for (int i = 0; i < m_installOptions.size(); ++i) {
        const QVariantMap version = m_installOptions.at(i).toMap();
        m_versionCombo->addItem(version.value(QStringLiteral("id")).toString(),
                                version.value(QStringLiteral("id")).toString());
        if (selected < 0 && version.value(QStringLiteral("isLatestRelease")).toBool())
            selected = i;
    }
    if (m_versionCombo->count() > 0) {
        const int previous = previousVersion.isEmpty()
                                 ? -1
                                 : m_versionCombo->findData(previousVersion);
        m_versionCombo->setCurrentIndex(previous >= 0 ? previous : (selected >= 0 ? selected : 0));
    }
    blocker.unblock();
    const QString currentVersion = m_versionCombo->currentData().toString();
    if (currentVersion != previousVersion) {
        m_installLoaderVersions.clear();
        m_loaderVersionCombo->clear();
        m_loaderVersionCombo->setCurrentIndex(-1);
        const QString loaderType = m_loaderCombo->currentData().toString();
        if (!loaderType.isEmpty() && !currentVersion.isEmpty())
            m_app->loadInstallLoaderVersions(loaderType, currentVersion);
    }
    refreshInstallDialog();
}

void InstancesPage::refreshInstallDialog()
{
    auto *versions = m_app->versions();
    m_categoryCombo->blockSignals(true);
    if (m_categoryCombo->count() == 0) {
        m_categoryCombo->addItem(tr("Release"), QStringLiteral("release"));
        m_categoryCombo->addItem(tr("Snapshots"), QStringLiteral("snapshot"));
        m_categoryCombo->addItem(tr("Old versions"), QStringLiteral("old"));
        m_categoryCombo->addItem(tr("April fools"), QStringLiteral("april"));
    } else {
        m_categoryCombo->setItemText(0, tr("Release"));
        m_categoryCombo->setItemText(1, tr("Snapshots"));
        m_categoryCombo->setItemText(2, tr("Old versions"));
        m_categoryCombo->setItemText(3, tr("April fools"));
    }
    m_categoryCombo->blockSignals(false);

    m_versionDescription->setText(
        versions->hasData()
            ? tr("Latest release: %1 · Latest snapshot: %2")
                  .arg(versions->latestRelease(), versions->latestSnapshot())
            : tr("The official version list has not been loaded yet."));
    m_versionCombo->setEnabled(!m_installOptions.isEmpty());
    m_versionsBusy->setVisible(versions->isLoading());
    m_versionsError->setMessage(versions->error(),
                                versions->error().isEmpty() ? QString() : tr("Retry"),
                                QStringLiteral("critical"));
    m_modpackError->setMessage(m_app->modError(), QString(), QStringLiteral("critical"));
    m_refreshVersionsButton->setEnabled(!versions->isLoading());
    const QString versionId = m_versionCombo->currentData().toString();
    m_nameField->setPlaceholderText(versionId.isEmpty() ? tr("Minecraft")
                                                       : tr("Minecraft %1").arg(versionId));
    const bool loaderSelected = m_loaderCombo->currentIndex() > 0;
    m_loaderVersionRow->setVisible(loaderSelected);
    m_loaderVersionCombo->setEnabled(!m_installLoaderVersions.isEmpty());
    m_installConfirm->setEnabled(!m_installOptions.isEmpty() && !versions->isLoading()
                                && !m_app->installer()->isRunning()
                                && m_versionCombo->currentIndex() >= 0);
    m_importModpackButton->setEnabled(!m_app->installer()->isRunning()
                                      && !m_app->modpacks()->isRunning());
    m_importInstanceButton->setEnabled(!m_app->transfers()->isRunning());
    m_installButton->setEnabled(!m_app->installer()->isRunning());
    const bool modpackValid = !m_modpackPath->text().trimmed().isEmpty()
        && m_app->inspectModpack(m_modpackPath->text().trimmed())
               .value(QStringLiteral("valid")).toBool();
    m_modpackConfirm->setEnabled(modpackValid
                                 && !m_app->installer()->isRunning()
                                 && !m_app->modpacks()->isRunning());
    const bool transfersRunning = m_app->transfers()->isRunning();
    m_duplicateButton->setEnabled(!transfersRunning);
    m_exportButton->setEnabled(!transfersRunning);
    m_exportConfirm->setEnabled(!m_exportField->text().trimmed().isEmpty() && !transfersRunning);
    m_importInstanceConfirm->setEnabled(!m_importInstanceField->text().trimmed().isEmpty()
                                        && !transfersRunning);
    m_mrpackExport->setEnabled(!m_mrpackField->text().trimmed().isEmpty());
    m_renameConfirm->setEnabled(!m_renameField->text().trimmed().isEmpty());
    m_duplicateConfirm->setEnabled(!m_duplicateField->text().trimmed().isEmpty());
    m_quickPlayStart->setEnabled(!m_app->launching() && m_app->accounts()->canPlay()
                                 && m_app->activeInstanceJava().value(QStringLiteral("ready")).toBool());
}

void InstancesPage::refreshTaskCard()
{
    auto *installer = m_app->installer();
    const bool running = installer->isRunning();
    const bool hasError = !m_app->installError().isEmpty() && !running;
    const bool canceled = m_app->installCanceled() && !running;
    const bool visible = running || hasError || canceled;
    m_taskCard->setVisible(visible);
    if (!visible)
        return;
    const QString border = hasError ? UiUtil::alphaColor(UiUtil::colorForRole(QStringLiteral("critical")), 0.5)
                                    : canceled ? UiUtil::alphaColor(UiUtil::colorForRole(QStringLiteral("warning")), 0.5)
                                               : UiUtil::roleColorName(QStringLiteral("border"));
    m_taskCard->setStyleSheet(
        QStringLiteral("QFrame#taskCard { background: %1; border: 1px solid %2; border-radius: 4px; }")
            .arg(UiUtil::roleColorName(QStringLiteral("surface")), border));
    m_taskIcon->setIconName(running ? QStringLiteral("download")
                                    : canceled ? QStringLiteral("dialog-information")
                                               : QStringLiteral("dialog-error"));
    m_taskIcon->setRole(hasError ? QStringLiteral("critical")
                                 : canceled ? QStringLiteral("warning") : QStringLiteral("accent"));
    m_taskTitle->setText(running ? installer->stage()
                                 : canceled ? tr("Installation canceled") : tr("Installation failed"));
    m_taskPercent->setVisible(running);
    m_taskPercent->setText(QString::number(qRound(installer->progress() * 100)) + QStringLiteral("%"));
    m_taskProgress->setVisible(running);
    m_taskProgress->setValue(int(qBound(0.0, installer->progress(), 1.0) * 1000));
    m_taskDetail->setText(running ? installer->detail()
                                  : canceled
                                        ? tr("Verified files were kept. Retry continues without re-downloading them.")
                                        : m_app->installError());
    m_taskDetail->setStyleSheet(
        QStringLiteral("color: %1;")
            .arg(hasError ? UiUtil::roleColorName(QStringLiteral("critical"))
                          : UiUtil::roleColorName(QStringLiteral("muted"))));
    m_taskCancel->setVisible(running);
    m_taskRetry->setVisible(!running && (hasError || canceled));
}

void InstancesPage::refresh()
{
    auto *app = m_app;
    const QVariantMap active = app->activeInstance();
    const int count = app->instances()->count();
    const bool installRunning = app->installer()->isRunning();

    m_launchBanner->setMessage(app->launchError(),
                               app->launchError().isEmpty() ? QString() : tr("Open launch log"),
                               QStringLiteral("critical"));
    refreshTaskCard();

    auto *loaders = app->loaders();
    auto loaderType = loaders->type();
    if (loaderType.isEmpty())
        loaderType = app->activeInstance().value(QStringLiteral("loaderType")).toString();
    m_loaderDownload->setProgress(loaders->isBusy(),
                                  tr("Installing the %1 loader").arg(UiUtil::loaderName(loaderType)),
                                  !loaders->progressText().isEmpty() ? loaders->progressText()
                                                                     : loaders->status(),
                                  loaders->progress(), tr("Cancel"), loaders->isPaused(),
                                  loaders->bytesPerSecond(), loaders->etaSeconds(), true);
    auto *modpacks = app->modpacks();
    m_modpackDownload->setProgress(modpacks->isRunning(), tr("Importing the modpack"),
                                   !modpacks->progressText().isEmpty() ? modpacks->progressText()
                                                                       : modpacks->status(),
                                   modpacks->progress(), tr("Cancel"), modpacks->isPaused(),
                                   modpacks->bytesPerSecond(), modpacks->etaSeconds(), true);
    auto *transfers = app->transfers();
    m_transferDownload->setProgress(transfers->isRunning(), transfers->status(),
                                    transfers->progressText(), transfers->progress());

    m_emptyCard->setVisible(count == 0 && !installRunning);
    m_splitRow->setVisible(count > 0);
    refreshInstanceList();
    refreshDetails();
    refreshLog();
    refreshInstallDialog();
}

void InstancesPage::refreshInstanceList()
{
    m_instanceList->blockSignals(true);
    m_instanceList->clear();
    const QString activeId = m_app->activeInstanceId();
    const QString query = m_instanceSearch->text().trimmed();
    const QString sortOrder = m_instanceSort->currentData().toString().isEmpty()
                                  ? QStringLiteral("recent")
                                  : m_instanceSort->currentData().toString();

    QStringList allTags;
    QList<QVariantMap> records;
    for (const QString &id : m_app->instances()->ids()) {
        const QVariantMap data = m_app->instances()->findById(id);
        records.append(data);
        for (const QString &tag : data.value(QStringLiteral("tags")).toStringList()) {
            if (!allTags.contains(tag))
                allTags.append(tag);
        }
    }
    allTags.sort(Qt::CaseInsensitive);
    const QString previousTag = m_instanceTagFilter->currentData().toString();
    m_instanceTagFilter->blockSignals(true);
    m_instanceTagFilter->clear();
    m_instanceTagFilter->addItem(tr("All tags"), QString());
    for (const QString &tag : allTags)
        m_instanceTagFilter->addItem(tag, tag);
    const int tagIndex = m_instanceTagFilter->findData(previousTag);
    m_instanceTagFilter->setCurrentIndex(tagIndex >= 0 ? tagIndex : 0);
    m_instanceTagFilter->blockSignals(false);
    const QString tagFilter = m_instanceTagFilter->currentData().toString();

    std::sort(records.begin(), records.end(), [sortOrder](const QVariantMap &left,
                                                          const QVariantMap &right) {
        if (sortOrder == QLatin1String("name")) {
            return QString::localeAwareCompare(
                       left.value(QStringLiteral("name")).toString().toCaseFolded(),
                       right.value(QStringLiteral("name")).toString().toCaseFolded()) < 0;
        }
        if (sortOrder == QLatin1String("created")) {
            return left.value(QStringLiteral("createdAt")).toLongLong()
                   > right.value(QStringLiteral("createdAt")).toLongLong();
        }
        const qint64 leftPlayed = left.value(QStringLiteral("lastPlayed")).toLongLong();
        const qint64 rightPlayed = right.value(QStringLiteral("lastPlayed")).toLongLong();
        if (leftPlayed != rightPlayed)
            return leftPlayed > rightPlayed;
        return left.value(QStringLiteral("createdAt")).toLongLong()
               > right.value(QStringLiteral("createdAt")).toLongLong();
    });

    int shown = 0;
    for (const QVariantMap &data : records) {
        const QStringList tags = data.value(QStringLiteral("tags")).toStringList();
        if (!tagFilter.isEmpty() && !tags.contains(tagFilter))
            continue;
        if (!query.isEmpty()) {
            const QString haystack = data.value(QStringLiteral("name")).toString() + QLatin1Char(' ')
                + data.value(QStringLiteral("versionId")).toString() + QLatin1Char(' ')
                + data.value(QStringLiteral("loaderType")).toString() + QLatin1Char(' ')
                + data.value(QStringLiteral("loaderVersion")).toString() + QLatin1Char(' ')
                + data.value(QStringLiteral("modpackName")).toString() + QLatin1Char(' ')
                + tags.join(QLatin1Char(' '));
            if (!haystack.contains(query, Qt::CaseInsensitive))
                continue;
        }
        ++shown;
        const QString id = data.value(QStringLiteral("instanceId")).toString();
        auto *item = new QListWidgetItem(m_instanceList);
        item->setData(Qt::UserRole, id);
        item->setSizeHint(QSize(200, 68));

        auto *row = new QWidget(m_instanceList);
        auto *rowLayout = new QVBoxLayout(row);
        rowLayout->setContentsMargins(8, 6, 8, 6);
        rowLayout->setSpacing(1);
        const bool active = id == activeId;
        auto *title = new ElidedLabel(data.value(QStringLiteral("name")).toString(),
                                      Qt::ElideRight, row);
        title->setTone(QStringLiteral("text"));
        if (active) {
            QFont font = title->font();
            font.setWeight(QFont::DemiBold);
            title->setFont(font);
        }
        QString subtitle = data.value(QStringLiteral("versionId")).toString() + QStringLiteral(" · ")
                           + typeLabel(data.value(QStringLiteral("versionType")).toString());
        const QString loaderType = data.value(QStringLiteral("loaderType")).toString();
        if (!loaderType.isEmpty()) {
            subtitle += QStringLiteral(" · ") + loaderType + QStringLiteral(" ")
                        + data.value(QStringLiteral("loaderVersion")).toString();
        }
        auto *subtitleLabel = new ElidedLabel(subtitle, Qt::ElideRight, row);
        subtitleLabel->setTone(QStringLiteral("muted"));
        QFont small = subtitleLabel->font();
        small.setPointSizeF(qMax(7.5, QApplication::font().pointSizeF() - 1.0));
        subtitleLabel->setFont(small);
        rowLayout->addWidget(title);
        rowLayout->addWidget(subtitleLabel);
        if (!tags.isEmpty()) {
            auto *tagLabel = new ElidedLabel(tags.join(QStringLiteral(" · ")), Qt::ElideRight, row);
            tagLabel->setTone(QStringLiteral("accent"));
            tagLabel->setFont(small);
            rowLayout->addWidget(tagLabel);
        } else {
            const QString lastPlayed = data.value(QStringLiteral("lastPlayedText")).toString();
            if (!lastPlayed.isEmpty()) {
                auto *date = new ElidedLabel(lastPlayed, Qt::ElideRight, row);
                date->setTone(QStringLiteral("faint"));
                date->setFont(small);
                rowLayout->addWidget(date);
            }
        }
        m_instanceList->setItemWidget(item, row);
        if (active)
            m_instanceList->setCurrentItem(item);
    }
    if (shown == 0) {
        auto *emptyItem = new QListWidgetItem(tr("No instances match the filter."), m_instanceList);
        emptyItem->setFlags(Qt::NoItemFlags);
        emptyItem->setSizeHint(QSize(200, 48));
        QFont font = emptyItem->font();
        font.setItalic(true);
        emptyItem->setFont(font);
    }
    m_instanceList->blockSignals(false);
}
void InstancesPage::refreshDetails()
{
    auto *app = m_app;
    const QVariantMap active = app->activeInstance();
    const bool hasActive = !active.isEmpty()
                           && !active.value(QStringLiteral("instanceId")).toString().isEmpty();
    m_detailCard->setVisible(hasActive);
    m_prereqCard->setVisible(hasActive);
    if (hasActive) {
        m_activeName->setText(active.value(QStringLiteral("name")).toString());
        m_activeTypePill->setPill(typeLabel(active.value(QStringLiteral("versionType")).toString()),
                                  QStringLiteral("neutral"));
        const QString played = active.value(QStringLiteral("lastPlayedText")).toString();
        QString meta = tr("Minecraft %1 · %2")
                           .arg(active.value(QStringLiteral("versionId")).toString(),
                                played.isEmpty() ? tr("never played") : played);
        const QString modpackName = active.value(QStringLiteral("modpackName")).toString();
        const QString modpackVersion
            = active.value(QStringLiteral("modpackVersionNumber")).toString();
        if (!modpackName.isEmpty()) {
            meta += QStringLiteral(" · ")
                    + (modpackVersion.isEmpty() ? modpackName
                                                : QStringLiteral("%1 %2").arg(modpackName,
                                                                              modpackVersion));
        }
        m_activeMeta->setText(meta);
        const QString activeId = active.value(QStringLiteral("instanceId")).toString();
        const bool canRollback = m_app->hasModpackBackup(activeId);
        m_rollbackButton->setVisible(canRollback);
        m_rollbackButton->setEnabled(canRollback && !m_app->modpacks()->isRunning());
        {
            QSignalBlocker blocker(m_tagsField);
            if (!m_tagsField->hasFocus())
                m_tagsField->setText(active.value(QStringLiteral("tags")).toStringList()
                                         .join(QStringLiteral(", ")));
        }
        m_activeDir->setFullText(active.value(QStringLiteral("gameDir")).toString());
        m_launchingLabel->setVisible(app->launching());
        m_launchingLabel->setText(app->launching() ? tr("Starting…") : QString());
        m_stopButton->setVisible(app->gameRunning());
        m_playButton->setVisible(!app->gameRunning());
        m_playButton->setText(app->launching() ? tr("Starting…") : tr("Play"));
        const QVariantMap activeJava = app->activeInstanceJava();
        const bool javaReady = activeJava.value(QStringLiteral("ready")).toBool();
        m_playButton->setEnabled(!app->launching() && app->accounts()->canPlay() && javaReady);
        m_jumpButton->setEnabled(!app->launching() && app->accounts()->canPlay() && javaReady);

        m_prereqJavaIcon->setRole(javaReady ? QStringLiteral("positive") : QStringLiteral("warning"));
        m_javaSummary->setText(activeJava.value(QStringLiteral("summary")).toString());
        m_javaDetail->setText(activeJava.value(QStringLiteral("detail")).toString());
        m_javaPill->setPill(javaReady ? tr("Ready") : tr("Unavailable"),
                            javaReady ? QStringLiteral("positive") : QStringLiteral("warning"));
        auto *accounts = app->accounts();
        const bool signedIn = accounts->signedIn();
        m_prereqAccountIcon->setRole(signedIn
                                         ? (accounts->canPlay() ? QStringLiteral("positive")
                                                                : QStringLiteral("warning"))
                                         : QStringLiteral("warning"));
        m_accountName->setText(signedIn ? accounts->playerName() : tr("No Microsoft account"));
        QString detail;
        if (signedIn) {
            if (accounts->offlineMode())
                detail = tr("Offline session");
            else if (accounts->thirdPartyAccount())
                detail = tr("Third party account");
            else if (accounts->ownsMinecraft())
                detail = tr("Java Edition ownership verified");
            else
                detail = tr("Ownership verification failed");
        } else {
            detail = accounts->clientIdConfigured()
                         ? tr("Sign in to launch the game online.")
                         : tr("Microsoft sign-in is not configured.");
        }
        m_accountDetail->setText(detail);
        m_accountDetail->setStyleSheet(
            QStringLiteral("color: %1;")
                .arg(signedIn && accounts->canPlay()
                         ? UiUtil::roleColorName(QStringLiteral("muted"))
                         : UiUtil::roleColorName(QStringLiteral("warning"))));
        m_accountPill->setPill(signedIn ? tr("Signed in") : tr("Signed out"),
                               signedIn ? QStringLiteral("positive") : QStringLiteral("warning"));

        {
            QSignalBlocker memoryBlocker(m_instanceMemorySpin);
            QSignalBlocker jvmBlocker(m_instanceJvmArgsField);
            QSignalBlocker gameBlocker(m_instanceGameArgsField);
            m_instanceMemorySpin->setValue(active.value(QStringLiteral("memoryMb")).toInt());
            if (!m_instanceJvmArgsField->hasFocus())
                m_instanceJvmArgsField->setText(active.value(QStringLiteral("customJvmArgs")).toString());
            if (!m_instanceGameArgsField->hasFocus())
                m_instanceGameArgsField->setText(active.value(QStringLiteral("customGameArgs")).toString());
        }
    }
    m_launchSettingsCard->setVisible(hasActive);
}

void InstancesPage::refreshLog()
{
    auto *game = m_app->game();
    QString currentText = m_app->gameLogText();
    if (currentText.isEmpty())
        currentText = game->logText();

    // Populate the log source selector with the current log and the files of
    // the instance (launcher log, game log and crash reports).
    {
        QSignalBlocker blocker(m_logSourceCombo);
        m_logSourceCombo->clear();
        m_logSourceCombo->addItem(tr("Current log"), QString());
        const QString selected = m_app->selectedLogPath();
        int selectedIndex = 0;
        int row = 1;
        for (const QVariant &value : m_app->logEntries()) {
            const QVariantMap entry = value.toMap();
            const QString path = entry.value(QStringLiteral("path")).toString();
            m_logSourceCombo->addItem(entry.value(QStringLiteral("name")).toString(), path);
            if (!selected.isEmpty() && path == selected)
                selectedIndex = row;
            ++row;
        }
        for (const QVariant &value : m_app->crashEntries()) {
            const QVariantMap entry = value.toMap();
            const QString path = entry.value(QStringLiteral("path")).toString();
            if (m_logSourceCombo->findData(path) >= 0)
                continue;
            m_logSourceCombo->addItem(entry.value(QStringLiteral("name")).toString(), path);
            if (!selected.isEmpty() && path == selected)
                selectedIndex = row;
            ++row;
        }
        m_logSourceCombo->setCurrentIndex(selectedIndex);
    }

    QString text = m_app->selectedLogPath().isEmpty() ? currentText
                                                      : m_app->selectedLogText();
    const QString filter = m_logSearch->text().trimmed();
    if (!filter.isEmpty()) {
        QStringList lines;
        for (const QString &line : text.split(QLatin1Char('\n'))) {
            if (line.contains(filter, Qt::CaseInsensitive))
                lines.append(line);
        }
        text = lines.join(QLatin1Char('\n'));
    }
    if (m_logView->toPlainText() != text) {
        m_logView->setPlainText(text);
        m_logView->verticalScrollBar()->setValue(m_logView->verticalScrollBar()->maximum());
    }
    const bool hasLogs = m_app->logEntries().size() > 0 || m_app->crashEntries().size() > 0;
    m_logCard->setVisible(game->isRunning() || !game->logText().isEmpty() || !currentText.isEmpty()
                          || hasLogs || !m_app->selectedLogPath().isEmpty());
    m_logPill->setPill(game->stateText(),
                       game->isRunning() ? QStringLiteral("positive")
                                         : (!game->isNormalExit() ? QStringLiteral("critical")
                                                                  : QStringLiteral("neutral")));
    m_logPill->setVisible(!game->stateText().isEmpty());
    m_copyLogButton->setVisible(!m_logView->toPlainText().isEmpty());
    {
        QSignalBlocker blocker(m_logLevelBox);
        const int index = m_logLevelBox->findText(m_app->gameLogLevel());
        if (index >= 0)
            m_logLevelBox->setCurrentIndex(index);
    }
    if (m_app->logUploadRunning())
        m_uploadLogResult->setText(tr("Uploading the log…"));
    else if (!m_app->logUploadUrl().isEmpty())
        m_uploadLogResult->setText(tr("Log uploaded: %1").arg(m_app->logUploadUrl()));
    else
        m_uploadLogResult->setText(m_app->logUploadError());
    m_commandPreview->setText(game->commandPreview());
    m_commandPreview->setVisible(!game->commandPreview().isEmpty());
    refreshDiagnosis();
}
