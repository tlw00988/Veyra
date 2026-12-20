#include "ui/MainWindow.h"

#include "core/InstanceManager.h"
#include "core/JavaDetector.h"
#include "core/Settings.h"
#include "core/auth/AccountManager.h"
#include "core/launch/GameLauncher.h"
#include "core/minecraft/VersionInstaller.h"
#include "ui/AppController.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"
#include "ui/pages/AccountsPage.h"
#include "ui/pages/DatapacksPage.h"
#include "ui/pages/InstancesPage.h"
#include "ui/pages/ModsPage.h"
#include "ui/pages/OverviewPage.h"
#include "ui/pages/ResourcePacksPage.h"
#include "ui/pages/SettingsPage.h"
#include "ui/pages/ShaderPacksPage.h"

#include <QApplication>
#include <QAction>
#include <QCloseEvent>
#include <QMenu>
#include <QSystemTrayIcon>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QShortcut>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {

QPushButton *makeSidebarRow(QWidget *parent, IconLabel **outIcon, ElidedLabel **outTitle,
                            ElidedLabel **outDetail)
{
    auto *row = new QPushButton(parent);
    row->setObjectName(QStringLiteral("sidebarItem"));
    row->setCursor(Qt::PointingHandCursor);
    row->setFixedHeight(48);
    row->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(8, 4, 8, 4);
    layout->setSpacing(9);
    auto *icon = new IconLabel(QStringLiteral("user-identity"), 18, QStringLiteral("muted"), row);
    layout->addWidget(icon);
    auto *column = new QVBoxLayout;
    column->setSpacing(0);
    auto *title = new ElidedLabel(QString(), Qt::ElideRight, row);
    title->setTone(QStringLiteral("text"));
    auto *detail = new ElidedLabel(QString(), Qt::ElideRight, row);
    detail->setTone(QStringLiteral("muted"));
    QFont small = detail->font();
    small.setPointSizeF(qMax(7.5, QApplication::font().pointSizeF() - 1.0));
    title->setFont(small);
    detail->setFont(small);
    column->addWidget(title);
    column->addWidget(detail);
    layout->addLayout(column, 1);
    *outIcon = icon;
    *outTitle = title;
    *outDetail = detail;
    return row;
}

} // namespace

