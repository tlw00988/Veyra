#include "ui/pages/DatapacksPage.h"

#include "core/InstanceManager.h"
#include "core/launch/GameLauncher.h"
#include "ui/AppController.h"
#include "ui/Widgets.h"

#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QInputDialog>
#include <QMessageBox>
#include <QFileDialog>
#include <QUrl>
#include <QVBoxLayout>

DatapacksPage::DatapacksPage(AppController *app, QWidget *parent)
    : QScrollArea(parent)
    , m_app(app)
{
    QVBoxLayout *layout = nullptr;
    QWidget *content = UiUtil::setupScrollPage(this, &layout);

    m_header = new PageHeader(QString(), QString(), content);
    layout->addWidget(m_header);

    m_runningBanner = new MessageBanner(QStringLiteral("warning"), content);
    layout->addWidget(m_runningBanner);

    m_instanceCard = new AppCard(content);
    auto *instanceRow = new QHBoxLayout;
    instanceRow->setSpacing(8);
    m_instanceName = makeHeadingLabel(QString(), m_instanceCard);
    m_instanceName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_importButton = new AppButton(QString(), QStringLiteral("document-open"),
                                   QStringLiteral("secondary"), m_instanceCard);
    m_folderButton = new AppButton(QString(), QStringLiteral("folder-open"),
                                   QStringLiteral("secondary"), m_instanceCard);
    instanceRow->addWidget(m_instanceName, 1);
    instanceRow->addWidget(m_importButton);
    instanceRow->addWidget(m_folderButton);
    m_instanceCard->body()->addLayout(instanceRow);
    layout->addWidget(m_instanceCard);
    connect(m_importButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Select a data pack"), QString(),
            tr("Data pack (*.zip)") + QStringLiteral(";;") + tr("All files (*)"));
        if (!path.isEmpty())
            m_app->importDatapack(QUrl::fromLocalFile(path));
    });
    connect(m_folderButton, &QPushButton::clicked, this, [this] { m_app->openDatapackFolder(); });

    m_worldCard = new AppCard(content);
    m_worldTitle = makeLabel(QStringLiteral("World"), QStringLiteral("text"));
    m_worldDesc = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    m_worldCombo = new QComboBox(m_worldCard);
    m_worldCombo->setMinimumWidth(270);
    connect(m_worldCombo, &QComboBox::activated, this,
            [this](int index) { m_app->selectDatapackWorld(m_worldCombo->itemText(index)); });
    m_worldCard->body()->addWidget(m_worldTitle);
    m_worldCard->body()->addWidget(m_worldDesc);
    m_worldCard->body()->addWidget(m_worldCombo);
    auto *worldActions = new QHBoxLayout;
    worldActions->setSpacing(8);
    m_renameWorldButton = new AppButton(QString(), QStringLiteral("edit-rename"),
                                        QStringLiteral("secondary"), m_worldCard);
    m_deleteWorldButton = new AppButton(QString(), QStringLiteral("edit-delete"),
                                        QStringLiteral("destructive"), m_worldCard);
    m_backupWorldButton = new AppButton(QString(), QStringLiteral("document-save"),
                                        QStringLiteral("secondary"), m_worldCard);
    m_restoreWorldButton = new AppButton(QString(), QStringLiteral("document-open"),
                                         QStringLiteral("secondary"), m_worldCard);
    m_importWorldButton = new AppButton(QString(), QStringLiteral("folder-open"),
                                        QStringLiteral("secondary"), m_worldCard);
    for (AppButton *button : { m_renameWorldButton, m_deleteWorldButton, m_backupWorldButton,
                               m_restoreWorldButton, m_importWorldButton })
        worldActions->addWidget(button);
    worldActions->addStretch(1);
    m_worldCard->body()->addLayout(worldActions);
    layout->addWidget(m_worldCard);
    connect(m_renameWorldButton, &QPushButton::clicked, this, [this] {
        const QString world = m_app->instanceWorlds().value(m_worldCombo->currentIndex());
        if (world.isEmpty())
            return;
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Rename world"),
                                                   tr("New world name:"), QLineEdit::Normal,
                                                   world, &ok);
        if (ok && !name.trimmed().isEmpty())
            m_app->renameWorld(world, name.trimmed());
    });
    connect(m_deleteWorldButton, &QPushButton::clicked, this, [this] {
        const QString world = m_app->instanceWorlds().value(m_worldCombo->currentIndex());
        if (world.isEmpty())
            return;
        if (QMessageBox::question(this, tr("Delete world"),
                                  tr("Delete the world “%1” permanently?").arg(world))
            == QMessageBox::Yes)
            m_app->deleteWorld(world);
    });
    connect(m_backupWorldButton, &QPushButton::clicked, this, [this] {
        const QString world = m_app->instanceWorlds().value(m_worldCombo->currentIndex());
        if (world.isEmpty())
            return;
        const QString path = QFileDialog::getSaveFileName(
            this, tr("Back up world"), world + QStringLiteral(".zip"),
            tr("World archive (*.zip)"));
        if (!path.isEmpty())
            m_app->backupWorld(world, path);
    });
    connect(m_restoreWorldButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Restore world backup"), QString(), tr("World archive (*.zip)"));
        if (!path.isEmpty())
            m_app->restoreWorld(path);
    });
    connect(m_importWorldButton, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Import world folder"));
        if (!dir.isEmpty())
            m_app->importWorldFolder(dir);
    });

    m_packsCard = new AppCard(content);
    m_packsTitle = makeHeadingLabel(QString(), m_packsCard);
    m_packsCard->body()->addWidget(m_packsTitle);
    m_packsLayout = new QVBoxLayout;
    m_packsLayout->setSpacing(2);
    m_packsCard->body()->addLayout(m_packsLayout);
    layout->addWidget(m_packsCard);

    m_recommendedCard = new AppCard(content);
    m_recommendedTitle = makeHeadingLabel(QString(), m_recommendedCard);
    m_recommendedSubtitle = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    m_recommendedCard->body()->addWidget(m_recommendedTitle);
    m_recommendedCard->body()->addWidget(m_recommendedSubtitle);
    m_recommendedLayout = new QVBoxLayout;
    m_recommendedLayout->setSpacing(2);
    m_recommendedCard->body()->addLayout(m_recommendedLayout);
    layout->addWidget(m_recommendedCard);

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
            [this] { m_app->searchDatapacks(m_searchField->text()); });
    connect(m_searchField, &QLineEdit::returnPressed, this,
            [this] { m_app->searchDatapacks(m_searchField->text()); });

    m_resultsCard = new AppCard(content);
    m_resultsTitle = makeHeadingLabel(QString(), m_resultsCard);
    m_resultsCard->body()->addWidget(m_resultsTitle);
    m_resultsLayout = new QVBoxLayout;
    m_resultsLayout->setSpacing(2);
    m_resultsCard->body()->addLayout(m_resultsLayout);
    layout->addWidget(m_resultsCard);

    m_updatesCard = new AppCard(content);
    auto *updatesHeader = new QHBoxLayout;
    updatesHeader->setSpacing(8);
    m_updatesTitle = makeHeadingLabel(QString(), m_updatesCard);
    m_updatesButton = new AppButton(QString(), QStringLiteral("view-refresh"),
                                    QStringLiteral("secondary"), m_updatesCard);
    updatesHeader->addWidget(m_updatesTitle, 1);
    updatesHeader->addWidget(m_updatesButton);
    m_updatesCard->body()->addLayout(updatesHeader);
    m_updatesStatus = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true,
                                m_updatesCard);
    m_updatesCard->body()->addWidget(m_updatesStatus);
    m_updatesLayout = new QVBoxLayout;
    m_updatesLayout->setSpacing(2);
    m_updatesCard->body()->addLayout(m_updatesLayout);
    layout->addWidget(m_updatesCard);
    connect(m_updatesButton, &QPushButton::clicked, this,
            [this] { m_app->checkContentUpdates(); });

    m_empty = new EmptyState(QStringLiteral("drive-harddisk"), content);
    layout->addWidget(m_empty);
    layout->addStretch(1);

    retranslateUi();

    connect(m_app, &AppController::instanceDatapacksChanged, this, &DatapacksPage::refresh);
    connect(m_app, &AppController::instanceWorldsChanged, this, &DatapacksPage::refresh);
    connect(m_app, &AppController::datapackResultsChanged, this, &DatapacksPage::rebuildResults);
    connect(m_app, &AppController::recommendedDatapacksChanged, this,
            &DatapacksPage::rebuildRecommended);
    connect(m_app, &AppController::activeInstanceChanged, this, [this] {
        m_app->refreshDatapacks();
        m_app->loadRecommendedDatapacks();
        refresh();
    });
    connect(m_app, &AppController::uiLanguageChanged, this, &DatapacksPage::retranslateUi);
    connect(m_app, &AppController::contentUpdatesChanged, this, &DatapacksPage::rebuildUpdates);
    connect(m_app->game(), &GameLauncher::runningChanged, this, &DatapacksPage::refresh);
    connect(m_app->instances(), &QAbstractItemModel::modelReset, this, &DatapacksPage::refresh);
    connect(m_app->instances(), &InstanceManager::countChanged, this, &DatapacksPage::refresh);
    m_app->refreshDatapacks();
    m_app->loadRecommendedDatapacks();
    refresh();
}

