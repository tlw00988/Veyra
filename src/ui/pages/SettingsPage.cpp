#include "ui/pages/SettingsPage.h"

#include "core/InstanceManager.h"
#include "core/JavaDetector.h"
#include "core/Settings.h"
#include "ui/AppController.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

#include <QComboBox>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QCheckBox>
#include <QProgressBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

SettingsPage::SettingsPage(AppController *app, QWidget *parent)
    : QScrollArea(parent)
    , m_app(app)
{
    QVBoxLayout *layout = nullptr;
    QWidget *content = UiUtil::setupScrollPage(this, &layout);

    m_header = new PageHeader(QString(), QString(), content);
    layout->addWidget(m_header);

    // Java card.
    m_javaCard = new AppCard(content);
    auto *javaHeaderRow = new QHBoxLayout;
    javaHeaderRow->setSpacing(12);
    m_javaIcon = new IconLabel(QStringLiteral("utilities-terminal"), 24,
                               QStringLiteral("warning"), m_javaCard);
    javaHeaderRow->addWidget(m_javaIcon, 0, Qt::AlignTop);
    auto *javaText = new QVBoxLayout;
    javaText->setSpacing(2);
    m_javaTitle = makeHeadingLabel(QString(), m_javaCard);
    m_javaSummary = new ElidedLabel(QString(), Qt::ElideRight, m_javaCard);
    m_javaDetail = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    javaText->addWidget(m_javaTitle);
    javaText->addWidget(m_javaSummary);
    javaText->addWidget(m_javaDetail);
    javaHeaderRow->addLayout(javaText, 1);
    m_javaBusy = new QProgressBar(m_javaCard);
    m_javaBusy->setRange(0, 0);
    m_javaBusy->setTextVisible(false);
    m_javaBusy->setFixedSize(28, 10);
    javaHeaderRow->addWidget(m_javaBusy);
    m_javaPill = new StatusPill(QString(), QStringLiteral("warning"), QString(), m_javaCard);
    javaHeaderRow->addWidget(m_javaPill, 0, Qt::AlignVCenter);
    m_javaCard->body()->addLayout(javaHeaderRow);

    auto *javaButtons = new QHBoxLayout;
    javaButtons->setSpacing(8);
    m_detectButton = new AppButton(QString(), QStringLiteral("view-refresh"),
                                   QStringLiteral("secondary"), m_javaCard);
    m_browseJavaButton = new AppButton(QString(), QStringLiteral("folder-open"),
                                       QStringLiteral("secondary"), m_javaCard);
    m_autoJavaButton = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_javaCard);
    javaButtons->addWidget(m_detectButton);
    javaButtons->addWidget(m_browseJavaButton);
    javaButtons->addStretch(1);
    javaButtons->addWidget(m_autoJavaButton);
    m_javaCard->body()->addLayout(javaButtons);

    m_javaCard->body()->addWidget(makeDivider(m_javaCard));

    auto *autoRow = new SettingRow(QString(), QString(), m_javaCard);
    m_autoJavaTitle = autoRow->findChildren<QLabel *>().value(0);
    m_autoJavaDescription = autoRow->findChildren<QLabel *>().value(1);
    m_autoJavaPill = new StatusPill(QString(), QStringLiteral("neutral"), QString(), autoRow);
    autoRow->addControl(m_autoJavaPill);
    m_javaCard->body()->addWidget(autoRow);

    m_javaError = new MessageBanner(QStringLiteral("critical"), m_javaCard);
    m_javaCard->body()->addWidget(m_javaError);
    m_noJava = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    m_javaCard->body()->addWidget(m_noJava);
    m_javaListLayout = new QVBoxLayout;
    m_javaListLayout->setSpacing(6);
    m_javaCard->body()->addLayout(m_javaListLayout);
    layout->addWidget(m_javaCard);

    connect(m_detectButton, &QPushButton::clicked, this, [this] { m_app->detectJava(); });
    connect(m_browseJavaButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Select Java executable"), QString(),
            tr("Java executable (java)") + QStringLiteral(";;") + tr("All files (*)"));
        if (!path.isEmpty())
            m_app->setJavaPath(path);
    });
    connect(m_autoJavaButton, &QPushButton::clicked, this, [this] { m_app->clearJavaPath(); });

    // Storage card.
    m_storageCard = new AppCard(content);
    m_storageTitle = makeHeadingLabel(QString(), m_storageCard);
    m_storageCard->body()->addWidget(m_storageTitle);

    auto *memoryRow = new SettingRow(QString(), QString(), m_storageCard);
    m_memoryTitle = memoryRow->findChildren<QLabel *>().value(0);
    m_memoryDescription = memoryRow->findChildren<QLabel *>().value(1);
    m_memorySpin = new QSpinBox(memoryRow);
    m_memorySpin->setRange(512, 65536);
    m_memorySpin->setSingleStep(512);
    m_memorySpin->setKeyboardTracking(false);
    m_memorySpin->setFixedWidth(150);
    memoryRow->addControl(m_memorySpin);
    m_storageCard->body()->addWidget(memoryRow);
    connect(m_memorySpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int value) { m_app->settings()->setMemoryMb(value); });

    auto *proxyRow = new SettingRow(QString(), QString(), m_storageCard);
    m_proxyTitle = proxyRow->findChildren<QLabel *>().value(0);
    m_proxyDescription = proxyRow->findChildren<QLabel *>().value(1);
    m_proxyField = new QLineEdit(proxyRow);
    m_proxyField->setPlaceholderText(QStringLiteral("http://…"));
    m_proxyField->setFixedWidth(320);
    proxyRow->addControl(m_proxyField);
    m_storageCard->body()->addWidget(proxyRow);
    connect(m_proxyField, &QLineEdit::editingFinished, this,
            [this] { m_app->settings()->setProxyUrl(m_proxyField->text().trimmed()); });

    auto addLineSetting = [this](const QString &placeholder, QLabel **title, QLabel **description,
                                 QLineEdit **field, const QString &initial) {
        auto *row = new SettingRow(QString(), QString(), m_storageCard);
        const QList<QLabel *> labels = row->findChildren<QLabel *>();
        *title = labels.value(0);
        *description = labels.value(1);
        *field = new QLineEdit(row);
        (*field)->setPlaceholderText(placeholder);
        (*field)->setFixedWidth(360);
        (*field)->setText(initial);
        row->addControl(*field);
        m_storageCard->body()->addWidget(row);
    };
    addLineSetting(QStringLiteral("-XX:+UseG1GC …"), &m_jvmArgsTitle, &m_jvmArgsDescription,
                   &m_jvmArgsField, m_app->settings()->customJvmArgs());
    connect(m_jvmArgsField, &QLineEdit::editingFinished, this, [this] {
        m_app->settings()->setCustomJvmArgs(m_jvmArgsField->text());
    });
    addLineSetting(QStringLiteral("--width 1280 …"), &m_gameArgsTitle, &m_gameArgsDescription,
                   &m_gameArgsField, m_app->settings()->customGameArgs());
    connect(m_gameArgsField, &QLineEdit::editingFinished, this, [this] {
        m_app->settings()->setCustomGameArgs(m_gameArgsField->text());
    });

    auto *concurrencyRow = new SettingRow(QString(), QString(), m_storageCard);
    const QList<QLabel *> concLabels = concurrencyRow->findChildren<QLabel *>();
    m_concurrencyTitle = concLabels.value(0);
    m_concurrencyDescription = concLabels.value(1);
    m_concurrencySpin = new QSpinBox(concurrencyRow);
    m_concurrencySpin->setRange(1, 16);
    m_concurrencySpin->setFixedWidth(100);
    concurrencyRow->addControl(m_concurrencySpin);
    m_storageCard->body()->addWidget(concurrencyRow);
    connect(m_concurrencySpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int value) { m_app->settings()->setDownloadConcurrency(value); });

    m_desktopTitle = makeHeadingLabel(QString(), m_storageCard);
    m_storageCard->body()->addWidget(m_desktopTitle);
    auto addCheck = [this](QCheckBox **check, const QString &text) {
        *check = new QCheckBox(text, m_storageCard);
        m_storageCard->body()->addWidget(*check);
    };
    addCheck(&m_trayCheck, QString());
    addCheck(&m_notifyCheck, QString());
    addCheck(&m_taskbarCheck, QString());
    addCheck(&m_optimizeCheck, QString());
    connect(m_trayCheck, &QCheckBox::toggled, this,
            [this](bool on) { m_app->settings()->setMinimizeToTray(on); });
    connect(m_notifyCheck, &QCheckBox::toggled, this,
            [this](bool on) { m_app->settings()->setNotificationsEnabled(on); });
    connect(m_taskbarCheck, &QCheckBox::toggled, this,
            [this](bool on) { m_app->settings()->setTaskbarProgress(on); });
    connect(m_optimizeCheck, &QCheckBox::toggled, this,
            [this](bool on) { m_app->settings()->setGameWindowOptimizations(on); });

    m_updatesTitle = makeHeadingLabel(QString(), m_storageCard);
    m_storageCard->body()->addWidget(m_updatesTitle);
    auto *updatesRow = new QHBoxLayout;
    updatesRow->setSpacing(12);
    m_scheduledCheck = new QCheckBox(QString(), m_storageCard);
    m_intervalSpin = new QSpinBox(m_storageCard);
    m_intervalSpin->setRange(1, 168);
    m_intervalSpin->setSuffix(QStringLiteral(" h"));
    m_intervalSpin->setFixedWidth(100);
    updatesRow->addWidget(m_scheduledCheck);
    updatesRow->addWidget(m_intervalSpin);
    updatesRow->addStretch(1);
    m_storageCard->body()->addLayout(updatesRow);
    connect(m_scheduledCheck, &QCheckBox::toggled, this,
            [this](bool on) { m_app->settings()->setScheduledModUpdates(on); });
    connect(m_intervalSpin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this](int value) { m_app->settings()->setModUpdateIntervalHours(value); });

    auto *dirRow = new SettingRow(QString(), QString(), m_storageCard);
    m_instancesDirTitle = dirRow->findChildren<QLabel *>().value(0);
    m_instancesDirDescription = dirRow->findChildren<QLabel *>().value(1);
    m_instancesDirValue = new ElidedLabel(QString(), Qt::ElideMiddle, dirRow);
    m_instancesDirValue->setTone(QStringLiteral("faint"));
    m_instancesDirValue->setMinimumWidth(240);
    m_instancesDirValue->setMaximumWidth(360);
    dirRow->addControl(m_instancesDirValue);
    m_storageCard->body()->addWidget(dirRow);

    auto *storageButtons = new QHBoxLayout;
    m_openDataButton = new AppButton(QString(), QStringLiteral("folder-open"),
                                     QStringLiteral("secondary"), m_storageCard);
    storageButtons->addWidget(m_openDataButton);
    storageButtons->addStretch(1);
    m_storageCard->body()->addLayout(storageButtons);
    connect(m_openDataButton, &QPushButton::clicked, this, [this] { m_app->openDataFolder(); });
    layout->addWidget(m_storageCard);

    // Microsoft auth card.
    m_msCard = new AppCard(content);
    m_msTitle = makeHeadingLabel(QString(), m_msCard);
    m_msDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_msEnvBanner = new MessageBanner(QStringLiteral("warning"), m_msCard);
    auto *clientRow = new SettingRow(QString(), QString(), m_msCard);
    m_clientIdTitle = clientRow->findChildren<QLabel *>().value(0);
    m_clientIdDescription = clientRow->findChildren<QLabel *>().value(1);
    auto *clientControls = new QHBoxLayout;
    clientControls->setSpacing(8);
    m_clientIdField = new QLineEdit(clientRow);
    m_clientIdField->setFixedWidth(300);
    m_saveClientIdButton = new AppButton(QString(), QString(), QStringLiteral("secondary"), clientRow);
    clientControls->addWidget(m_clientIdField);
    clientControls->addWidget(m_saveClientIdButton);
    clientRow->addControlLayout(clientControls);
    m_clientIdPill = new StatusPill(QString(), QStringLiteral("warning"), QString(), m_msCard);
    m_msCard->body()->addWidget(m_msTitle);
    m_msCard->body()->addWidget(m_msDescription);
    m_msCard->body()->addWidget(m_msEnvBanner);
    m_msCard->body()->addWidget(clientRow);
    m_msCard->body()->addWidget(m_clientIdPill, 0, Qt::AlignLeft);
    layout->addWidget(m_msCard);
    auto saveClientId = [this] {
        if (m_app->settings()->clientIdFromEnvironment())
            return;
        m_app->settings()->setClientId(m_clientIdField->text().trimmed());
    };
    connect(m_saveClientIdButton, &QPushButton::clicked, this, saveClientId);
    connect(m_clientIdField, &QLineEdit::editingFinished, this, saveClientId);

    // Language / appearance card.
    m_languageCard = new AppCard(content);
    m_languageTitle = makeHeadingLabel(QString(), m_languageCard);
    m_languageCard->body()->addWidget(m_languageTitle);
    auto *langRow = new SettingRow(QString(), QString(), m_languageCard);
    m_languageRowTitle = langRow->findChildren<QLabel *>().value(0);
    m_languageRowDescription = langRow->findChildren<QLabel *>().value(1);
    m_languageCombo = new QComboBox(langRow);
    m_languageCombo->setFixedWidth(200);
    langRow->addControl(m_languageCombo);
    m_languageCard->body()->addWidget(langRow);
    connect(m_languageCombo, &QComboBox::activated, this, [this](int index) {
        const QString value = m_languageCombo->itemData(index).toString();
        m_app->setUiLanguage(value);
    });

    m_appearanceTitle = makeHeadingLabel(QString(), m_languageCard);
    m_languageCard->body()->addWidget(m_appearanceTitle);
    auto *schemeRow = new SettingRow(QString(), QString(), m_languageCard);
    m_colorSchemeTitle = schemeRow->findChildren<QLabel *>().value(0);
    m_colorSchemeDescription = schemeRow->findChildren<QLabel *>().value(1);
    auto *swatchRow = new QHBoxLayout;
    swatchRow->setSpacing(8);
    m_accentSwatch = new QFrame(schemeRow);
    m_accentSwatch->setFixedSize(20, 20);
    m_darkPill = new StatusPill(QString(), QStringLiteral("neutral"), QString(), schemeRow);
    swatchRow->addWidget(m_accentSwatch);
    swatchRow->addWidget(m_darkPill);
    schemeRow->addControlLayout(swatchRow);
    m_languageCard->body()->addWidget(schemeRow);
    layout->addWidget(m_languageCard);

    // About card.
    m_aboutCard = new AppCard(content);
    m_aboutTitle = makeHeadingLabel(QString(), m_aboutCard);
    m_aboutCard->body()->addWidget(m_aboutTitle);

    auto *versionRow = new SettingRow(QString(), QString(), m_aboutCard);
    m_versionTitle = versionRow->findChildren<QLabel *>().value(0);
    m_versionDescription = versionRow->findChildren<QLabel *>().value(1);
    m_versionValue = makeMonoLabel(m_app->appVersion(), QStringLiteral("muted"), 0.0, versionRow);
    versionRow->addControl(m_versionValue);
    m_aboutCard->body()->addWidget(versionRow);

    auto *platformRow = new SettingRow(QString(), QString(), m_aboutCard);
    m_platformTitle = platformRow->findChildren<QLabel *>().value(0);
    m_platformDescription = platformRow->findChildren<QLabel *>().value(1);
    m_platformValue = makeLabel(UiUtil::platformName(), QStringLiteral("muted"), QString(), 0.0, false, platformRow);
    platformRow->addControl(m_platformValue);
    m_aboutCard->body()->addWidget(platformRow);

    m_limitations = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    m_aboutCard->body()->addWidget(m_limitations);

    auto *aboutButtons = new QHBoxLayout;
    m_openConfigButton = new AppButton(QString(), QStringLiteral("folder-open"),
                                       QStringLiteral("secondary"), m_aboutCard);
    m_dataPathLabel = new ElidedLabel(QString(), Qt::ElideMiddle, m_aboutCard);
    m_dataPathLabel->setTone(QStringLiteral("faint"));
    m_dataPathLabel->setMinimumWidth(200);
    m_dataPathLabel->setMaximumWidth(360);
    aboutButtons->addWidget(m_openConfigButton);
    aboutButtons->addStretch(1);
    aboutButtons->addWidget(m_dataPathLabel);
    m_aboutCard->body()->addLayout(aboutButtons);
    connect(m_openConfigButton, &QPushButton::clicked, this, [this] { m_app->openConfigFolder(); });
    layout->addWidget(m_aboutCard);

    layout->addStretch(1);

    retranslateUi();

    auto *settings = m_app->settings();
    connect(m_app, &AppController::javaStatusChanged, this, &SettingsPage::refresh);
    connect(m_app, &AppController::uiLanguageChanged, this, &SettingsPage::retranslateUi);
    connect(m_app->java(), &JavaDetector::installationsChanged, this, &SettingsPage::refresh);
    connect(m_app->java(), &JavaDetector::detectingChanged, this, &SettingsPage::refresh);
    connect(m_app->java(), &JavaDetector::errorChanged, this, &SettingsPage::refresh);
    connect(settings, &Settings::javaPathChanged, this, &SettingsPage::refresh);
    connect(settings, &Settings::memoryMbChanged, this, &SettingsPage::refresh);
    connect(settings, &Settings::proxyUrlChanged, this, &SettingsPage::refresh);
    connect(settings, &Settings::clientIdChanged, this, &SettingsPage::refresh);
    connect(settings, &Settings::effectiveClientIdChanged, this, &SettingsPage::refresh);
    if (Theme::instance()) {
        connect(Theme::instance(), &Theme::themeChanged, this, &SettingsPage::refresh);
    }
    refresh();
}

