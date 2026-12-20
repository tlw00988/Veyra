#include "ui/pages/OverviewPage.h"

#include "core/Settings.h"
#include "core/InstanceManager.h"
#include "core/JavaDetector.h"
#include "core/auth/AccountManager.h"
#include "core/launch/GameLauncher.h"
#include "core/minecraft/VersionCatalog.h"
#include "core/minecraft/VersionInstaller.h"
#include "ui/AppController.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QVBoxLayout>

OverviewPage::OverviewPage(AppController *app, QWidget *parent)
    : QScrollArea(parent)
    , m_app(app)
{
    QVBoxLayout *layout = nullptr;
    QWidget *content = UiUtil::setupScrollPage(this, &layout);

    m_header = new PageHeader(QString(), QString(), content);
    layout->addWidget(m_header);

    m_launchBanner = new MessageBanner(QStringLiteral("critical"), content);
    layout->addWidget(m_launchBanner);
    connect(m_launchBanner, &MessageBanner::actionClicked, this, [this] { m_app->openGameLog(); });

    m_installBanner = new MessageBanner(QStringLiteral("info"), content);
    layout->addWidget(m_installBanner);
    connect(m_installBanner, &MessageBanner::actionClicked, this,
            [this] { emit navigateRequested(QStringLiteral("instances")); });

    m_download = new DownloadProgress(content);
    layout->addWidget(m_download);
    connect(m_download, &DownloadProgress::cancelClicked, this,
            [this] { m_app->cancelInstall(); });
    connect(m_download, &DownloadProgress::pauseClicked, this, [this] {
        if (m_app->downloadPaused())
            m_app->resumeDownload();
        else
            m_app->pauseDownload();
    });

    m_emptyCard = new AppCard(content);
    m_emptyState = new EmptyState(QStringLiteral("applications-games"), m_emptyCard);
    m_emptyCard->body()->addWidget(m_emptyState);
    connect(m_emptyState, &EmptyState::actionClicked, this,
            [this] { emit navigateRequested(QStringLiteral("instances")); });
    layout->addWidget(m_emptyCard);

    // Active instance card.
    m_activeCard = new AppCard(content);
    auto *activeRow = new QHBoxLayout;
    activeRow->setSpacing(18);
    auto *iconBox = new QFrame(m_activeCard);
    iconBox->setFixedSize(52, 52);
    iconBox->setStyleSheet(QStringLiteral("QFrame { background: %1; border: 1px solid %2; border-radius: 10px; }")
                               .arg(Theme::instance() ? Theme::instance()->surfaceAlt().name() : QString(),
                                    Theme::instance() ? Theme::instance()->border().name() : QString()));
    auto *iconLayout = new QVBoxLayout(iconBox);
    iconLayout->setContentsMargins(0, 0, 0, 0);
    m_activeIcon = new IconLabel(QStringLiteral("applications-games"), 30, QStringLiteral("accent"), iconBox);
    m_activeIcon->setAlignment(Qt::AlignCenter);
    iconLayout->addWidget(m_activeIcon, 0, Qt::AlignCenter);
    activeRow->addWidget(iconBox, 0, Qt::AlignVCenter);

    auto *activeText = new QVBoxLayout;
    activeText->setSpacing(3);
    auto *nameRow = new QHBoxLayout;
    nameRow->setSpacing(8);
    m_activeName = makeLabel(QString(), QStringLiteral("text"), QStringLiteral("demi"), 4.0);
    m_activeName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_activePill = new StatusPill(QString(), QStringLiteral("neutral"), QString(), m_activeCard);
    nameRow->addWidget(m_activeName, 1);
    nameRow->addWidget(m_activePill);
    activeText->addLayout(nameRow);
    m_activeMeta = makeLabel(QString(), QStringLiteral("muted"));
    m_activeMeta->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    activeText->addWidget(m_activeMeta);
    m_activePath = new ElidedLabel(QString(), Qt::ElideMiddle, m_activeCard);
    m_activePath->setTone(QStringLiteral("faint"));
    QFont pathFont = m_activePath->font();
    pathFont.setPointSizeF(qMax(7.5, QApplication::font().pointSizeF() - 1.0));
    m_activePath->setFont(pathFont);
    activeText->addWidget(m_activePath);
    activeRow->addLayout(activeText, 1);

    m_launchingLabel = makeLabel(QString(), QStringLiteral("muted"));
    activeRow->addWidget(m_launchingLabel);
    m_stopButton = new AppButton(QString(), QStringLiteral("media-playback-stop"),
                                 QStringLiteral("destructive"), m_activeCard);
    connect(m_stopButton, &QPushButton::clicked, this, [this] { m_app->stopGame(); });
    activeRow->addWidget(m_stopButton);
    m_playButton = new AppButton(QString(), QStringLiteral("media-playback-start"),
                                 QStringLiteral("primary"), m_activeCard);
    connect(m_playButton, &QPushButton::clicked, this, [this] {
        m_app->playInstance(m_app->activeInstanceId());
    });
    activeRow->addWidget(m_playButton);
    m_folderButton = new AppButton(QString(), QStringLiteral("folder-open"),
                                   QStringLiteral("secondary"), m_activeCard);
    connect(m_folderButton, &QPushButton::clicked, this, [this] {
        m_app->openInstanceFolder(m_app->activeInstanceId());
    });
    activeRow->addWidget(m_folderButton);
    m_activeCard->body()->addLayout(activeRow);
    layout->addWidget(m_activeCard);

    // Java + account cards.
    m_summaryRow = new QWidget(content);
    auto *summaryLayout = new QHBoxLayout(m_summaryRow);
    summaryLayout->setContentsMargins(0, 0, 0, 0);
    summaryLayout->setSpacing(18);

    auto *javaCard = new AppCard(m_summaryRow);
    auto *javaRow = new QHBoxLayout;
    javaRow->setSpacing(12);
    m_javaIcon = new IconLabel(QStringLiteral("utilities-terminal"), 22, QStringLiteral("warning"), javaCard);
    javaRow->addWidget(m_javaIcon, 0, Qt::AlignTop);
    auto *javaText = new QVBoxLayout;
    javaText->setSpacing(2);
    m_javaTitle = makeHeadingLabel(QString(), javaCard);
    m_javaSummary = new ElidedLabel(QString(), Qt::ElideRight, javaCard);
    m_javaDetail = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    m_javaDetail->setMaximumHeight(40);
    javaText->addWidget(m_javaTitle);
    javaText->addWidget(m_javaSummary);
    javaText->addWidget(m_javaDetail);
    javaRow->addLayout(javaText, 1);
    m_javaPill = new StatusPill(QString(), QStringLiteral("warning"), QString(), javaCard);
    javaRow->addWidget(m_javaPill, 0, Qt::AlignVCenter);
    javaCard->body()->addLayout(javaRow);
    auto *javaButtons = new QHBoxLayout;
    javaButtons->setSpacing(8);
    m_javaSettingsButton = new AppButton(QString(), QString(), QStringLiteral("secondary"), javaCard);
    connect(m_javaSettingsButton, &QPushButton::clicked, this,
            [this] { emit navigateRequested(QStringLiteral("settings")); });
    m_detectButton = new AppButton(QString(), QStringLiteral("view-refresh"),
                                   QStringLiteral("secondary"), javaCard);
    connect(m_detectButton, &QPushButton::clicked, this, [this] { m_app->detectJava(); });
    javaButtons->addWidget(m_javaSettingsButton);
    javaButtons->addWidget(m_detectButton);
    javaButtons->addStretch(1);
    javaCard->body()->addLayout(javaButtons);
    summaryLayout->addWidget(javaCard, 1);

    auto *accountCard = new AppCard(m_summaryRow);
    auto *accountRow = new QHBoxLayout;
    accountRow->setSpacing(12);
    m_accountIcon = new IconLabel(QStringLiteral("user-identity"), 22, QStringLiteral("warning"), accountCard);
    accountRow->addWidget(m_accountIcon, 0, Qt::AlignTop);
    auto *accountText = new QVBoxLayout;
    accountText->setSpacing(2);
    m_accountTitle = makeHeadingLabel(QString(), accountCard);
    m_accountName = new ElidedLabel(QString(), Qt::ElideRight, accountCard);
    m_accountDetail = new ElidedLabel(QString(), Qt::ElideRight, accountCard);
    m_accountDetail->setTone(QStringLiteral("muted"));
    QFont small = m_accountDetail->font();
    small.setPointSizeF(qMax(7.5, QApplication::font().pointSizeF() - 1.0));
    m_accountDetail->setFont(small);
    accountText->addWidget(m_accountTitle);
    accountText->addWidget(m_accountName);
    accountText->addWidget(m_accountDetail);
    accountRow->addLayout(accountText, 1);
    m_accountPill = new StatusPill(QString(), QStringLiteral("neutral"), QString(), accountCard);
    accountRow->addWidget(m_accountPill, 0, Qt::AlignVCenter);
    accountCard->body()->addLayout(accountRow);
    auto *accountButtons = new QHBoxLayout;
    accountButtons->setSpacing(8);
    m_accountSettingsButton = new AppButton(QString(), QString(), QStringLiteral("secondary"), accountCard);
    connect(m_accountSettingsButton, &QPushButton::clicked, this,
            [this] { emit navigateRequested(QStringLiteral("accounts")); });
    m_signInButton = new AppButton(QString(), QString(), QStringLiteral("primary"), accountCard);
    connect(m_signInButton, &QPushButton::clicked, this, [this] { m_app->signInMicrosoft(); });
    accountButtons->addWidget(m_accountSettingsButton);
    accountButtons->addWidget(m_signInButton);
    accountButtons->addStretch(1);
    accountCard->body()->addLayout(accountButtons);
    summaryLayout->addWidget(accountCard, 1);
    layout->addWidget(m_summaryRow);

    // Launcher data card.
    m_dataCard = new AppCard(content);
    auto *dataRow = new QHBoxLayout;
    dataRow->setSpacing(12);
    m_dataIcon = new IconLabel(QStringLiteral("drive-harddisk"), 22, QStringLiteral("muted"), m_dataCard);
    dataRow->addWidget(m_dataIcon, 0, Qt::AlignTop);
    auto *dataText = new QVBoxLayout;
    dataText->setSpacing(2);
    m_dataTitle = makeHeadingLabel(QString(), m_dataCard);
    m_dataSummary = new ElidedLabel(QString(), Qt::ElideRight, m_dataCard);
    m_dataSummary->setTone(QStringLiteral("muted"));
    auto *dataDirLabel = makeMonoLabel(QString(), QStringLiteral("faint"), -1.0, m_dataCard);
    dataDirLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    dataDirLabel->setText(m_app->settings()->dataDir());
    dataDirLabel->setToolTip(m_app->settings()->dataDir());
    dataText->addWidget(m_dataTitle);
    dataText->addWidget(m_dataSummary);
    dataText->addWidget(dataDirLabel);
    dataRow->addLayout(dataText, 1);
    m_openDataButton = new AppButton(QString(), QStringLiteral("folder-open"),
                                     QStringLiteral("secondary"), m_dataCard);
    connect(m_openDataButton, &QPushButton::clicked, this, [this] { m_app->openDataFolder(); });
    dataRow->addWidget(m_openDataButton, 0, Qt::AlignVCenter);
    m_dataCard->body()->addLayout(dataRow);
    layout->addWidget(m_dataCard);

    m_statusLabel = new ElidedLabel(QString(), Qt::ElideRight, content);
    m_statusLabel->setTone(QStringLiteral("muted"));
    QFont statusFont = m_statusLabel->font();
    statusFont.setPointSizeF(qMax(7.5, QApplication::font().pointSizeF() - 1.0));
    m_statusLabel->setFont(statusFont);
    layout->addWidget(m_statusLabel);
    layout->addStretch(1);

    retranslateUi();

    auto *settings = m_app->settings();
    auto *accounts = m_app->accounts();
    connect(m_app, &AppController::downloadChanged, this, &OverviewPage::refresh);
    connect(m_app, &AppController::launchErrorChanged, this, &OverviewPage::refresh);
    connect(m_app, &AppController::installErrorChanged, this, &OverviewPage::refresh);
    connect(m_app, &AppController::installCanceledChanged, this, &OverviewPage::refresh);
    connect(m_app, &AppController::activeInstanceChanged, this, &OverviewPage::refresh);
    connect(m_app, &AppController::activeInstanceJavaChanged, this, &OverviewPage::refresh);
    connect(m_app, &AppController::javaStatusChanged, this, &OverviewPage::refresh);
    connect(m_app, &AppController::launchingChanged, this, &OverviewPage::refresh);
    connect(m_app, &AppController::gameRunningChanged, this, &OverviewPage::refresh);
    connect(m_app, &AppController::statusMessageChanged, this, &OverviewPage::refresh);
    connect(m_app, &AppController::uiLanguageChanged, this, &OverviewPage::retranslateUi);
    connect(m_app->installer(), &VersionInstaller::runningChanged, this, &OverviewPage::refresh);
    connect(m_app->installer(), &VersionInstaller::stageChanged, this, &OverviewPage::refresh);
    connect(m_app->installer(), &VersionInstaller::detailChanged, this, &OverviewPage::refresh);
    connect(m_app->instances(), &QAbstractItemModel::modelReset, this, &OverviewPage::refresh);
    connect(m_app->instances(), &InstanceManager::countChanged, this, &OverviewPage::refresh);
    connect(m_app->java(), &JavaDetector::detectingChanged, this, &OverviewPage::refresh);
    connect(m_app->java(), &JavaDetector::installationsChanged, this, &OverviewPage::refresh);
    connect(m_app->versions(), &VersionCatalog::versionsChanged, this, &OverviewPage::refresh);
    connect(m_app->versions(), &VersionCatalog::latestChanged, this, &OverviewPage::refresh);
    connect(accounts, &AccountManager::accountChanged, this, &OverviewPage::refresh);
    connect(accounts, &AccountManager::signingInChanged, this, &OverviewPage::refresh);
    connect(accounts, &AccountManager::clientIdConfiguredChanged, this, &OverviewPage::refresh);
    connect(accounts, &AccountManager::statusChanged, this, &OverviewPage::refresh);
    refresh();
}