MainWindow::MainWindow(AppController *app, QWidget *parent)
    : QMainWindow(parent)
    , m_app(app)
{
    setWindowTitle(tr("Veyra Launcher"));
    resize(1180, 760);
    setMinimumSize(920, 600);

    m_pageOrder = { QStringLiteral("overview"), QStringLiteral("instances"), QStringLiteral("mods"),
                    QStringLiteral("resourcepacks"), QStringLiteral("datapacks"),
                    QStringLiteral("shaderpacks"), QStringLiteral("accounts"),
                    QStringLiteral("settings") };

    m_root = new QWidget(this);
    m_root->setObjectName(QStringLiteral("mainRoot"));
    setCentralWidget(m_root);
    auto *rootLayout = new QHBoxLayout(m_root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // Sidebar.
    auto *sidebar = new QFrame(m_root);
    sidebar->setObjectName(QStringLiteral("sidebar"));
    sidebar->setFixedWidth(Theme::instance() ? Theme::instance()->sidebarWidth() : 232);
    rootLayout->addWidget(sidebar);
    auto *sideLayout = new QVBoxLayout(sidebar);
    sideLayout->setContentsMargins(14, 14, 14, 12);
    sideLayout->setSpacing(2);

    auto *brandRow = new QHBoxLayout;
    brandRow->setContentsMargins(6, 6, 0, 14);
    brandRow->setSpacing(10);
    brandRow->addWidget(new IconLabel(QStringLiteral("applications-games"), 28,
                                      QStringLiteral("accent"), sidebar));
    auto *brandCol = new QVBoxLayout;
    brandCol->setSpacing(0);
    m_brandTitle = new QLabel(sidebar);
    QFont brandFont = m_brandTitle->font();
    brandFont.setPointSizeF(qMax(10.0, QApplication::font().pointSizeF() + 2.0));
    brandFont.setWeight(QFont::DemiBold);
    m_brandTitle->setFont(brandFont);
    m_brandSubtitle = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, false, sidebar);
    brandCol->addWidget(m_brandTitle);
    brandCol->addWidget(m_brandSubtitle);
    brandRow->addLayout(brandCol, 1);
    sideLayout->addLayout(brandRow);

    struct NavEntry {
        QString page;
        QString icon;
        int section; // 0 = main, 1 = content, 2 = system
    };
    const QList<NavEntry> navEntries = {
        { QStringLiteral("overview"), QStringLiteral("go-home"), 0 },
        { QStringLiteral("instances"), QStringLiteral("view-grid"), 0 },
        { QStringLiteral("mods"), QStringLiteral("system-search"), 1 },
        { QStringLiteral("resourcepacks"), QStringLiteral("document-import"), 1 },
        { QStringLiteral("datapacks"), QStringLiteral("drive-harddisk"), 1 },
        { QStringLiteral("shaderpacks"), QStringLiteral("applications-graphics"), 1 },
        { QStringLiteral("accounts"), QStringLiteral("system-users"), 2 },
        { QStringLiteral("settings"), QStringLiteral("settings-configure"), 2 },
    };
    m_navByPage = QList<NavButton *>(m_pageOrder.size(), nullptr);
    int currentSection = 0;
    for (const NavEntry &entry : navEntries) {
        if (entry.section != currentSection) {
            currentSection = entry.section;
            auto *caption = makeLabel(QString(), QStringLiteral("faint"), QString(), -1.0, false, sidebar);
            caption->setObjectName(QStringLiteral("sidebarSection"));
            sideLayout->addWidget(caption);
            m_sectionLabels.append(caption);
        }
        auto *button = new NavButton(QString(), entry.icon, sidebar);
        const QString page = entry.page;
        connect(button, &QPushButton::clicked, this, [this, page] { navigate(page); });
        sideLayout->addWidget(button);
        m_navByPage[m_pageOrder.indexOf(page)] = button;
    }

    sideLayout->addStretch(1);

    auto *summaryCard = new QFrame(sidebar);
    summaryCard->setObjectName(QStringLiteral("sidebarCard"));
    auto *summaryLayout = new QVBoxLayout(summaryCard);
    summaryLayout->setContentsMargins(4, 4, 4, 4);
    summaryLayout->setSpacing(0);
    m_accountRow = makeSidebarRow(summaryCard, &m_accountIcon, &m_accountName, &m_accountDetail);
    connect(m_accountRow, &QPushButton::clicked, this,
            [this] { navigate(QStringLiteral("accounts")); });
    summaryLayout->addWidget(m_accountRow);
    auto *summaryDivider = makeDivider(summaryCard);
    summaryDivider->setContentsMargins(8, 0, 8, 0);
    auto *dividerHost = new QVBoxLayout;
    dividerHost->setContentsMargins(8, 0, 8, 0);
    dividerHost->addWidget(summaryDivider);
    summaryLayout->addLayout(dividerHost);
    m_javaRow = makeSidebarRow(summaryCard, &m_javaIcon, &m_javaSummary, &m_javaCaption);
    m_javaSummary->setFullText(QString());
    connect(m_javaRow, &QPushButton::clicked, this,
            [this] { navigate(QStringLiteral("settings")); });
    summaryLayout->addWidget(m_javaRow);
    sideLayout->addWidget(summaryCard);

    m_versionLabel = makeLabel(QString(), QStringLiteral("faint"), QString(), -1.0, false, sidebar);
    m_versionLabel->setContentsMargins(8, 8, 0, 0);
    sideLayout->addWidget(m_versionLabel);

    // Right side: stacked pages + activity bar.
    auto *right = new QWidget(m_root);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(0);
    m_stack = new QStackedWidget(right);
    rightLayout->addWidget(m_stack, 1);

    m_overviewPage = new OverviewPage(m_app, m_stack);
    m_instancesPage = new InstancesPage(m_app, m_stack);
    m_modsPage = new ModsPage(m_app, m_stack);
    auto *resourcePage = new ResourcePacksPage(m_app, m_stack);
    auto *datapacksPage = new DatapacksPage(m_app, m_stack);
    auto *shaderPage = new ShaderPacksPage(m_app, m_stack);
    auto *accountsPage = new AccountsPage(m_app, m_stack);
    auto *settingsPage = new SettingsPage(m_app, m_stack);

    QList<QWidget *> pages = { m_overviewPage, m_instancesPage, m_modsPage, resourcePage,
                               datapacksPage, shaderPage, accountsPage, settingsPage };
    for (QWidget *page : pages)
        m_stack->addWidget(page);

    connect(m_overviewPage, &OverviewPage::navigateRequested, this, &MainWindow::navigate);
    connect(m_instancesPage, &InstancesPage::navigateRequested, this, &MainWindow::navigate);
    connect(m_modsPage, &ModsPage::navigateRequested, this, &MainWindow::navigate);
    connect(resourcePage, &ResourcePacksPage::navigateRequested, this, &MainWindow::navigate);
    connect(datapacksPage, &DatapacksPage::navigateRequested, this, &MainWindow::navigate);
    connect(shaderPage, &ShaderPacksPage::navigateRequested, this, &MainWindow::navigate);
    connect(accountsPage, &AccountsPage::navigateRequested, this, &MainWindow::navigate);

    m_activityBar = new ActivityBar(right);
    rightLayout->addWidget(m_activityBar);
    m_activityBar->setVisible(false);
    connect(m_activityBar, &ActivityBar::pauseClicked, this, [this] {
        if (m_app->downloadPaused())
            m_app->resumeDownload();
        else
            m_app->pauseDownload();
    });
    rootLayout->addWidget(right, 1);

    // Shortcuts.
    const QList<QPair<QString, QString>> shortcuts = {
        { QStringLiteral("Ctrl+1"), QStringLiteral("overview") },
        { QStringLiteral("Ctrl+2"), QStringLiteral("instances") },
        { QStringLiteral("Ctrl+3"), QStringLiteral("mods") },
        { QStringLiteral("Ctrl+4"), QStringLiteral("accounts") },
        { QStringLiteral("Ctrl+5"), QStringLiteral("settings") },
    };
    for (const auto &entry : shortcuts) {
        auto *shortcut = new QShortcut(QKeySequence(entry.first), this);
        const QString page = entry.second;
        connect(shortcut, &QShortcut::activated, this, [this, page] { navigate(page); });
    }

    // Dialogs.
    m_profileDialog = new AppDialog(QString(), this);
    m_profileDialog->resize(420, 320);
    m_profileTitle = makeHeadingLabel(QString(), m_profileDialog);
    m_profileDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true, m_profileDialog);
    m_profileDialog->body()->addWidget(m_profileTitle);
    m_profileDialog->body()->addWidget(m_profileDescription);
    m_profileLayout = new QVBoxLayout;
    m_profileLayout->setSpacing(4);
    m_profileDialog->body()->addLayout(m_profileLayout);
    m_profileDialog->body()->addStretch(1);
    m_profileDialog->footer()->addStretch(1);
    m_profileCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_profileDialog);
    m_profileDialog->footer()->addWidget(m_profileCancel);
    connect(m_profileCancel, &QPushButton::clicked, m_profileDialog, &QDialog::close);

    m_quitDialog = new AppDialog(QString(), this);
    m_quitDialog->resize(480, 240);
    m_quitTitle = makeHeadingLabel(QString(), m_quitDialog);
    m_quitDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true, m_quitDialog);
    m_quitDialog->body()->addWidget(m_quitTitle);
    m_quitDialog->body()->addWidget(m_quitDescription);
    m_quitDialog->body()->addStretch(1);
    m_quitDialog->footer()->addStretch(1);
    m_quitCancel = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_quitDialog);
    m_quitConfirm = new AppButton(QString(), QString(), QStringLiteral("destructive"), m_quitDialog);
    m_quitDialog->footer()->addWidget(m_quitCancel);
    m_quitDialog->footer()->addWidget(m_quitConfirm);
    connect(m_quitCancel, &QPushButton::clicked, m_quitDialog, &QDialog::close);
    connect(m_quitConfirm, &QPushButton::clicked, this, [this] {
        if (m_app->gameRunning())
            m_app->stopGame();
        else
            m_app->cancelInstall();
        m_allowClose = true;
        m_quitDialog->close();
        close();
    });

    setupTray();

    // Connections.
    connect(m_app, &AppController::uiLanguageChanged, this, &MainWindow::retranslateUi);
    connect(m_app, &AppController::activeInstanceChanged, this, &MainWindow::refreshSidebar);
    connect(m_app, &AppController::activeInstanceJavaChanged, this, &MainWindow::refreshSidebar);
    connect(m_app, &AppController::javaStatusChanged, this, &MainWindow::refreshSidebar);
    connect(m_app, &AppController::launchingChanged, this, &MainWindow::refreshSidebar);
    connect(m_app, &AppController::gameRunningChanged, this, &MainWindow::refreshSidebar);
    connect(m_app, &AppController::downloadChanged, this, &MainWindow::updateActivityBar);
    connect(m_app->accounts(), &AccountManager::accountChanged, this, &MainWindow::refreshSidebar);
    connect(m_app->accounts(), &AccountManager::signingInChanged, this, &MainWindow::refreshSidebar);
    connect(m_app->accounts(), &AccountManager::yggdrasilProfilesChanged, this,
            &MainWindow::showProfileDialog);
    connect(m_app->java(), &JavaDetector::installationsChanged, this, &MainWindow::refreshSidebar);
    connect(m_app, &AppController::installStarted, this,
            [this] { navigate(QStringLiteral("instances")); });
    connect(m_app, &AppController::installCompleted, this,
            [this](const QString &) {
                navigate(QStringLiteral("instances"));
                showNotification(tr("Installation finished"), tr("Minecraft was installed successfully."));
            });
    connect(m_app, &AppController::gameRunningChanged, this, [this] {
        const bool running = m_app->gameRunning();
        if (running && !m_gameWasRunning) {
            showNotification(tr("Minecraft is running"), tr("The game was started."));
        } else if (!running && m_gameWasRunning) {
            const QString error = m_app->launchError();
            if (error.isEmpty()) {
                showNotification(tr("Minecraft exited"), tr("The game exited normally."));
            } else {
                showNotification(tr("Minecraft exited"), error);
                m_app->refreshLogBrowser();
            }
            QApplication::alert(this);
        }
        m_gameWasRunning = running;
        updateTaskbarProgress();
    });
    connect(m_app, &AppController::downloadChanged, this, [this] {
        updateActivityBar();
        updateTaskbarProgress();
    });
    connect(m_app, &AppController::launchErrorChanged, this, [this] {
        m_activityBar->setVisible(m_app->downloadActive());
        updateTaskbarProgress();
    });
    if (Theme::instance())
        connect(Theme::instance(), &Theme::themeChanged, this, &MainWindow::applyTheme);

    applyTheme();
    retranslateUi();

    const QString saved = m_app->settings()->lastPage();
    navigate(m_pageOrder.contains(saved) ? saved : QStringLiteral("overview"));
}

