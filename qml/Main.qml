import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "components"
import "pages"

ApplicationWindow {
    id: window

    visible: true
    width: 1180
    height: 760
    minimumWidth: 920
    minimumHeight: 600
    title: qsTr("Veyra Launcher")
    color: theme.background

    property var pageOrder: ["overview", "instances", "mods", "resourcepacks",
                             "datapacks", "shaderpacks", "accounts", "settings"]
    property string currentPage: "overview"
    property bool allowClose: false

    // Development aid: opens a dialog of a page for screenshots.
    function openDialog(dialogName) {
        if (dialogName === "install")
            instancesPage.openInstallDialog();
        else if (dialogName === "modpack")
            instancesPage.openModpackDialog();
        else if (dialogName === "loaderlog")
            modsPage.openLoaderLog();
        else if (dialogName === "moddetails")
            modsPage.openDetailsDialog();
        else if (dialogName === "quickplay")
            instancesPage.openQuickPlayDialog();
        else if (dialogName === "mrpack")
            instancesPage.openMrpackDialog();
    }

    // Opens the install dialog with a loader type (development aid).
    function openInstallDialogWith(type) {
        instancesPage.openInstallDialogWith(type);
    }

    function navigate(pageName) {
        if (pageOrder.indexOf(pageName) >= 0)
            currentPage = pageName;
    }

    Component.onCompleted: {
        var saved = app.settings.lastPage;
        if (pageOrder.indexOf(saved) >= 0)
            currentPage = saved;
    }

    onCurrentPageChanged: app.settings.lastPage = currentPage

    Shortcut { sequence: "Ctrl+1"; onActivated: window.navigate("overview") }
    Shortcut { sequence: "Ctrl+2"; onActivated: window.navigate("instances") }
    Shortcut { sequence: "Ctrl+3"; onActivated: window.navigate("mods") }
    Shortcut { sequence: "Ctrl+4"; onActivated: window.navigate("accounts") }
    Shortcut { sequence: "Ctrl+5"; onActivated: window.navigate("settings") }

    onClosing: function(close) {
        if (window.allowClose)
            return;
        if (app.gameRunning || app.installer.running) {
            close.accepted = false;
            quitDialog.open();
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: theme.sidebarWidth
            color: theme.sidebar

            Rectangle {
                anchors.right: parent.right
                width: 1
                height: parent.height
                color: theme.border
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: theme.spaceM
                spacing: theme.spaceXs

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 6
                    Layout.topMargin: theme.spaceS
                    Layout.bottomMargin: theme.spaceM
                    spacing: theme.spaceS

                    Icon {
                        name: "applications-games"
                        iconSize: 26
                        color: theme.accent
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Label {
                            text: qsTr("Veyra")
                            font.pointSize: theme.fontSizeHeading
                            font.weight: Font.DemiBold
                            color: theme.text
                        }
                        Label {
                            text: qsTr("Launcher")
                            font.pointSize: theme.fontSizeSmall
                            color: theme.textMuted
                        }
                    }
                }

                NavButton {
                    Layout.fillWidth: true
                    label: qsTr("Overview")
                    iconName: "go-home"
                    selected: window.currentPage === "overview"
                    onClicked: window.navigate("overview")
                }
                NavButton {
                    Layout.fillWidth: true
                    label: qsTr("Instances")
                    iconName: "view-grid"
                    selected: window.currentPage === "instances"
                    onClicked: window.navigate("instances")
                }
                NavButton {
                    Layout.fillWidth: true
                    label: qsTr("Mods")
                    iconName: "system-search"
                    selected: window.currentPage === "mods"
                    onClicked: window.navigate("mods")
                }
                NavButton {
                    Layout.fillWidth: true
                    label: qsTr("Resource packs")
                    iconName: "document-import"
                    selected: window.currentPage === "resourcepacks"
                    onClicked: window.navigate("resourcepacks")
                }
                NavButton {
                    Layout.fillWidth: true
                    label: qsTr("Data packs")
                    iconName: "drive-harddisk"
                    selected: window.currentPage === "datapacks"
                    onClicked: window.navigate("datapacks")
                }
                NavButton {
                    Layout.fillWidth: true
                    label: qsTr("Shader packs")
                    iconName: "preferences-desktop-theme"
                    selected: window.currentPage === "shaderpacks"
                    onClicked: window.navigate("shaderpacks")
                }
                NavButton {
                    Layout.fillWidth: true
                    label: qsTr("Accounts")
                    iconName: "system-users"
                    selected: window.currentPage === "accounts"
                    onClicked: window.navigate("accounts")
                }
                NavButton {
                    Layout.fillWidth: true
                    label: qsTr("Settings")
                    iconName: "settings-configure"
                    selected: window.currentPage === "settings"
                    onClicked: window.navigate("settings")
                }

                Item { Layout.fillHeight: true }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: theme.border
                    Layout.bottomMargin: theme.spaceS
                }

                Rectangle {
                    id: accountSummary
                    Layout.fillWidth: true
                    implicitHeight: 46
                    radius: theme.radius
                    color: accountMouse.containsMouse ? theme.hover : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: theme.spaceS
                        anchors.rightMargin: theme.spaceS
                        spacing: theme.spaceS

                        Icon {
                            name: "user-identity"
                            iconSize: 18
                            color: app.accounts.signedIn ? theme.positive : theme.textMuted
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Label {
                                Layout.fillWidth: true
                                text: app.accounts.signedIn ? app.accounts.playerName
                                                            : qsTr("Not signed in")
                                font.pointSize: theme.fontSizeSmall
                                color: theme.text
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                text: app.accounts.signedIn
                                      ? (app.accounts.offlineMode
                                         ? qsTr("Offline session")
                                         : (app.accounts.accountType === qsTr("Yggdrasil")
                                            ? qsTr("Third party account")
                                            : (app.accounts.ownsMinecraft
                                               ? qsTr("Java Edition verified")
                                               : qsTr("Ownership not verified"))))
                                      : qsTr("Microsoft account")
                                font.pointSize: theme.fontSizeSmall
                                color: theme.textMuted
                                elide: Text.ElideRight
                            }
                        }
                    }

                    MouseArea {
                        id: accountMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: window.navigate("accounts")
                    }
                }

                Rectangle {
                    id: javaSummary
                    Layout.fillWidth: true
                    implicitHeight: 46
                    radius: theme.radius
                    color: javaMouse.containsMouse ? theme.hover : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: theme.spaceS
                        anchors.rightMargin: theme.spaceS
                        spacing: theme.spaceS

                        Icon {
                            name: "utilities-terminal"
                            iconSize: 18
                            color: app.activeInstanceJava.ready ? theme.positive : theme.warning
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Label {
                                Layout.fillWidth: true
                                text: app.activeInstanceJava.summary || app.javaSummary
                                font.pointSize: theme.fontSizeSmall
                                color: theme.text
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                text: qsTr("Java runtime")
                                font.pointSize: theme.fontSizeSmall
                                color: theme.textMuted
                            }
                        }
                    }

                    MouseArea {
                        id: javaMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: window.navigate("settings")
                    }
                }

                Label {
                    Layout.fillWidth: true
                    Layout.leftMargin: 6
                    Layout.topMargin: theme.spaceXs
                    text: qsTr("Veyra %1").arg(app.appVersion)
                    font.pointSize: theme.fontSizeSmall
                    color: theme.textFaint
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: window.pageOrder.indexOf(window.currentPage)

                OverviewPage {
                    id: overviewPage
                    onNavigateRequested: function(pageName) { window.navigate(pageName); }
                }

                InstancesPage {
                    id: instancesPage
                    onNavigateRequested: function(pageName) { window.navigate(pageName); }
                }

                ModsPage {
                    id: modsPage
                    onNavigateRequested: function(pageName) { window.navigate(pageName); }
                }

                ResourcePacksPage {
                    id: resourcePacksPage
                    onNavigateRequested: function(pageName) { window.navigate(pageName); }
                }

                DatapacksPage {
                    id: datapacksPage
                    onNavigateRequested: function(pageName) { window.navigate(pageName); }
                }

                ShaderPacksPage {
                    id: shaderPacksPage
                    onNavigateRequested: function(pageName) { window.navigate(pageName); }
                }

                AccountsPage {
                    id: accountsPage
                    onNavigateRequested: function(pageName) { window.navigate(pageName); }
                }

                SettingsPage {
                    id: settingsPage
                }
            }

            // Shows every download of the launcher, wherever it was started.
            ActivityBar {
                Layout.fillWidth: true
                visible: app.downloadActive
                title: app.downloadTitle
                detail: app.downloadDetail
                fraction: app.downloadProgress
            }
        }
    }

    Connections {
        target: app.accounts
        function onYggdrasilProfilesChanged() {
            if (app.accounts.yggdrasilProfiles.length > 0)
                profileDialog.open();
        }
    }

    Connections {
        target: app
        function onInstallStarted() {
            window.navigate("instances");
        }
        function onInstallCompleted(instanceId) {
            window.navigate("instances");
        }
    }

        Dialog {
            id: profileDialog

            modal: true
            width: 420
            padding: theme.spaceL
            anchors.centerIn: Overlay.overlay
            closePolicy: Popup.CloseOnEscape

            background: Rectangle {
                color: theme.surface
                border.width: 1
                border.color: theme.border
                radius: theme.radius
            }

            contentItem: ColumnLayout {
                spacing: theme.spaceM

                Label {
                    text: qsTr("Choose a character")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("The account has several characters. Choose the one that should be used.")
                    font.pointSize: theme.fontSize
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                }

                Repeater {
                    model: app.accounts.yggdrasilProfiles

                    delegate: Rectangle {
                        required property var modelData
                        required property int index

                        Layout.fillWidth: true
                        implicitHeight: 44
                        radius: theme.radius
                        color: index % 2 === 0 ? "transparent" : theme.surfaceAlt

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: theme.spaceS
                            anchors.rightMargin: theme.spaceS
                            spacing: theme.spaceS

                            Icon {
                                name: "user-identity"
                                iconSize: 18
                                color: theme.accent
                            }

                            Label {
                                text: modelData.name
                                font.pointSize: theme.fontSize
                                color: theme.text
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            AppButton {
                                label: qsTr("Use")
                                variant: "primary"
                                onClicked: {
                                    profileDialog.close();
                                    app.accounts.selectYggdrasilProfile(modelData.id);
                                }
                            }
                        }
                    }
                }
            }

            footer: Item {
                implicitHeight: footerRow10.implicitHeight + theme.spaceS + theme.spaceL / 2

                RowLayout {
                    id: footerRow10
                    anchors.fill: parent
                    anchors.leftMargin: theme.spaceL
                    anchors.rightMargin: theme.spaceL
                    anchors.bottomMargin: theme.spaceL / 2
                    anchors.topMargin: theme.spaceS
                    spacing: theme.spaceS

                    Item { Layout.fillWidth: true }

                    AppButton {
                        label: qsTr("Cancel")
                        onClicked: profileDialog.close()
                    }
                }
            }
        }

    Dialog {
        id: quitDialog

        modal: true
        width: 480
        padding: theme.spaceL
        anchors.centerIn: Overlay.overlay
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            color: theme.surface
            border.width: 1
            border.color: theme.border
            radius: theme.radius
        }

        contentItem: ColumnLayout {
            spacing: theme.spaceM

            Label {
                text: app.gameRunning ? qsTr("Minecraft is running")
                                      : qsTr("Installation in progress")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Label {
                Layout.fillWidth: true
                text: app.gameRunning
                      ? qsTr("Closing Veyra will stop the Minecraft process. Quit anyway?")
                      : qsTr("Closing Veyra will cancel the current installation. Quit anyway?")
                font.pointSize: theme.fontSize
                color: theme.textMuted
                wrapMode: Text.Wrap
            }
        }

        footer: Item {
            implicitHeight: footerRow11.implicitHeight + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: footerRow11
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS
                Item { Layout.fillWidth: true }
                AppButton {
                    label: qsTr("Cancel")
                    onClicked: quitDialog.close()
                }
                AppButton {
                    label: app.gameRunning ? qsTr("Stop game and quit")
                                           : qsTr("Cancel installation and quit")
                    variant: "destructive"
                    onClicked: {
                        if (app.gameRunning)
                            app.stopGame();
                        else
                            app.cancelInstall();
                        window.allowClose = true;
                        window.close();
                    }
                }
            }
        }
    }
}
