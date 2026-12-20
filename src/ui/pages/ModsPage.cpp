#include "ui/pages/ModsPage.h"

#include "core/InstanceManager.h"
#include "core/mods/LoaderManager.h"
#include "core/mods/ModManager.h"
#include "ui/AppController.h"
#include "ui/Widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QTextBrowser>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

ModsPage::ModsPage(AppController *app, QWidget *parent)
    : QScrollArea(parent)
    , m_app(app)
{
    QVBoxLayout *layout = nullptr;
    QWidget *content = UiUtil::setupScrollPage(this, &layout);

    m_header = new PageHeader(QString(), QString(), content);
    layout->addWidget(m_header);

    m_noInstanceBanner = new MessageBanner(QStringLiteral("warning"), content);
    layout->addWidget(m_noInstanceBanner);
    connect(m_noInstanceBanner, &MessageBanner::actionClicked, this,
            [this] { emit navigateRequested(QStringLiteral("instances")); });

    m_errorBanner = new MessageBanner(QStringLiteral("critical"), content);
    layout->addWidget(m_errorBanner);
    m_statusBanner = new MessageBanner(QStringLiteral("info"), content);
    layout->addWidget(m_statusBanner);
    m_noticesBanner = new MessageBanner(QStringLiteral("warning"), content);
    layout->addWidget(m_noticesBanner);
    connect(m_noticesBanner, &MessageBanner::actionClicked, this,
            [this] { m_app->installMissingDependencies(); });

    m_download = new DownloadProgress(content);
    layout->addWidget(m_download);
    connect(m_download, &DownloadProgress::cancelClicked, this,
            [this] { m_app->cancelModInstall(); });
    connect(m_download, &DownloadProgress::pauseClicked, this, [this] {
        if (m_app->mods()->isPaused())
            m_app->mods()->resume();
        else
            m_app->mods()->pause();
    });

    // Instance / loader card.
    m_instanceCard = new AppCard(content);
    auto *instRow = new QHBoxLayout;
    instRow->setSpacing(12);
    instRow->addWidget(new IconLabel(QStringLiteral("view-grid"), 24,
                                     QStringLiteral("accent"), m_instanceCard), 0, Qt::AlignTop);
    auto *instText = new QVBoxLayout;
    instText->setSpacing(2);
    m_instanceTitle = makeHeadingLabel(QString(), m_instanceCard);
    m_instanceTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_instanceSubtitle = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0);
    instText->addWidget(m_instanceTitle);
    instText->addWidget(m_instanceSubtitle);
    instRow->addLayout(instText, 1);
    m_loaderPill = new StatusPill(QString(), QStringLiteral("warning"), QString(), m_instanceCard);
    instRow->addWidget(m_loaderPill, 0, Qt::AlignVCenter);
    m_instanceCard->body()->addLayout(instRow);

    m_loaderPickerRow = new QWidget(m_instanceCard);
    auto *pickerLayout = new QHBoxLayout(m_loaderPickerRow);
    pickerLayout->setContentsMargins(0, 0, 0, 0);
    pickerLayout->setSpacing(8);
    const QList<QPair<QString, QString>> loaders = {
        { QStringLiteral("Fabric"), QStringLiteral("fabric") },
        { QStringLiteral("Quilt"), QStringLiteral("quilt") },
        { QStringLiteral("Forge"), QStringLiteral("forge") },
        { QStringLiteral("NeoForge"), QStringLiteral("neoforge") },
    };
    for (const auto &entry : loaders) {
        auto *button = new AppButton(entry.first, QStringLiteral("applications-games"),
                                     QStringLiteral("secondary"), m_loaderPickerRow);
        button->setProperty("loaderType", entry.second);
        const QString type = entry.second;
        connect(button, &QPushButton::clicked, this, [this, type] { selectLoader(type); });
        pickerLayout->addWidget(button);
    }
    pickerLayout->addStretch(1);
    m_instanceCard->body()->addWidget(m_loaderPickerRow);

    m_changeRow = new QWidget(m_instanceCard);
    auto *changeLayout = new QHBoxLayout(m_changeRow);
    changeLayout->setContentsMargins(0, 0, 0, 0);
    changeLayout->setSpacing(8);
    auto *changeButton = new AppButton(tr("Change loader"), QStringLiteral("view-refresh"),
                                       QStringLiteral("secondary"), m_changeRow);
    auto *removeLoaderButton = new AppButton(tr("Remove loader"), QString(), QStringLiteral("destructive"),
                                             m_changeRow);
    changeButton->setObjectName(QStringLiteral("changeLoaderButton"));
    removeLoaderButton->setObjectName(QStringLiteral("removeLoaderButton"));
    connect(changeButton, &QPushButton::clicked, this, [this] {
        m_loaderPickerOpen = true;
        refresh();
    });
    connect(removeLoaderButton, &QPushButton::clicked, this, [this] { m_app->removeLoader(); });
    changeLayout->addWidget(changeButton);
    changeLayout->addWidget(removeLoaderButton);
    changeLayout->addStretch(1);
    m_instanceCard->body()->addWidget(m_changeRow);

    m_loaderHint = makeLabel(QString(), QStringLiteral("faint"), QString(), -1.0, true);
    m_instanceCard->body()->addWidget(m_loaderHint);

    m_loaderLogRow = new QWidget(content);
    auto *loaderLogLayout = new QHBoxLayout(m_loaderLogRow);
    loaderLogLayout->setContentsMargins(0, 0, 0, 0);
    loaderLogLayout->setSpacing(8);
    m_loaderLogHint = makeLabel(QString(), QStringLiteral("warning"), QString(), -1.0, true);
    m_loaderLogButton = new AppButton(QString(), QString(), QStringLiteral("quiet"), m_loaderLogRow);
    loaderLogLayout->addWidget(m_loaderLogHint, 0);
    loaderLogLayout->addWidget(m_loaderLogButton, 0, Qt::AlignVCenter);
    loaderLogLayout->addStretch(1);
    layout->addWidget(m_loaderLogRow);
    connect(m_loaderLogButton, &QPushButton::clicked, this, &ModsPage::openLoaderLog);

    m_loaderBusyLabel = makeLabel(QString(), QStringLiteral("muted"));
    m_instanceCard->body()->addWidget(m_loaderBusyLabel);

    m_loaderVersionRow = new QWidget(m_instanceCard);
    auto *versionLayout = new QHBoxLayout(m_loaderVersionRow);
    versionLayout->setContentsMargins(0, 0, 0, 0);
    versionLayout->setSpacing(8);
    m_loaderVersionLabel = makeLabel(QString(), QStringLiteral("muted"));
    m_loaderVersionBox = new QComboBox(m_loaderVersionRow);
    m_loaderVersionBox->setMinimumWidth(260);
    m_installLoaderButton = new AppButton(QString(), QString(), QStringLiteral("primary"), m_loaderVersionRow);
    versionLayout->addWidget(m_loaderVersionLabel);
    versionLayout->addWidget(m_loaderVersionBox);
    versionLayout->addWidget(m_installLoaderButton);
    versionLayout->addStretch(1);
    m_instanceCard->body()->addWidget(m_loaderVersionRow);
    connect(m_installLoaderButton, &QPushButton::clicked, this, [this] {
        const QString version = m_loaderVersionBox->currentData().toString();
        if (!version.isEmpty())
            m_app->installLoader(m_loaderType, version);
    });
    layout->addWidget(m_instanceCard);

    // Installed mods are the primary management view; discovery stays below.
    m_installedCard = new AppCard(content);
    auto *installedHeader = new QHBoxLayout;
    installedHeader->setSpacing(8);
    m_installedTitle = makeHeadingLabel(QString(), m_installedCard);
    m_installedCountLabel = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0);
    m_openModsFolderButton = new AppButton(QString(), QStringLiteral("folder-open"),
                                           QStringLiteral("secondary"), m_installedCard);
    m_importModButton = new AppButton(QString(), QStringLiteral("document-open"),
                                      QStringLiteral("secondary"), m_installedCard);
    installedHeader->addWidget(m_installedTitle, 1);
    installedHeader->addWidget(m_installedCountLabel);
    installedHeader->addWidget(m_openModsFolderButton);
    installedHeader->addWidget(m_importModButton);
    m_installedCard->body()->addLayout(installedHeader);

    auto *installedFilters = new QHBoxLayout;
    installedFilters->setSpacing(8);
    m_installedSearchField = new QLineEdit(m_installedCard);
    m_installedStateBox = new QComboBox(m_installedCard);
    m_installedSortBox = new QComboBox(m_installedCard);
    m_installedStateBox->addItem(QString(), QStringLiteral("all"));
    m_installedStateBox->addItem(QString(), QStringLiteral("enabled"));
    m_installedStateBox->addItem(QString(), QStringLiteral("disabled"));
    m_installedSortBox->addItem(QString(), QStringLiteral("name"));
    m_installedSortBox->addItem(QString(), QStringLiteral("recent"));
    installedFilters->addWidget(m_installedSearchField, 1);
    installedFilters->addWidget(m_installedStateBox);
    installedFilters->addWidget(m_installedSortBox);
    m_installedCard->body()->addLayout(installedFilters);

    auto *installedActions = new QHBoxLayout;
    installedActions->setSpacing(8);
    m_enableAllButton = new AppButton(QString(), QString(), QStringLiteral("quiet"), m_installedCard);
    m_disableAllButton = new AppButton(QString(), QString(), QStringLiteral("quiet"), m_installedCard);
    m_checkUpdatesButton = new AppButton(QString(), QStringLiteral("view-refresh"),
                                         QStringLiteral("secondary"), m_installedCard);
    m_updateAllButton = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_installedCard);
    installedActions->addWidget(m_enableAllButton);
    installedActions->addWidget(m_disableAllButton);
    installedActions->addStretch(1);
    installedActions->addWidget(m_checkUpdatesButton);
    installedActions->addWidget(m_updateAllButton);
    m_installedCard->body()->addLayout(installedActions);

    auto *batchActions = new QHBoxLayout;
    batchActions->setSpacing(8);
    m_selectAllButton = new AppButton(QString(), QString(), QStringLiteral("quiet"), m_installedCard);
    m_selectionLabel = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, false,
                                 m_installedCard);
    m_batchEnableButton = new AppButton(QString(), QString(), QStringLiteral("secondary"),
                                        m_installedCard);
    m_batchDisableButton = new AppButton(QString(), QString(), QStringLiteral("secondary"),
                                         m_installedCard);
    m_batchRemoveButton = new AppButton(QString(), QString(), QStringLiteral("destructive"),
                                        m_installedCard);
    batchActions->addWidget(m_selectAllButton);
    batchActions->addWidget(m_selectionLabel);
    batchActions->addStretch(1);
    batchActions->addWidget(m_batchEnableButton);
    batchActions->addWidget(m_batchDisableButton);
    batchActions->addWidget(m_batchRemoveButton);
    m_installedCard->body()->addLayout(batchActions);
    m_installedCard->body()->addWidget(makeDivider(m_installedCard));

    m_installedLayout = new QVBoxLayout;
    m_installedLayout->setSpacing(2);
    m_installedCard->body()->addLayout(m_installedLayout);
    layout->addWidget(m_installedCard);

    // Dependency tree of the installed mods.
    m_treeCard = new AppCard(content);
    m_treeTitle = makeHeadingLabel(QString(), m_treeCard);
    m_treeSubtitle = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true,
                               m_treeCard);
    m_treeCard->body()->addWidget(m_treeTitle);
    m_treeCard->body()->addWidget(m_treeSubtitle);
    m_treeLayout = new QVBoxLayout;
    m_treeLayout->setSpacing(2);
    m_treeCard->body()->addLayout(m_treeLayout);
    layout->addWidget(m_treeCard);

    connect(m_openModsFolderButton, &QPushButton::clicked, this,
            [this] { m_app->openModFolder(); });
    connect(m_importModButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Select a mod file"), QString(), tr("Mod files (*.jar)"));
        if (!path.isEmpty())
            m_app->importModFile(QUrl::fromLocalFile(path));
    });
    connect(m_installedSearchField, &QLineEdit::textChanged, this,
            [this] { rebuildInstalled(); });
    connect(m_installedStateBox, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this] { rebuildInstalled(); });
    connect(m_installedSortBox, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this] { rebuildInstalled(); });
    connect(m_checkUpdatesButton, &QPushButton::clicked, this,
            [this] { m_app->checkModUpdates(); });
    connect(m_updateAllButton, &QPushButton::clicked, this,
            [this] { m_app->updateAllMods(); });
    connect(m_enableAllButton, &QPushButton::clicked, this,
            [this] { m_app->setAllModsEnabled(true); });
    connect(m_disableAllButton, &QPushButton::clicked, this,
            [this] { m_app->setAllModsEnabled(false); });
    connect(m_selectAllButton, &QPushButton::clicked, this, [this] {
        bool allSelected = true;
        for (const QVariant &value : m_app->installedMods()) {
            const QString file = value.toMap().value(QStringLiteral("fileName")).toString();
            if (!m_selectedModFiles.contains(file)) {
                allSelected = false;
                break;
            }
        }
        m_selectedModFiles.clear();
        if (!allSelected) {
            for (const QVariant &value : m_app->installedMods()) {
                const QString file = value.toMap().value(QStringLiteral("fileName")).toString();
                if (!file.isEmpty())
                    m_selectedModFiles.insert(file);
            }
        }
        rebuildInstalled();
    });
    connect(m_batchEnableButton, &QPushButton::clicked, this, [this] {
        const QSet<QString> selected = m_selectedModFiles;
        for (const QVariant &value : m_app->installedMods()) {
            const QVariantMap data = value.toMap();
            const QString file = data.value(QStringLiteral("fileName")).toString();
            if (selected.contains(file) && !data.value(QStringLiteral("enabled")).toBool())
                m_app->setModEnabled(file, true);
        }
    });
    connect(m_batchDisableButton, &QPushButton::clicked, this, [this] {
        const QSet<QString> selected = m_selectedModFiles;
        for (const QVariant &value : m_app->installedMods()) {
            const QVariantMap data = value.toMap();
            const QString file = data.value(QStringLiteral("fileName")).toString();
            if (selected.contains(file) && data.value(QStringLiteral("enabled")).toBool())
                m_app->setModEnabled(file, false);
        }
    });
    connect(m_batchRemoveButton, &QPushButton::clicked, this, [this] {
        const QSet<QString> selected = m_selectedModFiles;
        if (selected.isEmpty())
            return;
        for (const QVariant &value : m_app->installedMods()) {
            const QString file = value.toMap().value(QStringLiteral("fileName")).toString();
            if (selected.contains(file))
                m_app->removeMod(file);
        }
        m_selectedModFiles.clear();
    });

    // Search card.
    m_searchCard = new AppCard(content);
    auto *searchRow = new QHBoxLayout;
    searchRow->setSpacing(8);
    m_searchField = new QLineEdit(m_searchCard);
    m_searchButton = new AppButton(QString(), QStringLiteral("edit-find"),
                                   QStringLiteral("primary"), m_searchCard);
    searchRow->addWidget(m_searchField, 1);
    searchRow->addWidget(m_searchButton);
    m_searchCard->body()->addLayout(searchRow);
    layout->addWidget(m_searchCard);
    connect(m_searchButton, &QPushButton::clicked, this,
            [this] { m_app->searchMods(m_searchField->text()); });
    connect(m_searchField, &QLineEdit::returnPressed, this,
            [this] { m_app->searchMods(m_searchField->text()); });

    // Recommended card.
    m_recommendedCard = new AppCard(content);
    m_recommendedTitle = makeHeadingLabel(QString(), m_recommendedCard);
    m_recommendedSubtitle = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    m_recommendedCard->body()->addWidget(m_recommendedTitle);
    m_recommendedCard->body()->addWidget(m_recommendedSubtitle);
    m_recommendedLayout = new QVBoxLayout;
    m_recommendedLayout->setSpacing(2);
    m_recommendedCard->body()->addLayout(m_recommendedLayout);
    layout->addWidget(m_recommendedCard);

    // Results card.
    m_resultsCard = new AppCard(content);
    m_resultsTitle = makeHeadingLabel(QString(), m_resultsCard);
    m_resultsCard->body()->addWidget(m_resultsTitle);
    m_resultsLayout = new QVBoxLayout;
    m_resultsLayout->setSpacing(2);
    m_resultsCard->body()->addLayout(m_resultsLayout);
    layout->addWidget(m_resultsCard);

    // Modpack browser / updates card.
    m_modpackCard = new AppCard(content);
    m_modpackTitle = makeHeadingLabel(QString(), m_modpackCard);
    m_modpackCard->body()->addWidget(m_modpackTitle);
    auto *modpackSearchRow = new QHBoxLayout;
    modpackSearchRow->setSpacing(8);
    m_modpackSearchField = new QLineEdit(m_modpackCard);
    m_modpackSearchButton = new AppButton(QString(), QStringLiteral("edit-find"),
                                          QStringLiteral("secondary"), m_modpackCard);
    m_modpackUpdatesButton = new AppButton(QString(), QStringLiteral("view-refresh"),
                                           QStringLiteral("secondary"), m_modpackCard);
    modpackSearchRow->addWidget(m_modpackSearchField, 1);
    modpackSearchRow->addWidget(m_modpackSearchButton);
    modpackSearchRow->addWidget(m_modpackUpdatesButton);
    m_modpackCard->body()->addLayout(modpackSearchRow);
    m_modpackUpdatesLayout = new QVBoxLayout;
    m_modpackUpdatesLayout->setSpacing(2);
    m_modpackCard->body()->addLayout(m_modpackUpdatesLayout);
    m_modpackResultsLayout = new QVBoxLayout;
    m_modpackResultsLayout->setSpacing(2);
    m_modpackCard->body()->addLayout(m_modpackResultsLayout);
    layout->addWidget(m_modpackCard);
    connect(m_modpackSearchButton, &QPushButton::clicked, this, [this] {
        m_app->searchModpacks(m_modpackSearchField->text());
    });
    connect(m_modpackSearchField, &QLineEdit::returnPressed, this, [this] {
        m_app->searchModpacks(m_modpackSearchField->text());
    });
    connect(m_modpackUpdatesButton, &QPushButton::clicked, this,
            [this] { m_app->checkModpackUpdates(); });

    m_empty = new EmptyState(QStringLiteral("system-search"), content);
    layout->addWidget(m_empty);
    layout->addStretch(1);

    // Loader log dialog.
    m_loaderLogDialog = new AppDialog(QString(), this);
    m_loaderLogDialog->resize(760, 560);
    m_loaderLogEdit = new QTextEdit(m_loaderLogDialog);
    m_loaderLogEdit->setReadOnly(true);
    m_loaderLogEdit->setLineWrapMode(QTextEdit::NoWrap);
    QFont mono = m_loaderLogEdit->font();
    mono.setFamily(QStringLiteral("monospace"));
    m_loaderLogEdit->setFont(mono);
    m_loaderLogDialog->addBodyWidget(m_loaderLogEdit, 1);
    m_loaderLogDialog->footer()->addStretch(1);
    m_loaderLogCopy = new AppButton(QString(), QStringLiteral("edit-copy"),
                                    QStringLiteral("secondary"), m_loaderLogDialog);
    m_loaderLogClose = new AppButton(QString(), QString(), QStringLiteral("primary"), m_loaderLogDialog);
    m_loaderLogDialog->footer()->addWidget(m_loaderLogCopy);
    m_loaderLogDialog->footer()->addWidget(m_loaderLogClose);
    connect(m_loaderLogCopy, &QPushButton::clicked, this,
            [this] { m_app->copyText(m_app->loaderInstallerLog()); });
    connect(m_loaderLogClose, &QPushButton::clicked, m_loaderLogDialog, &QDialog::close);

    // Details dialog.
    m_detailsDialog = new AppDialog(QString(), this);
    m_detailsDialog->resize(660, 680);
    auto *detailsTop = new QHBoxLayout;
    detailsTop->setSpacing(12);
    m_detailsIcon = new ProjectIcon(QStringLiteral("system-search"), QStringLiteral("faint"), 64,
                                    m_detailsDialog);
    detailsTop->addWidget(m_detailsIcon, 0, Qt::AlignTop);
    auto *detailsHeadCol = new QVBoxLayout;
    detailsHeadCol->setSpacing(2);
    m_detailsTitle = makeHeadingLabel(QString(), m_detailsDialog);
    m_detailsTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_detailsAuthor = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0);
    m_detailsStats = makeLabel(QString(), QStringLiteral("faint"), QString(), -1.0);
    detailsHeadCol->addWidget(m_detailsTitle);
    detailsHeadCol->addWidget(m_detailsAuthor);
    detailsHeadCol->addWidget(m_detailsStats);
    detailsTop->addLayout(detailsHeadCol, 1);
    m_detailsDialog->body()->addLayout(detailsTop);
    m_detailsDescription = makeLabel(QString(), QStringLiteral("text"), QString(), 0.0, true);
    m_detailsDialog->body()->addWidget(m_detailsDescription);
    m_detailsVersionRow = new QWidget(m_detailsDialog);
    auto *verLayout = new QHBoxLayout(m_detailsVersionRow);
    verLayout->setContentsMargins(0, 0, 0, 0);
    verLayout->setSpacing(8);
    m_detailsVersionLabel = makeLabel(QString(), QStringLiteral("muted"));
    m_detailsVersionBox = new QComboBox(m_detailsVersionRow);
    m_detailsVersionBox->setMinimumWidth(240);
    m_detailsInstallButton = new AppButton(QString(), QString(), QStringLiteral("primary"),
                                           m_detailsVersionRow);
    verLayout->addWidget(m_detailsVersionLabel);
    verLayout->addWidget(m_detailsVersionBox);
    verLayout->addWidget(m_detailsInstallButton);
    verLayout->addStretch(1);
    m_detailsDialog->body()->addWidget(m_detailsVersionRow);
    m_detailsCategories = new QWidget(m_detailsDialog);
    new FlowLayout(m_detailsCategories, 4, 4);
    m_detailsDialog->body()->addWidget(m_detailsCategories);
    m_detailsGallery = new QWidget(m_detailsDialog);
    new FlowLayout(m_detailsGallery, 8, 8);
    m_detailsDialog->body()->addWidget(m_detailsGallery);
    connect(m_detailsInstallButton, &QPushButton::clicked, this, [this] {
        const QString id = m_detailsVersionBox->currentData().toString();
        if (!id.isEmpty())
            m_app->planInstallVersion(id);
    });
    m_detailsBody = new QTextBrowser(m_detailsDialog);
    m_detailsBody->setOpenExternalLinks(true);
    m_detailsBody->setMinimumHeight(180);
    m_detailsDialog->body()->addWidget(m_detailsBody, 1);
    auto *detailsLinks = new QHBoxLayout;
    m_detailsIssues = new AppButton(QString(), QStringLiteral("help-browser"),
                                    QStringLiteral("secondary"), m_detailsDialog);
    m_detailsSource = new AppButton(QString(), QStringLiteral("edit-copy"),
                                    QStringLiteral("secondary"), m_detailsDialog);
    detailsLinks->addWidget(m_detailsIssues);
    detailsLinks->addWidget(m_detailsSource);
    detailsLinks->addStretch(1);
    m_detailsDialog->body()->addLayout(detailsLinks);
    connect(m_detailsIssues, &QPushButton::clicked, this, [this] {
        UiUtil::openUrl(m_app->modDetails().value(QStringLiteral("issuesUrl")).toString());
    });
    connect(m_detailsSource, &QPushButton::clicked, this, [this] {
        UiUtil::openUrl(m_app->modDetails().value(QStringLiteral("sourceUrl")).toString());
    });
    m_detailsDialog->footer()->addStretch(1);
    m_detailsClose = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_detailsDialog);
    m_detailsDialog->footer()->addWidget(m_detailsClose);
    connect(m_detailsClose, &QPushButton::clicked, m_detailsDialog, &QDialog::close);

    // Dependency confirmation dialog.
    m_dependencyDialog = new AppDialog(QString(), this);
    m_dependencyDialog->resize(480, 300);
    m_dependencyHint = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    m_dependencyDialog->body()->addWidget(m_dependencyHint);
    m_dependencyLayout = new QVBoxLayout;
    m_dependencyLayout->setSpacing(4);
    m_dependencyDialog->body()->addLayout(m_dependencyLayout);
    m_dependencyDialog->footer()->addStretch(1);
    m_dependencyCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_dependencyDialog);
    m_dependencyInstall = new AppButton(QString(), QString(), QStringLiteral("primary"), m_dependencyDialog);
    m_dependencyDialog->footer()->addWidget(m_dependencyCancel);
    m_dependencyDialog->footer()->addWidget(m_dependencyInstall);
    connect(m_dependencyCancel, &QPushButton::clicked, m_dependencyDialog, &QDialog::reject);
    connect(m_dependencyDialog, &QDialog::rejected, this, [this] { m_app->cancelInstallPlan(); });
    connect(m_dependencyInstall, &QPushButton::clicked, this, [this] {
        QStringList optionalIds;
        for (QCheckBox *check : m_planOptionalChecks) {
            if (check->isChecked())
                optionalIds.append(check->property("projectId").toString());
        }
        m_app->confirmInstallPlan(optionalIds);
        m_detailsDialog->close();
        m_dependencyDialog->close();
    });

    retranslateUi();

    connect(m_app, &AppController::activeInstanceChanged, this, [this] {
        m_app->loadRecommendedMods();
        refresh();
    });
    connect(m_app, &AppController::modResultsChanged, this, &ModsPage::refresh);
    connect(m_app, &AppController::installedModsChanged, this, &ModsPage::refresh);
    connect(m_app, &AppController::recommendedModsChanged, this, &ModsPage::refresh);
    connect(m_app, &AppController::modUpdatesChanged, this, &ModsPage::refresh);
    connect(m_app, &AppController::modNoticesChanged, this, &ModsPage::refresh);
    connect(m_app, &AppController::modpackResultsChanged, this, &ModsPage::refresh);
    connect(m_app, &AppController::modpackUpdatesChanged, this, &ModsPage::refresh);
    connect(m_app, &AppController::modStatusChanged, this, &ModsPage::refreshTransient);
    connect(m_app, &AppController::modSearchRunningChanged, this, &ModsPage::refreshTransient);
    connect(m_app, &AppController::loaderVersionsChanged, this, &ModsPage::refresh);
    connect(m_app, &AppController::loaderInstallerLogChanged, this, [this] {
        updateLoaderLog();
        if (m_loaderLogDialog->isVisible())
            m_loaderLogEdit->setText(m_app->loaderInstallerLog());
    });
    connect(m_app, &AppController::modDetailsChanged, this, [this] {
        if (!m_app->modDetails().value(QStringLiteral("id")).toString().isEmpty())
            openDetailsDialog();
    });
    connect(m_app, &AppController::modInstallVersionsChanged, this, &ModsPage::refreshDetails);
    connect(m_app, &AppController::installPlanChanged, this, [this] {
        refreshPlan();
        if (!m_app->installPlan().isEmpty())
            m_dependencyDialog->show();
        else
            m_dependencyDialog->close();
    });
    connect(m_app, &AppController::uiLanguageChanged, this, &ModsPage::retranslateUi);
    connect(m_app->mods(), &ModManager::busyChanged, this, &ModsPage::refreshTransient);
    connect(m_app->mods(), &ModManager::progressChanged, this, &ModsPage::refreshTransient);
    connect(m_app->mods(), &ModManager::statusChanged, this, &ModsPage::refreshTransient);
    connect(m_app->loaders(), &LoaderManager::busyChanged, this, &ModsPage::refreshTransient);
    connect(m_app->loaders(), &LoaderManager::progressChanged, this, &ModsPage::refreshTransient);
    connect(m_app->loaders(), &LoaderManager::statusChanged, this, &ModsPage::refreshTransient);
    connect(m_app->loaders(), &LoaderManager::typeChanged, this, &ModsPage::refresh);
    connect(m_app->instances(), &InstanceManager::countChanged, this, &ModsPage::refresh);
    connect(m_app->instances(), &QAbstractItemModel::modelReset, this, &ModsPage::refresh);

    m_app->loadRecommendedMods();
    refresh();
}

