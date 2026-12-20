#pragma once

#include <QScrollArea>

class AppController;
class AppButton;
class AppCard;
class ElidedLabel;
class EmptyState;
class IconLabel;
class MessageBanner;
class PageHeader;
class QLabel;
class QLineEdit;
class QProgressBar;
class QCheckBox;
class RemoteImage;
class QVBoxLayout;

class AccountsPage : public QScrollArea
{
    Q_OBJECT
public:
    explicit AccountsPage(AppController *app, QWidget *parent = nullptr);
    void retranslateUi();

signals:
    void navigateRequested(const QString &pageName);

private:
    void refresh();
    void rebuildServers();
    void refreshAccountsList();
    void refreshSignedIn();
    void updateOfflineButton();
    void updateSignInButtons();

    AppController *m_app = nullptr;
    PageHeader *m_header = nullptr;
    MessageBanner *m_configBanner = nullptr;
    MessageBanner *m_errorBanner = nullptr;

    AppCard *m_injectorCard = nullptr;
    QLabel *m_injectorTitle = nullptr;
    QProgressBar *m_injectorProgress = nullptr;
    QLabel *m_injectorDetail = nullptr;

    AppCard *m_storedCard = nullptr;
    QLabel *m_storedTitle = nullptr;
    AppButton *m_signInButton = nullptr;
    QVBoxLayout *m_accountsLayout = nullptr;

    AppCard *m_signedInCard = nullptr;
    QLabel *m_avatar = nullptr;
    QLabel *m_playerName = nullptr;
    class StatusPill *m_typePill = nullptr;
    class StatusPill *m_ownershipPill = nullptr;
    class StatusPill *m_thirdPartyPill = nullptr;
    class StatusPill *m_offlinePill = nullptr;
    ElidedLabel *m_uuidLabel = nullptr;
    ElidedLabel *m_statusLabel = nullptr;
    AppButton *m_renewButton = nullptr;
    AppButton *m_reloginButton = nullptr;
    AppButton *m_signOutButton = nullptr;

    AppCard *m_appearanceCard = nullptr;
    QLabel *m_appearanceTitle = nullptr;
    RemoteImage *m_skinImage = nullptr;
    RemoteImage *m_capeImage = nullptr;
    QCheckBox *m_slimCheck = nullptr;
    AppButton *m_uploadSkinButton = nullptr;
    AppButton *m_clearSkinButton = nullptr;
    AppButton *m_uploadCapeButton = nullptr;
    AppButton *m_clearCapeButton = nullptr;
    QLabel *m_appearanceStatus = nullptr;

    AppCard *m_favoritesCard = nullptr;
    QLabel *m_favoritesTitle = nullptr;
    QLineEdit *m_favoriteField = nullptr;
    AppButton *m_addFavoriteButton = nullptr;
    QVBoxLayout *m_favoritesLayout = nullptr;

    AppCard *m_serversCard = nullptr;
    QLabel *m_serversTitle = nullptr;
    QLabel *m_serversDescription = nullptr;
    QLineEdit *m_serverNameField = nullptr;
    QLineEdit *m_serverAddressField = nullptr;
    AppButton *m_addServerButton = nullptr;
    AppButton *m_cancelServerEditButton = nullptr;
    AppButton *m_pingAllServersButton = nullptr;
    QVBoxLayout *m_serversLayout = nullptr;
    int m_editingServerIndex = -1;

    AppCard *m_securityCard = nullptr;
    QLabel *m_securityTitle = nullptr;
    QLabel *m_securityText1 = nullptr;
    QLabel *m_securityText2 = nullptr;

    AppCard *m_deviceCard = nullptr;
    QLabel *m_deviceTitle = nullptr;
    QLabel *m_deviceStatus = nullptr;
    QLineEdit *m_codeField = nullptr;
    QLabel *m_deviceHint = nullptr;
    AppButton *m_openBrowserButton = nullptr;
    AppButton *m_copyCodeButton = nullptr;
    AppButton *m_cancelDeviceButton = nullptr;
    QProgressBar *m_deviceBusy = nullptr;

    AppCard *m_signingInCard = nullptr;
    QLabel *m_signingInTitle = nullptr;
    QLabel *m_signingInStatus = nullptr;
    AppButton *m_cancelSignInButton = nullptr;
    QProgressBar *m_signingInBusy = nullptr;

    AppCard *m_thirdPartyCard = nullptr;
    QLabel *m_thirdPartyTitle = nullptr;
    QLabel *m_thirdPartyDescription = nullptr;
    QLabel *m_serverTitle = nullptr;
    QLabel *m_serverDescription = nullptr;
    QLineEdit *m_serverField = nullptr;
    QLabel *m_userTitle = nullptr;
    QLabel *m_userDescription = nullptr;
    QLineEdit *m_userField = nullptr;
    QLabel *m_passwordTitle = nullptr;
    QLabel *m_passwordDescription = nullptr;
    QLineEdit *m_passwordField = nullptr;
    AppButton *m_yggSignInButton = nullptr;
    QLabel *m_oauthTitle = nullptr;
    QLabel *m_oauthDescription = nullptr;
    QLabel *m_oauthClientTitle = nullptr;
    QLabel *m_oauthClientDescription = nullptr;
    QLineEdit *m_oauthClientField = nullptr;
    AppButton *m_oauthSignInButton = nullptr;
    QLabel *m_codeFlowTitle = nullptr;
    QLabel *m_codeFlowDescription = nullptr;
    QLabel *m_secretTitle = nullptr;
    QLabel *m_secretDescription = nullptr;
    QLineEdit *m_secretField = nullptr;
    QLabel *m_redirectTitle = nullptr;
    QLabel *m_redirectDescription = nullptr;
    QLineEdit *m_redirectField = nullptr;
    AppButton *m_codeFlowSignInButton = nullptr;

    AppCard *m_offlineCard = nullptr;
    QLabel *m_offlineTitle = nullptr;
    QLabel *m_offlineDescription = nullptr;
    QLineEdit *m_offlineName = nullptr;
    AppButton *m_offlineButton = nullptr;
    QLabel *m_offlineCurrent = nullptr;

    AppCard *m_signedOutCard = nullptr;
    EmptyState *m_signedOutEmpty = nullptr;
    MessageBanner *m_signedOutBanner = nullptr;
    QLabel *m_signedOutSteps = nullptr;

    QLabel *m_bottomStatus = nullptr;
};
