#pragma once

#include <QMainWindow>
#include <QStringList>

class AppController;
class ActivityBar;
class AppButton;
class ElidedLabel;
class QPushButton;
class QSystemTrayIcon;
class QMenu;
class QAction;
class AppDialog;
class IconLabel;
class NavButton;
class QLabel;
class QStackedWidget;
class QVBoxLayout;
class InstancesPage;
class ModsPage;
class OverviewPage;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(AppController *app, QWidget *parent = nullptr);

    void navigate(const QString &pageName);
    void openDialog(const QString &dialogName);
    void openInstallDialogWith(const QString &arg);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void retranslateUi();
    void refreshSidebar();
    void updateActivityBar();
    void showProfileDialog();
    void rebuildProfileDialog();
    void applyTheme();
    void setupTray();
    void updateTrayText();
    void updateTaskbarProgress();
    void showNotification(const QString &title, const QString &message);

    AppController *m_app = nullptr;

    QWidget *m_root = nullptr;
    QStackedWidget *m_stack = nullptr;
    QStringList m_pageOrder;
    QString m_currentPage = QStringLiteral("overview");
    bool m_allowClose = false;
    bool m_gameWasRunning = false;
    bool m_trayHintShown = false;
    bool m_trayQuitRequested = false;
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_trayMenu = nullptr;
    QAction *m_trayShowAction = nullptr;
    QAction *m_trayQuitAction = nullptr;

    QLabel *m_brandTitle = nullptr;
    QLabel *m_brandSubtitle = nullptr;
    QList<NavButton *> m_navByPage;
    QList<QLabel *> m_sectionLabels;

    QPushButton *m_accountRow = nullptr;
    IconLabel *m_accountIcon = nullptr;
    ElidedLabel *m_accountName = nullptr;
    ElidedLabel *m_accountDetail = nullptr;

    QPushButton *m_javaRow = nullptr;
    IconLabel *m_javaIcon = nullptr;
    ElidedLabel *m_javaSummary = nullptr;
    ElidedLabel *m_javaCaption = nullptr;

    QLabel *m_versionLabel = nullptr;
    ActivityBar *m_activityBar = nullptr;

    OverviewPage *m_overviewPage = nullptr;
    InstancesPage *m_instancesPage = nullptr;
    ModsPage *m_modsPage = nullptr;

    AppDialog *m_profileDialog = nullptr;
    QLabel *m_profileTitle = nullptr;
    QLabel *m_profileDescription = nullptr;
    QVBoxLayout *m_profileLayout = nullptr;
    AppButton *m_profileCancel = nullptr;

    AppDialog *m_quitDialog = nullptr;
    QLabel *m_quitTitle = nullptr;
    QLabel *m_quitDescription = nullptr;
    AppButton *m_quitCancel = nullptr;
    AppButton *m_quitConfirm = nullptr;
};