void ModsPage::retranslateUi()
{
    m_header->setHeader(tr("Mods"),
                        tr("Install mods from Modrinth. A Fabric or Quilt loader is required for the selected instance."));
    m_noInstanceBanner->setMessage(
        m_app->activeInstanceId().isEmpty()
            ? tr("Select an instance on the Instances page to manage its mods.")
            : QString(),
        tr("Open instances"), QStringLiteral("warning"));
    updateLoaderLog();
    m_loaderHint->setText(
        !m_app->activeInstance().value(QStringLiteral("loaderType")).toString().isEmpty()
            ? tr("Removing the loader keeps the installed mods. They cannot be loaded without their loader, so remove them as well.")
            : QString());
    m_loaderHint->setVisible(!m_loaderHint->text().isEmpty());
    m_searchField->setPlaceholderText(tr("Search Modrinth for mods…"));
    m_searchButton->setText(tr("Search"));
    m_recommendedTitle->setText(tr("Recommended mods"));
    m_recommendedSubtitle->setText(
        tr("The most downloaded mods that fit this instance, straight from Modrinth."));
    m_resultsTitle->setText(tr("Search results"));
    m_installedTitle->setText(tr("Installed mods"));
    m_openModsFolderButton->setText(tr("Open folder"));
    m_importModButton->setText(tr("Install from file"));
    m_installedSearchField->setPlaceholderText(
        tr("Filter by name, file, description or tag…"));
    const QString stateFilter = m_installedStateBox->currentData().toString();
    m_installedStateBox->blockSignals(true);
    m_installedStateBox->clear();
    m_installedStateBox->addItem(tr("All mods"), QStringLiteral("all"));
    m_installedStateBox->addItem(tr("Enabled"), QStringLiteral("enabled"));
    m_installedStateBox->addItem(tr("Disabled"), QStringLiteral("disabled"));
    m_installedStateBox->setCurrentIndex(qMax(0, m_installedStateBox->findData(stateFilter)));
    m_installedStateBox->blockSignals(false);
    const QString sortOrder = m_installedSortBox->currentData().toString();
    m_installedSortBox->blockSignals(true);
    m_installedSortBox->clear();
    m_installedSortBox->addItem(tr("Name (A–Z)"), QStringLiteral("name"));
    m_installedSortBox->addItem(tr("Recently added"), QStringLiteral("recent"));
    m_installedSortBox->setCurrentIndex(qMax(0, m_installedSortBox->findData(sortOrder)));
    m_installedSortBox->blockSignals(false);
    m_checkUpdatesButton->setText(tr("Check for updates"));
    m_updateAllButton->setText(tr("Update all"));
    m_enableAllButton->setText(tr("Enable all"));
    m_disableAllButton->setText(tr("Disable all"));
    m_batchEnableButton->setText(tr("Enable selected"));
    m_batchDisableButton->setText(tr("Disable selected"));
    m_batchRemoveButton->setText(tr("Remove selected"));
    m_selectAllButton->setText(tr("Select all"));
    m_treeTitle->setText(tr("Dependency tree"));
    m_treeSubtitle->setText(tr("Dependencies declared by the installed mods."));
    m_modpackTitle->setText(tr("Modpacks"));
    m_modpackSearchField->setPlaceholderText(tr("Search Modrinth for modpacks…"));
    m_modpackSearchButton->setText(tr("Search"));
    m_modpackUpdatesButton->setText(tr("Check modpack updates"));
    m_loaderVersionLabel->setText(QString());
    m_installLoaderButton->setText(tr("Install loader"));
    m_loaderLogDialog->setTitle(tr("Log of the mod loader installer"));
    m_loaderLogCopy->setText(tr("Copy"));
    m_loaderLogClose->setText(tr("Close"));
    m_detailsDialog->setTitle(tr("Mod details"));
    m_detailsVersionLabel->setText(tr("Version"));
    m_detailsInstallButton->setText(tr("Install"));
    m_detailsIssues->setText(tr("Issues"));
    m_detailsSource->setText(tr("Source"));
    m_detailsClose->setText(tr("Close"));
    m_dependencyDialog->setTitle(tr("Install this mod"));
    m_dependencyHint->setText(tr("The download contains the following mods:"));
    m_dependencyCancel->setText(tr("Cancel"));
    m_dependencyInstall->setText(tr("Install"));
    m_empty->setContent(QStringLiteral("system-search"), tr("No mods yet"),
                        tr("Search Modrinth and install a mod to get started."));
    // Update picker button labels.
    const QList<AppButton *> pickerButtons = m_loaderPickerRow->findChildren<AppButton *>();
    for (AppButton *button : pickerButtons) {
        const QString type = button->property("loaderType").toString();
        if (type == QLatin1String("fabric"))
            button->setText(tr("Fabric"));
        else if (type == QLatin1String("quilt"))
            button->setText(tr("Quilt"));
        else if (type == QLatin1String("forge"))
            button->setText(tr("Forge"));
        else if (type == QLatin1String("neoforge"))
            button->setText(tr("NeoForge"));
    }
    if (auto *change = m_changeRow->findChild<AppButton *>(QStringLiteral("changeLoaderButton")))
        change->setText(tr("Change loader"));
    if (auto *remove = m_changeRow->findChild<AppButton *>(QStringLiteral("removeLoaderButton")))
        remove->setText(tr("Remove loader"));
    refreshPlan();
    refreshDetails();
    refresh();
}

