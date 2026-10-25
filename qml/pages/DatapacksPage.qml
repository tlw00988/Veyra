import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "../components"

ScrollView {
    id: page

    signal navigateRequested(string pageName)

    clip: true
    contentWidth: availableWidth
    ScrollBar.vertical.policy: ScrollBar.AsNeeded

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: theme.spaceXl
        spacing: theme.spaceL

        PageHeader {
            Layout.fillWidth: true
            title: qsTr("Data packs")
            subtitle: qsTr("Manage the data packs of the worlds of the selected instance. Their enabled state is managed in the game with /datapack.")
        }

        MessageBanner {
            Layout.fillWidth: true
            visible: app.game.running
            text: qsTr("Minecraft is running: it will overwrite these changes when it exits.")
        }

        AppCard {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length > 0

            RowLayout {
                Layout.fillWidth: true
                spacing: theme.spaceS

                Label {
                    text: app.activeInstance.name || ""
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                AppButton {
                    label: qsTr("Import…")
                    iconName: "document-open"
                    onClicked: packFileDialog.open()
                }

                AppButton {
                    label: qsTr("Open folder")
                    iconName: "folder-open"
                    onClicked: app.openDatapackFolder()
                }
            }
        }

        AppCard {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length > 0

            SettingRow {
                Layout.fillWidth: true
                title: qsTr("World")
                description: qsTr("Data packs live inside a world.")

                ComboBox {
                    id: worldCombo
                    implicitWidth: 270
                    model: app.instanceWorlds
                    enabled: app.instanceWorlds.length > 0
                    font.pointSize: theme.fontSize
                    onActivated: app.selectDatapackWorld(currentText)
                }
            }
        }

        AppCard {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length > 0
                     && app.instanceDatapacks.length > 0

            Label {
                text: qsTr("Data packs")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Repeater {
                model: app.instanceDatapacks

                delegate: Rectangle {
                    required property var modelData
                    required property int index

                    Layout.fillWidth: true
                    implicitHeight: packRow.implicitHeight + theme.spaceM * 2
                    color: index % 2 === 0 ? "transparent" : theme.surfaceAlt
                    radius: theme.radius

                    RowLayout {
                        id: packRow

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
            }
        }

        // Modrinth recommendations and search; installing goes into the
        // world selected above.
        AppCard {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length > 0
                     && app.instanceWorlds.length > 0
                     && app.recommendedDatapacks.length > 0

            Label {
                text: qsTr("Recommended data packs")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("The most downloaded data packs that fit this instance, straight from Modrinth.")
                font.pointSize: theme.fontSizeSmall
                color: theme.textMuted
                wrapMode: Text.Wrap
            }

            Repeater {
                model: app.recommendedDatapacks

                delegate: Rectangle {
                    required property var modelData
                    required property int index

                    Layout.fillWidth: true
                    implicitHeight: searchRow.implicitHeight + theme.spaceM * 2
                    color: index % 2 === 0 ? "transparent" : theme.surfaceAlt
                    radius: theme.radius

                    RowLayout {
                        id: searchRow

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
                                visible: !packIcon.visible
                                name: "drive-harddisk"
                                iconSize: 32
                                color: theme.textFaint
                            }

                            Image {
                                id: packIcon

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
                                Layout.fillWidth: true
                                text: modelData.description
                                font.pointSize: theme.fontSizeSmall
                                color: theme.textMuted
                                elide: Text.ElideRight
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
                            onClicked: app.installDatapack(modelData.id)
                        }
                    }
                }
            }
        }

        AppCard {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length > 0
                     && app.instanceWorlds.length > 0

            RowLayout {
                Layout.fillWidth: true
                spacing: theme.spaceS

                TextField {
                    id: searchField

                    Layout.fillWidth: true
                    placeholderText: qsTr("Search Modrinth for data packs…")
                    font.pointSize: theme.fontSize
                    onAccepted: app.searchDatapacks(searchField.text)
                }

                AppButton {
                    label: qsTr("Search")
                    iconName: "edit-find"
                    variant: "primary"
                    enabled: !app.datapackSearchRunning
                    onClicked: app.searchDatapacks(searchField.text)
                }
            }
        }

        AppCard {
            Layout.fillWidth: true
            visible: app.datapackResults.length > 0

            Label {
                text: qsTr("Search results")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Repeater {
                model: app.datapackResults

                delegate: Rectangle {
                    required property var modelData
                    required property int index

                    Layout.fillWidth: true
                    implicitHeight: resultRow.implicitHeight + theme.spaceM * 2
                    color: index % 2 === 0 ? "transparent" : theme.surfaceAlt
                    radius: theme.radius

                    RowLayout {
                        id: resultRow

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
                                visible: !resultIcon.visible
                                name: "drive-harddisk"
                                iconSize: 32
                                color: theme.textFaint
                            }

                            Image {
                                id: resultIcon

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
                                Layout.fillWidth: true
                                text: modelData.description
                                font.pointSize: theme.fontSizeSmall
                                color: theme.textMuted
                                elide: Text.ElideRight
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
                            onClicked: app.installDatapack(modelData.id)
                        }
                    }
                }
            }
        }

        EmptyState {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length === 0
                     || (app.instanceWorlds.length === 0
                         && app.instanceDatapacks.length === 0)
            iconName: "drive-harddisk"
            title: app.activeInstanceId.length === 0 ? qsTr("Select an instance")
                   : app.instanceWorlds.length === 0  ? qsTr("No worlds")
                                                      : qsTr("No data packs")
            description: app.activeInstanceId.length === 0
                             ? qsTr("Select an instance to manage its data packs.")
                         : app.instanceWorlds.length === 0
                             ? qsTr("The worlds of the instance appear here once it has been started once.")
                             : qsTr("Import a data pack or drop it into the datapacks folder of the world.")
        }
    }

    FileDialog {
        id: packFileDialog

        title: qsTr("Select a data pack")
        nameFilters: [qsTr("Data pack (*.zip)"), qsTr("All files (*)")]
        onAccepted: app.importDatapack(selectedFile)
    }

    Component.onCompleted: {
        app.refreshDatapacks();
        app.loadRecommendedDatapacks();
    }

    function compactCount(value) {
        var n = Number(value) || 0;
        if (n >= 100000000)
            return (n / 100000000).toFixed(1) + "亿";
        if (n >= 10000)
            return (n / 10000).toFixed(1) + "万";
        return n.toLocaleString();
    }

    Connections {
        target: app
        function onActiveInstanceChanged() {
            app.refreshDatapacks();
            app.loadRecommendedDatapacks();
        }
    }
}