void DatapacksPage::rebuildUpdates()
{
    if (!m_updatesLayout)
        return;
    UiUtil::clearLayout(m_updatesLayout);
    const bool hasInstance = !m_app->activeInstanceId().isEmpty();
    m_updatesCard->setVisible(hasInstance);
    if (!hasInstance)
        return;
    const bool running = m_app->contentUpdateRunning();
    m_updatesButton->setEnabled(!running);
    m_updatesButton->setText(running ? tr("Checking…") : tr("Check for updates"));
    int shown = 0;
    for (const QVariant &value : m_app->contentUpdates()) {
        const QVariantMap data = value.toMap();
        if (data.value(QStringLiteral("kind")).toString() != QLatin1String("datapack"))
            continue;
        auto *row = new ListRow(shown % 2 == 1, m_updatesCard);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        col->addWidget(makeLabel(data.value(QStringLiteral("name")).toString(),
                                 QStringLiteral("text"), QStringLiteral("demi")));
        const QString file = data.value(QStringLiteral("file")).toString();
        QString detail = tr("%1 → %2")
                             .arg(data.value(QStringLiteral("from")).toString(),
                                  data.value(QStringLiteral("versionNumber")).toString());
        if (!file.isEmpty())
            detail += QStringLiteral(" · ") + file;
        col->addWidget(makeLabel(detail, QStringLiteral("muted"), QString(), -1.0, true));
        row->row()->addLayout(col, 1);
        auto *update = new AppButton(tr("Update"), QString(), QStringLiteral("primary"), row);
        const QString updateKind = data.value(QStringLiteral("kind")).toString();
        connect(update, &QPushButton::clicked, this,
                [this, updateKind, file] { m_app->updateContent(updateKind, file); });
        row->row()->addWidget(update);
        m_updatesLayout->addWidget(row);
        ++shown;
    }
    m_updatesStatus->setText(running ? tr("Checking installed content for updates…")
                                     : (shown == 0 ? tr("No data pack updates available.") : QString()));
    m_updatesStatus->setVisible(running || shown == 0);
}