void ModsPage::openDialog(const QString &name)
{
    if (name == QLatin1String("loaderlog"))
        openLoaderLog();
    else if (name == QLatin1String("moddetails"))
        openDetailsDialog();
}

void ModsPage::openLoaderLog()
{
    m_loaderLogEdit->setText(m_app->loaderInstallerLog());
    m_loaderLogDialog->show();
}

void ModsPage::openDetailsDialog()
{
    refreshDetails();
    m_detailsDialog->show();
}

void ModsPage::selectLoader(const QString &type)
{
    m_loaderType = type;
    m_loaderPickerOpen = false;
    m_loaderVersionBox->clear();
    m_app->loadLoaderVersions(type);
    refresh();
}

void ModsPage::updateLoaderLog()
{
    const bool available = m_app->loaderInstallerLogAvailable();
    m_loaderLogRow->setVisible(available);
    m_loaderLogHint->setText(
        available ? tr("The log of the mod loader installer explains what went wrong.") : QString());
    m_loaderLogButton->setText(tr("Show log"));
}

void ModsPage::refreshTransient()
{
    auto *app = m_app;
    const bool hasInstance = !app->activeInstanceId().isEmpty();
    auto *mods = app->mods();
    m_errorBanner->setMessage(app->modError(), QString(), QStringLiteral("critical"));
    m_statusBanner->setMessage(
        !app->modStatus().isEmpty() && app->modError().isEmpty() ? app->modStatus() : QString(),
        QString(), QStringLiteral("info"));
    QStringList noticeLines;
    bool hasMissing = false;
    for (const QVariant &value : app->modNotices()) {
        const QVariantMap notice = value.toMap();
        noticeLines.append(notice.value(QStringLiteral("message")).toString());
        if (notice.value(QStringLiteral("kind")).toString() == QLatin1String("missing"))
            hasMissing = true;
    }
    m_noticesBanner->setMessage(noticeLines.join(QLatin1Char('\n')),
                                hasMissing ? tr("Install missing") : QString(),
                                QStringLiteral("warning"));
    m_noticesBanner->setVisible(!noticeLines.isEmpty() && hasInstance);
    m_download->setProgress(mods->isBusy(), tr("Installing mods"),
                            !mods->progressText().isEmpty() ? mods->progressText() : mods->status(),
                            mods->progress(), tr("Cancel"), mods->isPaused(),
                            mods->bytesPerSecond(), mods->etaSeconds(), true);
    m_searchButton->setEnabled(!app->modSearchRunning());
    m_modpackSearchButton->setEnabled(!app->modpackSearchRunning());
    m_updateAllButton->setVisible(!app->modUpdates().isEmpty());
    m_updateAllButton->setEnabled(!mods->isBusy());
    const bool hasMods = !app->installedMods().isEmpty();
    m_enableAllButton->setEnabled(hasInstance && hasMods && !mods->isBusy());
    m_disableAllButton->setEnabled(hasInstance && hasMods && !mods->isBusy());
    m_checkUpdatesButton->setEnabled(hasInstance && hasMods && !mods->isBusy());
    m_importModButton->setEnabled(hasInstance && !mods->isBusy());
    m_openModsFolderButton->setEnabled(hasInstance);
    const bool busy = app->loaders()->isBusy();
    for (AppButton *button : m_loaderPickerRow->findChildren<AppButton *>())
        button->setEnabled(!busy);
    m_loaderBusyLabel->setVisible(hasInstance && busy);
    m_loaderBusyLabel->setText(hasInstance && busy ? tr("Working…") : QString());
    m_installLoaderButton->setEnabled(m_loaderVersionBox->currentIndex() >= 0 && !busy);
    updateLoaderLog();
}

