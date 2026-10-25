import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import "../components"

Item {
    id: page

    signal navigateRequested(string pageName)

    property var active: app.activeInstance
    // The lines of the log view. The source is a joined string; the list
    // view needs real lines so that it can size its content horizontally
    // (the wide launch command line scrolls instead of being cut off).
    property var logLines: {
        var text = app.gameLogText.length > 0 ? app.gameLogText : app.game.logText;
        return text.length > 0 ? text.split("\n") : [];
    }
    property var activeJava: app.activeInstanceJava
    // The loader versions of the install dialog. The list is empty while the
    // versions are loaded, so that a version of another loader type cannot
    // be picked.
    property var installLoaderVersionList: []
    // The loader types in the order of the combo box. The type is taken from
    // the index and not from the translated text, because the text of a combo
    // box is not always up to date when the index is set from the code.
    property var loaderTypes: ["", "fabric", "quilt", "forge", "neoforge"]
    property string removeId
    property string removeName

    function typeLabel(type) {
        if (!type)
            return "";
        if (type === "release")
            return qsTr("Release");
        if (type === "snapshot")
            return qsTr("Snapshot");
        if (type === "old_beta")
            return qsTr("Old Beta");
        if (type === "old_alpha")
            return qsTr("Old Alpha");
        return type;
    }

    function openInstallDialog() {
        app.ensureVersions();
        installDialog.rebuild();
        installDialog.open();
    }

    // Opens the Quick Play dialog (development aid for screenshots).
    function openQuickPlayDialog() {
        quickPlayDialog.open();
    }

    // Opens the pack management dialogs (development aid for screenshots).
    function openResourcePacksDialog() {
        app.refreshResourcePacks();
        resourcePacksDialog.open();
    }

    function openDatapacksDialog() {
        app.refreshDatapacks();
        datapacksDialog.open();
    }

    // Opens the install dialog with a loader type — or with a version
    // category key (release/snapshot/old/april), which the screenshot aid
    // uses (development aid).
    function openInstallDialogWith(arg) {
        app.ensureVersions();
        installDialog.rebuild();
        var category = installDialog.categories
                           ? installDialog.categories.findIndex(function (entry) {
                                 return entry.key === arg;
                             })
                           : -1;
        if (category >= 0) {
            categoryCombo.currentIndex = category;
            loaderCombo.currentIndex = 0;
        } else {
            loaderCombo.currentIndex = arg === "fabric" ? 1
                                    : arg === "quilt" ? 2
                                    : arg === "forge" ? 3
                                    : arg === "neoforge" ? 4 : 0;
        }
        installDialog.open();
    }

    function openModpackDialog() {
        modpackDialog.open();
    }

    // The name of a loader in a readable form.
    function loaderName(type) {
        if (!type)
            return "";
        return type.charAt(0).toUpperCase() + type.slice(1);
    }


    TextEdit {
        id: logClipboard
        visible: false
        width: 0
        height: 0
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.spaceXl
        spacing: theme.spaceL

        PageHeader {
            Layout.fillWidth: true
            title: qsTr("Instances")
            subtitle: qsTr("Install and manage isolated Minecraft: Java Edition game directories.")

            AppButton {
                label: qsTr("Import modpack")
                iconName: "document-open"
                enabled: !app.installer.running && !app.modpacks.running
                onClicked: modpackDialog.open()
            }

            AppButton {
                label: qsTr("Import instance")
                iconName: "document-open"
                enabled: !app.transfers.running
                onClicked: importInstanceDialog.open()
            }

            AppButton {
                label: qsTr("Install Minecraft")
                iconName: "list-add"
                variant: "primary"
                enabled: !app.installer.running
                onClicked: page.openInstallDialog()
            }
        }

        MessageBanner {
            Layout.fillWidth: true
            text: app.launchError
            actionText: app.launchError.length > 0 ? qsTr("Open launch log") : ""
            onActionClicked: app.openGameLog()
        }

        Rectangle {
            Layout.fillWidth: true
            visible: app.installer.running || app.installError.length > 0 || app.installCanceled
            implicitHeight: taskContent.implicitHeight + theme.spaceL
            color: theme.surface
            border.width: 1
            border.color: app.installError.length > 0 && !app.installer.running
                          ? Qt.rgba(theme.critical.r, theme.critical.g, theme.critical.b, 0.5)
                          : (app.installCanceled && !app.installer.running
                             ? Qt.rgba(theme.warning.r, theme.warning.g, theme.warning.b, 0.5)
                             : theme.border)
            radius: theme.radius

            ColumnLayout {
                id: taskContent
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: theme.spaceL
                spacing: theme.spaceS

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    Icon {
                        name: app.installer.running ? "download"
                              : app.installCanceled ? "dialog-information" : "dialog-error"
                        iconSize: 18
                        color: app.installError.length > 0 && !app.installer.running
                               ? theme.critical
                               : (app.installCanceled ? theme.warning : theme.accent)
                    }

                    Label {
                        text: app.installer.running ? app.installer.stage
                              : app.installCanceled ? qsTr("Installation canceled")
                                                    : qsTr("Installation failed")
                        font.pointSize: theme.fontSize
                        font.weight: Font.DemiBold
                        color: theme.text
                        Layout.fillWidth: true
                    }

                    Label {
                        visible: app.installer.running
                        text: Math.round(app.installer.progress * 100) + "%"
                        font.pointSize: theme.fontSizeSmall
                        color: theme.textMuted
                    }
                }

                Rectangle {
                    visible: app.installer.running
                    Layout.fillWidth: true
                    implicitHeight: 6
                    radius: 3
                    color: theme.surfaceAlt

                    Rectangle {
                        height: parent.height
                        width: parent.width * Math.max(0, Math.min(1, app.installer.progress))
                        radius: parent.radius
                        color: theme.accent
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: app.installer.running ? app.installer.detail
                          : app.installCanceled
                            ? qsTr("Verified files were kept. Retry continues without re-downloading them.")
                            : app.installError
                    font.pointSize: theme.fontSizeSmall
                    color: app.installError.length > 0 && !app.installer.running
                           ? theme.critical : theme.textMuted
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    Item { Layout.fillWidth: true }

                    AppButton {
                        visible: app.installer.running
                        label: qsTr("Cancel")
                        onClicked: app.cancelInstall()
                    }

                    AppButton {
                        visible: !app.installer.running
                                 && (app.installError.length > 0 || app.installCanceled)
                        label: qsTr("Retry")
                        iconName: "view-refresh"
                        variant: "primary"
                        onClicked: app.retryInstall()
                    }
                }
            }
        }

        DownloadProgress {
            Layout.fillWidth: true
            busy: app.loaders.busy
            title: qsTr("Installing the %1 loader").arg(page.loaderName(app.loaders.type))
            detail: app.loaders.progressText.length > 0 ? app.loaders.progressText
                                                        : app.loaders.status
            fraction: app.loaders.progress
            cancelText: qsTr("Cancel")
            onCancelClicked: app.cancelLoaderInstall()
        }

        DownloadProgress {
            Layout.fillWidth: true
            busy: app.modpacks.running
            title: qsTr("Importing the modpack")
            detail: app.modpacks.progressText.length > 0 ? app.modpacks.progressText
                                                        : app.modpacks.status
            fraction: app.modpacks.progress
            cancelText: qsTr("Cancel")
            onCancelClicked: app.cancelModpackImport()
        }

        DownloadProgress {
            Layout.fillWidth: true
            busy: app.transfers.running
            title: app.transfers.status
            detail: app.transfers.progressText
            fraction: app.transfers.progress
        }

        AppCard {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: app.instances.count === 0 && !app.installer.running

            EmptyState {
                Layout.fillWidth: true
                Layout.fillHeight: true
                iconName: "applications-games"
                title: qsTr("No instances installed")
                description: qsTr("Create an instance by downloading an official Minecraft version. Every instance gets its own libraries, assets and game directory.")
                actionText: qsTr("Install Minecraft")
                onActionClicked: page.openInstallDialog()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: theme.spaceL
            visible: app.instances.count > 0

            Rectangle {
                Layout.preferredWidth: 280
                Layout.fillHeight: true
                color: theme.surface
                border.width: 1
                border.color: theme.border
                radius: theme.radius

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: theme.spaceS
                    spacing: theme.spaceXs

                    Label {
                        text: qsTr("Installed instances")
                        font.pointSize: theme.fontSizeSmall
                        color: theme.textMuted
                        Layout.leftMargin: theme.spaceS
                        Layout.topMargin: theme.spaceS
                        Layout.bottomMargin: theme.spaceXs
                    }

                    ListView {
                        id: instanceList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 2
                        model: app.instances
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: delegateItem

                            required property string instanceId
                            required property string name
                            required property string versionId
                            required property string versionType
                            required property string lastPlayedText
                            required property string loaderType
                            required property string loaderVersion

                            width: ListView.view.width
                            height: 62
                            radius: theme.radius
                            color: app.activeInstanceId === delegateItem.instanceId
                                   ? theme.selection
                                   : (mouse.containsMouse ? theme.hover : "transparent")
                            border.width: app.activeInstanceId === delegateItem.instanceId ? 1 : 0
                            border.color: theme.border

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: theme.spaceS
                                anchors.rightMargin: theme.spaceS
                                spacing: theme.spaceS

                                Icon {
                                    name: "applications-games"
                                    iconSize: 20
                                    color: app.activeInstanceId === delegateItem.instanceId
                                           ? theme.accent : theme.textMuted
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Label {
                                        text: delegateItem.name
                                        font.pointSize: theme.fontSize
                                        font.weight: Font.DemiBold
                                        color: theme.text
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: delegateItem.versionId + " · " + page.typeLabel(delegateItem.versionType)
                                              + ((delegateItem.loaderType || "").length > 0
                                                 ? " · " + delegateItem.loaderType + " " + delegateItem.loaderVersion
                                                 : "")
                                        font.pointSize: theme.fontSizeSmall
                                        color: theme.textMuted
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: delegateItem.lastPlayedText
                                        font.pointSize: theme.fontSizeSmall
                                        color: theme.textFaint
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                            }

                            MouseArea {
                                id: mouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: app.selectInstance(delegateItem.instanceId)
                            }
                        }
                    }
                }
            }

            ScrollView {
                id: detailScroll

                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ScrollBar.vertical.policy: ScrollBar.AsNeeded

                Item {
                    width: detailScroll.availableWidth
                    implicitHeight: detailColumn.implicitHeight + theme.spaceXs

                    ColumnLayout {
                        id: detailColumn
                        width: parent.width
                        spacing: theme.spaceL

                        AppCard {
                            Layout.fillWidth: true

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: theme.spaceM

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: theme.spaceS

                                        Label {
                                            text: page.active.name || qsTr("Select an instance")
                                            font.pointSize: theme.fontSizeHeading
                                            font.weight: Font.DemiBold
                                            color: theme.text
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        StatusPill {
                                            visible: page.active.instanceId !== undefined
                                            text: page.typeLabel(page.active.versionType)
                                            tone: "neutral"
                                        }
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: qsTr("Minecraft %1 · %2").arg(page.active.versionId || "")
                                                                       .arg(page.active.lastPlayedText || qsTr("never played"))
                                        font.pointSize: theme.fontSize
                                        color: theme.textMuted
                                        elide: Text.ElideRight
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: page.active.gameDir || ""
                                        font.pointSize: theme.fontSizeSmall
                                        font.family: "monospace"
                                        color: theme.textFaint
                                        elide: Text.ElideMiddle
                                    }
                                }

                                BusyIndicator {
                                    visible: app.launching
                                    running: visible
                                    implicitWidth: 24
                                    implicitHeight: 24
                                }

                                AppButton {
                                    visible: app.gameRunning
                                    label: qsTr("Stop")
                                    iconName: "media-playback-stop"
                                    variant: "destructive"
                                    onClicked: app.stopGame()
                                }

                                AppButton {
                                    visible: !app.gameRunning
                                    label: app.launching ? qsTr("Starting…") : qsTr("Play")
                                    iconName: "media-playback-start"
                                    variant: "primary"
                                    enabled: !app.launching && app.accounts.canPlay
                                             && page.activeJava.ready
                                    onClicked: app.playInstance(page.active.instanceId)
                                }

                                AppButton {
                                    label: qsTr("Jump into…")
                                    enabled: !app.launching && app.accounts.canPlay
                                             && page.activeJava.ready
                                    onClicked: {
                                        quickPlayWorld.text = "";
                                        quickPlayServer.text = "";
                                        quickPlayDialog.open();
                                    }
                                }
                            }

                            // Flows onto a second line at the minimum window
                            // width; a RowLayout would push the trailing
                            // buttons out of the window.
                            Flow {
                                Layout.fillWidth: true
                                spacing: theme.spaceS

                                AppButton {
                                    label: qsTr("Open folder")
                                    iconName: "folder-open"
                                    onClicked: app.openInstanceFolder(page.active.instanceId)
                                }
                                AppButton {
                                    label: qsTr("Logs")
                                    iconName: "text-x-generic"
                                    onClicked: app.openInstanceLogFolder(page.active.instanceId)
                                }
                                AppButton {
                                    label: qsTr("Rename")
                                    iconName: "edit-rename"
                                    onClicked: {
                                        renameField.text = page.active.name || "";
                                        renameDialog.open();
                                    }
                                }
                                AppButton {
                                    label: qsTr("Duplicate")
                                    iconName: "edit-copy"
                                    enabled: !app.transfers.running
                                    onClicked: {
                                        duplicateField.text = (page.active.name || "") + " (copy)";
                                        duplicateDialog.open();
                                    }
                                }
                                AppButton {
                                    label: qsTr("Export")
                                    iconName: "document-save"
                                    enabled: !app.transfers.running
                                    onClicked: {
                                        exportField.text = (page.active.name || "instance") + ".veyra-instance.zip";
                                        exportDialog.open();
                                    }
                                }
                                AppButton {
                                    label: qsTr("Remove")
                                    iconName: "edit-delete"
                                    variant: "destructive"
                                    onClicked: {
                                        page.removeId = page.active.instanceId;
                                        page.removeName = page.active.name;
                                        removeDialog.open();
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: theme.spaceS

                                AppButton {
                                    label: qsTr("Resource packs")
                                    iconName: "preferences-desktop-theme"
                                    onClicked: app.openResourcePackFolder(page.active.instanceId)
                                }
                                AppButton {
                                    label: qsTr("Shader packs")
                                    iconName: "applications-graphics"
                                    onClicked: app.openShaderPackFolder(page.active.instanceId)
                                }

                                AppButton {
                                    label: qsTr("Manage resource packs")
                                    onClicked: {
                                        app.refreshResourcePacks();
                                        resourcePacksDialog.open();
                                    }
                                }

                                AppButton {
                                    label: qsTr("Manage data packs")
                                    onClicked: {
                                        app.refreshDatapacks();
                                        datapacksDialog.open();
                                    }
                                }
                                Item { Layout.fillWidth: true }
                            }
                        }

                        AppCard {
                            Layout.fillWidth: true

                            Label {
                                text: qsTr("Launch prerequisites")
                                font.pointSize: theme.fontSizeHeading
                                font.weight: Font.DemiBold
                                color: theme.text
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: theme.spaceM

                                Icon {
                                    name: "utilities-terminal"
                                    iconSize: 20
                                    color: page.activeJava.ready ? theme.positive : theme.warning
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Label {
                                        text: page.activeJava.summary || ""
                                        font.pointSize: theme.fontSize
                                        color: theme.text
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        text: page.activeJava.detail || ""
                                        font.pointSize: theme.fontSizeSmall
                                        color: theme.textMuted
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                                StatusPill {
                                    text: page.activeJava.ready ? qsTr("Ready") : qsTr("Unavailable")
                                    tone: page.activeJava.ready ? "positive" : "warning"
                                }
                                AppButton {
                                    label: qsTr("Manage")
                                    onClicked: page.navigateRequested("settings")
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 1
                                color: theme.border
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: theme.spaceM

                                Icon {
                                    name: "user-identity"
                                    iconSize: 20
                                    color: app.accounts.signedIn
                                           ? (app.accounts.canPlay ? theme.positive : theme.warning)
                                           : theme.warning
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Label {
                                        text: app.accounts.signedIn
                                              ? app.accounts.playerName
                                              : qsTr("No Microsoft account")
                                        font.pointSize: theme.fontSize
                                        color: theme.text
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        text: app.accounts.signedIn
                                              ? (app.accounts.offlineMode
                                                 ? qsTr("Offline session")
                                                 : (app.accounts.accountType === qsTr("Yggdrasil")
                                                    ? qsTr("Third party account")
                                                    : (app.accounts.ownsMinecraft
                                                       ? qsTr("Java Edition ownership verified")
                                                       : qsTr("Ownership verification failed"))))
                                              : (app.accounts.clientIdConfigured
                                                 ? qsTr("Sign in to launch the game online.")
                                                 : qsTr("Microsoft sign-in is not configured."))
                                        font.pointSize: theme.fontSizeSmall
                                        color: app.accounts.signedIn && app.accounts.canPlay
                                               ? theme.textMuted : theme.warning
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }
                                StatusPill {
                                    text: app.accounts.signedIn ? qsTr("Signed in") : qsTr("Signed out")
                                    tone: app.accounts.signedIn ? "positive" : "warning"
                                }
                                AppButton {
                                    label: qsTr("Manage")
                                    onClicked: page.navigateRequested("accounts")
                                }
                            }
                        }

                        AppCard {
                            Layout.fillWidth: true
                            visible: app.game.running || app.game.logText.length > 0
                                     || app.gameLogText.length > 0

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: theme.spaceS

                                Label {
                                    text: qsTr("Launch log")
                                    font.pointSize: theme.fontSizeHeading
                                    font.weight: Font.DemiBold
                                    color: theme.text
                                    Layout.fillWidth: true
                                }

                                StatusPill {
                                    text: app.game.stateText
                                    tone: app.game.running ? "positive"
                                          : !app.game.normalExit ? "critical" : "neutral"
                                }

                                ComboBox {
                                    id: logLevelBox
                                    implicitWidth: 120
                                    model: ["ALL", "DEBUG", "INFO", "WARN", "ERROR"]
                                    onActivated: app.gameLogLevel = currentText
                                }

                                AppButton {
                                    label: qsTr("Copy")
                                    iconName: "edit-copy"
                                    visible: logLines.length > 0
                                    onClicked: {
                                        logClipboard.text = logLines.join("\n");
                                        logClipboard.selectAll();
                                        logClipboard.copy();
                                    }
                                }

                                AppButton {
                                    label: qsTr("Clear")
                                    variant: "quiet"
                                    onClicked: app.clearGameLog()
                                }
                                AppButton {
                                    label: qsTr("Open log file")
                                    iconName: "document-open"
                                    onClicked: app.openGameLogFile()
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 210
                                color: theme.surfaceAlt
                                border.width: 1
                                border.color: theme.border
                                radius: theme.radius
                                clip: true

                                ListView {
                                    id: logView
                                    anchors.fill: parent
                                    anchors.margins: 1
                                    clip: true
                                    // The log of the game is parsed out of the
                                    // log4j XML, the output of the process is
                                    // the fallback.
                                    model: logLines
                                    boundsBehavior: Flickable.StopAtBounds
                                    // A vertical list view does not derive its
                                    // content width from the delegates by
                                    // itself; the wide launch command line
                                    // needs it for horizontal panning.
                                    contentWidth: logView.contentItem
                                                      ? logView.contentItem.childrenRect.width
                                                      : 0

                                    // Long lines (the launch command for
                                    // example) pan horizontally instead of
                                    // being cut off.
                                    ScrollBar.vertical: ScrollBar { }
                                    ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AlwaysOn }

                                    delegate: Text {
                                        required property string modelData
                                        width: Math.max(logView.width, implicitWidth)
                                        text: modelData
                                        font.family: "monospace"
                                        font.pointSize: theme.fontSizeSmall
                                        color: theme.text
                                        wrapMode: Text.NoWrap
                                    }

                                    onCountChanged: positionViewAtEnd()
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                text: app.game.commandPreview
                                font.pointSize: theme.fontSizeSmall
                                font.family: "monospace"
                                color: theme.textFaint
                                elide: Text.ElideRight
                                visible: app.game.commandPreview.length > 0
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }
                }
            }
        }
    }

    Dialog {
        id: installDialog

        modal: true
        width: 600
        padding: theme.spaceL
        anchors.centerIn: Overlay.overlay
        closePolicy: Popup.CloseOnEscape

        property var options: []
        // The pools of the version picker; the manifest does not know the
        // April fools ones, the catalog flags them separately.
        property var categories: [
            { key: "release", label: qsTr("Release") },
            { key: "snapshot", label: qsTr("Snapshots") },
            { key: "old", label: qsTr("Old versions") },
            { key: "april", label: qsTr("April fools") },
        ]

        function currentCategory() {
            return categoryCombo.currentIndex >= 0
                        && categoryCombo.currentIndex < categories.length
                     ? categories[categoryCombo.currentIndex].key : "release";
        }

        function rebuild() {
            var source = app.versions.versions;
            var category = installDialog.currentCategory();
            var needle = typeof versionFilter !== "undefined"
                         && versionFilter.text ? String(versionFilter.text)
                                                         .toLowerCase().trim() : "";
            var result = [];
            for (var i = 0; i < source.length; ++i) {
                var version = source[i];
                if (category === "release" && !version.isRelease)
                    continue;
                // The April fools versions are snapshots in the manifest;
                // they belong into their own pool.
                if (category === "snapshot"
                    && (version.type !== "snapshot" || version.isAprilFools))
                    continue;
                if (category === "old" && version.type !== "old_beta"
                    && version.type !== "old_alpha")
                    continue;
                if (category === "april" && !version.isAprilFools)
                    continue;
                // The needle matches the version id, its type or nothing at all.
                if (needle.length > 0
                    && version.id.toLowerCase().indexOf(needle) < 0
                    && version.type.toLowerCase().indexOf(needle) < 0)
                    continue;
                result.push(version);
            }
            options = result;

            if (result.length > 0) {
                var selected = -1;
                for (var j = 0; j < result.length; ++j) {
                    if (result[j].isLatestRelease) {
                        selected = j;
                        break;
                    }
                }
                if (versionCombo.currentIndex < 0 || versionCombo.currentIndex >= result.length)
                    versionCombo.currentIndex = selected >= 0 ? selected : 0;
            }
        }

        onOpened: rebuild()

        background: Rectangle {
            color: theme.surface
            border.width: 1
            border.color: theme.border
            radius: theme.radius
        }

        contentItem: ColumnLayout {
            spacing: theme.spaceM

            Label {
                text: qsTr("Install Minecraft")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Label {
                text: qsTr("Veyra downloads the official client, libraries, assets and native libraries, then verifies them against Mojang's metadata.")
                font.pointSize: theme.fontSize
                color: theme.textMuted
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: theme.spaceS

                TextField {
                    id: versionFilter
                    Layout.fillWidth: true
                    placeholderText: qsTr("Filter the list, e.g. '1.21' or 'a1.2'")
                    font.pointSize: theme.fontSize
                    onTextChanged: installDialog.rebuild()

                    background: Rectangle {
                        implicitHeight: theme.controlHeight
                        color: theme.surfaceAlt
                        border.width: 1
                        border.color: versionFilter.activeFocus ? theme.accent : theme.border
                        radius: theme.radius
                    }
                }

                AppButton {
                    label: qsTr("Refresh list")
                    iconName: "view-refresh"
                    enabled: !app.versions.loading
                    onClicked: app.refreshVersions()
                }
            }

            SettingRow {
                Layout.fillWidth: true
                title: qsTr("Version category")
                description: qsTr("Releases, development snapshots, the old versions and the April fools ones.")

                ComboBox {
                    id: categoryCombo
                    implicitWidth: 270
                    model: installDialog.categories
                    textRole: "label"
                    font.pointSize: theme.fontSize

                    // A new category is a new pool: the version selection
                    // starts over.
                    onCurrentIndexChanged: {
                        versionCombo.currentIndex = -1;
                        installDialog.rebuild();
                    }
                }
            }

            SettingRow {
                Layout.fillWidth: true
                title: qsTr("Version")
                description: app.versions.hasData
                             ? qsTr("Latest release: %1 · Latest snapshot: %2")
                               .arg(app.versions.latestRelease)
                               .arg(app.versions.latestSnapshot)
                             : qsTr("The official version list has not been loaded yet.")

                ComboBox {
                    id: versionCombo
                    implicitWidth: 270
                    model: installDialog.options
                    textRole: "id"
                    enabled: installDialog.options.length > 0
                    font.pointSize: theme.fontSize

                    // The loader versions depend on the Minecraft version.
                    onCurrentIndexChanged: {
                        page.installLoaderVersionList = [];
                        loaderVersionCombo.currentIndex = -1;
                        if (loaderCombo.currentIndex > 0)
                            app.loadInstallLoaderVersions(page.loaderTypes[loaderCombo.currentIndex],
                                                         currentText);
                    }

                    background: Rectangle {
                        implicitHeight: theme.controlHeight
                        color: theme.surfaceAlt
                        border.width: 1
                        border.color: versionCombo.activeFocus ? theme.accent : theme.border
                        radius: theme.radius
                    }

                    contentItem: Label {
                        leftPadding: 10
                        text: versionCombo.currentIndex >= 0 && versionCombo.model.length > 0
                              ? versionCombo.model[versionCombo.currentIndex].id
                              : qsTr("No versions available")
                        color: versionCombo.enabled ? theme.text : theme.textFaint
                        font.pointSize: theme.fontSize
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }

                    delegate: ItemDelegate {
                        required property var modelData
                        required property int index

                        width: versionCombo.width
                        highlighted: versionCombo.highlightedIndex === index

                        contentItem: RowLayout {
                            spacing: theme.spaceS

                            Label {
                                text: modelData.id
                                font.pointSize: theme.fontSize
                                color: theme.text
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                            }
                            Label {
                                text: page.typeLabel(modelData.type)
                                font.pointSize: theme.fontSizeSmall
                                color: theme.textMuted
                            }
                            Label {
                                text: modelData.releaseTime
                                font.pointSize: theme.fontSizeSmall
                                color: theme.textFaint
                            }
                        }

                        background: Rectangle {
                            color: highlighted ? theme.selection
                                               : (hovered ? theme.hover : "transparent")
                        }
                    }
                }
            }

            BusyIndicator {
                visible: app.versions.loading
                running: visible
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 24
                implicitHeight: 24
            }

            MessageBanner {
                Layout.fillWidth: true
                text: app.versions.error
                actionText: app.versions.error.length > 0 ? qsTr("Retry") : ""
                onActionClicked: app.refreshVersions()
            }

            SettingRow {
                Layout.fillWidth: true
                title: qsTr("Instance name")
                description: qsTr("Used only inside Veyra. The game files stay in a separate directory.")

                TextField {
                    id: nameField
                    implicitWidth: 270
                    placeholderText: versionCombo.currentIndex >= 0
                                     && versionCombo.model.length > 0
                                     ? qsTr("Minecraft %1").arg(versionCombo.model[versionCombo.currentIndex].id)
                                     : qsTr("Minecraft")
                    font.pointSize: theme.fontSize
                    background: Rectangle {
                        implicitHeight: theme.controlHeight
                        color: theme.surfaceAlt
                        border.width: 1
                        border.color: nameField.activeFocus ? theme.accent : theme.border
                        radius: theme.radius
                    }
                }
            }

            SettingRow {
                Layout.fillWidth: true
                title: qsTr("Mod loader")
                description: qsTr("Install a Fabric, Quilt, Forge or NeoForge loader into the new instance so that mods can be used.")

                ComboBox {
                    id: loaderCombo
                    implicitWidth: 190
                    model: [qsTr("None"), qsTr("Fabric"), qsTr("Quilt"), qsTr("Forge"),
                            qsTr("NeoForge")]

                    onCurrentIndexChanged: {
                        page.installLoaderVersionList = [];
                        loaderVersionCombo.currentIndex = -1;
                        if (currentIndex > 0)
                            app.loadInstallLoaderVersions(page.loaderTypes[currentIndex],
                                                         versionCombo.currentText);
                    }
                }
            }

            SettingRow {
                Layout.fillWidth: true
                visible: loaderCombo.currentIndex > 0
                title: qsTr("Loader version")
                description: qsTr("The version of the loader. The newest stable release is used when nothing is selected.")

                ComboBox {
                    id: loaderVersionCombo
                    implicitWidth: 190
                    // The list is long, the newest versions are enough.
                    model: page.installLoaderVersionList
                    textRole: "version"
                    enabled: page.installLoaderVersionList.length > 0

                    onCurrentIndexChanged: {
                        if (currentIndex < 0 && page.installLoaderVersionList.length > 0)
                            currentIndex = 0;
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Download size depends on the version. Assets are around 500 MB for recent releases.")
                font.pointSize: theme.fontSizeSmall
                color: theme.textFaint
                wrapMode: Text.Wrap
            }
        }

        footer: Item {
            implicitHeight: footerRow1.implicitHeight + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: footerRow1
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Cancel")
                    onClicked: installDialog.close()
                }

                AppButton {
                    label: qsTr("Install")
                    iconName: "download"
                    variant: "primary"
                    enabled: installDialog.options.length > 0
                             && !app.versions.loading
                             && !app.installer.running
                    onClicked: {
                        if (versionCombo.currentIndex < 0)
                            return;
                        var version = versionCombo.model[versionCombo.currentIndex];
                        installDialog.close();
                        var loaderType = loaderCombo.currentIndex > 0
                                         ? page.loaderTypes[loaderCombo.currentIndex] : "";
                        var loaderVersion = "";
                        if (loaderVersionCombo.currentIndex >= 0) {
                            var entry = loaderVersionCombo.model[loaderVersionCombo.currentIndex];
                            if (entry)
                                loaderVersion = entry.version;
                        }
                        app.startInstall(version.id, nameField.text, loaderType, loaderVersion);
                    }
                }
            }
        }
    }


    Dialog {
        id: quickPlayDialog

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
                text: qsTr("Jump straight in")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Skip the Minecraft title screen (1.20 and newer). Fill in one of the two fields; leave both empty for a normal launch.")
                font.pointSize: theme.fontSize
                color: theme.textMuted
                wrapMode: Text.Wrap
            }

            SettingRow {
                Layout.fillWidth: true
                title: qsTr("World")
                description: qsTr("The folder name of the save below saves/, for example \"New World\".")

                TextField {
                    id: quickPlayWorld
                    Layout.preferredWidth: 270
                    placeholderText: qsTr("Save folder name")
                    font.pointSize: theme.fontSize
                    background: Rectangle {
                        implicitHeight: theme.controlHeight
                        color: theme.surfaceAlt
                        border.width: 1
                        border.color: quickPlayWorld.activeFocus ? theme.accent : theme.border
                        radius: theme.radius
                    }
                }
            }

            SettingRow {
                Layout.fillWidth: true
                title: qsTr("Server address")
                description: qsTr("Jump into a multiplayer server instead, for example mc.example.com.")

                TextField {
                    id: quickPlayServer
                    Layout.preferredWidth: 270
                    placeholderText: qsTr("mc.example.com")
                    font.pointSize: theme.fontSize
                    background: Rectangle {
                        implicitHeight: theme.controlHeight
                        color: theme.surfaceAlt
                        border.width: 1
                        border.color: quickPlayServer.activeFocus ? theme.accent : theme.border
                        radius: theme.radius
                    }
                }
            }
        }

        footer: Item {
            implicitHeight: quickPlayFooter.implicitHeight
                            + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: quickPlayFooter
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Cancel")
                    onClicked: quickPlayDialog.close()
                }

                AppButton {
                    label: qsTr("Start")
                    variant: "primary"
                    enabled: !app.launching && app.accounts.canPlay && page.activeJava.ready
                    onClicked: {
                        quickPlayDialog.close();
                        app.playInstanceQuickPlay(page.active.instanceId,
                                                  quickPlayWorld.text.trim(),
                                                  quickPlayServer.text.trim());
                    }
                }
            }
        }
    }

    Dialog {
        id: resourcePacksDialog

        modal: true
        width: 620
        height: 520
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

            RowLayout {
                Layout.fillWidth: true
                spacing: theme.spaceS

                Label {
                    text: qsTr("Resource packs")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                    Layout.fillWidth: true
                }

                AppButton {
                    label: qsTr("Import…")
                    iconName: "document-open"
                    onClicked: resourcePackFileDialog.open()
                }
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Enabled packs override the ones below them. Changes are picked up by the game on its next start.")
                font.pointSize: theme.fontSizeSmall
                color: theme.textMuted
                wrapMode: Text.Wrap
            }

            Label {
                Layout.fillWidth: true
                visible: app.game.running
                text: qsTr("Minecraft is running: it will overwrite these changes when it exits.")
                font.pointSize: theme.fontSizeSmall
                color: theme.warning
                wrapMode: Text.Wrap
            }

            ListView {
                id: resourcePackList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: app.instanceResourcePacks
                spacing: theme.spaceS

                delegate: Rectangle {
                    required property var modelData

                    width: resourcePackList.width
                    height: packRow.implicitHeight + theme.spaceM * 2
                    color: theme.surfaceAlt
                    radius: theme.radius

                    RowLayout {
                        id: packRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: theme.spaceM
                        spacing: theme.spaceS

                        CheckBox {
                            checked: modelData.enabled
                            onToggled: app.setResourcePackEnabled(modelData.file, checked)

                            indicator: Rectangle {
                                implicitWidth: 18
                                implicitHeight: 18
                                radius: 2
                                color: parent.checked ? theme.accent : "transparent"
                                border.width: 1
                                border.color: parent.checked ? theme.accent : theme.border

                                Icon {
                                    anchors.centerIn: parent
                                    visible: parent.checked
                                    name: "dialog-ok-apply"
                                    iconSize: 12
                                    color: theme.onAccent
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                text: modelData.file
                                font.pointSize: theme.fontSize
                                font.weight: Font.DemiBold
                                color: modelData.enabled ? theme.text : theme.textMuted
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Label {
                                Layout.fillWidth: true
                                text: modelData.description.length > 0
                                      ? (modelData.format > 0
                                             ? qsTr("Format %1 · %2").arg(modelData.format)
                                                                         .arg(modelData.description)
                                             : modelData.description)
                                      : (modelData.format > 0
                                             ? qsTr("Format %1").arg(modelData.format)
                                             : qsTr("No pack.mcmeta"))
                                font.pointSize: theme.fontSizeSmall
                                color: theme.textFaint
                                elide: Text.ElideRight
                            }
                        }

                        AppButton {
                            label: qsTr("Up")
                            enabled: modelData.enabled
                            onClicked: app.moveResourcePack(modelData.file, 1)
                        }

                        AppButton {
                            label: qsTr("Down")
                            enabled: modelData.enabled
                            onClicked: app.moveResourcePack(modelData.file, -1)
                        }

                        AppButton {
                            label: qsTr("Remove")
                            variant: "destructive"
                            onClicked: app.removeResourcePack(modelData.file)
                        }
                    }
                }

                EmptyState {
                    width: resourcePackList.width
                    visible: app.instanceResourcePacks.length === 0
                    title: qsTr("No resource packs")
                    description: qsTr("Import a pack or put it into the resourcepacks folder.")
                }
            }
        }

        footer: Item {
            implicitHeight: resourcePackFooter.implicitHeight
                            + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: resourcePackFooter
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                AppButton {
                    label: qsTr("Open folder")
                    iconName: "folder-open"
                    onClicked: app.openResourcePackFolder(page.active.instanceId)
                }

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Close")
                    onClicked: resourcePacksDialog.close()
                }
            }
        }
    }

    FileDialog {
        id: resourcePackFileDialog
        title: qsTr("Select a resource pack")
        nameFilters: [qsTr("Resource pack (*.zip)"), qsTr("All files (*)")]
        onAccepted: app.importResourcePack(selectedFile)
    }

    Dialog {
        id: datapacksDialog

        modal: true
        width: 620
        height: 520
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

            RowLayout {
                Layout.fillWidth: true
                spacing: theme.spaceS

                Label {
                    text: qsTr("Data packs")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                    Layout.fillWidth: true
                }

                AppButton {
                    label: qsTr("Import…")
                    iconName: "document-open"
                    onClicked: datapackFileDialog.open()
                }
            }

            SettingRow {
                Layout.fillWidth: true
                title: qsTr("World")
                description: qsTr("Data packs live inside a world. Their enabled state is managed in the game with /datapack.")

                ComboBox {
                    id: worldCombo
                    implicitWidth: 270
                    model: app.instanceWorlds
                    enabled: app.instanceWorlds.length > 0
                    font.pointSize: theme.fontSize
                    onActivated: app.selectDatapackWorld(currentText)
                }
            }

            Label {
                Layout.fillWidth: true
                visible: app.game.running
                text: qsTr("Minecraft is running: it will overwrite these changes when it exits.")
                font.pointSize: theme.fontSizeSmall
                color: theme.warning
                wrapMode: Text.Wrap
            }

            ListView {
                id: datapackList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: app.instanceDatapacks
                spacing: theme.spaceS

                delegate: Rectangle {
                    required property var modelData

                    width: datapackList.width
                    height: datapackRow.implicitHeight + theme.spaceM * 2
                    color: theme.surfaceAlt
                    radius: theme.radius

                    RowLayout {
                        id: datapackRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: theme.spaceM
                        spacing: theme.spaceS

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                text: modelData.file
                                font.pointSize: theme.fontSize
                                font.weight: Font.DemiBold
                                color: modelData.enabled ? theme.text : theme.textMuted
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Label {
                                text: modelData.enabled ? qsTr("enabled")
                                                        : qsTr("disabled by the game")
                                font.pointSize: theme.fontSizeSmall
                                color: modelData.enabled ? theme.positive : theme.textFaint
                            }
                        }

                        AppButton {
                            label: qsTr("Remove")
                            variant: "destructive"
                            onClicked: app.removeDatapack(modelData.file)
                        }
                    }
                }

                EmptyState {
                    width: datapackList.width
                    visible: app.instanceDatapacks.length === 0
                    title: qsTr("No data packs")
                    description: qsTr("Import a data pack or drop it into the datapacks folder of the world.")
                }
            }
        }

        footer: Item {
            implicitHeight: datapackFooter.implicitHeight
                            + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: datapackFooter
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                AppButton {
                    label: qsTr("Open folder")
                    iconName: "folder-open"
                    onClicked: app.openDatapackFolder()
                }

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Close")
                    onClicked: datapacksDialog.close()
                }
            }
        }
    }

    FileDialog {
        id: datapackFileDialog
        title: qsTr("Select a data pack")
        nameFilters: [qsTr("Data pack (*.zip)"), qsTr("All files (*)")]
        onAccepted: app.importDatapack(selectedFile)
    }

    Dialog {
        id: removeDialog

        modal: true
        width: 460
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
                text: qsTr("Remove instance?")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("“%1” and its game directory will be deleted permanently, including worlds, options and logs.").arg(page.removeName)
                color: theme.textMuted
                font.pointSize: theme.fontSize
                wrapMode: Text.Wrap
            }
        }

        footer: Item {
            implicitHeight: footerRow2.implicitHeight + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: footerRow2
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS
                Item { Layout.fillWidth: true }
                AppButton {
                    label: qsTr("Cancel")
                    onClicked: removeDialog.close()
                }
                AppButton {
                    label: qsTr("Remove")
                    iconName: "edit-delete"
                    variant: "destructive"
                    onClicked: {
                        var id = page.removeId;
                        removeDialog.close();
                        app.removeInstance(id);
                    }
                }
            }
        }
    }

    Connections {
        target: app.versions
        function onVersionsChanged() {
            installDialog.rebuild();
        }
    }

    Connections {
        target: app
        function onInstallLoaderVersionsChanged() {
            page.installLoaderVersionList = app.installLoaderVersions.slice(0, 25);
        }
    }

    // Drag and drop a .mrpack file onto the page to import it.
    DropArea {
        anchors.fill: parent
        onDropped: function(drop) {
            if (drop.hasUrls && drop.urls.length > 0) {
                var url = drop.urls[0];
                if (url.toString().endsWith(".mrpack")) {
                    modpackPath.text = app.localFile(url);
                    modpackDialog.open();
                }
            }
        }
    }

    Dialog {
        id: modpackDialog

        modal: true
        width: 520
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
                text: qsTr("Import a modpack")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Modrinth modpacks (.mrpack) are imported with their Minecraft version, their mod loader and all mod files. The files are verified against the hashes of the pack.")
                font.pointSize: theme.fontSize
                color: theme.textMuted
                wrapMode: Text.Wrap
            }

            SettingRow {
                Layout.fillWidth: true
                title: qsTr("Modpack file")
                description: qsTr("You can also drag a .mrpack file onto this page.")

                TextField {
                    id: modpackPath
                    Layout.preferredWidth: 320
                    // Short placeholder: a long one gets elided in the
                    // fixed-width field.
                    placeholderText: qsTr(".mrpack path")
                    font.pointSize: theme.fontSize
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: theme.spaceS

                AppButton {
                    label: qsTr("Browse…")
                    iconName: "document-open"
                    onClicked: modpackFileDialog.open()
                }

                Item { Layout.fillWidth: true }
            }

            SettingRow {
                Layout.fillWidth: true
                title: qsTr("Instance name")
                description: qsTr("Leave empty to use the name of the modpack.")

                TextField {
                    id: modpackName
                    Layout.preferredWidth: 260
                    placeholderText: qsTr("Modpack instance")
                    font.pointSize: theme.fontSize
                }
            }

            MessageBanner {
                Layout.fillWidth: true
                text: app.modError
            }
        }

        footer: Item {
            implicitHeight: footerRow3.implicitHeight + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: footerRow3
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Cancel")
                    onClicked: modpackDialog.close()
                }

                AppButton {
                    label: qsTr("Import")
                    iconName: "document-import"
                    variant: "primary"
                    enabled: modpackPath.text.trim().length > 0 && !app.installer.running
                    onClicked: {
                        modpackDialog.close();
                        app.importModpack(modpackPath.text.trim(), modpackName.text.trim());
                    }
                }
            }
        }
    }

    FileDialog {
        id: modpackFileDialog
        title: qsTr("Select a modpack")
        nameFilters: [qsTr("Modrinth modpack (*.mrpack)"), qsTr("All files (*)")]
        onAccepted: modpackPath.text = app.localFile(selectedFile)
    }

    Dialog {
        id: renameDialog

        modal: true
        width: 440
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
                text: qsTr("Rename instance")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            TextField {
                id: renameField
                Layout.fillWidth: true
                placeholderText: qsTr("Instance name")
            }
        }

        footer: Item {
            implicitHeight: footerRow4.implicitHeight + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: footerRow4
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Cancel")
                    onClicked: renameDialog.close()
                }

                AppButton {
                    label: qsTr("Rename")
                    variant: "primary"
                    enabled: renameField.text.trim().length > 0
                    onClicked: {
                        if (app.renameInstance(page.active.instanceId, renameField.text))
                            renameDialog.close();
                    }
                }
            }
        }
    }

    Dialog {
        id: duplicateDialog

        modal: true
        width: 440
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
                text: qsTr("Duplicate instance")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("The game directory is copied, so the copy uses the same disk space as the original.")
                font.pointSize: theme.fontSize
                color: theme.textMuted
                wrapMode: Text.Wrap
            }

            TextField {
                id: duplicateField
                Layout.fillWidth: true
                placeholderText: qsTr("Instance name")
            }
        }

        footer: Item {
            implicitHeight: footerRow5.implicitHeight + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: footerRow5
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Cancel")
                    onClicked: duplicateDialog.close()
                }

                AppButton {
                    label: qsTr("Duplicate")
                    variant: "primary"
                    enabled: duplicateField.text.trim().length > 0
                    onClicked: {
                        duplicateDialog.close();
                        app.duplicateInstance(page.active.instanceId, duplicateField.text);
                    }
                }
            }
        }
    }

    Dialog {
        id: exportDialog

        modal: true
        width: 520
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
                text: qsTr("Export instance")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("The game directory, the mods and the loader are written into a ZIP archive that can be imported again.")
                font.pointSize: theme.fontSize
                color: theme.textMuted
                wrapMode: Text.Wrap
            }

            TextField {
                id: exportField
                Layout.fillWidth: true
                placeholderText: qsTr("/path/to/instance.zip")
            }
        }

        footer: Item {
            implicitHeight: footerRow6.implicitHeight + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: footerRow6
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                AppButton {
                    label: qsTr("Browse…")
                    iconName: "document-open"
                    onClicked: exportFileDialog.open()
                }

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Cancel")
                    onClicked: exportDialog.close()
                }

                AppButton {
                    label: qsTr("Export")
                    variant: "primary"
                    enabled: exportField.text.trim().length > 0 && !app.transfers.running
                    onClicked: {
                        exportDialog.close();
                        app.exportInstance(page.active.instanceId, exportField.text.trim());
                    }
                }
            }
        }
    }

    FileDialog {
        id: exportFileDialog
        title: qsTr("Save the instance")
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("Veyra instance (*.veyra-instance.zip)"), qsTr("All files (*)")]
        onAccepted: exportField.text = app.localFile(selectedFile)
    }

    Dialog {
        id: importInstanceDialog

        modal: true
        width: 520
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
                text: qsTr("Import instance")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            TextField {
                id: importInstanceField
                Layout.fillWidth: true
                placeholderText: qsTr("/path/to/instance.veyra-instance.zip")
            }
        }

        footer: Item {
            implicitHeight: footerRow7.implicitHeight + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: footerRow7
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                AppButton {
                    label: qsTr("Browse…")
                    iconName: "document-open"
                    onClicked: importInstanceFileDialog.open()
                }

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Cancel")
                    onClicked: importInstanceDialog.close()
                }

                AppButton {
                    label: qsTr("Import")
                    variant: "primary"
                    enabled: importInstanceField.text.trim().length > 0 && !app.transfers.running
                    onClicked: {
                        importInstanceDialog.close();
                        app.importInstance(importInstanceField.text.trim(), "");
                    }
                }
            }
        }
    }

    FileDialog {
        id: importInstanceFileDialog
        title: qsTr("Select an instance archive")
        nameFilters: [qsTr("Veyra instance (*.veyra-instance.zip)"), qsTr("All files (*)")]
        onAccepted: importInstanceField.text = app.localFile(selectedFile)
    }
}