void MainWindow::applyTheme()
{
    if (Theme::instance())
        qApp->setStyleSheet(UiUtil::buildStyleSheet(Theme::instance()));
}

void MainWindow::navigate(const QString &pageName)
{
    if (!m_pageOrder.contains(pageName))
        return;
    m_currentPage = pageName;
    const int pageIndex = m_pageOrder.indexOf(pageName);
    m_stack->setCurrentIndex(pageIndex);
    for (int i = 0; i < m_navByPage.size(); ++i) {
        if (NavButton *button = m_navByPage.at(i))
            button->setSelected(i == pageIndex);
    }
    // Keep keyboard focus on the active entry so no other nav button looks
    // hovered just because it received the initial focus.
    if (NavButton *nav = m_navByPage.value(pageIndex))
        nav->setFocus(Qt::OtherFocusReason);
    m_app->settings()->setLastPage(pageName);
}

void MainWindow::openDialog(const QString &dialogName)
{
    if (dialogName == QLatin1String("install"))
        m_instancesPage->openInstallDialog();
    else if (dialogName == QLatin1String("modpack"))
        m_instancesPage->openDialog(QStringLiteral("modpack"));
    else if (dialogName == QLatin1String("loaderlog"))
        m_modsPage->openDialog(QStringLiteral("loaderlog"));
    else if (dialogName == QLatin1String("moddetails"))
        m_modsPage->openDialog(QStringLiteral("moddetails"));
    else if (dialogName == QLatin1String("quickplay"))
        m_instancesPage->openDialog(QStringLiteral("quickplay"));
    else if (dialogName == QLatin1String("mrpack"))
        m_instancesPage->openDialog(QStringLiteral("mrpack"));
}