void ModsPage::refresh()
{
    auto *app = m_app;
    const QVariantMap active = app->activeInstance();
    const bool hasInstance = !app->activeInstanceId().isEmpty();
    const QString loaderType = active.value(QStringLiteral("loaderType")).toString();

    m_noInstanceBanner->setMessage(
        hasInstance ? QString() : tr("Select an instance on the Instances page to manage its mods."),
        hasInstance ? QString() : tr("Open instances"), QStringLiteral("warning"));
    m_loaderHint->setText(
        loaderType.isEmpty()
            ? QString()
            : tr("Removing the loader keeps the installed mods. They cannot be loaded without their loader, so remove them as well."));
    m_loaderHint->setVisible(!m_loaderHint->text().isEmpty());

    m_instanceCard->setVisible(hasInstance);
    if (hasInstance) {
        const QString name = active.value(QStringLiteral("name")).toString();
        m_instanceTitle->setText(name.isEmpty() ? tr("No instance") : name);
        const QString versionId = active.value(QStringLiteral("versionId")).toString();
        m_instanceSubtitle->setText(tr("Minecraft %1").arg(versionId.isEmpty() ? QStringLiteral("?")
                                                                               : versionId));
        if (!loaderType.isEmpty()) {
            m_loaderPill->setPill(QStringLiteral("%1 %2")
                                      .arg(loaderType,
                                           active.value(QStringLiteral("loaderVersion")).toString()),
                                  QStringLiteral("positive"), QStringLiteral("dialog-ok-apply"));
        } else {
            m_loaderPill->setPill(tr("No loader"), QStringLiteral("warning"),
                                  QStringLiteral("dialog-warning"));
        }
        const bool pickerVisible = loaderType.isEmpty() || m_loaderPickerOpen;
        m_loaderPickerRow->setVisible(pickerVisible);
        m_changeRow->setVisible(!loaderType.isEmpty() && !m_loaderPickerOpen);
        rebuildLoaderVersions();
        m_loaderVersionRow->setVisible(!app->loaderVersions().isEmpty());
        m_loaderVersionLabel->setText(tr("%1 version").arg(m_loaderType));
    } else {
        m_loaderPickerRow->hide();
        m_changeRow->hide();
        m_loaderVersionRow->hide();
    }

    m_searchCard->setVisible(hasInstance && !loaderType.isEmpty());
    const QVariantList recommended = app->recommendedMods();
    m_recommendedCard->setVisible(hasInstance && !loaderType.isEmpty() && !recommended.isEmpty());
    rebuildRecommended();
    const QVariantList results = app->modResults();
    m_resultsCard->setVisible(hasInstance && !loaderType.isEmpty() && !results.isEmpty());
    rebuildResults();
    const QVariantList installed = app->installedMods();
    m_installedCard->setVisible(hasInstance);
    rebuildInstalled();
    const bool showEmpty = hasInstance && !loaderType.isEmpty() && results.isEmpty()
                           && installed.isEmpty() && !app->modSearchRunning()
                           && !m_searchField->text().trimmed().isEmpty();
    m_empty->setVisible(showEmpty);
    if (showEmpty) {
        m_empty->setContent(QStringLiteral("system-search"), tr("No search results"),
                            tr("Try a different search or install a mod from a file."));
    }
    rebuildDependencyTree();
    rebuildModpackSection();
    refreshTransient();
}

