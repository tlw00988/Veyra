import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../components"

ScrollView {
    id: page

    signal navigateRequested(string pageName)

    clip: true
    contentWidth: availableWidth
    ScrollBar.vertical.policy: ScrollBar.AsNeeded

    Item {
        width: page.availableWidth
        implicitHeight: content.implicitHeight + theme.spaceXl * 2

        ColumnLayout {
            id: content
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: theme.spaceXl
            spacing: theme.spaceL

            PageHeader {
                Layout.fillWidth: true
                title: qsTr("Accounts")
                subtitle: qsTr("Sign in with Microsoft to verify ownership and obtain Minecraft session credentials.")
            }

            MessageBanner {
                Layout.fillWidth: true
                tone: "warning"
                visible: !app.accounts.clientIdConfigured
                text: qsTr("Microsoft sign-in is not configured. Veyra needs an Azure public-client application ID with device-code flow enabled. No account data can be verified without it.")
                actionText: qsTr("Open settings")
                onActionClicked: page.navigateRequested("settings")
            }

            MessageBanner {
                Layout.fillWidth: true
                text: app.accounts.error
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.accounts.injectorVisible

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceM

                    Icon {
                        name: "view-download"
                        iconSize: 20
                        color: theme.accent
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: theme.spaceXs

                        Label {
                            text: app.accounts.injectorDownloading
                                  ? qsTr("Downloading the authlib-injector…")
                                  : qsTr("The authlib-injector is ready.")
                            font.pointSize: theme.fontSize
                            color: theme.text
                        }

                        ProgressBar {
                            Layout.fillWidth: true
                            from: 0
                            to: 1
                            value: app.accounts.injectorProgress
                            indeterminate: app.accounts.injectorProgress <= 0
                                          && app.accounts.injectorDownloading
                        }

                        Label {
                            Layout.fillWidth: true
                            text: {
                                if (app.accounts.injectorBytesTotal <= 0)
                                    return "";
                                var received = app.accounts.injectorBytesReceived / 1024;
                                var total = app.accounts.injectorBytesTotal / 1024;
                                return qsTr("%1 of %2 KB downloaded (%3 %)")
                                    .arg(Math.round(received))
                                    .arg(Math.round(total))
                                    .arg(Math.round(app.accounts.injectorProgress * 100));
                            }
                            font.pointSize: theme.fontSizeSmall
                            color: theme.textMuted
                        }
                    }
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.accounts.accountCount > 0

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    Label {
                        text: qsTr("Stored accounts")
                        font.pointSize: theme.fontSizeHeading
                        font.weight: Font.DemiBold
                        color: theme.text
                        Layout.fillWidth: true
                    }

                    AppButton {
                        label: qsTr("Sign in with Microsoft")
                        iconName: "system-users"
                        enabled: app.accounts.clientIdConfigured && !app.accounts.signingIn
                        onClicked: app.signInMicrosoft()
                    }
                }

                Repeater {
                    model: app.accounts.accounts

                    delegate: Rectangle {
                        required property var modelData
                        required property int index

                        Layout.fillWidth: true
                        implicitHeight: accountRow.implicitHeight + theme.spaceM * 2
                        color: index % 2 === 0 ? "transparent" : theme.surfaceAlt
                        radius: theme.radius

                        RowLayout {
                            id: accountRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: theme.spaceM
                            spacing: theme.spaceS

                            Icon {
                                name: modelData.offline ? "user-identity" : "system-users"
                                iconSize: 18
                                color: modelData.selected ? theme.accent : theme.textMuted
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1

                                Label {
                                    text: modelData.name
                                    font.pointSize: theme.fontSize
                                    font.weight: Font.DemiBold
                                    color: theme.text
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: modelData.server
                                          ? qsTr("%1 · %2 · %3").arg(modelData.type)
                                                .arg(modelData.server)
                                                .arg(modelData.uuidShort)
                                          : qsTr("%1 · %2").arg(modelData.type)
                                                .arg(modelData.uuidShort)
                                    font.pointSize: theme.fontSizeSmall
                                    color: theme.textMuted
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            StatusPill {
                                visible: !modelData.offline && !modelData.thirdParty
                                text: modelData.ownsMinecraft
                                      ? qsTr("Java Edition verified")
                                      : qsTr("Ownership not verified")
                                tone: modelData.ownsMinecraft ? "positive" : "critical"
                            }

                            StatusPill {
                                visible: modelData.offline
                                text: qsTr("Local session")
                                tone: "warning"
                            }

                            StatusPill {
                                visible: modelData.thirdParty
                                text: qsTr("Third party account")
                                tone: "neutral"
                            }

                            AppButton {
                                visible: !modelData.selected
                                label: qsTr("Use")
                                variant: "primary"
                                onClicked: app.accounts.selectAccount(modelData.id)
                            }

                            AppButton {
                                label: qsTr("Remove")
                                variant: "destructive"
                                onClicked: app.accounts.removeAccount(modelData.id)
                            }
                        }
                    }
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.accounts.signedIn

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceL

                    Rectangle {
                        width: 56
                        height: 56
                        radius: 28
                        color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b,
                                       theme.dark ? 0.28 : 0.18)
                        border.width: 1
                        border.color: theme.border

                        Label {
                            anchors.centerIn: parent
                            text: app.accounts.playerName.length > 0
                                  ? app.accounts.playerName.charAt(0).toUpperCase() : "?"
                            font.pointSize: theme.fontSizeTitle
                            font.weight: Font.DemiBold
                            color: theme.accent
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: theme.spaceS

                            Label {
                                text: app.accounts.playerName
                                font.pointSize: theme.fontSizeHeading
                                font.weight: Font.DemiBold
                                color: theme.text
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }

                            StatusPill {
                                text: app.accounts.accountType
                                tone: app.accounts.offlineMode ? "warning" : "neutral"
                            }

                            StatusPill {
                                visible: !app.accounts.offlineMode
                                       && app.accounts.accountType !== qsTr("Yggdrasil")
                                text: app.accounts.ownsMinecraft
                                      ? qsTr("Java Edition verified")
                                      : qsTr("Ownership not verified")
                                tone: app.accounts.ownsMinecraft ? "positive" : "critical"
                                iconName: app.accounts.ownsMinecraft ? "dialog-ok-apply"
                                                                     : "dialog-warning"
                            }

                            StatusPill {
                                visible: app.accounts.accountType === qsTr("Yggdrasil")
                                text: qsTr("Third party account")
                                tone: "neutral"
                            }

                            StatusPill {
                                visible: app.accounts.offlineMode
                                text: qsTr("Local session")
                                tone: "warning"
                                iconName: "dialog-warning"
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("UUID %1").arg(app.accounts.playerUuid)
                            font.pointSize: theme.fontSizeSmall
                            font.family: "monospace"
                            color: theme.textMuted
                            elide: Text.ElideMiddle
                        }

                        Label {
                            Layout.fillWidth: true
                            text: app.accounts.status
                            font.pointSize: theme.fontSizeSmall
                            color: theme.textMuted
                            elide: Text.ElideRight
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    AppButton {
                        visible: !app.accounts.offlineMode
                        label: app.accounts.signingIn ? qsTr("Working…") : qsTr("Renew session")
                        iconName: "view-refresh"
                        enabled: !app.accounts.signingIn
                        onClicked: app.refreshMicrosoftSession()
                    }

                    Item { Layout.fillWidth: true }

                    AppButton {
                        label: qsTr("Sign out")
                        variant: "destructive"
                        onClicked: app.signOutMicrosoft()
                    }
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.accounts.signedIn

                Label {
                    text: qsTr("Session security")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Veyra stores the Microsoft refresh token and the Minecraft access token in its configuration directory with owner-only permissions. Tokens are never written to launch logs or exposed in the interface. The Minecraft session is renewed before launch when needed. Local sessions store no token at all.")
                    font.pointSize: theme.fontSize
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                    lineHeight: 1.15
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Signing in with Microsoft and owning Minecraft: Java Edition are verified separately: the Xbox Live and Minecraft Services entitlement checks must both succeed.")
                    font.pointSize: theme.fontSize
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                    lineHeight: 1.15
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.accounts.awaitingDeviceCode

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceM

                    Icon {
                        name: "user-identity"
                        iconSize: 26
                        color: theme.accent
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            text: app.accounts.thirdPartySignIn
                                  ? qsTr("Authorize Veyra with the third party server")
                                  : qsTr("Authorize Veyra with Microsoft")
                            font.pointSize: theme.fontSizeHeading
                            font.weight: Font.DemiBold
                            color: theme.text
                        }

                        Label {
                            text: app.accounts.status
                            font.pointSize: theme.fontSize
                            color: theme.textMuted
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                    }

                    BusyIndicator {
                        running: true
                        implicitWidth: 24
                        implicitHeight: 24
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 76
                    color: theme.surfaceAlt
                    border.width: 1
                    border.color: theme.border
                    radius: theme.radius

                    TextEdit {
                        id: codeField
                        anchors.centerIn: parent
                        width: parent.width - 20
                        height: parent.height - 10
                        text: app.accounts.userCode
                        readOnly: true
                        selectByMouse: true
                        color: theme.text
                        font.family: "monospace"
                        font.pointSize: theme.fontSizeTitle
                        font.weight: Font.DemiBold
                        horizontalAlignment: TextEdit.AlignHCenter
                        verticalAlignment: TextEdit.AlignVCenter
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Open %1 in a browser and enter the code above.").arg(app.accounts.verificationUri)
                    font.pointSize: theme.fontSize
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    AppButton {
                        label: qsTr("Open browser")
                        iconName: "globe"
                        variant: "primary"
                        enabled: app.accounts.verificationUri.length > 0
                        onClicked: Qt.openUrlExternally(app.accounts.verificationUri)
                    }

                    AppButton {
                        label: qsTr("Copy code")
                        iconName: "edit-copy"
                        onClicked: {
                            codeField.selectAll();
                            codeField.copy();
                        }
                    }

                    Item { Layout.fillWidth: true }

                    AppButton {
                        label: qsTr("Cancel")
                        onClicked: app.cancelMicrosoftSignIn()
                    }
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.accounts.signingIn
                        && !app.accounts.awaitingDeviceCode

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceM

                    BusyIndicator {
                        running: true
                        implicitWidth: 26
                        implicitHeight: 26
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            text: qsTr("Signing in")
                            font.pointSize: theme.fontSizeHeading
                            font.weight: Font.DemiBold
                            color: theme.text
                        }
                        Label {
                            Layout.fillWidth: true
                            text: app.accounts.status
                            font.pointSize: theme.fontSize
                            color: theme.textMuted
                            wrapMode: Text.Wrap
                        }
                    }

                    AppButton {
                        label: qsTr("Cancel")
                        onClicked: app.cancelMicrosoftSignIn()
                    }
                }
            }


            AppCard {
                Layout.fillWidth: true

                Label {
                    text: qsTr("Third party login (Yggdrasil)")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Sign in with an account of a Yggdrasil server such as LittleSkin. The account is used for the skins and for the servers of that server, it does not replace a Microsoft account.")
                    font.pointSize: theme.fontSize
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                    lineHeight: 1.15
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("Authentication server")
                    description: qsTr("The address of the Yggdrasil API, for example https://littleskin.cn/api/yggdrasil")

                    TextField {
                        id: yggdrasilServer
                        implicitWidth: 300
                        text: "https://littleskin.cn/api/yggdrasil"
                        font.pointSize: theme.fontSize
                    }
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("User name")
                    description: qsTr("The mail address or the name of your character.")

                    TextField {
                        id: yggdrasilUser
                        implicitWidth: 300
                        placeholderText: qsTr("Mail address")
                        font.pointSize: theme.fontSize
                        echoMode: TextInput.Password
                    }
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("Password")
                    description: qsTr("The password of your account on the server.")

                    TextField {
                        id: yggdrasilPassword
                        implicitWidth: 300
                        placeholderText: qsTr("Password")
                        font.pointSize: theme.fontSize
                        echoMode: TextInput.Password
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    AppButton {
                        label: qsTr("Sign in")
                        iconName: "system-users"
                        variant: "primary"
                        enabled: !app.accounts.signingIn
                        onClicked: app.accounts.signInYggdrasil(yggdrasilServer.text,
                                                                 yggdrasilUser.text,
                                                                 yggdrasilPassword.text)
                    }

                    Item { Layout.fillWidth: true }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: theme.border
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("LittleSkin without a password")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("LittleSkin offers an OAuth device code flow. The launcher shows a code, you confirm it in the browser and no password is needed. The application has to be registered at LittleSkin and allowed to use the device code flow.")
                    font.pointSize: theme.fontSize
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                    lineHeight: 1.15
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("OAuth client ID")
                    description: qsTr("The client ID of your application in the OAuth management of LittleSkin.")

                    TextField {
                        id: yggdrasilClientId
                        implicitWidth: 300
                        placeholderText: qsTr("Client ID")
                        font.pointSize: theme.fontSize
                        text: app.settings.thirdPartyClientId
                        onEditingFinished: app.settings.thirdPartyClientId = text.trim()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    AppButton {
                        label: qsTr("Sign in with a code")
                        iconName: "edit-find"
                        enabled: !app.accounts.signingIn && yggdrasilClientId.text.trim().length > 0
                        onClicked: app.accounts.signInYggdrasilOauth(yggdrasilServer.text,
                                                                    yggdrasilClientId.text.trim())
                    }

                    Item { Layout.fillWidth: true }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: theme.border
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Authorisation code with the browser")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("The launcher opens the browser, you authorise there and the browser redirects back to a local address of the launcher. LittleSkin does not support PKCE, so the client secret of the application is needed.")
                    font.pointSize: theme.fontSize
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                    lineHeight: 1.15
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("Client secret")
                    description: qsTr("The client secret of your application in the OAuth management of LittleSkin.")

                    TextField {
                        id: yggdrasilSecret
                        implicitWidth: 300
                        placeholderText: qsTr("Client secret")
                        font.pointSize: theme.fontSize
                        echoMode: TextInput.Password
                        text: app.settings.thirdPartyClientSecret
                        onEditingFinished: app.settings.thirdPartyClientSecret = text.trim()
                    }
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("Callback address")
                    description: qsTr("The address that LittleSkin redirects to. It has to be registered with the application.")

                    TextField {
                        id: yggdrasilRedirect
                        implicitWidth: 300
                        text: app.settings.thirdPartyRedirectUri
                        font.pointSize: theme.fontSize
                        onEditingFinished: app.settings.thirdPartyRedirectUri = text.trim()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    AppButton {
                        label: qsTr("Sign in with the browser")
                        iconName: "globe"
                        variant: "primary"
                        enabled: !app.accounts.signingIn
                                 && yggdrasilClientId.text.trim().length > 0
                                 && yggdrasilSecret.text.trim().length > 0
                        onClicked: app.accounts.signInYggdrasilOauthCode(yggdrasilClientId.text.trim(),
                                                                          yggdrasilSecret.text.trim(),
                                                                          yggdrasilRedirect.text.trim())
                    }

                    Item { Layout.fillWidth: true }
                }
            }

            AppCard {
                Layout.fillWidth: true

                Label {
                    text: qsTr("Offline session")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("A local session starts the game without contacting Microsoft or Minecraft Services. Singleplayer and local worlds work, but no game content is owned: online servers, Realms and the skin service stay unavailable.")
                    font.pointSize: theme.fontSize
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                    lineHeight: 1.15
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    TextField {
                        id: offlineName
                        Layout.fillWidth: true
                        placeholderText: qsTr("Player name")
                        maximumLength: 16
                        text: ""
                        onAccepted: offlineButton.clicked()
                    }

                    AppButton {
                        id: offlineButton
                        label: qsTr("Play offline")
                        iconName: "go-home"
                        variant: "primary"
                        enabled: offlineName.text.trim().length > 0
                        onClicked: {
                            app.accounts.signInOffline(offlineName.text);
                            offlineName.text = "";
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: app.accounts.offlineMode
                    text: qsTr("Currently playing offline as %1.").arg(app.accounts.playerName)
                    font.pointSize: theme.fontSizeSmall
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: !app.accounts.signedIn && !app.accounts.signingIn

                EmptyState {
                    Layout.fillWidth: true
                    iconName: "user-identity"
                    title: qsTr("Not signed in")
                    description: qsTr("Use Microsoft's device-code flow. Veyra opens no embedded browser and never asks for your Microsoft password.")
                    actionText: qsTr("Sign in with Microsoft")
                    actionEnabled: app.accounts.clientIdConfigured
                    onActionClicked: app.signInMicrosoft()
                }

                MessageBanner {
                    Layout.fillWidth: true
                    tone: "warning"
                    visible: !app.accounts.clientIdConfigured
                    text: qsTr("Sign-in is unavailable until a Microsoft OAuth client ID is configured in Settings.")
                    actionText: qsTr("Configure")
                    onActionClicked: page.navigateRequested("settings")
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("1. Veyra requests a one-time code from Microsoft.\n2. You authorize the code in your browser.\n3. Veyra verifies Xbox Live, the Minecraft profile and Java Edition ownership before saving the account.")
                    font.pointSize: theme.fontSize
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                    lineHeight: 1.2
                }
            }

            Label {
                Layout.fillWidth: true
                visible: app.accounts.status.length > 0 && !app.accounts.signedIn
                         && !app.accounts.signingIn
                text: app.accounts.status
                font.pointSize: theme.fontSizeSmall
                color: theme.textMuted
                wrapMode: Text.Wrap
            }

            Item { Layout.fillHeight: true; implicitHeight: 1 }
        }
    }


}
