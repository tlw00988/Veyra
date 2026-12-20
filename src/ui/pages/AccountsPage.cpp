#include "ui/pages/AccountsPage.h"

#include "core/Settings.h"
#include "core/auth/AccountManager.h"
#include "ui/AppController.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QCheckBox>
#include <QFileDialog>
#include <QProgressBar>
#include <QSignalBlocker>
#include <QVBoxLayout>

AccountsPage::AccountsPage(AppController *app, QWidget *parent)
    : QScrollArea(parent)
    , m_app(app)
{
    QVBoxLayout *layout = nullptr;
    QWidget *content = UiUtil::setupScrollPage(this, &layout);
    auto *accounts = m_app->accounts();

    m_header = new PageHeader(QString(), QString(), content);
    layout->addWidget(m_header);

    m_configBanner = new MessageBanner(QStringLiteral("warning"), content);
    layout->addWidget(m_configBanner);
    connect(m_configBanner, &MessageBanner::actionClicked, this,
            [this] { emit navigateRequested(QStringLiteral("settings")); });

    m_errorBanner = new MessageBanner(QStringLiteral("critical"), content);
    layout->addWidget(m_errorBanner);

    // Injector card.
    m_injectorCard = new AppCard(content);
    auto *injectorRow = new QHBoxLayout;
    injectorRow->setSpacing(12);
    injectorRow->addWidget(new IconLabel(QStringLiteral("view-download"), 20,
                                         QStringLiteral("accent"), m_injectorCard),
                           0, Qt::AlignTop);
    auto *injectorCol = new QVBoxLayout;
    injectorCol->setSpacing(4);
    m_injectorTitle = makeLabel(QString());
    m_injectorProgress = new QProgressBar;
    m_injectorProgress->setTextVisible(false);
    m_injectorProgress->setFixedHeight(10);
    m_injectorDetail = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    injectorCol->addWidget(m_injectorTitle);
    injectorCol->addWidget(m_injectorProgress);
    injectorCol->addWidget(m_injectorDetail);
    injectorRow->addLayout(injectorCol, 1);
    m_injectorCard->body()->addLayout(injectorRow);
    layout->addWidget(m_injectorCard);

    // Stored accounts card.
    m_storedCard = new AppCard(content);
    auto *storedHeader = new QHBoxLayout;
    storedHeader->setSpacing(8);
    m_storedTitle = makeHeadingLabel(QString(), m_storedCard);
    m_signInButton = new AppButton(QString(), QStringLiteral("system-users"),
                                   QStringLiteral("secondary"), m_storedCard);
    storedHeader->addWidget(m_storedTitle, 1);
    storedHeader->addWidget(m_signInButton);
    m_storedCard->body()->addLayout(storedHeader);
    m_accountsLayout = new QVBoxLayout;
    m_accountsLayout->setSpacing(2);
    m_storedCard->body()->addLayout(m_accountsLayout);
    layout->addWidget(m_storedCard);
    connect(m_signInButton, &QPushButton::clicked, this, [this] { m_app->signInMicrosoft(); });

    // Signed in card.
    m_signedInCard = new AppCard(content);
    auto *signedRow = new QHBoxLayout;
    signedRow->setSpacing(18);
    m_avatar = new QLabel(m_signedInCard);
    m_avatar->setFixedSize(56, 56);
    m_avatar->setAlignment(Qt::AlignCenter);
    signedRow->addWidget(m_avatar, 0, Qt::AlignTop);
    auto *signedCol = new QVBoxLayout;
    signedCol->setSpacing(3);
    auto *nameRow = new QHBoxLayout;
    nameRow->setSpacing(8);
    m_playerName = makeHeadingLabel(QString(), m_signedInCard);
    m_playerName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_typePill = new StatusPill(QString(), QStringLiteral("neutral"), QString(), m_signedInCard);
    m_ownershipPill = new StatusPill(QString(), QStringLiteral("positive"), QString(), m_signedInCard);
    m_thirdPartyPill = new StatusPill(QString(), QStringLiteral("neutral"), QString(), m_signedInCard);
    m_offlinePill = new StatusPill(QString(), QStringLiteral("warning"), QString(), m_signedInCard);
    nameRow->addWidget(m_playerName, 1);
    nameRow->addWidget(m_typePill);
    nameRow->addWidget(m_ownershipPill);
    nameRow->addWidget(m_thirdPartyPill);
    nameRow->addWidget(m_offlinePill);
    signedCol->addLayout(nameRow);
    m_uuidLabel = new ElidedLabel(QString(), Qt::ElideMiddle, m_signedInCard);
    m_uuidLabel->setTone(QStringLiteral("muted"));
    QFont mono = m_uuidLabel->font();
    mono.setFamily(QStringLiteral("monospace"));
    m_uuidLabel->setFont(mono);
    m_statusLabel = new ElidedLabel(QString(), Qt::ElideRight, m_signedInCard);
    m_statusLabel->setTone(QStringLiteral("muted"));
    signedCol->addWidget(m_uuidLabel);
    signedCol->addWidget(m_statusLabel);
    signedRow->addLayout(signedCol, 1);
    m_signedInCard->body()->addLayout(signedRow);
    auto *signedButtons = new QHBoxLayout;
    m_renewButton = new AppButton(QString(), QStringLiteral("view-refresh"),
                                  QStringLiteral("secondary"), m_signedInCard);
    m_reloginButton = new AppButton(QString(), QStringLiteral("system-users"),
                                    QStringLiteral("secondary"), m_signedInCard);
    m_signOutButton = new AppButton(QString(), QString(), QStringLiteral("destructive"), m_signedInCard);
    signedButtons->addWidget(m_renewButton);
    signedButtons->addWidget(m_reloginButton);
    signedButtons->addStretch(1);
    signedButtons->addWidget(m_signOutButton);
    m_signedInCard->body()->addLayout(signedButtons);
    layout->addWidget(m_signedInCard);
    connect(m_renewButton, &QPushButton::clicked, this, [this] { m_app->refreshMicrosoftSession(); });
    connect(m_reloginButton, &QPushButton::clicked, this, [this] {
        m_app->accounts()->reloginThirdParty(m_app->settings()->thirdPartyClientId());
    });
    connect(m_signOutButton, &QPushButton::clicked, this, [this] { m_app->signOutMicrosoft(); });

    // Appearance / skin and cape card.
    m_appearanceCard = new AppCard(content);
    m_appearanceTitle = makeHeadingLabel(QString(), m_appearanceCard);
    m_appearanceCard->body()->addWidget(m_appearanceTitle);
    auto *appearanceRow = new QHBoxLayout;
    appearanceRow->setSpacing(16);
    m_skinImage = new RemoteImage(160, 320, m_appearanceCard);
    m_skinImage->setStyleSheet(QStringLiteral("QLabel { background: transparent; }"));
    m_capeImage = new RemoteImage(160, 240, m_appearanceCard);
    appearanceRow->addWidget(m_skinImage);
    appearanceRow->addWidget(m_capeImage);
    auto *appearanceCol = new QVBoxLayout;
    appearanceCol->setSpacing(8);
    m_slimCheck = new QCheckBox(m_appearanceCard);
    m_uploadSkinButton = new AppButton(QString(), QStringLiteral("document-open"),
                                       QStringLiteral("secondary"), m_appearanceCard);
    m_clearSkinButton = new AppButton(QString(), QString(), QStringLiteral("secondary"),
                                      m_appearanceCard);
    m_uploadCapeButton = new AppButton(QString(), QStringLiteral("document-open"),
                                       QStringLiteral("secondary"), m_appearanceCard);
    m_clearCapeButton = new AppButton(QString(), QString(), QStringLiteral("secondary"),
                                      m_appearanceCard);
    m_appearanceStatus = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true,
                                   m_appearanceCard);
    appearanceCol->addWidget(m_slimCheck);
    appearanceCol->addWidget(m_uploadSkinButton);
    appearanceCol->addWidget(m_clearSkinButton);
    appearanceCol->addWidget(m_uploadCapeButton);
    appearanceCol->addWidget(m_clearCapeButton);
    appearanceCol->addWidget(m_appearanceStatus);
    appearanceCol->addStretch(1);
    appearanceRow->addLayout(appearanceCol, 1);
    m_appearanceCard->body()->addLayout(appearanceRow);
    layout->addWidget(m_appearanceCard);
    connect(m_uploadSkinButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Select a skin texture"), QString(), tr("Skin texture (*.png)"));
        if (!path.isEmpty())
            m_app->accounts()->uploadSkin(QUrl::fromLocalFile(path), m_slimCheck->isChecked());
    });
    connect(m_clearSkinButton, &QPushButton::clicked, this, [this] {
        m_app->accounts()->uploadSkin(QUrl(), false);
    });
    connect(m_uploadCapeButton, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Select a cape texture"), QString(), tr("Cape texture (*.png)"));
        if (!path.isEmpty())
            m_app->accounts()->uploadCape(QUrl::fromLocalFile(path));
    });
    connect(m_clearCapeButton, &QPushButton::clicked, this,
            [this] { m_app->accounts()->clearCape(); });

    // Favourite servers.
    m_favoritesCard = new AppCard(content);
    m_favoritesTitle = makeHeadingLabel(QString(), m_favoritesCard);
    m_favoritesCard->body()->addWidget(m_favoritesTitle);
    auto *favoriteRow = new QHBoxLayout;
    favoriteRow->setSpacing(8);
    m_favoriteField = new QLineEdit(m_favoritesCard);
    m_addFavoriteButton = new AppButton(QString(), QStringLiteral("list-add"),
                                        QStringLiteral("secondary"), m_favoritesCard);
    favoriteRow->addWidget(m_favoriteField, 1);
    favoriteRow->addWidget(m_addFavoriteButton);
    m_favoritesCard->body()->addLayout(favoriteRow);
    m_favoritesLayout = new QVBoxLayout;
    m_favoritesLayout->setSpacing(2);
    m_favoritesCard->body()->addLayout(m_favoritesLayout);
    layout->addWidget(m_favoritesCard);
    connect(m_addFavoriteButton, &QPushButton::clicked, this, [this] {
        if (m_app->addFavoriteServer(m_favoriteField->text()))
            m_favoriteField->clear();
    });
    connect(m_favoriteField, &QLineEdit::returnPressed, this,
            [this] { m_addFavoriteButton->click(); });

    // Named multiplayer server manager.
    m_serversCard = new AppCard(content);
    m_serversTitle = makeHeadingLabel(QString(), m_serversCard);
    m_serversDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true,
                                     m_serversCard);
    m_serversCard->body()->addWidget(m_serversTitle);
    m_serversCard->body()->addWidget(m_serversDescription);
    auto *serverForm = new QHBoxLayout;
    serverForm->setSpacing(8);
    m_serverNameField = new QLineEdit(m_serversCard);
    m_serverAddressField = new QLineEdit(m_serversCard);
    m_addServerButton = new AppButton(QString(), QStringLiteral("list-add"),
                                      QStringLiteral("primary"), m_serversCard);
    m_cancelServerEditButton = new AppButton(QString(), QString(), QStringLiteral("secondary"),
                                             m_serversCard);
    m_cancelServerEditButton->setVisible(false);
    serverForm->addWidget(m_serverNameField, 1);
    serverForm->addWidget(m_serverAddressField, 2);
    serverForm->addWidget(m_addServerButton);
    serverForm->addWidget(m_cancelServerEditButton);
    m_serversCard->body()->addLayout(serverForm);
    auto *serverTools = new QHBoxLayout;
    serverTools->addStretch(1);
    m_pingAllServersButton = new AppButton(QString(), QStringLiteral("view-refresh"),
                                           QStringLiteral("secondary"), m_serversCard);
    serverTools->addWidget(m_pingAllServersButton);
    m_serversCard->body()->addLayout(serverTools);
    m_serversLayout = new QVBoxLayout;
    m_serversLayout->setSpacing(2);
    m_serversCard->body()->addLayout(m_serversLayout);
    layout->addWidget(m_serversCard);
    connect(m_addServerButton, &QPushButton::clicked, this, [this] {
        const QString name = m_serverNameField->text().trimmed();
        const QString address = m_serverAddressField->text().trimmed();
        if (address.isEmpty())
            return;
        bool ok = false;
        if (m_editingServerIndex >= 0)
            ok = m_app->updateServer(m_editingServerIndex, name, address);
        else
            ok = m_app->addServer(name, address);
        if (!ok)
            return;
        m_editingServerIndex = -1;
        m_serverNameField->clear();
        m_serverAddressField->clear();
        rebuildServers();
    });
    connect(m_cancelServerEditButton, &QPushButton::clicked, this, [this] {
        m_editingServerIndex = -1;
        m_serverNameField->clear();
        m_serverAddressField->clear();
        rebuildServers();
    });
    connect(m_pingAllServersButton, &QPushButton::clicked, this,
            [this] { m_app->pingAllServers(); });

    // Security card.
    m_securityCard = new AppCard(content);
    m_securityTitle = makeHeadingLabel(QString(), m_securityCard);
    m_securityText1 = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_securityText2 = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_securityCard->body()->addWidget(m_securityTitle);
    m_securityCard->body()->addWidget(m_securityText1);
    m_securityCard->body()->addWidget(m_securityText2);
    layout->addWidget(m_securityCard);

    // Device code card.
    m_deviceCard = new AppCard(content);
    auto *deviceHeader = new QHBoxLayout;
    deviceHeader->setSpacing(12);
    deviceHeader->addWidget(new IconLabel(QStringLiteral("user-identity"), 26,
                                          QStringLiteral("accent"), m_deviceCard), 0, Qt::AlignTop);
    auto *deviceCol = new QVBoxLayout;
    deviceCol->setSpacing(2);
    m_deviceTitle = makeHeadingLabel(QString(), m_deviceCard);
    m_deviceStatus = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    deviceCol->addWidget(m_deviceTitle);
    deviceCol->addWidget(m_deviceStatus);
    deviceHeader->addLayout(deviceCol, 1);
    m_deviceBusy = new QProgressBar(m_deviceCard);
    m_deviceBusy->setRange(0, 0);
    m_deviceBusy->setTextVisible(false);
    m_deviceBusy->setFixedSize(26, 8);
    deviceHeader->addWidget(m_deviceBusy);
    m_deviceCard->body()->addLayout(deviceHeader);
    auto *codeBox = new QFrame(m_deviceCard);
    codeBox->setObjectName(QStringLiteral("codeBox"));
    codeBox->setMinimumHeight(76);
    auto *codeLayout = new QVBoxLayout(codeBox);
    codeLayout->setContentsMargins(10, 5, 10, 5);
    m_codeField = new QLineEdit(codeBox);
    m_codeField->setReadOnly(true);
    m_codeField->setAlignment(Qt::AlignCenter);
    QFont codeFont = m_codeField->font();
    codeFont.setFamily(QStringLiteral("monospace"));
    codeFont.setPointSizeF(qMax(12.0, QApplication::font().pointSizeF() + 6.0));
    codeFont.setWeight(QFont::DemiBold);
    m_codeField->setFont(codeFont);
    m_codeField->setStyleSheet(QStringLiteral("QLineEdit { background: transparent; border: none; }"));
    codeLayout->addWidget(m_codeField);
    m_deviceCard->body()->addWidget(codeBox);
    m_deviceHint = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_deviceCard->body()->addWidget(m_deviceHint);
    auto *deviceButtons = new QHBoxLayout;
    deviceButtons->setSpacing(8);
    m_openBrowserButton = new AppButton(QString(), QStringLiteral("globe"),
                                        QStringLiteral("primary"), m_deviceCard);
    m_copyCodeButton = new AppButton(QString(), QStringLiteral("edit-copy"),
                                     QStringLiteral("secondary"), m_deviceCard);
    m_cancelDeviceButton = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_deviceCard);
    deviceButtons->addWidget(m_openBrowserButton);
    deviceButtons->addWidget(m_copyCodeButton);
    deviceButtons->addStretch(1);
    deviceButtons->addWidget(m_cancelDeviceButton);
    m_deviceCard->body()->addLayout(deviceButtons);
    layout->addWidget(m_deviceCard);
    connect(m_openBrowserButton, &QPushButton::clicked, this,
            [this] { UiUtil::openUrl(m_app->accounts()->verificationUri()); });
    connect(m_copyCodeButton, &QPushButton::clicked, this,
            [this] { QApplication::clipboard()->setText(m_app->accounts()->userCode()); });
    connect(m_cancelDeviceButton, &QPushButton::clicked, this,
            [this] { m_app->cancelMicrosoftSignIn(); });

    // Signing in card.
    m_signingInCard = new AppCard(content);
    auto *signingRow = new QHBoxLayout;
    signingRow->setSpacing(12);
    m_signingInBusy = new QProgressBar(m_signingInCard);
    m_signingInBusy->setRange(0, 0);
    m_signingInBusy->setTextVisible(false);
    m_signingInBusy->setFixedSize(26, 10);
    signingRow->addWidget(m_signingInBusy);
    auto *signingCol = new QVBoxLayout;
    signingCol->setSpacing(2);
    m_signingInTitle = makeHeadingLabel(QString(), m_signingInCard);
    m_signingInStatus = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    signingCol->addWidget(m_signingInTitle);
    signingCol->addWidget(m_signingInStatus);
    signingRow->addLayout(signingCol, 1);
    m_cancelSignInButton = new AppButton(QString(), QString(), QStringLiteral("secondary"), m_signingInCard);
    signingRow->addWidget(m_cancelSignInButton);
    m_signingInCard->body()->addLayout(signingRow);
    layout->addWidget(m_signingInCard);
    connect(m_cancelSignInButton, &QPushButton::clicked, this,
            [this] { m_app->cancelMicrosoftSignIn(); });

    // Third party login card.
    m_thirdPartyCard = new AppCard(content);
    m_thirdPartyTitle = makeHeadingLabel(QString(), m_thirdPartyCard);
    m_thirdPartyDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_thirdPartyCard->body()->addWidget(m_thirdPartyTitle);
    m_thirdPartyCard->body()->addWidget(m_thirdPartyDescription);

    auto addFieldRow = [this](const QString &title, const QString &description, QLineEdit **field,
                              const QString &placeholder, bool password = false,
                              const QString &initial = QString()) {
        auto *row = new SettingRow(QString(), QString(), m_thirdPartyCard);
        const QList<QLabel *> labels = row->findChildren<QLabel *>();
        if (labels.size() > 0)
            labels.at(0)->setObjectName(QStringLiteral("titleLabel"));
        *field = new QLineEdit(row);
        (*field)->setFixedWidth(300);
        (*field)->setPlaceholderText(placeholder);
        if (password)
            (*field)->setEchoMode(QLineEdit::Password);
        if (!initial.isEmpty())
            (*field)->setText(initial);
        row->addControl(*field);
        m_thirdPartyCard->body()->addWidget(row);
        return QList<QLabel *>{labels.value(0), labels.value(1)};
    };
    auto serverLabels = addFieldRow(QString(), QString(), &m_serverField, QString(),
                                    false, QStringLiteral("https://littleskin.cn/api/yggdrasil"));
    m_serverTitle = serverLabels.value(0);
    m_serverDescription = serverLabels.value(1);
    auto userLabels = addFieldRow(QString(), QString(), &m_userField, QString(), true);
    m_userTitle = userLabels.value(0);
    m_userDescription = userLabels.value(1);
    auto passLabels = addFieldRow(QString(), QString(), &m_passwordField, QString(), true);
    m_passwordTitle = passLabels.value(0);
    m_passwordDescription = passLabels.value(1);

    auto *yggButtons = new QHBoxLayout;
    m_yggSignInButton = new AppButton(QString(), QStringLiteral("system-users"),
                                      QStringLiteral("primary"), m_thirdPartyCard);
    yggButtons->addWidget(m_yggSignInButton);
    yggButtons->addStretch(1);
    m_thirdPartyCard->body()->addLayout(yggButtons);
    connect(m_yggSignInButton, &QPushButton::clicked, this, [this] {
        m_app->accounts()->signInYggdrasil(m_serverField->text(), m_userField->text(),
                                           m_passwordField->text());
    });

    m_thirdPartyCard->body()->addWidget(makeDivider(m_thirdPartyCard));
    m_oauthTitle = makeHeadingLabel(QString(), m_thirdPartyCard);
    m_oauthDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_thirdPartyCard->body()->addWidget(m_oauthTitle);
    m_thirdPartyCard->body()->addWidget(m_oauthDescription);
    auto oauthLabels = addFieldRow(QString(), QString(), &m_oauthClientField, QString(), false,
                                   m_app->settings()->thirdPartyClientId());
    m_oauthClientTitle = oauthLabels.value(0);
    m_oauthClientDescription = oauthLabels.value(1);
    connect(m_oauthClientField, &QLineEdit::editingFinished, this, [this] {
        m_app->settings()->setThirdPartyClientId(m_oauthClientField->text().trimmed());
    });
    auto *oauthButtons = new QHBoxLayout;
    m_oauthSignInButton = new AppButton(QString(), QStringLiteral("edit-find"),
                                        QStringLiteral("secondary"), m_thirdPartyCard);
    oauthButtons->addWidget(m_oauthSignInButton);
    oauthButtons->addStretch(1);
    m_thirdPartyCard->body()->addLayout(oauthButtons);
    connect(m_oauthSignInButton, &QPushButton::clicked, this, [this] {
        m_app->accounts()->signInYggdrasilOauth(m_serverField->text(),
                                                m_oauthClientField->text().trimmed());
    });
    connect(m_oauthClientField, &QLineEdit::textChanged, this,
            &AccountsPage::updateSignInButtons);

    m_thirdPartyCard->body()->addWidget(makeDivider(m_thirdPartyCard));
    m_codeFlowTitle = makeHeadingLabel(QString(), m_thirdPartyCard);
    m_codeFlowDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_thirdPartyCard->body()->addWidget(m_codeFlowTitle);
    m_thirdPartyCard->body()->addWidget(m_codeFlowDescription);
    auto secretLabels = addFieldRow(QString(), QString(), &m_secretField, QString(), true,
                                    m_app->settings()->thirdPartyClientSecret());
    m_secretTitle = secretLabels.value(0);
    m_secretDescription = secretLabels.value(1);
    connect(m_secretField, &QLineEdit::editingFinished, this, [this] {
        m_app->settings()->setThirdPartyClientSecret(m_secretField->text().trimmed());
    });
    connect(m_secretField, &QLineEdit::textChanged, this,
            &AccountsPage::updateSignInButtons);
    auto redirectLabels = addFieldRow(QString(), QString(), &m_redirectField, QString(), false,
                                      m_app->settings()->thirdPartyRedirectUri());
    m_redirectTitle = redirectLabels.value(0);
    m_redirectDescription = redirectLabels.value(1);
    connect(m_redirectField, &QLineEdit::editingFinished, this, [this] {
        m_app->settings()->setThirdPartyRedirectUri(m_redirectField->text().trimmed());
    });
    auto *codeFlowButtons = new QHBoxLayout;
    m_codeFlowSignInButton = new AppButton(QString(), QStringLiteral("globe"),
                                           QStringLiteral("primary"), m_thirdPartyCard);
    codeFlowButtons->addWidget(m_codeFlowSignInButton);
    codeFlowButtons->addStretch(1);
    m_thirdPartyCard->body()->addLayout(codeFlowButtons);
    connect(m_codeFlowSignInButton, &QPushButton::clicked, this, [this] {
        m_app->accounts()->signInYggdrasilOauthCode(m_oauthClientField->text().trimmed(),
                                                    m_secretField->text().trimmed(),
                                                    m_redirectField->text().trimmed());
    });
    layout->addWidget(m_thirdPartyCard);

    // Offline card.
    m_offlineCard = new AppCard(content);
    m_offlineTitle = makeHeadingLabel(QString(), m_offlineCard);
    m_offlineDescription = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    auto *offlineRow = new QHBoxLayout;
    offlineRow->setSpacing(8);
    m_offlineName = new QLineEdit(m_offlineCard);
    m_offlineName->setMaxLength(16);
    m_offlineButton = new AppButton(QString(), QStringLiteral("go-home"),
                                    QStringLiteral("primary"), m_offlineCard);
    offlineRow->addWidget(m_offlineName, 1);
    offlineRow->addWidget(m_offlineButton);
    m_offlineCurrent = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    m_offlineCard->body()->addWidget(m_offlineTitle);
    m_offlineCard->body()->addWidget(m_offlineDescription);
    m_offlineCard->body()->addLayout(offlineRow);
    m_offlineCard->body()->addWidget(m_offlineCurrent);
    layout->addWidget(m_offlineCard);
    connect(m_offlineName, &QLineEdit::textChanged, this, &AccountsPage::updateOfflineButton);
    connect(m_offlineName, &QLineEdit::returnPressed, this, [this] {
        if (m_offlineButton->isEnabled())
            m_offlineButton->click();
    });
    connect(m_offlineButton, &QPushButton::clicked, this, [this] {
        m_app->accounts()->signInOffline(m_offlineName->text());
        m_offlineName->clear();
    });

    // Signed out card.
    m_signedOutCard = new AppCard(content);
    m_signedOutEmpty = new EmptyState(QStringLiteral("user-identity"), m_signedOutCard);
    m_signedOutBanner = new MessageBanner(QStringLiteral("warning"), m_signedOutCard);
    m_signedOutSteps = makeLabel(QString(), QStringLiteral("muted"), QString(), 0.0, true);
    m_signedOutCard->body()->addWidget(m_signedOutEmpty);
    m_signedOutCard->body()->addWidget(m_signedOutBanner);
    m_signedOutCard->body()->addWidget(m_signedOutSteps);
    layout->addWidget(m_signedOutCard);
    connect(m_signedOutEmpty, &EmptyState::actionClicked, this, [this] { m_app->signInMicrosoft(); });
    connect(m_signedOutBanner, &MessageBanner::actionClicked, this,
            [this] { emit navigateRequested(QStringLiteral("settings")); });

    m_bottomStatus = makeLabel(QString(), QStringLiteral("muted"), QString(), -1.0, true);
    layout->addWidget(m_bottomStatus);
    layout->addStretch(1);

    retranslateUi();

    connect(accounts, &AccountManager::accountChanged, this, &AccountsPage::refresh);
    connect(accounts, &AccountManager::signingInChanged, this, &AccountsPage::refresh);
    connect(accounts, &AccountManager::statusChanged, this, &AccountsPage::refresh);
    connect(accounts, &AccountManager::errorChanged, this, &AccountsPage::refresh);
    connect(accounts, &AccountManager::deviceCodeChanged, this, &AccountsPage::refresh);
    connect(accounts, &AccountManager::injectorProgressChanged, this, &AccountsPage::refresh);
    connect(accounts, &AccountManager::clientIdConfiguredChanged, this, &AccountsPage::refresh);
    connect(m_app, &AppController::uiLanguageChanged, this, &AccountsPage::retranslateUi);
    connect(m_app->settings(), &Settings::favoriteServersChanged, this, &AccountsPage::refresh);
    connect(m_app->settings(), &Settings::serversChanged, this, &AccountsPage::rebuildServers);
    connect(m_app, &AppController::serverStatusesChanged, this, &AccountsPage::rebuildServers);
    connect(accounts, &AccountManager::actionStatusChanged, this, &AccountsPage::refresh);
    auto syncThirdPartyFields = [this] {
        auto *settings = m_app->settings();
        if (!m_oauthClientField->hasFocus()) {
            QSignalBlocker blocker(m_oauthClientField);
            m_oauthClientField->setText(settings->thirdPartyClientId());
        }
        if (!m_secretField->hasFocus()) {
            QSignalBlocker blocker(m_secretField);
            m_secretField->setText(settings->thirdPartyClientSecret());
        }
        if (!m_redirectField->hasFocus()) {
            QSignalBlocker blocker(m_redirectField);
            m_redirectField->setText(settings->thirdPartyRedirectUri());
        }
        updateSignInButtons();
    };
    connect(m_app->settings(), &Settings::thirdPartyClientIdChanged, this, syncThirdPartyFields);
    connect(m_app->settings(), &Settings::thirdPartyClientSecretChanged, this, syncThirdPartyFields);
    connect(m_app->settings(), &Settings::thirdPartyRedirectUriChanged, this, syncThirdPartyFields);
    refresh();
}