void ModsPage::rebuildModpackSection()
{
    UiUtil::clearLayout(m_modpackUpdatesLayout);
    UiUtil::clearLayout(m_modpackResultsLayout);
    for (const QVariant &value : m_app->modpackUpdates()) {
        const QVariantMap data = value.toMap();
        auto *row = new ListRow(false, m_modpackCard);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        col->addWidget(makeLabel(data.value(QStringLiteral("instanceName")).toString(),
                                 QStringLiteral("text"), QStringLiteral("demi")));
        col->addWidget(makeLabel(tr("%1 → %2")
                                     .arg(data.value(QStringLiteral("from")).toString(),
                                          data.value(QStringLiteral("to")).toString()),
                                 QStringLiteral("muted"), QString(), -1.0));
        row->row()->addLayout(col, 1);
        auto *update = new AppButton(tr("Update"), QString(), QStringLiteral("primary"), row);
        const QString instanceId = data.value(QStringLiteral("instanceId")).toString();
        connect(update, &QPushButton::clicked, this,
                [this, instanceId] { m_app->updateModpack(instanceId); });
        row->row()->addWidget(update);
        m_modpackUpdatesLayout->addWidget(row);
    }
    for (const QVariant &value : m_app->modpackResults()) {
        const QVariantMap data = value.toMap();
        auto *row = new ListRow(false, m_modpackCard);
        auto *icon = new ProjectIcon(QStringLiteral("package-x-generic"), QStringLiteral("faint"),
                                     36, row);
        icon->setIconUrl(data.value(QStringLiteral("iconUrl")).toString());
        row->row()->addWidget(icon);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        col->addWidget(makeLabel(data.value(QStringLiteral("title")).toString(),
                                 QStringLiteral("text"), QStringLiteral("demi")));
        auto *desc = new ElidedLabel(data.value(QStringLiteral("description")).toString(),
                                     Qt::ElideRight, row);
        desc->setTone(QStringLiteral("muted"));
        col->addWidget(desc);
        row->row()->addLayout(col, 1);
        auto *install = new AppButton(tr("Install"), QString(), QStringLiteral("secondary"), row);
        const QString id = data.value(QStringLiteral("id")).toString();
        connect(install, &QPushButton::clicked, this,
                [this, id] { m_app->installModpackProject(id); });
        row->row()->addWidget(install);
        m_modpackResultsLayout->addWidget(row);
    }
}

