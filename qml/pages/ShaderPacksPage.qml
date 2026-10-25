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
            title: qsTr("Shader packs")
            subtitle: qsTr("Manage the shader packs of the selected instance and install new ones from Modrinth. Shaders need a loader such as Iris or OptiFine.")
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
                    onClicked: app.openShaderPackFolder(app.activeInstanceId)
                }
            }
        }

        AppCard {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length > 0

            Label {
                text: qsTr("Installed shader packs")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Repeater {
                model: app.instanceShaderPacks

                delegate: Rectangle {
                    required property var modelData
                    required property int index

                    Layout.fillWidth: true
                    implicitHeight: shaderColumn.implicitHeight + theme.spaceM * 2
                    color: index % 2 === 0 ? "transparent" : theme.surfaceAlt
                    radius: theme.radius

                    RowLayout {
                        id: shaderRow

                        ColumnLayout {
                            id: shaderColumn

                            Layout.fillWidth: true
                            spacing: 2

                            Label {
                                text: modelData.file
                                font.pointSize: theme.fontSize
                                font.weight: Font.DemiBold
                                color: theme.text
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Label {
                                Layout.fillWidth: true
                                visible: modelData.description.length > 0
                                text: modelData.description
                                font.pointSize: theme.fontSizeSmall
                                color: theme.textFaint
                                elide: Text.ElideRight
                            }
                        }

                        AppButton {
                            label: qsTr("Remove")
                            variant: "destructive"
                            onClicked: app.removeShaderPack(modelData.file)
                        }
                    }
                }
            }

            Label {
                visible: app.instanceShaderPacks.length === 0
                text: qsTr("No shader packs installed.")
                font.pointSize: theme.fontSize
                color: theme.textMuted
            }
        }

        // Curated recommendations (live metadata from Modrinth)
        AppCard {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length > 0
                     && app.recommendedShaders.length > 0

            Label {
                text: qsTr("Recommended shader packs")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Popular packs from Modrinth, one click to install.")
                font.pointSize: theme.fontSizeSmall
                color: theme.textMuted
                wrapMode: Text.Wrap
            }

            Repeater {
                model: app.recommendedShaders

                delegate: Rectangle {
                    required property var modelData
                    required property int index

                    Layout.fillWidth: true
                    implicitHeight: recoRow.implicitHeight + theme.spaceM * 2
                    color: index % 2 === 0 ? "transparent" : theme.surfaceAlt
                    radius: theme.radius

                    RowLayout {
                        id: recoRow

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
                                visible: !projectIcon1.visible
                                name: "preferences-desktop-theme"
                                iconSize: 32
                                color: theme.textFaint
                            }

                            Image {
                                id: projectIcon1

                                anchors.fill: parent
                                visible: modelData.iconUrl && modelData.iconUrl.length > 0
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
                            onClicked: app.installShaderPack(modelData.id)
                        }
                    }
                }
            }
        }

        // Modrinth search
        AppCard {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length > 0

            RowLayout {
                Layout.fillWidth: true
                spacing: theme.spaceS

                TextField {
                    id: searchField

                    Layout.fillWidth: true
                    placeholderText: qsTr("Search Modrinth for shader packs…")
                    font.pointSize: theme.fontSize
                    onAccepted: app.searchShaderPacks(searchField.text)
                }

                AppButton {
                    label: qsTr("Search")
                    iconName: "edit-find"
                    variant: "primary"
                    enabled: !app.shaderSearchRunning
                    onClicked: app.searchShaderPacks(searchField.text)
                }
            }
        }

        AppCard {
            Layout.fillWidth: true
            visible: app.shaderResults.length > 0

            Label {
                text: qsTr("Search results")
                font.pointSize: theme.fontSizeHeading
                font.weight: Font.DemiBold
                color: theme.text
            }

            Repeater {
                model: app.shaderResults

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
                                visible: !projectIcon2.visible
                                name: "preferences-desktop-theme"
                                iconSize: 32
                                color: theme.textFaint
                            }

                            Image {
                                id: projectIcon2

                                anchors.fill: parent
                                visible: modelData.iconUrl && modelData.iconUrl.length > 0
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
                            onClicked: app.installShaderPack(modelData.id)
                        }
                    }
                }
            }
        }

        EmptyState {
            Layout.fillWidth: true
            visible: app.activeInstanceId.length === 0
            iconName: "preferences-desktop-theme"
            title: qsTr("Select an instance")
            description: qsTr("Select an instance to manage its shader packs.")
        }
    }

    FileDialog {
        id: packFileDialog

        title: qsTr("Select a shader pack")
        nameFilters: [qsTr("Shader pack (*.zip)"), qsTr("All files (*)")]
        onAccepted: app.importShaderPack(selectedFile)
    }

    function compactCount(value) {
        var n = Number(value) || 0;
        if (n >= 100000000)
            return (n / 100000000).toFixed(1) + "亿";
        if (n >= 10000)
            return (n / 10000).toFixed(1) + "万";
        return n.toLocaleString();
    }

    Component.onCompleted: {
        app.refreshShaderPacks();
        app.loadRecommendedShaders();
    }

    Connections {
        target: app
        function onActiveInstanceChanged() {
            app.refreshShaderPacks();
        }
    }
}
