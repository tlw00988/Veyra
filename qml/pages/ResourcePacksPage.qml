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
            title: qsTr("Resource packs")
            subtitle: qsTr("Manage the resource packs of the selected instance: enable, order and remove. Enabled packs override the ones below them.")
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
                    onClicked: app.openResourcePackFolder(app.activeInstanceId)
                }
            }
        }

        AppCard {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length > 0
                     && app.instanceResourcePacks.length > 0

            Label {
                text: qsTr("Resource packs")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Repeater {
                model: app.instanceResourcePacks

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

                        CheckBox {
                            id: enableCheck

                            checked: modelData.enabled
                            onToggled: app.setResourcePackEnabled(modelData.file, checked)

                            indicator: Rectangle {
                                implicitWidth: 18
                                implicitHeight: 18
                                radius: 2
                                color: enableCheck.checked ? theme.accent : "transparent"
                                border.width: 1
                                border.color: enableCheck.checked ? theme.accent : theme.border

                                Icon {
                                    anchors.centerIn: parent
                                    visible: enableCheck.checked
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
            }
        }

        EmptyState {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length === 0
                     || app.instanceResourcePacks.length === 0
            iconName: "preferences-desktop-theme"
            title: app.activeInstanceId.length === 0 ? qsTr("Select an instance")
                                                     : qsTr("No resource packs")
            description: app.activeInstanceId.length === 0
                             ? qsTr("Select an instance to manage its resource packs.")
                             : qsTr("Import a pack or put it into the resourcepacks folder of the instance.")
        }
    }

    FileDialog {
        id: packFileDialog

        title: qsTr("Select a resource pack")
        nameFilters: [qsTr("Resource pack (*.zip)"), qsTr("All files (*)")]
        onAccepted: app.importResourcePack(selectedFile)
    }

    Component.onCompleted: app.refreshResourcePacks()

    Connections {
        target: app
        function onActiveInstanceChanged() {
            app.refreshResourcePacks();
        }
    }
}