void AccountsPage::updateOfflineButton()
{
    m_offlineButton->setEnabled(!m_offlineName->text().trimmed().isEmpty());
}

void AccountsPage::updateSignInButtons()
{
    auto *accounts = m_app->accounts();
    const bool signingIn = accounts->signingIn();
    const bool hasClient = !m_oauthClientField->text().trimmed().isEmpty();
    const bool hasSecret = !m_secretField->text().trimmed().isEmpty();
    m_yggSignInButton->setEnabled(!signingIn);
    m_oauthSignInButton->setEnabled(!signingIn && hasClient);
    m_codeFlowSignInButton->setEnabled(!signingIn && hasClient && hasSecret);
}

void AccountsPage::retranslateUi()
{
    m_header->setHeader(tr("Accounts"),
                        tr("Sign in with Microsoft to verify ownership and obtain Minecraft session credentials."));
    m_configBanner->setMessage(
        !m_app->accounts()->clientIdConfigured()
            ? tr("Microsoft sign-in is not configured. Veyra needs an Azure public-client application ID with device-code flow enabled. No account data can be verified without it.")
            : QString(),
        tr("Open settings"), QStringLiteral("warning"));
    m_errorBanner->setMessage(m_app->accounts()->error(), QString(), QStringLiteral("critical"));
    m_storedTitle->setText(tr("Stored accounts"));
    m_signInButton->setText(tr("Sign in with Microsoft"));
    m_securityTitle->setText(tr("Session security"));
    m_securityText1->setText(
        tr("Veyra stores the Microsoft refresh token and the Minecraft access token in its configuration directory with owner-only permissions. Tokens are never written to launch logs or exposed in the interface. The Minecraft session is renewed before launch when needed. Local sessions store no token at all."));
    m_securityText2->setText(
        tr("Signing in with Microsoft and owning Minecraft: Java Edition are verified separately: the Xbox Live and Minecraft Services entitlement checks must both succeed."));
    m_renewButton->setText(tr("Renew session"));
    m_reloginButton->setText(tr("Sign in again"));
    m_appearanceTitle->setText(tr("Skin and cape"));
    m_slimCheck->setText(tr("Slim (Alex) skin model"));
    m_uploadSkinButton->setText(tr("Upload skin…"));
    m_clearSkinButton->setText(tr("Clear skin"));
    m_uploadCapeButton->setText(tr("Upload cape…"));
    m_clearCapeButton->setText(tr("Clear cape"));
    m_favoritesTitle->setText(tr("Favourite servers"));
    m_favoriteField->setPlaceholderText(tr("Server address, for example play.example.com"));
    m_addFavoriteButton->setText(tr("Add"));
    m_serversTitle->setText(tr("Server list"));
    m_serversDescription->setText(
        tr("Save named servers, query their MOTD, player count and latency, or start the game directly."));
    m_serverNameField->setPlaceholderText(tr("Server name"));
    m_serverAddressField->setPlaceholderText(tr("Address, for example play.example.com"));
    m_addServerButton->setText(m_editingServerIndex >= 0 ? tr("Save") : tr("Add server"));
    m_cancelServerEditButton->setText(tr("Cancel"));
    m_pingAllServersButton->setText(tr("Ping all"));
    m_signOutButton->setText(tr("Sign out"));
    m_copyCodeButton->setText(tr("Copy code"));
    m_openBrowserButton->setText(tr("Open browser"));
    m_cancelDeviceButton->setText(tr("Cancel"));
    m_signingInTitle->setText(tr("Signing in"));
    m_cancelSignInButton->setText(tr("Cancel"));
    m_thirdPartyTitle->setText(tr("Third party login (Yggdrasil)"));
    m_thirdPartyDescription->setText(
        tr("Sign in with an account of a Yggdrasil server such as LittleSkin. The account is used for the skins and for the servers of that server, it does not replace a Microsoft account."));
    m_serverTitle->setText(tr("Authentication server"));
    m_serverDescription->setText(
        tr("The address of the Yggdrasil API, for example https://littleskin.cn/api/yggdrasil"));
    m_userTitle->setText(tr("User name"));
    m_userDescription->setText(tr("The mail address or the name of your character."));
    m_userField->setPlaceholderText(tr("Mail address"));
    m_passwordTitle->setText(tr("Password"));
    m_passwordDescription->setText(tr("The password of your account on the server."));
    m_passwordField->setPlaceholderText(tr("Password"));
    m_yggSignInButton->setText(tr("Sign in"));
    m_oauthTitle->setText(tr("LittleSkin without a password"));
    m_oauthDescription->setText(
        tr("LittleSkin offers an OAuth device code flow. The launcher shows a code, you confirm it in the browser and no password is needed. The application has to be registered at LittleSkin and allowed to use the device code flow."));
    m_oauthClientTitle->setText(tr("OAuth client ID"));
    m_oauthClientDescription->setText(
        tr("The client ID of your application in the OAuth management of LittleSkin."));
    m_oauthClientField->setPlaceholderText(tr("Client ID"));
    m_oauthSignInButton->setText(tr("Sign in with a code"));
    m_codeFlowTitle->setText(tr("Authorisation code with the browser"));
    m_codeFlowDescription->setText(
        tr("The launcher opens the browser, you authorise there and the browser redirects back to a local address of the launcher. LittleSkin does not support PKCE, so the client secret of the application is needed."));
    m_secretTitle->setText(tr("Client secret"));
    m_secretDescription->setText(
        tr("The client secret of your application in the OAuth management of LittleSkin."));
    m_secretField->setPlaceholderText(tr("Client secret"));
    m_redirectTitle->setText(tr("Callback address"));
    m_redirectDescription->setText(
        tr("The address that LittleSkin redirects to. It has to be registered with the application."));
    m_codeFlowSignInButton->setText(tr("Sign in with the browser"));
    m_offlineTitle->setText(tr("Offline session"));
    m_offlineDescription->setText(
        tr("A local session starts the game without contacting Microsoft or Minecraft Services. Singleplayer and local worlds work, but no game content is owned: online servers, Realms and the skin service stay unavailable."));
    m_offlineName->setPlaceholderText(tr("Player name"));
    m_offlineButton->setText(tr("Play offline"));
    m_signedOutEmpty->setContent(
        QStringLiteral("user-identity"), tr("Not signed in"),
        tr("Use Microsoft's device-code flow. Veyra opens no embedded browser and never asks for your Microsoft password."),
        tr("Sign in with Microsoft"), QString(), m_app->accounts()->clientIdConfigured());
    m_signedOutBanner->setMessage(
        !m_app->accounts()->clientIdConfigured()
            ? tr("Sign-in is unavailable until a Microsoft OAuth client ID is configured in Settings.")
            : QString(),
        tr("Configure"), QStringLiteral("warning"));
    m_signedOutSteps->setText(
        tr("1. Veyra requests a one-time code from Microsoft.\n2. You authorize the code in your browser.\n3. Veyra verifies Xbox Live, the Minecraft profile and Java Edition ownership before saving the account."));
    refresh();
}

