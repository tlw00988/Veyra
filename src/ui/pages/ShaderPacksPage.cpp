#include "ui/pages/ShaderPacksPage.h"

#include "core/InstanceManager.h"
#include "ui/AppController.h"
#include "ui/Widgets.h"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QUrl>
#include <QVBoxLayout>

ShaderPacksPage::ShaderPacksPage(AppController *app, QWidget *parent)
    : QScrollArea(parent)
    , m_app(app)
{
    QVBoxLayout *layout = nullptr;
    QWidget *content = UiUtil::setupScrollPage(this, &layout);

    m_header = new PageHeader(QString(), QString(), content);
    layout->addWidget(m_header);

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
            this, tr("Select a shader pack"), QString(),
            tr("Shader pack (*.zip)") + QStringLiteral(";;") + tr("All files (*)"));
        if (!path.isEmpty())
            m_app->importShaderPack(QUrl::fromLocalFile(path));
    });
    connect(m_folderButton, &QPushButton::clicked, this,
            [this] { m_app->openShaderPackFolder(m_app->activeInstanceId()); });

    m_installedCard = new AppCard(content);
    m_installedTitle = makeHeadingLabel(QString(), m_installedCard);
    m_installedCard->body()->addWidget(m_installedTitle);
    m_installedLayout = new QVBoxLayout;
    m_installedLayout->setSpacing(2);
    m_installedCard->body()->addLayout(m_installedLayout);
    m_noInstalled = makeLabel(QString(), QStringLiteral("muted"));
    m_installedCard->body()->addWidget(m_noInstalled);
    layout->addWidget(m_installedCard);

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
            [this] { m_app->searchShaderPacks(m_searchField->text()); });
    connect(m_searchField, &QLineEdit::returnPressed, this,
            [this] { m_app->searchShaderPacks(m_searchField->text()); });

    m_resultsCard = new AppCard(content);
    m_resultsTitle = makeHeadingLabel(QString(), m_resultsCard);
    m_resultsCard->body()->addWidget(m_resultsTitle);
    m_resultsLayout = new QVBoxLayout;
    m_resultsLayout->setSpacing(2);
    m_resultsCard->body()->addLayout(m_resultsLayout);
    layout->addWidget(m_resultsCard);

    m_empty = new EmptyState(QStringLiteral("applications-graphics"), content);
    layout->addWidget(m_empty);
    layout->addStretch(1);

    retranslateUi();

    connect(m_app, &AppController::instanceShaderPacksChanged, this, &ShaderPacksPage::refresh);
    connect(m_app, &AppController::shaderResultsChanged, this, &ShaderPacksPage::refresh);
    connect(m_app, &AppController::recommendedShadersChanged, this, &ShaderPacksPage::refresh);
    connect(m_app, &AppController::activeInstanceChanged, this, [this] {
        m_app->refreshShaderPacks();
        refresh();
    });
    connect(m_app, &AppController::uiLanguageChanged, this, &ShaderPacksPage::retranslateUi);
    connect(m_app->instances(), &QAbstractItemModel::modelReset, this, &ShaderPacksPage::refresh);
    connect(m_app->instances(), &InstanceManager::countChanged, this, &ShaderPacksPage::refresh);
    m_app->refreshShaderPacks();
    m_app->loadRecommendedShaders();
    refresh();
}

void ShaderPacksPage::retranslateUi()
{
    m_header->setHeader(tr("Shader packs"),
                        tr("Manage the shader packs of the selected instance and install new ones from Modrinth. Shaders need a loader such as Iris or OptiFine."));
    m_importButton->setText(tr("Import…"));
    m_folderButton->setText(tr("Open folder"));
    m_installedTitle->setText(tr("Installed shader packs"));
    m_noInstalled->setText(tr("No shader packs installed."));
    m_recommendedTitle->setText(tr("Recommended shader packs"));
    m_recommendedSubtitle->setText(tr("Popular packs from Modrinth, one click to install."));
    m_searchField->setPlaceholderText(tr("Search Modrinth for shader packs…"));
    m_searchButton->setText(tr("Search"));
    m_resultsTitle->setText(tr("Search results"));
    m_searchButton->setEnabled(!m_app->shaderSearchRunning());
    refresh();
}

void ShaderPacksPage::refresh()
{
    const bool hasInstance = !m_app->activeInstanceId().isEmpty();
    m_instanceCard->setVisible(hasInstance);
    m_instanceName->setText(m_app->activeInstance().value(QStringLiteral("name")).toString());
    m_installedCard->setVisible(hasInstance);
    rebuildInstalled();
    m_noInstalled->setVisible(m_app->instanceShaderPacks().isEmpty());
    const QVariantList recommended = m_app->recommendedShaders();
    m_recommendedCard->setVisible(hasInstance && !recommended.isEmpty());
    UiUtil::clearLayout(m_recommendedLayout);
    if (hasInstance)
        rebuildProjectList(m_recommendedLayout, m_recommendedCard, recommended);
    m_searchCard->setVisible(hasInstance);
    const QVariantList results = m_app->shaderResults();
    m_resultsCard->setVisible(!results.isEmpty());
    UiUtil::clearLayout(m_resultsLayout);
    if (!results.isEmpty())
        rebuildProjectList(m_resultsLayout, m_resultsCard, results);
    m_searchButton->setEnabled(!m_app->shaderSearchRunning());
    m_empty->setContent(QStringLiteral("applications-graphics"), tr("Select an instance"),
                        tr("Select an instance to manage its shader packs."));
    m_empty->setVisible(!hasInstance);
}

void ShaderPacksPage::rebuildInstalled()
{
    UiUtil::clearLayout(m_installedLayout);
    int index = 0;
    for (const QVariant &value : m_app->instanceShaderPacks()) {
        const QVariantMap data = value.toMap();
        const QString file = data.value(QStringLiteral("file")).toString();
        auto *row = new ListRow(index % 2 == 1, m_installedCard);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        col->addWidget(makeLabel(file, QStringLiteral("text"), QStringLiteral("demi")));
        const QString description = data.value(QStringLiteral("description")).toString();
        if (!description.isEmpty())
            col->addWidget(makeLabel(description, QStringLiteral("faint"), QString(), -1.0));
        row->row()->addLayout(col, 1);
        auto *remove = new AppButton(tr("Remove"), QString(), QStringLiteral("destructive"), row);
        connect(remove, &QPushButton::clicked, this, [this, file] { m_app->removeShaderPack(file); });
        row->row()->addWidget(remove);
        m_installedLayout->addWidget(row);
        ++index;
    }
}

QWidget *ShaderPacksPage::makeProjectRow(const QVariantMap &data, bool alt, QWidget *parent)
{
    auto *row = new ListRow(alt, parent);
    auto *icon = new ProjectIcon(QStringLiteral("applications-graphics"),
                                 QStringLiteral("faint"), 40, row);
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
    connect(install, &QPushButton::clicked, this, [this, id] { m_app->installShaderPack(id); });
    row->row()->addWidget(install);
    return row;
}

void ShaderPacksPage::rebuildProjectList(QVBoxLayout *layout, QWidget *parent,
                                         const QVariantList &items)
{
    int index = 0;
    for (const QVariant &value : items) {
        layout->addWidget(makeProjectRow(value.toMap(), index % 2 == 1, parent));
        ++index;
    }
}