void SettingsPage::retranslateUi()
{
    m_header->setHeader(tr("Settings"), tr("Java runtime, game storage and Microsoft authentication."));
    m_javaTitle->setText(tr("Java runtime"));
    m_detectButton->setText(tr("Detect again"));
    m_browseJavaButton->setText(tr("Browse…"));
    m_autoJavaButton->setText(tr("Use automatic selection"));
    m_autoJavaTitle->setText(tr("Automatic Java selection"));
    m_autoJavaDescription->setText(
        tr("Use a detected runtime that satisfies the Minecraft version requirement."));
    m_noJava->setText(tr("No Java installations were found. Install a JDK, for example: sudo pacman -S jdk-openjdk"));
    m_storageTitle->setText(tr("Game and storage"));
    m_memoryTitle->setText(tr("Maximum memory"));
    m_memoryDescription->setText(
        tr("Passed to Java as -Xmx. Unless set by hand, the heap is three quarters of the currently available memory (1024-8192 MB), so it follows the machine state at launch. Restart Minecraft for changes to take effect."));
    m_proxyTitle->setText(tr("Proxy"));
    m_proxyDescription->setText(
        tr("Used for every download, including the Java installer of the mod loaders. Leave empty to use the proxy of the environment."));
    m_instancesDirTitle->setText(tr("Instances directory"));
    m_instancesDirDescription->setText(
        tr("Every instance keeps its own game directory in the versions folder."));
    m_openDataButton->setText(tr("Open data folder"));
    m_msTitle->setText(tr("Microsoft authentication"));
    m_msDescription->setText(
        tr("Veyra uses Microsoft's device-code flow, so no client secret or redirect URI is needed. Register a public client application in Azure, enable “Allow public client flows”, and paste its application (client) ID here. Minecraft ownership is checked separately against Minecraft Services."));
    m_msEnvBanner->setMessage(tr("The client ID is currently provided by VEYRA_MS_CLIENT_ID and overrides the value below."));
    m_clientIdTitle->setText(tr("OAuth client ID"));
    m_clientIdDescription->setText(tr("Public client application ID; not a secret."));
    m_clientIdField->setPlaceholderText(tr("Azure application (client) ID"));
    m_saveClientIdButton->setText(tr("Save"));
    m_languageTitle->setText(tr("Language"));
    m_languageRowTitle->setText(tr("Interface language"));
    m_languageRowDescription->setText(
        tr("The language of the launcher interface. The system language is used by default."));
    refreshLanguageCombo();
    m_appearanceTitle->setText(tr("Appearance"));
    m_colorSchemeTitle->setText(tr("System color scheme"));
    m_colorSchemeDescription->setText(
        tr("Veyra follows the Breeze palette and the system accent color. It does not override your theme."));
    m_aboutTitle->setText(tr("About Veyra"));
    m_versionTitle->setText(tr("Version"));
    m_versionDescription->setText(tr("Veyra Launcher"));
    m_platformTitle->setText(tr("Platform"));
    m_platformDescription->setText(tr("Linux-first, Qt 6 / Qt Widgets desktop application"));
    m_limitations->setVisible(false);
    m_jvmArgsTitle->setText(tr("Custom JVM arguments"));
    m_jvmArgsDescription->setText(tr("Extra arguments passed to Java for every instance. Use quotes to group values."));
    m_gameArgsTitle->setText(tr("Custom game arguments"));
    m_gameArgsDescription->setText(tr("Extra arguments appended to the Minecraft command line."));
    m_concurrencyTitle->setText(tr("Download concurrency"));
    m_concurrencyDescription->setText(tr("Maximum number of files downloaded in parallel (1-16)."));
    m_desktopTitle->setText(tr("Desktop integration"));
    m_trayCheck->setText(tr("Minimize to the system tray"));
    m_notifyCheck->setText(tr("Show desktop notifications"));
    m_taskbarCheck->setText(tr("Show download progress on the taskbar"));
    m_optimizeCheck->setText(tr("Optimize the game window and process tree"));
    m_updatesTitle->setText(tr("Scheduled mod update checks"));
    m_scheduledCheck->setText(tr("Check for mod updates automatically every"));
    m_intervalSpin->setSuffix(tr(" h"));
    m_openConfigButton->setText(tr("Open configuration folder"));
    refresh();
}