void DatapacksPage::retranslateUi()
{
    m_header->setHeader(tr("Data packs"),
                        tr("Manage the data packs of the worlds of the selected instance. Their enabled state is managed in the game with /datapack."));
    m_runningBanner->setMessage(
        m_app->game()->isRunning()
            ? tr("Minecraft is running: it will overwrite these changes when it exits.")
            : QString());
    m_importButton->setText(tr("Import…"));
    m_folderButton->setText(tr("Open folder"));
    m_worldTitle->setText(tr("World"));
    m_worldDesc->setText(tr("Data packs live inside a world."));
    m_renameWorldButton->setText(tr("Rename"));
    m_deleteWorldButton->setText(tr("Delete"));
    m_backupWorldButton->setText(tr("Back up"));
    m_restoreWorldButton->setText(tr("Restore"));
    m_importWorldButton->setText(tr("Import folder"));
    m_packsTitle->setText(tr("Data packs"));
    m_recommendedTitle->setText(tr("Recommended data packs"));
    m_recommendedSubtitle->setText(
        tr("The most downloaded data packs that fit this instance, straight from Modrinth."));
    m_searchField->setPlaceholderText(tr("Search Modrinth for data packs…"));
    m_searchButton->setText(tr("Search"));
    m_resultsTitle->setText(tr("Search results"));
    m_searchButton->setEnabled(!m_app->datapackSearchRunning());
    m_updatesTitle->setText(tr("Data pack updates"));
    m_updatesButton->setText(tr("Check for updates"));
    refresh();
}

void DatapacksPage::refresh()
{
    const bool hasInstance = !m_app->activeInstanceId().isEmpty();
    const QStringList worlds = m_app->instanceWorlds();
    const QVariantList packs = m_app->instanceDatapacks();
    m_instanceCard->setVisible(hasInstance);
    m_instanceName->setText(m_app->activeInstance().value(QStringLiteral("name")).toString());
    m_worldCard->setVisible(hasInstance && !worlds.isEmpty());
    const QString currentWorld = m_worldCombo->currentText();
    m_worldCombo->blockSignals(true);
    m_worldCombo->clear();
    m_worldCombo->addItems(worlds);
    const int idx = worlds.indexOf(currentWorld);
    if (idx >= 0)
        m_worldCombo->setCurrentIndex(idx);
    m_worldCombo->setEnabled(!worlds.isEmpty());
    m_worldCombo->blockSignals(false);
    m_packsCard->setVisible(hasInstance && !packs.isEmpty());
    rebuildInstalled();
    rebuildRecommended();
    m_searchCard->setVisible(hasInstance && !worlds.isEmpty());
    const QVariantList results = m_app->datapackResults();
    m_resultsCard->setVisible(!results.isEmpty());
    rebuildResults();
    if (!hasInstance) {
        m_empty->setContent(QStringLiteral("drive-harddisk"), tr("Select an instance"),
                            tr("Select an instance to manage its data packs."));
        m_empty->setVisible(true);
    } else if (worlds.isEmpty() && packs.isEmpty()) {
        m_empty->setContent(QStringLiteral("drive-harddisk"), tr("No worlds"),
                            tr("The worlds of the instance appear here once it has been started once."));
        m_empty->setVisible(true);
    } else {
        m_empty->setVisible(false);
    }
    rebuildUpdates();
}