void AccountsPage::refresh()
{
    auto *accounts = m_app->accounts();
    const bool signedIn = accounts->signedIn();
    const bool signingIn = accounts->signingIn();
    const bool awaiting = accounts->awaitingDeviceCode();
    const bool configured = accounts->clientIdConfigured();

    m_configBanner->setMessage(
        !configured
            ? tr("Microsoft sign-in is not configured. Veyra needs an Azure public-client application ID with device-code flow enabled. No account data can be verified without it.")
            : QString(),
        configured ? QString() : tr("Open settings"), QStringLiteral("warning"));
    m_errorBanner->setMessage(accounts->error(), QString(), QStringLiteral("critical"));

    const bool injectorVisible = accounts->injectorVisible();
    m_injectorCard->setVisible(injectorVisible);
    if (injectorVisible) {
        m_injectorTitle->setText(accounts->injectorDownloading()
                                     ? tr("Downloading the authlib-injector…")
                                     : tr("The authlib-injector is ready."));
        const double progress = accounts->injectorProgress();
        if (progress <= 0 && accounts->injectorDownloading()) {
            m_injectorProgress->setRange(0, 0);
        } else {
            m_injectorProgress->setRange(0, 1000);
            m_injectorProgress->setValue(int(qBound(0.0, progress, 1.0) * 1000));
        }
        if (accounts->injectorBytesTotal() > 0) {
            m_injectorDetail->setText(
                tr("%1 of %2 KB downloaded (%3 %)")
                    .arg(qRound(accounts->injectorBytesReceived() / 1024.0))
                    .arg(qRound(accounts->injectorBytesTotal() / 1024.0))
                    .arg(qRound(progress * 100)));
        } else {
            m_injectorDetail->clear();
        }
    }

    m_storedCard->setVisible(accounts->accountCount() > 0);
    m_signInButton->setEnabled(configured && !signingIn);
    refreshAccountsList();

    m_signedInCard->setVisible(signedIn);
    m_securityCard->setVisible(signedIn);
    refreshSignedIn();

    m_appearanceCard->setVisible(signedIn);
    if (signedIn) {
        m_skinImage->setImageUrl(accounts->skinUrl());
        m_capeImage->setImageUrl(accounts->capeUrl());
        const bool canManageSkin = !accounts->offlineMode();
        m_uploadSkinButton->setEnabled(canManageSkin && !accounts->skinActionRunning());
        m_clearSkinButton->setEnabled(canManageSkin && !accounts->skinActionRunning());
        m_uploadCapeButton->setEnabled(canManageSkin && !accounts->skinActionRunning());
        m_clearCapeButton->setEnabled(canManageSkin && !accounts->skinActionRunning());
        m_slimCheck->setChecked(accounts->slimSkin());
        QString skinStatus = accounts->actionError().isEmpty()
            ? accounts->actionStatus() : accounts->actionError();
        if (skinStatus.isEmpty() && accounts->offlineMode())
            skinStatus = tr("Offline accounts have no skin service.");
        m_appearanceStatus->setText(skinStatus);
    }
    m_reloginButton->setVisible(signedIn && accounts->thirdPartyAccount());

    m_favoritesCard->setVisible(true);
    UiUtil::clearLayout(m_favoritesLayout);
    const QStringList favorites = m_app->settings()->favoriteServers();
    if (favorites.isEmpty()) {
        m_favoritesLayout->addWidget(makeLabel(tr("No favourite servers yet."),
                                               QStringLiteral("muted")));
    }
    for (const QString &server : favorites) {
        auto *row = new ListRow(false, m_favoritesCard);
        row->row()->addWidget(new IconLabel(QStringLiteral("network-server"), 18,
                                            QStringLiteral("muted"), row));
        auto *label = makeLabel(server, QStringLiteral("text"));
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        row->row()->addWidget(label, 1);
        auto *play = new AppButton(tr("Play"), QStringLiteral("media-playback-start"),
                                   QStringLiteral("secondary"), row);
        play->setEnabled(!m_app->activeInstanceId().isEmpty() && signedIn);
        connect(play, &QPushButton::clicked, this, [this, server] {
            if (!m_app->activeInstanceId().isEmpty())
                m_app->playInstanceQuickPlay(m_app->activeInstanceId(), QString(), server);
        });
        auto *remove = new AppButton(tr("Remove"), QString(), QStringLiteral("destructive"), row);
        connect(remove, &QPushButton::clicked, this, [this, server] {
            m_app->removeFavoriteServer(server);
        });
        row->row()->addWidget(play);
        row->row()->addWidget(remove);
        m_favoritesLayout->addWidget(row);
    }
    rebuildServers();

    m_deviceCard->setVisible(awaiting);
    if (awaiting) {
        m_deviceTitle->setText(accounts->thirdPartySignIn()
                                   ? tr("Authorize Veyra with the third party server")
                                   : tr("Authorize Veyra with Microsoft"));
        m_deviceStatus->setText(accounts->status());
        m_codeField->setText(accounts->userCode());
        m_deviceHint->setText(tr("Open %1 in a browser and enter the code above.")
                                  .arg(accounts->verificationUri()));
        m_openBrowserButton->setEnabled(!accounts->verificationUri().isEmpty());
    }

    m_signingInCard->setVisible(signingIn && !awaiting);
    if (signingIn && !awaiting)
        m_signingInStatus->setText(accounts->status());

    updateSignInButtons();
    updateOfflineButton();
    m_offlineCurrent->setVisible(accounts->offlineMode());
    m_offlineCurrent->setText(tr("Currently playing offline as %1.").arg(accounts->playerName()));

    m_signedOutCard->setVisible(!signedIn && !signingIn);
    if (!signedIn && !signingIn) {
        m_signedOutEmpty->setActionEnabled(configured);
        m_signedOutBanner->setMessage(
            !configured
                ? tr("Sign-in is unavailable until a Microsoft OAuth client ID is configured in Settings.")
                : QString(),
            configured ? QString() : tr("Configure"), QStringLiteral("warning"));
    }

    const QString bottom = accounts->status();
    m_bottomStatus->setVisible(!bottom.isEmpty() && !signedIn && !signingIn);
    m_bottomStatus->setText(bottom);
}