void ModsPage::rebuildLoaderVersions()
{
    const QVariantList versions = m_app->loaderVersions();
    const QString current = m_loaderVersionBox->currentData().toString();
    m_loaderVersionBox->blockSignals(true);
    m_loaderVersionBox->clear();
    for (const QVariant &value : versions) {
        const QVariantMap entry = value.toMap();
        const QString version = entry.value(QStringLiteral("version")).toString();
        m_loaderVersionBox->addItem(version, version);
    }
    const int index = m_loaderVersionBox->findData(current);
    if (index >= 0)
        m_loaderVersionBox->setCurrentIndex(index);
    m_loaderVersionBox->blockSignals(false);
    m_installLoaderButton->setEnabled(m_loaderVersionBox->currentIndex() >= 0
                                      && !m_app->loaders()->isBusy());
}

void ModsPage::refreshDetails()
{
    const QVariantMap details = m_app->modDetails();
    m_detailsTitle->setText(details.value(QStringLiteral("title")).toString());
    m_detailsIcon->setIconUrl(details.value(QStringLiteral("iconUrl")).toString());
    m_detailsAuthor->setText(tr("by %1").arg(details.value(QStringLiteral("author")).toString()));
    m_detailsStats->setText(
        tr("%1 downloads · %2 followers")
            .arg(UiUtil::compactCount(details.value(QStringLiteral("downloads")).toLongLong()),
                 UiUtil::compactCount(details.value(QStringLiteral("follows")).toLongLong())));
    m_detailsDescription->setText(details.value(QStringLiteral("description")).toString());
    const QVariantList versions = m_app->modInstallVersions();
    m_detailsVersionRow->setVisible(!versions.isEmpty());
    const QString current = m_detailsVersionBox->currentData().toString();
    m_detailsVersionBox->blockSignals(true);
    m_detailsVersionBox->clear();
    for (const QVariant &value : versions) {
        const QVariantMap entry = value.toMap();
        m_detailsVersionBox->addItem(entry.value(QStringLiteral("versionNumber")).toString(),
                                     entry.value(QStringLiteral("id")).toString());
    }
    const int index = m_detailsVersionBox->findData(current);
    m_detailsVersionBox->setCurrentIndex(index >= 0 ? index : 0);
    m_detailsVersionBox->blockSignals(false);
    m_detailsInstallButton->setEnabled(m_detailsVersionBox->currentIndex() >= 0);
    m_detailsInstallButton->setText(tr("Install"));
    m_detailsVersionLabel->setText(tr("Version"));

    UiUtil::clearLayout(m_detailsCategories->layout());
    const QStringList categories = details.value(QStringLiteral("categories")).toStringList();
    for (const QString &category : categories) {
        auto *chip = makeLabel(category, QStringLiteral("muted"), QString(), -1.0, false,
                               m_detailsCategories);
        chip->setStyleSheet(
            QStringLiteral("QLabel { background: %1; border-radius: 3px; padding: 1px 5px; }")
                .arg(UiUtil::roleColorName(QStringLiteral("surfaceAlt"))));
        m_detailsCategories->layout()->addWidget(chip);
    }
    m_detailsCategories->setVisible(!categories.isEmpty());

    UiUtil::clearLayout(m_detailsGallery->layout());
    const QStringList gallery = details.value(QStringLiteral("gallery")).toStringList();
    int galleryCount = 0;
    for (const QString &url : gallery) {
        if (galleryCount >= 6)
            break;
        auto *image = new RemoteImage(132, 88, m_detailsGallery);
        image->setImageUrl(url);
        m_detailsGallery->layout()->addWidget(image);
        ++galleryCount;
    }
    m_detailsGallery->setVisible(galleryCount > 0);

    const QString html = details.value(QStringLiteral("bodyHtml")).toString();
    const QString body = details.value(QStringLiteral("body")).toString();
    m_detailsBody->setVisible(!html.isEmpty() || !body.isEmpty());
    if (!html.isEmpty()) {
        m_detailsBody->setHtml(html);
    } else if (!body.isEmpty()) {
        m_detailsBody->setHtml(body.toHtmlEscaped().replace(QLatin1Char('\n'),
                                                            QStringLiteral("<br>")));
    } else {
        m_detailsBody->clear();
    }
    const QString issues = details.value(QStringLiteral("issuesUrl")).toString();
    const QString source = details.value(QStringLiteral("sourceUrl")).toString();
    m_detailsIssues->setVisible(!issues.isEmpty());
    m_detailsSource->setVisible(!source.isEmpty());
}

