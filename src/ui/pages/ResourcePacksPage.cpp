#include "ui/pages/ResourcePacksPage.h"

#include "core/InstanceManager.h"
#include "core/launch/GameLauncher.h"
#include "ui/AppController.h"
#include "ui/Widgets.h"

#include <QApplication>
#include <QCheckBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QUrl>
#include <QPixmap>
#include <QVBoxLayout>
#include <QDrag>
#include <QMimeData>
#include <QMouseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <functional>

namespace {

const char *kPackMime = "application/x-veyra-resource-pack";

class PackDragRow : public ListRow
{
public:
    explicit PackDragRow(const QString &file, bool alternate, QWidget *parent = nullptr)
        : ListRow(alternate, parent)
        , m_file(file)
    {
        setAcceptDrops(true);
    }

    std::function<void(const QString &source, const QString &target)> onDrop;

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            m_pressPos = event->position().toPoint();
        ListRow::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!(event->buttons() & Qt::LeftButton))
            return;
        if ((event->position().toPoint() - m_pressPos).manhattanLength()
            < QApplication::startDragDistance()) {
            return;
        }
        auto *drag = new QDrag(this);
        auto *mime = new QMimeData;
        mime->setData(QString::fromLatin1(kPackMime), m_file.toUtf8());
        drag->setMimeData(mime);
        drag->exec(Qt::MoveAction);
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event->mimeData()->hasFormat(QString::fromLatin1(kPackMime)))
            event->acceptProposedAction();
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        if (event->mimeData()->hasFormat(QString::fromLatin1(kPackMime)))
            event->acceptProposedAction();
    }

    void dropEvent(QDropEvent *event) override
    {
        const QString source = QString::fromUtf8(
            event->mimeData()->data(QString::fromLatin1(kPackMime)));
        if (!source.isEmpty() && source != m_file && onDrop) {
            onDrop(source, m_file);
            event->acceptProposedAction();
        }
    }

private:
    QString m_file;
    QPoint m_pressPos;
};

} // namespace

ResourcePacksPage::ResourcePacksPage(AppController *app, QWidget *parent)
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
            this, tr("Select a resource pack"), QString(),
            tr("Resource pack (*.zip)") + QStringLiteral(";;") + tr("All files (*)"));
        if (!path.isEmpty())
            m_app->importResourcePack(QUrl::fromLocalFile(path));
    });
    connect(m_folderButton, &QPushButton::clicked, this,
            [this] { m_app->openResourcePackFolder(m_app->activeInstanceId()); });

    m_packsCard = new AppCard(content);
    m_packsTitle = makeHeadingLabel(QString(), m_packsCard);
    m_packsCard->body()->addWidget(m_packsTitle);
    m_rowsLayout = new QVBoxLayout;
    m_rowsLayout->setSpacing(2);
    m_packsCard->body()->addLayout(m_rowsLayout);
    layout->addWidget(m_packsCard);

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

    m_empty = new EmptyState(QStringLiteral("image-x-generic"), content);
    layout->addWidget(m_empty);
    connect(m_empty, &EmptyState::actionClicked, this, [this] { m_importButton->click(); });
    layout->addStretch(1);

    retranslateUi();

    connect(m_app, &AppController::instanceResourcePacksChanged, this, &ResourcePacksPage::refresh);
    connect(m_app, &AppController::activeInstanceChanged, this, [this] {
        m_app->refreshResourcePacks();
        refresh();
    });
    connect(m_app, &AppController::uiLanguageChanged, this, &ResourcePacksPage::retranslateUi);
    connect(m_app, &AppController::contentUpdatesChanged, this, &ResourcePacksPage::rebuildUpdates);
    connect(m_app->game(), &GameLauncher::runningChanged, this, &ResourcePacksPage::refresh);
    connect(m_app->instances(), &QAbstractItemModel::modelReset, this, &ResourcePacksPage::refresh);
    connect(m_app->instances(), &InstanceManager::countChanged, this, &ResourcePacksPage::refresh);
    m_app->refreshResourcePacks();
    refresh();
}

void ResourcePacksPage::rebuildUpdates()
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
        if (data.value(QStringLiteral("kind")).toString() != QLatin1String("resourcepack"))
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
                                     : (shown == 0 ? tr("No resource pack updates available.") : QString()));
    m_updatesStatus->setVisible(running || shown == 0);
}

void ResourcePacksPage::retranslateUi()
{
    m_header->setHeader(tr("Resource packs"),
                        tr("Manage the resource packs of the selected instance: enable, order and remove. Enabled packs override the ones below them."));
    m_runningBanner->setMessage(
        m_app->game()->isRunning()
            ? tr("Minecraft is running: it will overwrite these changes when it exits.")
            : QString());
    m_importButton->setText(tr("Import…"));
    m_folderButton->setText(tr("Open folder"));
    m_packsTitle->setText(tr("Resource packs"));
    m_updatesTitle->setText(tr("Resource pack updates"));
    m_updatesButton->setText(tr("Check for updates"));
    refresh();
}