void SettingsPage::refreshLanguageCombo()
{
    QSignalBlocker blocker(m_languageCombo);
    m_languageCombo->clear();
    m_languageCombo->addItem(tr("System language"), QStringLiteral("auto"));
    m_languageCombo->addItem(QStringLiteral("English"), QStringLiteral("en"));
    m_languageCombo->addItem(QStringLiteral("简体中文"), QStringLiteral("zh_CN"));
    const int index = m_languageCombo->findData(m_app->settings()->uiLanguage());
    m_languageCombo->setCurrentIndex(index >= 0 ? index : 0);
}

void SettingsPage::refresh()
{
    auto *settings = m_app->settings();
    auto *java = m_app->java();

    const bool ready = m_app->javaReady();
    m_javaIcon->setRole(ready ? QStringLiteral("positive") : QStringLiteral("warning"));
    m_javaSummary->setFullText(m_app->javaSummary());
    m_javaDetail->setText(m_app->javaDetail());
    m_javaPill->setPill(ready ? tr("Ready") : tr("Unavailable"),
                        ready ? QStringLiteral("positive") : QStringLiteral("warning"));
    m_javaBusy->setVisible(java->isDetecting());
    m_javaError->setMessage(java->error());
    m_detectButton->setEnabled(!java->isDetecting());
    m_autoJavaButton->setVisible(!settings->javaPath().isEmpty());
    m_autoJavaPill->setPill(settings->javaPath().isEmpty() ? tr("Active") : tr("Inactive"),
                            settings->javaPath().isEmpty() ? QStringLiteral("positive")
                                                           : QStringLiteral("neutral"));
    m_noJava->setVisible(java->installations().isEmpty() && !java->isDetecting());
    refreshJavaList();

    {
        QSignalBlocker blocker(m_memorySpin);
        m_memorySpin->setValue(settings->memoryMb());
    }
    if (!m_proxyField->hasFocus()) {
        QSignalBlocker blocker(m_proxyField);
        m_proxyField->setText(settings->proxyUrl());
    }
    m_instancesDirValue->setFullText(settings->dataDir() + QStringLiteral("/versions"));

    {
        QSignalBlocker blocker(m_concurrencySpin);
        m_concurrencySpin->setValue(settings->downloadConcurrency());
    }
    {
        QSignalBlocker blocker(m_trayCheck);
        m_trayCheck->setChecked(settings->minimizeToTray());
    }
    {
        QSignalBlocker blocker(m_notifyCheck);
        m_notifyCheck->setChecked(settings->notificationsEnabled());
    }
    {
        QSignalBlocker blocker(m_taskbarCheck);
        m_taskbarCheck->setChecked(settings->taskbarProgress());
    }
    {
        QSignalBlocker blocker(m_optimizeCheck);
        m_optimizeCheck->setChecked(settings->gameWindowOptimizations());
    }
    {
        QSignalBlocker blocker(m_scheduledCheck);
        m_scheduledCheck->setChecked(settings->scheduledModUpdates());
    }
    {
        QSignalBlocker blocker(m_intervalSpin);
        m_intervalSpin->setValue(settings->modUpdateIntervalHours());
    }
    if (!m_jvmArgsField->hasFocus()) {
        QSignalBlocker blocker(m_jvmArgsField);
        m_jvmArgsField->setText(settings->customJvmArgs());
    }
    if (!m_gameArgsField->hasFocus()) {
        QSignalBlocker blocker(m_gameArgsField);
        m_gameArgsField->setText(settings->customGameArgs());
    }
    const bool fromEnv = settings->clientIdFromEnvironment();
    m_msEnvBanner->setMessage(fromEnv
                                  ? tr("The client ID is currently provided by VEYRA_MS_CLIENT_ID and overrides the value below.")
                                  : QString());
    if (!m_clientIdField->hasFocus()) {
        QSignalBlocker blocker(m_clientIdField);
        m_clientIdField->setText(settings->clientId());
    }
    m_clientIdField->setEnabled(!fromEnv);
    m_saveClientIdButton->setEnabled(!fromEnv);
    m_clientIdDescription->setText(fromEnv ? tr("Environment override is active.")
                                           : tr("Public client application ID; not a secret."));
    const bool configured = !settings->effectiveClientId().isEmpty();
    m_clientIdPill->setPill(configured ? tr("Configured") : tr("Not configured"),
                            configured ? QStringLiteral("positive") : QStringLiteral("warning"),
                            configured ? QStringLiteral("dialog-ok-apply")
                                       : QStringLiteral("dialog-warning"));

    refreshLanguageCombo();
    const Theme *theme = Theme::instance();
    if (theme) {
        m_accentSwatch->setStyleSheet(
            QStringLiteral("QFrame { background: %1; border: 1px solid %2; border-radius: 3px; }")
                .arg(theme->accent().name(), theme->border().name()));
        m_darkPill->setPill(theme->isDark() ? tr("Dark") : tr("Light"), QStringLiteral("neutral"));
    }
    m_dataPathLabel->setFullText(tr("Data: %1").arg(settings->dataDir()));
}