QString OverviewPage::typeLabel(const QString &type) const
{
    if (type.isEmpty())
        return QString();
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

void OverviewPage::retranslateUi()
{
    m_header->setHeader(tr("Overview"), tr("Your Minecraft installation at a glance."));
    m_emptyState->setContent(QStringLiteral("applications-games"), tr("No Minecraft instances yet"),
                             tr("Install an official Minecraft: Java Edition version to create your first isolated game instance."),
                             tr("Install Minecraft"));
    m_stopButton->setText(tr("Stop"));
    m_folderButton->setText(tr("Folder"));
    m_javaTitle->setText(tr("Java runtime"));
    m_javaSettingsButton->setText(tr("Java settings"));
    m_detectButton->setText(tr("Detect again"));
    m_accountSettingsButton->setText(tr("Account settings"));
    m_signInButton->setText(tr("Sign in"));
    m_dataTitle->setText(tr("Launcher data"));
    m_openDataButton->setText(tr("Open data folder"));
    refresh();
}

void OverviewPage::refresh()
{
    m_launchBanner->setMessage(m_app->launchError(),
                               m_app->launchError().isEmpty() ? QString() : tr("Open log"),
                               QStringLiteral("critical"));
    const bool installerRunning = m_app->installer()->isRunning();
    m_download->setProgress(m_app->downloadActive(), m_app->downloadTitle(),
                            m_app->downloadDetail(), m_app->downloadProgress(),
                            tr("Cancel"), m_app->downloadPaused(),
                            m_app->downloadSpeed(), m_app->downloadEta(),
                            m_app->downloadProgress() >= 0.0);
    m_installBanner->setMessage(
        installerRunning
            ? QStringLiteral("%1 — %2").arg(m_app->installer()->stage(), m_app->installer()->detail())
            : QString(),
        installerRunning ? tr("Show details") : QString(), QStringLiteral("info"));

    const int instanceCount = m_app->instances()->count();
    const QVariantMap active = m_app->activeInstance();
    const bool hasActive = !active.isEmpty() && !active.value(QStringLiteral("instanceId")).toString().isEmpty();
    m_emptyCard->setVisible(instanceCount == 0);
    m_activeCard->setVisible(instanceCount > 0 && hasActive);

    // Empty state's action text is set on retranslation.
    if (m_emptyCard->isVisible()) {
        m_emptyState->setContent(QStringLiteral("applications-games"), tr("No Minecraft instances yet"),
                                 tr("Install an official Minecraft: Java Edition version to create your first isolated game instance."),
                                 tr("Install Minecraft"));
    }

    if (hasActive) {
        const QString name = active.value(QStringLiteral("name")).toString();
        m_activeName->setText(name.isEmpty() ? tr("Unnamed instance") : name);
        m_activePill->setPill(typeLabel(active.value(QStringLiteral("versionType")).toString()),
                              QStringLiteral("neutral"));
        const QString lastPlayed = active.value(QStringLiteral("lastPlayedText")).toString();
        m_activeMeta->setText(tr("Minecraft %1 · Last played: %2")
                                  .arg(active.value(QStringLiteral("versionId")).toString(),
                                       lastPlayed.isEmpty() ? tr("never") : lastPlayed));
        m_activePath->setFullText(active.value(QStringLiteral("gameDir")).toString());
        m_launchingLabel->setVisible(m_app->launching());
        m_launchingLabel->setText(m_app->launching() ? tr("Starting…") : QString());
        m_stopButton->setVisible(m_app->gameRunning());
        m_playButton->setVisible(!m_app->gameRunning());
        m_playButton->setText(m_app->launching() ? tr("Starting…") : tr("Play"));
        m_playButton->setEnabled(!m_app->launching() && m_app->accounts()->canPlay()
                                 && m_app->activeInstanceJava().value(QStringLiteral("ready")).toBool());
    }

    m_summaryRow->setVisible(instanceCount > 0);
    const QVariantMap activeJava = m_app->activeInstanceJava();
    const bool javaOk = activeJava.value(QStringLiteral("ready")).toBool();
    m_javaIcon->setRole(javaOk ? QStringLiteral("positive") : QStringLiteral("warning"));
    m_javaSummary->setFullText(activeJava.value(QStringLiteral("summary")).toString());
    m_javaDetail->setText(activeJava.value(QStringLiteral("detail")).toString());
    m_javaDetail->setVisible(!activeJava.value(QStringLiteral("detail")).toString().isEmpty());
    m_javaPill->setPill(javaOk ? tr("Ready") : tr("Unavailable"),
                        javaOk ? QStringLiteral("positive") : QStringLiteral("warning"),
                        javaOk ? QStringLiteral("dialog-ok-apply") : QStringLiteral("dialog-warning"));
    m_detectButton->setEnabled(!m_app->java()->isDetecting());

    auto *accounts = m_app->accounts();
    const bool signedIn = accounts->signedIn();
    m_accountIcon->setRole(signedIn ? QStringLiteral("positive") : QStringLiteral("warning"));
    QString accountTitle;
    if (!signedIn)
        accountTitle = tr("Microsoft account");
    else if (accounts->offlineMode())
        accountTitle = tr("Offline session");
    else if (accounts->thirdPartyAccount())
        accountTitle = tr("Third party account");
    else
        accountTitle = tr("Microsoft account");
    m_accountTitle->setText(accountTitle);
    m_accountName->setFullText(signedIn ? accounts->playerName() : tr("Not signed in"));
    QString accountDetail;
    if (signedIn) {
        if (accounts->offlineMode())
            accountDetail = tr("Local session, no online features");
        else if (accounts->thirdPartyAccount())
            accountDetail = tr("Third party account");
        else if (accounts->ownsMinecraft())
            accountDetail = tr("Java Edition ownership verified");
        else
            accountDetail = tr("Ownership not verified");
    } else {
        accountDetail = accounts->clientIdConfigured()
                            ? tr("Sign in to launch online")
                            : tr("Microsoft sign-in not configured");
    }
    m_accountDetail->setFullText(accountDetail);
    m_accountDetail->setTone(signedIn && !accounts->canPlay() ? QStringLiteral("warning")
                                                              : QStringLiteral("muted"));
    m_accountPill->setPill(signedIn ? tr("Signed in") : tr("Signed out"),
                           signedIn ? QStringLiteral("positive") : QStringLiteral("neutral"));
    m_signInButton->setVisible(!signedIn);
    m_signInButton->setEnabled(accounts->clientIdConfigured());

    const bool dataVisible = instanceCount > 0 || m_app->versions()->hasData();
    m_dataCard->setVisible(dataVisible);
    m_dataSummary->setFullText(
        tr("%1 instance(s) · %2")
            .arg(instanceCount)
            .arg(m_app->versions()->hasData()
                     ? tr("Latest release %1").arg(m_app->versions()->latestRelease())
                     : tr("Version list not loaded")));

    const QString status = m_app->statusMessage();
    m_statusLabel->setFullText(status);
    m_statusLabel->setVisible(!status.isEmpty());
}
