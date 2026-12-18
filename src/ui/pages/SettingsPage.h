#pragma once

#include <QScrollArea>

class AppController;
class AppButton;
class AppCard;
class ElidedLabel;
class MessageBanner;
class PageHeader;
class QComboBox;
class QLabel;
class QLineEdit;
class QCheckBox;
class QProgressBar;
class QSpinBox;
class QVBoxLayout;

class SettingsPage : public QScrollArea
{
    Q_OBJECT
public:
    explicit SettingsPage(AppController *app, QWidget *parent = nullptr);
    void retranslateUi();

private:
    void refresh();
    void refreshJavaList();
    void refreshLanguageCombo();

    AppController *m_app = nullptr;
    PageHeader *m_header = nullptr;

    AppCard *m_javaCard = nullptr;
    class IconLabel *m_javaIcon = nullptr;
    QLabel *m_javaTitle = nullptr;
    ElidedLabel *m_javaSummary = nullptr;
    QLabel *m_javaDetail = nullptr;
    QProgressBar *m_javaBusy = nullptr;
    class StatusPill *m_javaPill = nullptr;
    AppButton *m_detectButton = nullptr;
    AppButton *m_browseJavaButton = nullptr;
    AppButton *m_autoJavaButton = nullptr;
    QLabel *m_autoJavaTitle = nullptr;
    QLabel *m_autoJavaDescription = nullptr;
    class StatusPill *m_autoJavaPill = nullptr;
    MessageBanner *m_javaError = nullptr;
    QLabel *m_noJava = nullptr;
    QVBoxLayout *m_javaListLayout = nullptr;

    AppCard *m_storageCard = nullptr;
    QLabel *m_storageTitle = nullptr;
    QLabel *m_memoryTitle = nullptr;
    QLabel *m_memoryDescription = nullptr;
    QSpinBox *m_memorySpin = nullptr;
    QLabel *m_proxyTitle = nullptr;
    QLabel *m_proxyDescription = nullptr;
    QLineEdit *m_proxyField = nullptr;
    QLabel *m_jvmArgsTitle = nullptr;
    QLabel *m_jvmArgsDescription = nullptr;
    QLineEdit *m_jvmArgsField = nullptr;
    QLabel *m_gameArgsTitle = nullptr;
    QLabel *m_gameArgsDescription = nullptr;
    QLineEdit *m_gameArgsField = nullptr;
    QLabel *m_concurrencyTitle = nullptr;
    QLabel *m_concurrencyDescription = nullptr;
    QSpinBox *m_concurrencySpin = nullptr;
    QLabel *m_desktopTitle = nullptr;
    QCheckBox *m_trayCheck = nullptr;
    QCheckBox *m_notifyCheck = nullptr;
    QCheckBox *m_taskbarCheck = nullptr;
    QCheckBox *m_optimizeCheck = nullptr;
    QLabel *m_updatesTitle = nullptr;
    QCheckBox *m_scheduledCheck = nullptr;
    QSpinBox *m_intervalSpin = nullptr;
    QLabel *m_instancesDirTitle = nullptr;
    QLabel *m_instancesDirDescription = nullptr;
    ElidedLabel *m_instancesDirValue = nullptr;
    AppButton *m_openDataButton = nullptr;

    AppCard *m_msCard = nullptr;
    QLabel *m_msTitle = nullptr;
    QLabel *m_msDescription = nullptr;
    MessageBanner *m_msEnvBanner = nullptr;
    QLabel *m_clientIdTitle = nullptr;
    QLabel *m_clientIdDescription = nullptr;
    QLineEdit *m_clientIdField = nullptr;
    AppButton *m_saveClientIdButton = nullptr;
    class StatusPill *m_clientIdPill = nullptr;

    AppCard *m_languageCard = nullptr;
    QLabel *m_languageTitle = nullptr;
    QLabel *m_languageRowTitle = nullptr;
    QLabel *m_languageRowDescription = nullptr;
    QComboBox *m_languageCombo = nullptr;
    QLabel *m_appearanceTitle = nullptr;
    QLabel *m_colorSchemeTitle = nullptr;
    QLabel *m_colorSchemeDescription = nullptr;
    QFrame *m_accentSwatch = nullptr;
    class StatusPill *m_darkPill = nullptr;

    AppCard *m_aboutCard = nullptr;
    QLabel *m_aboutTitle = nullptr;
    QLabel *m_versionTitle = nullptr;
    QLabel *m_versionDescription = nullptr;
    QLabel *m_versionValue = nullptr;
    QLabel *m_platformTitle = nullptr;
    QLabel *m_platformDescription = nullptr;
    QLabel *m_platformValue = nullptr;
    QLabel *m_limitations = nullptr;
    AppButton *m_openConfigButton = nullptr;
    ElidedLabel *m_dataPathLabel = nullptr;
};