void AccountsPage::rebuildServers()
{
    if (!m_serversLayout)
        return;
    UiUtil::clearLayout(m_serversLayout);
    const QVariantList servers = m_app->settings()->servers();
    QHash<QString, QVariantMap> statusByAddress;
    for (const QVariant &value : m_app->serverStatuses()) {
        const QVariantMap status = value.toMap();
        statusByAddress.insert(status.value(QStringLiteral("address")).toString().toLower(), status);
    }
    m_addServerButton->setText(m_editingServerIndex >= 0 ? tr("Save") : tr("Add server"));
    m_cancelServerEditButton->setVisible(m_editingServerIndex >= 0);
    m_pingAllServersButton->setEnabled(!servers.isEmpty());
    if (servers.isEmpty()) {
        m_serversLayout->addWidget(makeLabel(tr("No servers saved yet."),
                                             QStringLiteral("muted")));
        return;
    }
    const bool signedIn = m_app->accounts()->signedIn();
    for (int serverIndex = 0; serverIndex < servers.size(); ++serverIndex) {
        const QVariantMap server = servers.at(serverIndex).toMap();
        const QString name = server.value(QStringLiteral("name")).toString();
        const QString address = server.value(QStringLiteral("address")).toString();
        auto *row = new ListRow(serverIndex % 2 == 1, m_serversCard);
        auto *icon = new IconLabel(QStringLiteral("network-server"), 18,
                                   QStringLiteral("muted"), row);
        row->row()->addWidget(icon, 0, Qt::AlignTop);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        auto *titleRow = new QHBoxLayout;
        titleRow->setSpacing(6);
        titleRow->addWidget(makeLabel(name, QStringLiteral("text"), QStringLiteral("demi")));
        titleRow->addWidget(makeLabel(address, QStringLiteral("muted"), QString(), -1.0));
        auto *statusPill = new StatusPill(QString(), QStringLiteral("neutral"), QString(), row);
        const QVariantMap status = statusByAddress.value(address.toLower());
        QString detail;
        if (status.isEmpty()) {
            statusPill->setPill(tr("Not pinged"), QStringLiteral("neutral"), QString());
            statusPill->setVisible(true);
        } else if (status.value(QStringLiteral("online")).toBool()) {
            statusPill->setPill(tr("Online"), QStringLiteral("positive"),
                                QStringLiteral("dialog-ok-apply"));
            detail = tr("%1 / %2 players · %3 ms")
                         .arg(status.value(QStringLiteral("playersOnline")).toInt())
                         .arg(status.value(QStringLiteral("playersMax")).toInt())
                         .arg(status.value(QStringLiteral("latency")).toInt());
            const QString motd = status.value(QStringLiteral("motd")).toString();
            if (!motd.isEmpty())
                detail += QStringLiteral(" · ") + motd;
            const QString version = status.value(QStringLiteral("version")).toString();
            if (!version.isEmpty())
                detail += QStringLiteral(" · ") + version;
        } else {
            statusPill->setPill(tr("Offline"), QStringLiteral("warning"),
                                QStringLiteral("dialog-warning"));
            detail = status.value(QStringLiteral("error")).toString();
        }
        titleRow->addWidget(statusPill);
        titleRow->addStretch(1);
        col->addLayout(titleRow);
        if (!detail.isEmpty()) {
            auto *detailLabel = makeLabel(detail, status.value(QStringLiteral("online")).toBool()
                                                  ? QStringLiteral("muted")
                                                  : QStringLiteral("warning"),
                                          QString(), -1.0, true, row);
            col->addWidget(detailLabel);
        }
        row->row()->addLayout(col, 1);
        auto *ping = new AppButton(tr("Ping"), QString(), QStringLiteral("secondary"), row);
        connect(ping, &QPushButton::clicked, this,
                [this, address] { m_app->pingServer(address); });
        row->row()->addWidget(ping, 0, Qt::AlignTop);
        auto *play = new AppButton(tr("Play"), QStringLiteral("media-playback-start"),
                                   QStringLiteral("secondary"), row);
        play->setEnabled(!m_app->activeInstanceId().isEmpty() && signedIn);
        connect(play, &QPushButton::clicked, this, [this, address] {
            if (!m_app->activeInstanceId().isEmpty())
                m_app->playInstanceQuickPlay(m_app->activeInstanceId(), QString(), address);
        });
        row->row()->addWidget(play, 0, Qt::AlignTop);
        auto *edit = new AppButton(tr("Edit"), QStringLiteral("document-edit"),
                                   QStringLiteral("quiet"), row);
        connect(edit, &QPushButton::clicked, this, [this, serverIndex, name, address] {
            m_editingServerIndex = serverIndex;
            m_serverNameField->setText(name);
            m_serverAddressField->setText(address);
            rebuildServers();
        });
        row->row()->addWidget(edit, 0, Qt::AlignTop);
        auto *remove = new AppButton(tr("Remove"), QString(), QStringLiteral("destructive"), row);
        connect(remove, &QPushButton::clicked, this, [this, serverIndex] {
            m_app->removeServer(serverIndex);
            if (m_editingServerIndex == serverIndex)
                m_editingServerIndex = -1;
            else if (m_editingServerIndex > serverIndex)
                --m_editingServerIndex;
            rebuildServers();
        });
        row->row()->addWidget(remove, 0, Qt::AlignTop);
        m_serversLayout->addWidget(row);
    }
}