void MainWindow::openInstallDialogWith(const QString &arg)
{
    m_instancesPage->openInstallDialogWith(arg);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_allowClose || m_trayQuitRequested) {
        event->accept();
        return;
    }
    if (m_app->settings()->minimizeToTray() && m_tray && m_tray->isVisible()) {
        event->ignore();
        hide();
        if (!m_trayHintShown) {
            m_trayHintShown = true;
            showNotification(tr("Veyra is still running"),
                             tr("The launcher was minimized to the system tray."));
        }
        return;
    }
    if (!m_app->gameRunning() && !m_app->installer()->isRunning()) {
        event->accept();
        return;
    }
    event->ignore();
    m_quitTitle->setText(m_app->gameRunning() ? tr("Minecraft is running")
                                              : tr("Installation in progress"));
    m_quitDescription->setText(
        m_app->gameRunning()
            ? tr("Closing Veyra will stop the Minecraft process. Quit anyway?")
            : tr("Closing Veyra will cancel the current installation. Quit anyway?"));
    m_quitConfirm->setText(m_app->gameRunning() ? tr("Stop game and quit")
                                                : tr("Cancel installation and quit"));
    m_quitDialog->show();
}

void MainWindow::showProfileDialog()
{
    if (m_app->accounts()->yggdrasilProfiles().isEmpty())
        return;
    rebuildProfileDialog();
    m_profileDialog->show();
}