void SettingsPage::refreshJavaList()
{
    UiUtil::clearLayout(m_javaListLayout);
    const QString selectedPath = m_app->settings()->javaPath();
    for (const QVariant &value : m_app->java()->installations()) {
        const QVariantMap data = value.toMap();
        const bool valid = data.value(QStringLiteral("valid")).toBool();
        const QString path = data.value(QStringLiteral("path")).toString();
        const bool selected = !selectedPath.isEmpty() && selectedPath == path;

        auto *row = new QFrame(m_javaCard);
        row->setObjectName(QStringLiteral("listRow"));
        row->setProperty("alt", !selected);
        row->setStyleSheet(
            selected
                ? QStringLiteral("QFrame#listRow { background: %1; border: 1px solid %2; border-radius: 4px; }")
                      .arg(UiUtil::roleColorName(QStringLiteral("selection")),
                           UiUtil::roleColorName(QStringLiteral("accent")))
                : QStringLiteral("QFrame#listRow { background: %1; border: 1px solid %2; border-radius: 4px; }")
                      .arg(UiUtil::roleColorName(QStringLiteral("surfaceAlt")),
                           UiUtil::roleColorName(QStringLiteral("border"))));
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(12, 12, 12, 12);
        rowLayout->setSpacing(8);
        rowLayout->addWidget(new IconLabel(QStringLiteral("utilities-terminal"), 18,
                                           valid ? QStringLiteral("positive") : QStringLiteral("critical"),
                                           row));
        auto *col = new QVBoxLayout;
        col->setSpacing(1);
        auto *label = makeLabel(valid ? data.value(QStringLiteral("label")).toString()
                                      : tr("Unusable Java"));
        auto *detail = new ElidedLabel(valid ? path : data.value(QStringLiteral("error")).toString(),
                                       Qt::ElideMiddle, row);
        detail->setTone(QStringLiteral("muted"));
        QFont mono = detail->font();
        mono.setFamily(QStringLiteral("monospace"));
        detail->setFont(mono);
        col->addWidget(label);
        col->addWidget(detail);
        rowLayout->addLayout(col, 1);
        rowLayout->addWidget(new StatusPill(
            valid ? tr("Java %1").arg(data.value(QStringLiteral("major")).toInt()) : tr("Invalid"),
            valid ? QStringLiteral("positive") : QStringLiteral("critical"), QString(), row));
        if (valid && !selected) {
            auto *use = new AppButton(tr("Use"), QString(), QStringLiteral("secondary"), row);
            connect(use, &QPushButton::clicked, this, [this, path] { m_app->setJavaPath(path); });
            rowLayout->addWidget(use);
        }
        if (selected)
            rowLayout->addWidget(new StatusPill(tr("Selected"), QStringLiteral("positive"), QString(), row));
        m_javaListLayout->addWidget(row);
    }
}