void AccountsPage::refreshAccountsList()
{
    UiUtil::clearLayout(m_accountsLayout);
    int index = 0;
    for (const QVariant &value : m_app->accounts()->accounts()) {
        const QVariantMap data = value.toMap();
        const QString id = data.value(QStringLiteral("id")).toString();
        auto *row = new ListRow(index % 2 == 1, m_storedCard);
        auto *col = new QVBoxLayout;
        col->setSpacing(2);
        col->addWidget(makeLabel(data.value(QStringLiteral("name")).toString(),
                                 QStringLiteral("text"), QStringLiteral("demi")));
        const QString type = data.value(QStringLiteral("type")).toString();
        const QString server = data.value(QStringLiteral("server")).toString();
        const QString uuidShort = data.value(QStringLiteral("uuidShort")).toString();
        col->addWidget(makeLabel(server.isEmpty()
                                     ? tr("%1 · %2").arg(type, uuidShort)
                                     : tr("%1 · %2 · %3").arg(type, server, uuidShort),
                                 QStringLiteral("muted"), QString(), -1.0));
        row->row()->addLayout(col, 1);
        const bool offline = data.value(QStringLiteral("offline")).toBool();
        const bool thirdParty = data.value(QStringLiteral("thirdParty")).toBool();
        if (!offline && !thirdParty) {
            const bool owns = data.value(QStringLiteral("ownsMinecraft")).toBool();
            row->row()->addWidget(new StatusPill(
                owns ? tr("Java Edition verified") : tr("Ownership not verified"),
                owns ? QStringLiteral("positive") : QStringLiteral("critical"), QString(), row));
        }
        if (offline)
            row->row()->addWidget(new StatusPill(tr("Local session"), QStringLiteral("warning"), QString(), row));
        if (thirdParty)
            row->row()->addWidget(new StatusPill(tr("Third party account"), QStringLiteral("neutral"), QString(), row));
        if (!data.value(QStringLiteral("selected")).toBool()) {
            auto *use = new AppButton(tr("Use"), QString(), QStringLiteral("primary"), row);
            connect(use, &QPushButton::clicked, this,
                    [this, id] { m_app->accounts()->selectAccount(id); });
            row->row()->addWidget(use);
        }
        auto *remove = new AppButton(tr("Remove"), QString(), QStringLiteral("destructive"), row);
        connect(remove, &QPushButton::clicked, this,
                [this, id] { m_app->accounts()->removeAccount(id); });
        row->row()->addWidget(remove);
        m_accountsLayout->addWidget(row);
        ++index;
    }
}