void ResourcePacksPage::refresh()
{
    const bool hasInstance = !m_app->activeInstanceId().isEmpty();
    m_runningBanner->setMessage(
        m_app->game()->isRunning()
            ? tr("Minecraft is running: it will overwrite these changes when it exits.")
            : QString());
    m_instanceCard->setVisible(hasInstance);
    const QString name = m_app->activeInstance().value(QStringLiteral("name")).toString();
    m_instanceName->setText(name);
    const QVariantList packs = m_app->instanceResourcePacks();
    m_packsCard->setVisible(hasInstance && !packs.isEmpty());
    rebuildRows();
    if (!hasInstance) {
        m_empty->setContent(QStringLiteral("image-x-generic"), tr("Select an instance"),
                            tr("Select an instance to manage its resource packs."));
    } else if (packs.isEmpty()) {
        m_empty->setContent(QStringLiteral("image-x-generic"), tr("No resource packs"),
                            tr("Import a pack or put it into the resourcepacks folder of the instance."),
                            tr("Import…"));
    } else {
        m_empty->setVisible(false);
    }
    m_empty->setVisible(!hasInstance || packs.isEmpty());
    rebuildUpdates();
}

void ResourcePacksPage::rebuildRows()
{
    UiUtil::clearLayout(m_rowsLayout);
    const QVariantList packs = m_app->instanceResourcePacks();
    int index = 0;
    for (const QVariant &value : packs) {
        const QVariantMap data = value.toMap();
        const QString file = data.value(QStringLiteral("file")).toString();
        auto *row = new PackDragRow(file, index % 2 == 1, m_packsCard);
        row->setToolTip(tr("Drag to reorder the enabled packs"));
        row->onDrop = [this](const QString &source, const QString &target) {
            const QVariantList current = m_app->instanceResourcePacks();
            int sourceIndex = -1;
            int targetIndex = -1;
            int enabledRank = 0;
            for (int i = 0; i < current.size(); ++i) {
                const QVariantMap item = current.at(i).toMap();
                const QString itemFile = item.value(QStringLiteral("file")).toString();
                if (!item.value(QStringLiteral("enabled")).toBool())
                    continue;
                if (itemFile == source)
                    sourceIndex = enabledRank;
                if (itemFile == target)
                    targetIndex = enabledRank;
                ++enabledRank;
            }
            if (sourceIndex < 0 || targetIndex < 0 || sourceIndex == targetIndex)
                return;
            const int step = targetIndex > sourceIndex ? 1 : -1;
            const int moves = qAbs(targetIndex - sourceIndex);
            for (int i = 0; i < moves; ++i)
                m_app->moveResourcePack(source, step);
        };
        const QString previewPath = data.value(QStringLiteral("preview")).toString();
        if (!previewPath.isEmpty()) {
            QPixmap pixmap(previewPath);
            if (!pixmap.isNull()) {
                auto *preview = new QLabel(row);
                preview->setFixedSize(36, 36);
                preview->setAlignment(Qt::AlignCenter);
                preview->setPixmap(pixmap.scaled(36, 36, Qt::KeepAspectRatio,
                                                 Qt::SmoothTransformation));
                row->row()->addWidget(preview);
            }
        }
        auto *check = new QCheckBox(row);
        check->setChecked(data.value(QStringLiteral("enabled")).toBool());
        connect(check, &QCheckBox::toggled, this,
                [this, file](bool checked) { m_app->setResourcePackEnabled(file, checked); });
        row->row()->addWidget(check);
        auto *textColumn = new QVBoxLayout;
        textColumn->setSpacing(2);
        auto *name = makeLabel(file, QStringLiteral("text"), QStringLiteral("demi"));
        name->setStyleSheet(QStringLiteral("color: %1;")
                                .arg(UiUtil::roleColorName(data.value(QStringLiteral("enabled")).toBool()
                                                               ? QStringLiteral("text")
                                                               : QStringLiteral("muted"))));
        const int format = data.value(QStringLiteral("format")).toInt();
        const QString description = data.value(QStringLiteral("description")).toString();
        QString sub;
        if (!description.isEmpty())
            sub = format > 0 ? tr("Format %1 · %2").arg(format).arg(description) : description;
        else
            sub = format > 0 ? tr("Format %1").arg(format) : tr("No pack.mcmeta");
        auto *meta = makeLabel(sub, QStringLiteral("faint"), QString(), -1.0, false);
        meta->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        textColumn->addWidget(name);
        textColumn->addWidget(meta);
        row->row()->addLayout(textColumn, 1);

        auto *up = new AppButton(tr("Up"), QString(), QStringLiteral("secondary"), row);
        up->setEnabled(data.value(QStringLiteral("enabled")).toBool());
        connect(up, &QPushButton::clicked, this, [this, file] { m_app->moveResourcePack(file, 1); });
        auto *down = new AppButton(tr("Down"), QString(), QStringLiteral("secondary"), row);
        down->setEnabled(data.value(QStringLiteral("enabled")).toBool());
        connect(down, &QPushButton::clicked, this, [this, file] { m_app->moveResourcePack(file, -1); });
        auto *remove = new AppButton(tr("Remove"), QString(), QStringLiteral("destructive"), row);
        connect(remove, &QPushButton::clicked, this, [this, file] { m_app->removeResourcePack(file); });
        row->row()->addWidget(up);
        row->row()->addWidget(down);
        row->row()->addWidget(remove);
        m_rowsLayout->addWidget(row);
        ++index;
    }
}