void MainWindow::rebuildProfileDialog()
{
    UiUtil::clearLayout(m_profileLayout);
    const QVariantList profiles = m_app->accounts()->yggdrasilProfiles();
    int index = 0;
    for (const QVariant &value : profiles) {
        const QVariantMap data = value.toMap();
        auto *row = new ListRow(index % 2 == 1, m_profileDialog);
        row->row()->addWidget(new IconLabel(QStringLiteral("user-identity"), 18,
                                            QStringLiteral("accent"), row));
        auto *name = makeLabel(data.value(QStringLiteral("name")).toString());
        name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        row->row()->addWidget(name, 1);
        auto *use = new AppButton(tr("Use"), QString(), QStringLiteral("primary"), row);
        const QString id = data.value(QStringLiteral("id")).toString();
        connect(use, &QPushButton::clicked, this, [this, id] {
            m_profileDialog->close();
            m_app->accounts()->selectYggdrasilProfile(id);
        });
        row->row()->addWidget(use);
        m_profileLayout->addWidget(row);
        ++index;
    }
}

void MainWindow::refreshSidebar()
{
    auto *accounts = m_app->accounts();
    const bool signedIn = accounts->signedIn();
    m_accountIcon->setRole(signedIn ? QStringLiteral("positive") : QStringLiteral("muted"));
    m_accountName->setFullText(signedIn ? accounts->playerName() : tr("Not signed in"));
    QString detail;
    if (!signedIn) {
        detail = tr("Microsoft account");
    } else if (accounts->offlineMode()) {
        detail = tr("Offline session");
    } else if (accounts->thirdPartyAccount()) {
        detail = tr("Third party account");
    } else if (accounts->ownsMinecraft()) {
        detail = tr("Java Edition verified");
    } else {
        detail = tr("Ownership not verified");
    }
    m_accountDetail->setFullText(detail);

    const QVariantMap activeJava = m_app->activeInstanceJava();
    const bool javaReady = activeJava.value(QStringLiteral("ready")).toBool();
    m_javaIcon->setRole(javaReady ? QStringLiteral("positive") : QStringLiteral("warning"));
    const QString summary = activeJava.value(QStringLiteral("summary")).toString();
    m_javaSummary->setFullText(summary.isEmpty() ? m_app->javaSummary() : summary);
    m_javaCaption->setFullText(tr("Java runtime"));
}

void MainWindow::updateActivityBar()
{
    const bool active = m_app->downloadActive();
    m_activityBar->setVisible(active);
    if (active)
        m_activityBar->setState(m_app->downloadTitle(), m_app->downloadDetail(),
                                m_app->downloadProgress(), m_app->downloadPaused(),
                                m_app->downloadSpeed(), m_app->downloadEta(),
                                m_app->downloadProgress() >= 0.0);
}

