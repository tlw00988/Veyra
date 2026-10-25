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

    property string loaderType: "fabric"

    // Compact count: JavaScript would print 250000000 as "2.5e+8".
    function compactCount(value) {
        var n = Number(value) || 0;
        if (n >= 100000000)
            return (n / 100000000).toFixed(1) + "亿";
        if (n >= 10000)
            return (n / 10000).toFixed(1) + "万";
        return n.toLocaleString();
    }

    // The loader types are only shown when the instance has no loader yet or
    // when the user wants to change it.
    property bool loaderPickerOpen: false

    // Opens the log of the loader installer (development aid).
    function openLoaderLog() {
        loaderLogDialog.open();
    }

    // Development aid: opens the project details dialog for a screenshot.
    function openDetailsDialog() {
        detailsDialog.open();
    }

    function selectLoader(type) {
        page.loaderType = type;
        page.loaderPickerOpen = false;
        // The old list belongs to the previous type; it must not be
        // installable as the version of the new one.
        page.loaderVersionBox.currentIndex = -1;
        page.loaderVersionBox.model = [];
        app.loadLoaderVersions(type);
    }

    Connections {
        target: app
        function onModDetailsChanged() {
            if (app.modDetails && app.modDetails.id)
                detailsDialog.open();
        }

        function onActiveInstanceChanged() {
            app.loadRecommendedMods();
        }
    }

    Component.onCompleted: app.loadRecommendedMods()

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
                title: qsTr("Mods")
                subtitle: qsTr("Install mods from Modrinth. A Fabric or Quilt loader is required for the selected instance.")
            }

            MessageBanner {
                Layout.fillWidth: true
                tone: "warning"
                visible: app.activeInstanceId.length === 0
                text: qsTr("Select an instance on the Instances page to manage its mods.")
                actionText: qsTr("Open instances")
                onActionClicked: page.navigateRequested("instances")
            }

            MessageBanner {
                Layout.fillWidth: true
                tone: "critical"
                visible: app.modError.length > 0
                text: app.modError
            }

            MessageBanner {
                Layout.fillWidth: true
                visible: app.loaderInstallerLogAvailable
                tone: "warning"
                text: qsTr("The log of the mod loader installer explains what went wrong.")
                actionText: qsTr("Show log")
                onActionClicked: loaderLogDialog.open()
            }

            MessageBanner {
                Layout.fillWidth: true
                visible: app.modStatus.length > 0 && app.modError.length === 0
                tone: "info"
                text: app.modStatus
            }

            MessageBanner {
                Layout.fillWidth: true
                tone: "warning"
                visible: (app.activeInstance.loaderType || "").length > 0
                text: qsTr("Removing the loader keeps the installed mods. They cannot be loaded without their loader, so remove them as well.")
            }

            DownloadProgress {
                Layout.fillWidth: true
                busy: app.mods.busy
                title: qsTr("Installing mods")
                detail: app.mods.progressText.length > 0 ? app.mods.progressText
                                                        : app.mods.status
                fraction: app.mods.progress
                cancelText: qsTr("Cancel")
                onCancelClicked: app.cancelModInstall()
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.activeInstanceId.length > 0

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceM

                    Icon {
                        name: "view-grid"
                        iconSize: 24
                        color: theme.accent
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            text: app.activeInstance.name || qsTr("No instance")
                            font.pointSize: theme.fontSizeHeading
                            font.weight: Font.DemiBold
                            color: theme.text
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Label {
                            text: qsTr("Minecraft %1").arg(app.activeInstance.versionId || "?")
                            font.pointSize: theme.fontSizeSmall
                            color: theme.textMuted
                        }
                    }

                    StatusPill {
                        text: app.activeInstance.loaderType
                              ? qsTr("%1 %2").arg(app.activeInstance.loaderType)
                                                     .arg(app.activeInstance.loaderVersion)
                              : qsTr("No loader")
                        tone: app.activeInstance.loaderType ? "positive" : "warning"
                        iconName: app.activeInstance.loaderType ? "dialog-ok-apply"
                                                                : "dialog-warning"
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: (app.activeInstance.loaderType || "").length === 0
                             || page.loaderPickerOpen
                    spacing: theme.spaceS

                    AppButton {
                        label: qsTr("Fabric")
                        iconName: "applications-games"
                        enabled: !app.loaders.busy
                        onClicked: page.selectLoader("fabric")
                    }

                    AppButton {
                        label: qsTr("Quilt")
                        iconName: "applications-games"
                        enabled: !app.loaders.busy
                        onClicked: page.selectLoader("quilt")
                    }

                    AppButton {
                        label: qsTr("Forge")
                        iconName: "applications-games"
                        enabled: !app.loaders.busy
                        onClicked: page.selectLoader("forge")
                    }

                    AppButton {
                        label: qsTr("NeoForge")
                        iconName: "applications-games"
                        enabled: !app.loaders.busy
                        onClicked: page.selectLoader("neoforge")
                    }

                    AppButton {
                        visible: (app.activeInstance.loaderType || "").length > 0
                                 && !page.loaderPickerOpen
                        label: qsTr("Change loader")
                        iconName: "view-refresh"
                        onClicked: page.loaderPickerOpen = true
                    }

                    AppButton {
                        visible: (app.activeInstance.loaderType || "").length > 0
                                 && !page.loaderPickerOpen
                        label: qsTr("Remove loader")
                        variant: "destructive"
                        onClicked: app.removeLoader()
                    }

                    Item { Layout.fillWidth: true }

                    BusyIndicator {
                        visible: app.loaders.busy
                        running: app.loaders.busy
                        implicitWidth: 22
                        implicitHeight: 22
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: app.loaderVersions.length > 0
                    spacing: theme.spaceS

                    Label {
                        text: qsTr("%1 version").arg(page.loaderType)
                        font.pointSize: theme.fontSize
                        color: theme.textMuted
                    }

                    ComboBox {
                        id: loaderVersionBox
                        Layout.preferredWidth: 260
                        model: app.loaderVersions
                        textRole: "version"
                    }

                    AppButton {
                        label: qsTr("Install loader")
                        variant: "primary"
                        enabled: loaderVersionBox.currentIndex >= 0 && !app.loaders.busy
                        onClicked: {
                            var entry = app.loaderVersions[loaderVersionBox.currentIndex];
                            if (entry)
                                app.installLoader(page.loaderType, entry.version);
                        }
                    }
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.activeInstanceId.length > 0
                         && (app.activeInstance.loaderType || "").length > 0

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    TextField {
                        id: searchField
                        Layout.fillWidth: true
                        placeholderText: qsTr("Search Modrinth for mods…")
                        onAccepted: app.searchMods(searchField.text)
                    }

                    AppButton {
                        label: qsTr("Search")
                        iconName: "edit-find"
                        variant: "primary"
                        enabled: !app.modSearchRunning
                        onClicked: app.searchMods(searchField.text)
                    }
                }
            }

            // Curated by nobody: Modrinth's own popularity ranking for the
            // game version and loader of the instance.
            AppCard {
                Layout.fillWidth: true
                visible: app.activeInstanceId.length > 0
                         && (app.activeInstance.loaderType || "").length > 0
                         && app.recommendedMods.length > 0

                Label {
                    text: qsTr("Recommended mods")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("The most downloaded mods that fit this instance, straight from Modrinth.")
                    font.pointSize: theme.fontSizeSmall
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                }

                Repeater {
                    model: app.recommendedMods

                    delegate: Rectangle {
                        required property var modelData
                        required property int index

                        Layout.fillWidth: true
                        implicitHeight: recoColumn.implicitHeight + theme.spaceM * 2
                        color: index % 2 === 0 ? "transparent" : theme.surfaceAlt
                        radius: theme.radius

                        ColumnLayout {
                            id: recoColumn

                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: theme.spaceM
                            spacing: theme.spaceXs

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: theme.spaceS

                                Item {
                                    Layout.preferredWidth: 40
                                    Layout.preferredHeight: 40

                                    Icon {
                                        anchors.fill: parent
                                        visible: !recoIcon.visible
                                        name: "system-search"
                                        iconSize: 32
                                        color: theme.textFaint
                                    }

                                    Image {
                                        id: recoIcon

                                        anchors.fill: parent
                                        visible: (modelData.iconUrl || "").length > 0
                                        source: visible ? modelData.iconUrl : ""
                                        asynchronous: true
                                        fillMode: Image.PreserveAspectCrop
                                        mipmap: true
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Label {
                                        text: modelData.title
                                        font.pointSize: theme.fontSize
                                        font.weight: Font.DemiBold
                                        color: theme.text
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: qsTr("by %1 · %2 downloads")
                                            .arg(modelData.author)
                                            .arg(page.compactCount(modelData.downloads))
                                        font.pointSize: theme.fontSizeSmall
                                        color: theme.textFaint
                                    }
                                }

                                AppButton {
                                    label: qsTr("Install")
                                    variant: "primary"
                                    onClicked: app.installMod(modelData.id)
                                }
                            }
                        }
                    }
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.activeInstanceId.length > 0
                         && (app.activeInstance.loaderType || "").length > 0
                         && app.modResults.length > 0

                Label {
                    text: qsTr("Search results")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                Repeater {
                    model: app.modResults

                    delegate: Rectangle {
                        required property var modelData
                        required property int index

                        Layout.fillWidth: true
                        implicitHeight: resultColumn.implicitHeight + theme.spaceM * 2
                        color: index % 2 === 0 ? "transparent" : theme.surfaceAlt
                        radius: theme.radius

                        ColumnLayout {
                            id: resultColumn
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: theme.spaceM
                            spacing: theme.spaceXs

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: theme.spaceS

                                Label {
                                    text: modelData.title
                                    font.pointSize: theme.fontSize
                                    font.weight: Font.DemiBold
                                    color: theme.text
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: theme.spaceXs

                                    Repeater {
                                        model: modelData.categories.slice(0, 8)

                                        delegate: Rectangle {
                                            required property var modelData
                                            width: categoryText.implicitWidth + theme.spaceXs * 2
                                            height: categoryText.implicitHeight + theme.spaceXs
                                            radius: theme.radius
                                            color: theme.surfaceAlt

                                            Text {
                                                id: categoryText
                                                anchors.centerIn: parent
                                                text: modelData
                                                font.pointSize: theme.fontSizeSmall
                                                color: theme.textMuted
                                            }
                                        }
                                    }
                                }

                                AppButton {
                                    label: qsTr("Details")
                                    iconName: "document-view"
                                    onClicked: app.showModDetails(modelData.id)
                                }

                                AppButton {
                                    label: qsTr("Install")
                                    variant: "primary"
                                    onClicked: app.installMod(modelData.id)
                                }
                            }

                            Label {
                                Layout.fillWidth: true
                                text: modelData.description
                                font.pointSize: theme.fontSizeSmall
                                color: theme.textMuted
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }

                            Label {
                                Layout.fillWidth: true
                                text: qsTr("by %1 · %2 downloads").arg(modelData.author)
                                                            .arg(page.compactCount(modelData.downloads))
                                font.pointSize: theme.fontSizeSmall
                                color: theme.textFaint
                            }
                        }
                    }
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.activeInstanceId.length > 0
                         && app.installedMods.length > 0

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    Label {
                        text: qsTr("Installed mods")
                        font.pointSize: theme.fontSizeHeading
                        font.weight: Font.DemiBold
                        color: theme.text
                        Layout.fillWidth: true
                    }

                    AppButton {
                        label: qsTr("Check for updates")
                        iconName: "view-refresh"
                        onClicked: app.checkModUpdates()
                    }

                    AppButton {
                        label: qsTr("Update all")
                        variant: "primary"
                        visible: app.modUpdates.length > 0
                        enabled: !app.mods.busy
                        onClicked: app.updateAllMods()
                    }
                }

                // Updates found by the check: one row per outdated mod.
                Repeater {
                    model: app.modUpdates

                    delegate: Rectangle {
                        required property var modelData

                        Layout.fillWidth: true
                        implicitHeight: updateRow.implicitHeight + theme.spaceM * 2
                        color: theme.selection
                        radius: theme.radius

                        RowLayout {
                            id: updateRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: theme.spaceM
                            spacing: theme.spaceS

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: modelData.title
                                    font.pointSize: theme.fontSize
                                    font.weight: Font.DemiBold
                                    color: theme.text
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: qsTr("%1 → %2").arg(modelData.from).arg(modelData.to)
                                    font.pointSize: theme.fontSizeSmall
                                    color: theme.textMuted
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            AppButton {
                                label: qsTr("Update")
                                variant: "primary"
                                onClicked: app.updateMod(modelData.projectId)
                            }
                        }
                    }
                }

                Repeater {
                    model: app.installedMods

                    delegate: Rectangle {
                        required property var modelData
                        required property int index

                        Layout.fillWidth: true
                        implicitHeight: installedColumn.implicitHeight + theme.spaceM * 2
                        color: index % 2 === 0 ? "transparent" : theme.surfaceAlt
                        radius: theme.radius

                        RowLayout {
                            id: installedColumn
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: theme.spaceM
                            spacing: theme.spaceS

                            Item {
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40

                                Icon {
                                    anchors.fill: parent
                                    visible: !installedIcon.visible
                                    name: "system-search"
                                    iconSize: 32
                                    color: theme.textFaint
                                }

                                Image {
                                    id: installedIcon

                                    anchors.fill: parent
                                    visible: (modelData.iconUrl || "").length > 0
                                    source: visible ? modelData.iconUrl : ""
                                    asynchronous: true
                                    fillMode: Image.PreserveAspectCrop
                                    mipmap: true
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: modelData.title
                                    font.pointSize: theme.fontSize
                                    font.weight: Font.DemiBold
                                    color: theme.text
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: modelData.versionNumber
                                    font.pointSize: theme.fontSizeSmall
                                    color: theme.textMuted
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Label {
                                    Layout.fillWidth: true
                                    // The Modrinth description when the
                                    // project is known, the file name
                                    // otherwise (a modpack import).
                                    text: modelData.description
                                          && modelData.description.length > 0
                                              ? modelData.description
                                              : modelData.fileName
                                    font.pointSize: theme.fontSizeSmall
                                    color: theme.textFaint
                                    elide: Text.ElideMiddle
                                }
                            }

                            AppButton {
                                label: qsTr("Remove")
                                variant: "destructive"
                                onClicked: app.removeMod(modelData.fileName)
                            }
                        }
                    }
                }
            }

            EmptyState {
                Layout.fillWidth: true
                visible: app.activeInstanceId.length > 0
                         && (app.activeInstance.loaderType || "").length > 0
                         && app.modResults.length === 0
                         && app.installedMods.length === 0
                iconName: "system-search"
                title: qsTr("No mods yet")
                description: qsTr("Search Modrinth and install a mod to get started.")
            }

            Item { Layout.fillHeight: true; implicitHeight: 1 }
        }
    }

    Dialog {
        id: loaderLogDialog

        modal: true
        width: 760
        height: Math.min(620, loaderLogDialog.parent.height - 60)
        padding: theme.spaceL
        anchors.centerIn: Overlay.overlay
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            color: theme.surface
            border.width: 1
            border.color: theme.border
            radius: theme.radius
        }

        header: Label {
            text: qsTr("Log of the mod loader installer")
            font.pointSize: theme.fontSizeHeading
            font.weight: Font.DemiBold
            color: theme.text
            padding: theme.spaceL
        }

        contentItem: ScrollView {
            id: loaderLogScroll
            clip: true

            // A plain TextEdit keeps this read-only log out of the styling
            // of Quick Controls; the breeze TextArea of the desktop style
            // prints an upstream warning while binding its tool bar. Long
            // installer lines scroll horizontally instead of being cut off.
            TextEdit {
                id: loaderLogEdit
                width: Math.max(loaderLogScroll.availableWidth, implicitWidth)
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.NoWrap
                color: theme.text
                font.family: "monospace"
                font.pointSize: theme.fontSizeSmall
                text: app.loaderInstallerLog
            }
        }

        footer: Item {
            implicitHeight: footerRow8.implicitHeight + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: footerRow8
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Copy")
                    iconName: "edit-copy"
                    onClicked: app.copyText(app.loaderInstallerLog)
                }

                AppButton {
                    label: qsTr("Close")
                    variant: "primary"
                    onClicked: loaderLogDialog.close()
                }
            }
        }
    }

    // The dependency confirmation dialog: lists what an install downloads
    // before the download of the picked version starts.
    Dialog {
        id: dependencyDialog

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

        onClosed: app.cancelInstallPlan()

        contentItem: ColumnLayout {
            spacing: theme.spaceM

            Label {
                text: qsTr("Install this mod")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Label {
                text: qsTr("The download contains the following mods:")
                font.pointSize: theme.fontSizeSmall
                color: theme.textMuted
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            Repeater {
                model: app.installPlan

                delegate: RowLayout {
                    Layout.fillWidth: true
                    required property var modelData
                    spacing: theme.spaceXs

                    Label {
                        text: {
                            if (modelData.kind === "self")
                                return app.modDetails.title || "";
                            // A dependency whose title lookup failed gets a
                            // neutral label; the name of the mod being
                            // installed would be misleading here.
                            return modelData.title
                                   || qsTr("(unnamed dependency)");
                        }
                        Layout.preferredWidth: 260
                        font.pointSize: theme.fontSize
                        font.weight: modelData.kind === "self" ? Font.DemiBold : Font.Normal
                        color: theme.text
                        elide: Text.ElideRight
                    }

                    Label {
                        text: {
                            if (modelData.kind === "self")
                                return modelData.versionNumber;
                            if (modelData.type === "optional")
                                return qsTr("optional");
                            if (!modelData.versionNumber)
                                return qsTr("newest compatible version");
                            return modelData.versionNumber;
                        }
                        font.pointSize: theme.fontSizeSmall
                        color: theme.textMuted
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }
            }
        }

        footer: Item {
            implicitHeight: footerRowDependency.implicitHeight
                            + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: footerRowDependency
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Cancel")
                    onClicked: dependencyDialog.close()
                }

                AppButton {
                    label: qsTr("Install")
                    variant: "primary"
                    onClicked: {
                        app.confirmInstallPlan();
                        detailsDialog.close();
                    }
                }
            }
        }
    }

    Connections {
        target: app
        function onInstallPlanChanged() {
            if (app.installPlan.length > 0)
                dependencyDialog.open();
            else if (dependencyDialog.visible)
                dependencyDialog.close();
        }
    }

    Dialog {
        id: detailsDialog

        modal: true
        width: 640
        height: Math.min(720, detailsDialog.parent.height - 60)
        padding: theme.spaceL
        anchors.centerIn: Overlay.overlay
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            color: theme.surface
            border.width: 1
            border.color: theme.border
            radius: theme.radius
        }

        contentItem: ScrollView {
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: detailsDialog.parent ? detailsDialog.parent.width : 600
                spacing: theme.spaceM

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceM

                    Image {
                        visible: (app.modDetails.iconUrl || "").length > 0
                        source: app.modDetails.iconUrl || ""
                        sourceSize.width: 64
                        sourceSize.height: 64
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        Layout.preferredWidth: 64
                        Layout.preferredHeight: 64
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            text: app.modDetails.title || ""
                            font.pointSize: theme.fontSizeHeading
                            font.weight: Font.DemiBold
                            color: theme.text
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Label {
                            text: qsTr("by %1").arg(app.modDetails.author || "")
                            font.pointSize: theme.fontSizeSmall
                            color: theme.textMuted
                        }

                        Label {
                            text: qsTr("%1 downloads · %2 followers")
                                .arg(page.compactCount(app.modDetails.downloads))
                                .arg(page.compactCount(app.modDetails.follows))
                            font.pointSize: theme.fontSizeSmall
                            color: theme.textFaint
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: app.modDetails.description || ""
                    font.pointSize: theme.fontSize
                    color: theme.text
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: (app.modInstallVersions || []).length > 0
                    spacing: theme.spaceS

                    Label {
                        text: qsTr("Version")
                        color: theme.textMuted
                    }

                    ComboBox {
                        id: modVersionBox
                        implicitWidth: 240
                        model: app.modInstallVersions
                        textRole: "versionNumber"
                        currentIndex: 0
                    }

                    AppButton {
                        label: qsTr("Install")
                        variant: "primary"
                        onClicked: {
                            const entry = app.modInstallVersions[modVersionBox.currentIndex] || null;
                            if (entry)
                                app.planInstallVersion(entry.id);
                        }
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: theme.spaceXs

                    Repeater {
                        model: app.modDetails.categories || []

                        delegate: Rectangle {
                            required property var modelData
                            width: categoryText.implicitWidth + theme.spaceM
                            height: categoryText.implicitHeight + theme.spaceXs
                            radius: theme.radius
                            color: theme.surfaceAlt

                            Text {
                                id: categoryText
                                anchors.centerIn: parent
                                text: modelData
                                font.pointSize: theme.fontSizeSmall
                                color: theme.textMuted
                            }
                        }
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    visible: (app.modDetails.gallery || []).length > 0
                    spacing: theme.spaceS

                    Repeater {
                        model: (app.modDetails.gallery || []).slice(0, 6)

                        delegate: Image {
                            required property var modelData
                            width: 132
                            height: 88
                            source: modelData
                            sourceSize.width: 264
                            sourceSize.height: 176
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            clip: true
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: (app.modDetails.bodyHtml || app.modDetails.body || "").length > 0
                    // The project page arrives as GitHub markdown; the
                    // controller serves the rendered HTML of it, with the
                    // plain text as the fallback.
                    text: app.modDetails.bodyHtml
                              ? app.modDetails.bodyHtml
                              : (app.modDetails.body || "")
                    textFormat: app.modDetails.bodyHtml ? Text.RichText : Text.PlainText
                    onLinkActivated: function(link) { Qt.openUrlExternally(link) }
                    font.pointSize: theme.fontSizeSmall
                    color: theme.text
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    AppButton {
                        visible: (app.modDetails.issuesUrl || "").length > 0
                        label: qsTr("Issues")
                        iconName: "help-browser"
                        onClicked: Qt.openUrlExternally(app.modDetails.issuesUrl)
                    }

                    AppButton {
                        visible: (app.modDetails.sourceUrl || "").length > 0
                        label: qsTr("Source")
                        iconName: "edit-copy"
                        onClicked: Qt.openUrlExternally(app.modDetails.sourceUrl)
                    }

                    Item { Layout.fillWidth: true }
                }
            }
        }

        footer: Item {
            implicitHeight: footerRow9.implicitHeight + theme.spaceS + theme.spaceL / 2

            RowLayout {
                id: footerRow9
                anchors.fill: parent
                anchors.leftMargin: theme.spaceL
                anchors.rightMargin: theme.spaceL
                anchors.bottomMargin: theme.spaceL / 2
                anchors.topMargin: theme.spaceS
                spacing: theme.spaceS

                Item { Layout.fillWidth: true }

                AppButton {
                    label: qsTr("Close")
                    onClicked: detailsDialog.close()
                }
            }
        }
    }
}