void AccountsPage::refreshSignedIn()
{
    auto *accounts = m_app->accounts();
    if (!accounts->signedIn())
        return;
    const Theme *theme = Theme::instance();
    const QColor accent = theme ? theme->accent() : QColor(QStringLiteral("#3daee9"));
    QColor avatarBg = accent;
    avatarBg.setAlphaF(theme && theme->isDark() ? 0.28 : 0.18);
    m_avatar->setText(accounts->playerName().isEmpty()
                          ? QStringLiteral("?")
                          : accounts->playerName().left(1).toUpper());
    m_avatar->setStyleSheet(
        QStringLiteral("QLabel { background: rgba(%1,%2,%3,%4); border: 1px solid %5;"
                       " border-radius: 28px; color: %6; font-weight: 600; font-size: 20pt; }")
            .arg(avatarBg.red()).arg(avatarBg.green()).arg(avatarBg.blue())
            .arg(avatarBg.alpha()).arg(theme ? theme->border().name() : QStringLiteral("#888"))
            .arg(accent.name()));
    m_playerName->setText(accounts->playerName());
    m_typePill->setPill(accounts->accountType(),
                        accounts->offlineMode() ? QStringLiteral("warning") : QStringLiteral("neutral"));
    const bool offline = accounts->offlineMode();
    const bool third = accounts->thirdPartyAccount();
    m_ownershipPill->setVisible(!offline && !third);
    m_ownershipPill->setPill(accounts->ownsMinecraft() ? tr("Java Edition verified")
                                                       : tr("Ownership not verified"),
                             accounts->ownsMinecraft() ? QStringLiteral("positive")
                                                       : QStringLiteral("critical"),
                             accounts->ownsMinecraft() ? QStringLiteral("dialog-ok-apply")
                                                       : QStringLiteral("dialog-warning"));
    m_thirdPartyPill->setVisible(third);
    m_thirdPartyPill->setPill(tr("Third party account"), QStringLiteral("neutral"));
    m_offlinePill->setVisible(offline);
    m_offlinePill->setPill(tr("Local session"), QStringLiteral("warning"), QStringLiteral("dialog-warning"));
    m_uuidLabel->setFullText(tr("UUID %1").arg(accounts->playerUuid()));
    m_statusLabel->setFullText(accounts->status());
    m_renewButton->setVisible(!offline);
    m_renewButton->setEnabled(!accounts->signingIn());
    m_renewButton->setText(accounts->signingIn() ? tr("Working…") : tr("Renew session"));
}