void ModsPage::refreshPlan()
{
    UiUtil::clearLayout(m_dependencyLayout);
    m_planOptionalChecks.clear();
    for (const QVariant &value : m_app->installPlan()) {
        const QVariantMap row = value.toMap();
        const bool self = row.value(QStringLiteral("kind")).toString() == QLatin1String("self");
        const bool optional = !self
            && row.value(QStringLiteral("type")).toString() == QLatin1String("optional");
        QString title;
        if (self)
            title = m_app->modDetails().value(QStringLiteral("title")).toString();
        else
            title = row.value(QStringLiteral("title")).toString();
        if (title.isEmpty() && !self)
            title = tr("(unnamed dependency)");
        QString version;
        if (self) {
            version = row.value(QStringLiteral("versionNumber")).toString();
        } else if (optional) {
            version = tr("optional");
        } else if (row.value(QStringLiteral("versionNumber")).toString().isEmpty()) {
            version = tr("newest compatible version");
        } else {
            version = row.value(QStringLiteral("versionNumber")).toString();
        }
        auto *line = new QHBoxLayout;
        QCheckBox *optionalCheck = nullptr;
        if (optional) {
            optionalCheck = new QCheckBox(m_dependencyDialog);
            optionalCheck->setChecked(true);
            optionalCheck->setProperty("projectId", row.value(QStringLiteral("projectId")).toString());
            m_planOptionalChecks.append(optionalCheck);
            line->addWidget(optionalCheck);
        }
        auto *titleLabel = makeLabel(title, QStringLiteral("text"),
                                     self ? QStringLiteral("demi") : QString());
        titleLabel->setMinimumWidth(200);
        auto *versionLabel = makeLabel(version, QStringLiteral("muted"), QString(), -1.0);
        line->addWidget(titleLabel, 1);
        line->addWidget(versionLabel, 1);
        m_dependencyLayout->addLayout(line);
    }
}

void ModsPage::rebuildDependencyTree()
{
    UiUtil::clearLayout(m_treeLayout);
    const QVariantList tree = m_app->modDependencyTree();
    m_treeCard->setVisible(!m_app->activeInstanceId().isEmpty() && !tree.isEmpty());
    for (const QVariant &value : tree) {
        const QVariantMap row = value.toMap();
        const int depth = row.value(QStringLiteral("depth")).toInt();
        const QString relation = row.value(QStringLiteral("relation")).toString();
        const bool missing = row.value(QStringLiteral("missing")).toBool();
        auto *line = new QHBoxLayout;
        line->setSpacing(6);
        if (depth > 0)
            line->addSpacing(depth * 18);
        if (depth > 0)
            line->addWidget(makeLabel(QStringLiteral("↳"), QStringLiteral("faint")));
        QString name = row.value(QStringLiteral("title")).toString();
        if (name.isEmpty())
            name = row.value(QStringLiteral("fileName")).toString();
        auto *nameLabel = makeLabel(name, missing ? QStringLiteral("critical") : QStringLiteral("text"),
                                    depth == 0 ? QStringLiteral("demi") : QString());
        line->addWidget(nameLabel, 1);
        QString relationText;
        if (relation == QLatin1String("optional"))
            relationText = tr("optional");
        else if (relation == QLatin1String("incompatible"))
            relationText = tr("incompatible");
        else if (missing)
            relationText = tr("missing");
        if (!relationText.isEmpty()) {
            auto *pill = new StatusPill(relationText,
                                        relation == QLatin1String("incompatible") || missing
                                            ? QStringLiteral("warning") : QStringLiteral("muted"),
                                        QString(), m_treeCard);
            line->addWidget(pill);
        }
        if (missing && !row.value(QStringLiteral("projectId")).toString().isEmpty()) {
            auto *install = new AppButton(tr("Install"), QString(), QStringLiteral("secondary"),
                                          m_treeCard);
            connect(install, &QPushButton::clicked, this,
                    [this] { m_app->installMissingDependencies(); });
            line->addWidget(install);
        }
        m_treeLayout->addLayout(line);
    }
}

void ModsPage::updateBatchButtons()
{
    const int selected = m_selectedModFiles.size();
    m_selectionLabel->setText(tr("%1 selected").arg(selected));
    m_batchEnableButton->setEnabled(selected > 0 && !m_app->mods()->isBusy());
    m_batchDisableButton->setEnabled(selected > 0 && !m_app->mods()->isBusy());
    m_batchRemoveButton->setEnabled(selected > 0 && !m_app->mods()->isBusy());
    m_selectAllButton->setEnabled(!m_app->installedMods().isEmpty() && !m_app->mods()->isBusy());
}
void ModsPage::rebuildRecommended()
{
    UiUtil::clearLayout(m_recommendedLayout);
    int index = 0;
    for (const QVariant &value : m_app->recommendedMods()) {
        const QVariantMap data = value.toMap();
        auto *row = new ListRow(index % 2 == 1, m_recommendedCard);
        auto *icon = new ProjectIcon(QStringLiteral("text-x-generic"), QStringLiteral("faint"), 36, row);
        icon->setIconUrl(data.value(QStringLiteral("iconUrl")).toString());
        row->row()->addWidget(icon);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        auto *title = makeLabel(data.value(QStringLiteral("title")).toString(),
                                QStringLiteral("text"), QStringLiteral("demi"));
        title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        auto *by = makeLabel(tr("by %1 · %2 downloads")
                                 .arg(data.value(QStringLiteral("author")).toString(),
                                      UiUtil::compactCount(data.value(QStringLiteral("downloads")).toLongLong())),
                             QStringLiteral("faint"), QString(), -1.0);
        col->addWidget(title);
        col->addWidget(by);
        row->row()->addLayout(col, 1);
        auto *install = new AppButton(tr("Install"), QString(), QStringLiteral("secondary"), row);
        const QString id = data.value(QStringLiteral("id")).toString();
        connect(install, &QPushButton::clicked, this, [this, id] { m_app->installMod(id); });
        row->row()->addWidget(install);
        m_recommendedLayout->addWidget(row);
        ++index;
    }
}

void ModsPage::rebuildResults()
{
    UiUtil::clearLayout(m_resultsLayout);
    int index = 0;
    for (const QVariant &value : m_app->modResults()) {
        const QVariantMap data = value.toMap();
        auto *row = new ListRow(index % 2 == 1, m_resultsCard);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        auto *top = new QHBoxLayout;
        top->setSpacing(8);
        auto *title = makeLabel(data.value(QStringLiteral("title")).toString(),
                                QStringLiteral("text"), QStringLiteral("demi"));
        title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        top->addWidget(title, 1);
        auto *detailsButton = new AppButton(tr("Details"), QStringLiteral("document-view"),
                                            QStringLiteral("quiet"), row);
        auto *install = new AppButton(tr("Install"), QString(), QStringLiteral("secondary"), row);
        const QString id = data.value(QStringLiteral("id")).toString();
        connect(detailsButton, &QPushButton::clicked, this,
                [this, id] { m_app->showModDetails(id); });
        connect(install, &QPushButton::clicked, this, [this, id] { m_app->installMod(id); });
        top->addWidget(detailsButton);
        top->addWidget(install);
        col->addLayout(top);
        const QStringList categories = data.value(QStringLiteral("categories")).toStringList();
        if (!categories.isEmpty()) {
            auto *chips = new QWidget(row);
            new FlowLayout(chips, 4, 4);
            int shown = 0;
            for (const QString &category : categories) {
                if (shown >= 8)
                    break;
                auto *chip = makeLabel(category, QStringLiteral("muted"), QString(), -1.0, false, chips);
                chip->setStyleSheet(
                    QStringLiteral("QLabel { background: %1; border-radius: 3px; padding: 1px 5px; }")
                        .arg(UiUtil::roleColorName(QStringLiteral("surfaceAlt"))));
                chips->layout()->addWidget(chip);
                ++shown;
            }
            if (shown > 0)
                col->addWidget(chips);
        }
        auto *desc = makeLabel(data.value(QStringLiteral("description")).toString(),
                               QStringLiteral("muted"), QString(), -1.0, true);
        desc->setMaximumHeight(42);
        col->addWidget(desc);
        col->addWidget(makeLabel(tr("by %1 · %2 downloads")
                                     .arg(data.value(QStringLiteral("author")).toString(),
                                          UiUtil::compactCount(data.value(QStringLiteral("downloads")).toLongLong())),
                                 QStringLiteral("faint"), QString(), -1.0));
        row->row()->addLayout(col, 1);
        m_resultsLayout->addWidget(row);
        ++index;
    }
}