void DatapacksPage::rebuildInstalled()
{
    UiUtil::clearLayout(m_packsLayout);
    int index = 0;
    for (const QVariant &value : m_app->instanceDatapacks()) {
        const QVariantMap data = value.toMap();
        const QString file = data.value(QStringLiteral("file")).toString();
        auto *row = new ListRow(index % 2 == 1, m_packsCard);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        const bool enabled = data.value(QStringLiteral("enabled")).toBool();
        auto *name = makeLabel(file, QStringLiteral("text"), QStringLiteral("demi"));
        auto *status = makeLabel(enabled ? tr("enabled") : tr("disabled by the game"),
                                 enabled ? QStringLiteral("positive") : QStringLiteral("faint"),
                                 QString(), -1.0);
        col->addWidget(name);
        col->addWidget(status);
        row->row()->addLayout(col, 1);
        auto *toggle = new AppButton(enabled ? tr("Disable") : tr("Enable"), QString(),
                                     QStringLiteral("secondary"), row);
        connect(toggle, &QPushButton::clicked, this,
                [this, file, enabled] { m_app->setDatapackEnabled(file, !enabled); });
        row->row()->addWidget(toggle);
        auto *remove = new AppButton(tr("Remove"), QString(), QStringLiteral("destructive"), row);
        connect(remove, &QPushButton::clicked, this, [this, file] { m_app->removeDatapack(file); });
        row->row()->addWidget(remove);
        m_packsLayout->addWidget(row);
        ++index;
    }
}

QWidget *DatapacksPage::makeProjectRow(const QVariantMap &data, bool alt, QWidget *parent)
{
    auto *row = new ListRow(alt, parent);
    auto *icon = new ProjectIcon(QStringLiteral("drive-harddisk"), QStringLiteral("faint"), 40, row);
    icon->setIconUrl(data.value(QStringLiteral("iconUrl")).toString());
    row->row()->addWidget(icon);
    auto *col = new QVBoxLayout;
    col->setSpacing(2);
    auto *title = makeLabel(data.value(QStringLiteral("title")).toString(),
                            QStringLiteral("text"), QStringLiteral("demi"));
    title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *description = new ElidedLabel(data.value(QStringLiteral("description")).toString(),
                                        Qt::ElideRight, row);
    description->setTone(QStringLiteral("muted"));
    auto *by = makeLabel(tr("by %1 · %2 downloads")
                             .arg(data.value(QStringLiteral("author")).toString(),
                                  UiUtil::compactCount(data.value(QStringLiteral("downloads")).toLongLong())),
                         QStringLiteral("faint"), QString(), -1.0);
    col->addWidget(title);
    col->addWidget(description);
    col->addWidget(by);
    row->row()->addLayout(col, 1);
    auto *install = new AppButton(tr("Install"), QString(), QStringLiteral("primary"), row);
    const QString id = data.value(QStringLiteral("id")).toString();
    connect(install, &QPushButton::clicked, this, [this, id] { m_app->installDatapack(id); });
    row->row()->addWidget(install);
    return row;
}

void DatapacksPage::rebuildRecommended()
{
    const bool hasInstance = !m_app->activeInstanceId().isEmpty();
    m_recommendedCard->setVisible(hasInstance && !m_app->instanceWorlds().isEmpty()
                                  && !m_app->recommendedDatapacks().isEmpty());
    UiUtil::clearLayout(m_recommendedLayout);
    int index = 0;
    for (const QVariant &value : m_app->recommendedDatapacks()) {
        m_recommendedLayout->addWidget(
            makeProjectRow(value.toMap(), index % 2 == 1, m_recommendedCard));
        ++index;
    }
}

void DatapacksPage::rebuildResults()
{
    UiUtil::clearLayout(m_resultsLayout);
    int index = 0;
    for (const QVariant &value : m_app->datapackResults()) {
        m_resultsLayout->addWidget(
            makeProjectRow(value.toMap(), index % 2 == 1, m_resultsCard));
        ++index;
    }
    m_resultsCard->setVisible(!m_app->datapackResults().isEmpty());
    m_searchButton->setEnabled(!m_app->datapackSearchRunning());
}

void DatapacksPage::rebuildResultsLayout()
{
    rebuildResults();
}