void MainWindow::retranslateUi()
{
    m_brandTitle->setText(tr("Veyra"));
    m_brandSubtitle->setText(tr("Launcher"));
    const QStringList navLabels = {
        tr("Overview"), tr("Instances"), tr("Mods"), tr("Resource packs"),
        tr("Data packs"), tr("Shader packs"), tr("Accounts"), tr("Settings")
    };
    for (int i = 0; i < m_navByPage.size(); ++i) {
        if (NavButton *button = m_navByPage.at(i))
            button->setText(navLabels.value(i));
    }
    const QStringList sections = { tr("Content"), tr("System") };
    for (int i = 0; i < m_sectionLabels.size(); ++i)
        m_sectionLabels.at(i)->setText(sections.value(i));
    m_versionLabel->setText(tr("Veyra %1").arg(m_app->appVersion()));
    m_profileTitle->setText(tr("Choose a character"));
    m_profileDescription->setText(
        tr("The account has several characters. Choose the one that should be used."));
    m_profileDialog->setTitle(tr("Choose a character"));
    m_profileCancel->setText(tr("Cancel"));
    m_quitDialog->setTitle(tr("Close Veyra?"));
    m_quitCancel->setText(tr("Cancel"));
    if (m_trayShowAction)
        m_trayShowAction->setText(tr("Show Veyra"));
    if (m_trayQuitAction)
        m_trayQuitAction->setText(tr("Quit Veyra"));
    refreshSidebar();
    updateTrayText();
    updateTaskbarProgress();
}

void MainWindow::setupTray()
{
    m_tray = new QSystemTrayIcon(this);
    const QColor accent = UiUtil::colorForRole(QStringLiteral("accent"));
    m_tray->setIcon(QIcon(UiUtil::tintedPixmap(QStringLiteral("applications-games"), accent, 32)));
    m_trayMenu = new QMenu(this);
    m_trayShowAction = m_trayMenu->addAction(QString());
    m_trayQuitAction = m_trayMenu->addAction(QString());
    connect(m_trayShowAction, &QAction::triggered, this, [this] {
        showNormal();
        raise();
        activateWindow();
    });
    connect(m_trayQuitAction, &QAction::triggered, this, [this] {
        m_trayQuitRequested = true;
        m_allowClose = true;
        if (m_app->gameRunning())
            m_app->stopGame();
        if (m_app->installer()->isRunning())
            m_app->cancelInstall();
        qApp->quit();
    });
    m_tray->setContextMenu(m_trayMenu);
    connect(m_tray, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
                    if (isVisible()) {
                        showNormal();
                        raise();
                        activateWindow();
                    } else {
                        showNormal();
                        raise();
                        activateWindow();
                    }
                }
            });
    m_tray->show();
    updateTrayText();
}

void MainWindow::updateTrayText()
{
    if (!m_tray)
        return;
    QString tooltip = tr("Veyra Launcher");
    if (m_app->gameRunning())
        tooltip += QStringLiteral(" — ") + tr("Minecraft is running");
    else if (m_app->downloadActive()) {
        tooltip += QStringLiteral(" — ") + m_app->downloadTitle();
        if (m_app->downloadProgress() >= 0.0)
            tooltip += QStringLiteral(" %1%").arg(int(m_app->downloadProgress() * 100.0));
    }
    m_tray->setToolTip(tooltip);
}

void MainWindow::updateTaskbarProgress()
{
    const bool showProgress = m_app->settings()->taskbarProgress()
                              && m_app->downloadActive()
                              && m_app->downloadProgress() >= 0.0;
    const int percent = showProgress ? int(qBound(0.0, m_app->downloadProgress(), 1.0) * 100.0)
                                     : -1;
    setProperty("taskbarProgress", percent);
    const QString base = tr("Veyra Launcher");
    if (showProgress)
        setWindowTitle(tr("%1 — %2%").arg(base).arg(percent));
    else
        setWindowTitle(base);
    updateTrayText();
}

void MainWindow::showNotification(const QString &title, const QString &message)
{
    if (!m_app->settings()->notificationsEnabled() || !m_tray || !m_tray->isVisible()
        || !QSystemTrayIcon::supportsMessages()) {
        return;
    }
    m_tray->showMessage(title, message, m_tray->icon(), 5000);
}
