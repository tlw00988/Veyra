#include "ui/pages/ModsPage.h"

#include "core/InstanceManager.h"
#include "core/mods/LoaderManager.h"
#include "core/mods/ModManager.h"
#include "ui/AppController.h"
#include "ui/Widgets.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QTextBrowser>
#include <QTextEdit>
#include <QVBoxLayout>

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

    m_download = new DownloadProgress(content);
    layout->addWidget(m_download);
    connect(m_download, &DownloadProgress::cancelClicked, this,
            [this] { m_app->cancelModInstall(); });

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

    // Installed card.
    m_installedCard = new AppCard(content);
    auto *installedHeader = new QHBoxLayout;
    installedHeader->setSpacing(8);
    m_installedTitle = makeHeadingLabel(QString(), m_installedCard);
    m_checkUpdatesButton = new AppButton(QString(), QStringLiteral("view-refresh"),
                                         QStringLiteral("secondary"), m_installedCard);
    m_updateAllButton = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_installedCard);
    m_enableAllButton = new AppButton(QString(), QString(), QStringLiteral("quiet"), m_installedCard);
    m_disableAllButton = new AppButton(QString(), QString(), QStringLiteral("quiet"), m_installedCard);
    installedHeader->addWidget(m_installedTitle, 1);
    installedHeader->addWidget(m_enableAllButton);
    installedHeader->addWidget(m_disableAllButton);
    installedHeader->addWidget(m_checkUpdatesButton);
    installedHeader->addWidget(m_updateAllButton);
    m_installedCard->body()->addLayout(installedHeader);
    m_installedLayout = new QVBoxLayout;
    m_installedLayout->setSpacing(2);
    m_installedCard->body()->addLayout(m_installedLayout);
    layout->addWidget(m_installedCard);
    connect(m_checkUpdatesButton, &QPushButton::clicked, this, [this] { m_app->checkModUpdates(); });
    connect(m_updateAllButton, &QPushButton::clicked, this, [this] { m_app->updateAllMods(); });
    connect(m_enableAllButton, &QPushButton::clicked, this, [this] { m_app->setAllModsEnabled(true); });
    connect(m_disableAllButton, &QPushButton::clicked, this, [this] { m_app->setAllModsEnabled(false); });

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
        m_app->confirmInstallPlan();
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
    m_checkUpdatesButton->setText(tr("Check for updates"));
    m_updateAllButton->setText(tr("Update all"));
    m_enableAllButton->setText(tr("Enable all"));
    m_disableAllButton->setText(tr("Disable all"));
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
    for (const QVariant &value : app->modNotices())
        noticeLines.append(value.toMap().value(QStringLiteral("message")).toString());
    m_noticesBanner->setMessage(noticeLines.join(QLatin1Char('\n')));
    m_noticesBanner->setVisible(!noticeLines.isEmpty() && hasInstance);
    m_download->setProgress(mods->isBusy(), tr("Installing mods"),
                            !mods->progressText().isEmpty() ? mods->progressText() : mods->status(),
                            mods->progress(), tr("Cancel"));
    m_searchButton->setEnabled(!app->modSearchRunning());
    m_modpackSearchButton->setEnabled(!app->modpackSearchRunning());
    m_updateAllButton->setVisible(!app->modUpdates().isEmpty());
    m_updateAllButton->setEnabled(!mods->isBusy());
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
    m_installedCard->setVisible(hasInstance && !installed.isEmpty());
    rebuildInstalled();
    const bool showEmpty = hasInstance && !loaderType.isEmpty() && results.isEmpty()
                           && installed.isEmpty();
    m_empty->setVisible(showEmpty);
    if (showEmpty) {
        m_empty->setContent(QStringLiteral("system-search"), tr("No mods yet"),
                            tr("Search Modrinth and install a mod to get started."));
    }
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
    for (const QVariant &value : m_app->installPlan()) {
        const QVariantMap row = value.toMap();
        const bool self = row.value(QStringLiteral("kind")).toString() == QLatin1String("self");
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
        } else if (row.value(QStringLiteral("type")).toString() == QLatin1String("optional")) {
            version = tr("optional");
        } else if (row.value(QStringLiteral("versionNumber")).toString().isEmpty()) {
            version = tr("newest compatible version");
        } else {
            version = row.value(QStringLiteral("versionNumber")).toString();
        }
        auto *line = new QHBoxLayout;
        auto *titleLabel = makeLabel(title, QStringLiteral("text"),
                                     self ? QStringLiteral("demi") : QString());
        titleLabel->setMinimumWidth(240);
        auto *versionLabel = makeLabel(version, QStringLiteral("muted"), QString(), -1.0);
        line->addWidget(titleLabel, 1);
        line->addWidget(versionLabel, 1);
        m_dependencyLayout->addLayout(line);
    }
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
    int index = 0;
    for (const QVariant &value : m_app->installedMods()) {
        const QVariantMap data = value.toMap();
        auto *row = new ListRow(index % 2 == 1, m_installedCard);
        auto *icon = new ProjectIcon(QStringLiteral("text-x-generic"), QStringLiteral("faint"), 36, row);
        icon->setIconUrl(data.value(QStringLiteral("iconUrl")).toString());
        row->row()->addWidget(icon);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        auto *title = makeLabel(data.value(QStringLiteral("title")).toString(),
                                QStringLiteral("text"), QStringLiteral("demi"));
        title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        col->addWidget(title);
        col->addWidget(makeLabel(data.value(QStringLiteral("versionNumber")).toString(),
                                 QStringLiteral("muted"), QString(), -1.0));
        QString description = data.value(QStringLiteral("description")).toString();
        if (description.isEmpty())
            description = data.value(QStringLiteral("fileName")).toString();
        auto *desc = new ElidedLabel(description, Qt::ElideMiddle, row);
        desc->setTone(QStringLiteral("faint"));
        col->addWidget(desc);
        row->row()->addLayout(col, 1);
        const bool enabled = data.value(QStringLiteral("enabled")).toBool();
        auto *toggle = new AppButton(enabled ? tr("Disable") : tr("Enable"), QString(),
                                     QStringLiteral("secondary"), row);
        const QString fileName = data.value(QStringLiteral("fileName")).toString();
        connect(toggle, &QPushButton::clicked, this,
                [this, fileName, enabled] { m_app->setModEnabled(fileName, !enabled); });
        row->row()->addWidget(toggle);
        auto *remove = new AppButton(tr("Remove"), QString(), QStringLiteral("destructive"), row);
        connect(remove, &QPushButton::clicked, this, [this, fileName] { m_app->removeMod(fileName); });
        row->row()->addWidget(remove);
        m_installedLayout->addWidget(row);
        ++index;
    }
}