void ModsPage::rebuildInstalled()
{
    UiUtil::clearLayout(m_installedLayout);
    const QVariantList installed = m_app->installedMods();
    // Drop selected files that no longer exist.
    {
        QSet<QString> existing;
        for (const QVariant &value : installed) {
            const QString file = value.toMap().value(QStringLiteral("fileName")).toString();
            if (!file.isEmpty())
                existing.insert(file);
        }
        for (auto it = m_selectedModFiles.begin(); it != m_selectedModFiles.end();) {
            if (existing.contains(*it))
                ++it;
            else
                it = m_selectedModFiles.erase(it);
        }
    }
    int enabledCount = 0;
    for (const QVariant &value : installed) {
        if (value.toMap().value(QStringLiteral("enabled")).toBool())
            ++enabledCount;
    }

    QList<QVariantMap> visibleMods;
    const QString query = m_installedSearchField->text().trimmed();
    const QString stateFilter = m_installedStateBox->currentData().toString();
    for (const QVariant &value : installed) {
        const QVariantMap data = value.toMap();
        const bool enabled = data.value(QStringLiteral("enabled")).toBool();
        if (stateFilter == QLatin1String("enabled") && !enabled)
            continue;
        if (stateFilter == QLatin1String("disabled") && enabled)
            continue;

        const QStringList categories = data.value(QStringLiteral("categories")).toStringList();
        const QStringList searchable {
            data.value(QStringLiteral("title")).toString(),
            data.value(QStringLiteral("fileName")).toString(),
            data.value(QStringLiteral("description")).toString(),
            data.value(QStringLiteral("author")).toString(),
        };
        bool matches = query.isEmpty();
        for (const QString &text : searchable)
            matches = matches || text.contains(query, Qt::CaseInsensitive);
        for (const QString &category : categories)
            matches = matches || category.contains(query, Qt::CaseInsensitive);
        if (matches)
            visibleMods.append(data);
    }

    const QString sortOrder = m_installedSortBox->currentData().toString();
    std::stable_sort(visibleMods.begin(), visibleMods.end(),
                     [sortOrder](const QVariantMap &left, const QVariantMap &right) {
        if (sortOrder == QLatin1String("recent")) {
            const qint64 leftDate = left.value(QStringLiteral("installedAt")).toLongLong();
            const qint64 rightDate = right.value(QStringLiteral("installedAt")).toLongLong();
            if (leftDate != rightDate)
                return leftDate > rightDate;
        }
        QString leftName = left.value(QStringLiteral("title")).toString();
        QString rightName = right.value(QStringLiteral("title")).toString();
        if (leftName.isEmpty())
            leftName = left.value(QStringLiteral("fileName")).toString();
        if (rightName.isEmpty())
            rightName = right.value(QStringLiteral("fileName")).toString();
        return QString::localeAwareCompare(leftName.toCaseFolded(),
                                           rightName.toCaseFolded()) < 0;
    });

    if (visibleMods.size() == installed.size()) {
        m_installedCountLabel->setText(
            tr("%1 mods · %2 enabled · %3 disabled")
                .arg(installed.size()).arg(enabledCount).arg(installed.size() - enabledCount));
    } else {
        m_installedCountLabel->setText(
            tr("%1 shown of %2 · %3 enabled")
                .arg(visibleMods.size()).arg(installed.size()).arg(enabledCount));
    }

    for (const QVariant &value : m_app->modUpdates()) {
        const QVariantMap data = value.toMap();
        auto *row = new QFrame(m_installedCard);
        row->setObjectName(QStringLiteral("updateRow"));
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(12, 8, 12, 8);
        rowLayout->setSpacing(8);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        col->addWidget(makeLabel(data.value(QStringLiteral("title")).toString(),
                                 QStringLiteral("text"), QStringLiteral("demi")));
        col->addWidget(makeLabel(tr("%1 → %2")
                                     .arg(data.value(QStringLiteral("from")).toString(),
                                          data.value(QStringLiteral("to")).toString()),
                                 QStringLiteral("muted"), QString(), -1.0));
        rowLayout->addLayout(col, 1);
        auto *update = new AppButton(tr("Update"), QString(), QStringLiteral("secondary"), row);
        const QString projectId = data.value(QStringLiteral("projectId")).toString();
        connect(update, &QPushButton::clicked, this,
                [this, projectId] { m_app->updateMod(projectId); });
        rowLayout->addWidget(update);
        m_installedLayout->addWidget(row);
    }

    if (visibleMods.isEmpty()) {
        const QString emptyText = installed.isEmpty()
            ? tr("No mods installed. Install a file or search Modrinth below.")
            : tr("No installed mods match these filters.");
        m_installedLayout->addWidget(
            makeLabel(emptyText, QStringLiteral("muted"), QString(), -1.0, true));
    }

    int index = 0;
    for (const QVariantMap &data : visibleMods) {
        auto *row = new ListRow(index % 2 == 1, m_installedCard);
        const QString fileName = data.value(QStringLiteral("fileName")).toString();
        auto *check = new QCheckBox(row);
        check->setChecked(m_selectedModFiles.contains(fileName));
        connect(check, &QCheckBox::toggled, this, [this, fileName](bool checked) {
            if (fileName.isEmpty())
                return;
            if (checked)
                m_selectedModFiles.insert(fileName);
            else
                m_selectedModFiles.remove(fileName);
            updateBatchButtons();
        });
        row->row()->addWidget(check);
        auto *icon = new ProjectIcon(QStringLiteral("text-x-generic"), QStringLiteral("faint"), 36, row);
        icon->setIconUrl(data.value(QStringLiteral("iconUrl")).toString());
        row->row()->addWidget(icon);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        auto *title = makeLabel(data.value(QStringLiteral("title")).toString(),
                                QStringLiteral("text"), QStringLiteral("demi"));
        title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        col->addWidget(title);
        const QString version = data.value(QStringLiteral("versionNumber")).toString();
        col->addWidget(makeLabel(version.isEmpty() ? tr("Local file") : version,
                                 QStringLiteral("muted"), QString(), -1.0));

        const QStringList categories = data.value(QStringLiteral("categories")).toStringList();
        if (!categories.isEmpty()) {
            auto *chips = new QWidget(row);
            new FlowLayout(chips, 4, 4);
            for (int i = 0; i < qMin(categories.size(), 6); ++i) {
                auto *chip = makeLabel(categories.at(i), QStringLiteral("muted"),
                                       QString(), -1.0, false, chips);
                chip->setStyleSheet(
                    QStringLiteral("QLabel { background: %1; border-radius: 3px; padding: 1px 5px; }")
                        .arg(UiUtil::roleColorName(QStringLiteral("surfaceAlt"))));
                chips->layout()->addWidget(chip);
            }
            col->addWidget(chips);
        }

        QString description = data.value(QStringLiteral("description")).toString();
        if (!fileName.isEmpty()) {
            if (!description.isEmpty())
                description.prepend(QStringLiteral(" · "));
            description.prepend(fileName);
        }
        auto *desc = new ElidedLabel(description, Qt::ElideMiddle, row);
        desc->setTone(QStringLiteral("faint"));
        col->addWidget(desc);
        row->row()->addLayout(col, 1);
        const bool enabled = data.value(QStringLiteral("enabled")).toBool();
        auto *toggle = new AppButton(enabled ? tr("Disable") : tr("Enable"), QString(),
                                     QStringLiteral("secondary"), row);
        connect(toggle, &QPushButton::clicked, this,
                [this, fileName, enabled] { m_app->setModEnabled(fileName, !enabled); });
        row->row()->addWidget(toggle);
        auto *remove = new AppButton(tr("Remove"), QString(), QStringLiteral("destructive"), row);
        connect(remove, &QPushButton::clicked, this, [this, fileName] { m_app->removeMod(fileName); });
        row->row()->addWidget(remove);
        m_installedLayout->addWidget(row);
        ++index;
    }
    updateBatchButtons();
}
