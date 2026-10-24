import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "../components"

ScrollView {
    id: page

    clip: true
    contentWidth: availableWidth
    ScrollBar.vertical.policy: ScrollBar.AsNeeded

    function isSelectedJava(path) {
        if (app.settings.javaPath.length === 0)
            return false;
        return app.settings.javaPath === path;
    }

    FileDialog {
        id: javaDialog
        title: qsTr("Select Java executable")
        nameFilters: [qsTr("Java executable (java)"), qsTr("All files (*)")]
        onAccepted: app.setJavaPath(app.localFile(selectedFile))
    }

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
                title: qsTr("Settings")
                subtitle: qsTr("Java runtime, game storage and Microsoft authentication.")
            }

            AppCard {
                Layout.fillWidth: true

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceM

                    Icon {
                        name: "utilities-terminal"
                        iconSize: 24
                        color: app.javaReady ? theme.positive : theme.warning
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            text: qsTr("Java runtime")
                            font.pointSize: theme.fontSizeHeading
                            font.weight: Font.DemiBold
                            color: theme.text
                        }
                        Label {
                            Layout.fillWidth: true
                            text: app.javaSummary
                            font.pointSize: theme.fontSize
                            color: theme.text
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: app.javaDetail
                            font.pointSize: theme.fontSizeSmall
                            color: theme.textMuted
                            wrapMode: Text.Wrap
                        }
                    }

                    BusyIndicator {
                        visible: app.java.detecting
                        running: visible
                        implicitWidth: 24
                        implicitHeight: 24
                    }

                    StatusPill {
                        text: app.javaReady ? qsTr("Ready") : qsTr("Unavailable")
                        tone: app.javaReady ? "positive" : "warning"
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    AppButton {
                        label: qsTr("Detect again")
                        iconName: "view-refresh"
                        enabled: !app.java.detecting
                        onClicked: app.detectJava()
                    }
                    AppButton {
                        label: qsTr("Browse…")
                        iconName: "folder-open"
                        onClicked: javaDialog.open()
                    }
                    Item { Layout.fillWidth: true }
                    AppButton {
                        visible: app.settings.javaPath.length > 0
                        label: qsTr("Use automatic selection")
                        onClicked: app.clearJavaPath()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: theme.border
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("Automatic Java selection")
                    description: qsTr("Use a detected runtime that satisfies the Minecraft version requirement.")
                    StatusPill {
                        text: app.settings.javaPath.length === 0 ? qsTr("Active") : qsTr("Inactive")
                        tone: app.settings.javaPath.length === 0 ? "positive" : "neutral"
                    }
                }

                MessageBanner {
                    Layout.fillWidth: true
                    text: app.java.error
                }

                Label {
                    Layout.fillWidth: true
                    visible: app.java.installations.length === 0 && !app.java.detecting
                    text: qsTr("No Java installations were found. Install a JDK, for example: sudo pacman -S jdk-openjdk")
                    font.pointSize: theme.fontSizeSmall
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                }

                Repeater {
                    model: app.java.installations

                    delegate: Rectangle {
                        required property var modelData

                        Layout.fillWidth: true
                        implicitHeight: javaRow.implicitHeight + theme.spaceM * 2
                        color: page.isSelectedJava(modelData.path) ? theme.selection
                                                                   : theme.surfaceAlt
                        border.width: 1
                        border.color: page.isSelectedJava(modelData.path) ? theme.accent
                                                                          : theme.border
                        radius: theme.radius

                        RowLayout {
                            id: javaRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: theme.spaceM
                            spacing: theme.spaceS

                            Icon {
                                name: "utilities-terminal"
                                iconSize: 18
                                color: modelData.valid ? theme.positive : theme.critical
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1

                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.valid ? modelData.label : qsTr("Unusable Java")
                                    font.pointSize: theme.fontSize
                                    color: theme.text
                                    elide: Text.ElideRight
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.valid ? modelData.path : modelData.error
                                    font.pointSize: theme.fontSizeSmall
                                    font.family: "monospace"
                                    color: theme.textMuted
                                    elide: Text.ElideMiddle
                                }
                            }

                            StatusPill {
                                text: modelData.valid
                                      ? qsTr("Java %1").arg(modelData.major)
                                      : qsTr("Invalid")
                                tone: modelData.valid ? "positive" : "critical"
                            }

                            AppButton {
                                visible: modelData.valid && !page.isSelectedJava(modelData.path)
                                label: qsTr("Use")
                                onClicked: app.setJavaPath(modelData.path)
                            }

                            StatusPill {
                                visible: page.isSelectedJava(modelData.path)
                                text: qsTr("Selected")
                                tone: "positive"
                            }
                        }
                    }
                }
            }

            AppCard {
                Layout.fillWidth: true

                Label {
                    text: qsTr("Game and storage")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("Maximum memory")
                    description: qsTr("Passed to Java as -Xmx. Unless set by hand, the heap is three quarters of the currently available memory (1024-8192 MB), so it follows the machine state at launch. Restart Minecraft for changes to take effect.")

                    SpinBox {
                        id: memorySpin
                        from: 512
                        to: 65536
                        stepSize: 512
                        editable: true
                        value: app.settings.memoryMb
                        implicitWidth: 150
                        font.pointSize: theme.fontSize
                        onValueModified: app.settings.memoryMb = value
                    }
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("Proxy")
                    description: qsTr("Used for every download, including the Java installer of the mod loaders. Leave empty to use the proxy of the environment.")

                    TextField {
                        id: proxyField
                        Layout.preferredWidth: 320
                        Layout.maximumWidth: 320
                        // The placeholder is short: a long one is elided in
                        // the fixed-width field and reads like a real value.
                        placeholderText: "http://…"
                        font.pointSize: theme.fontSize
                        text: app.settings.proxyUrl
                        onEditingFinished: app.settings.proxyUrl = text
                    }
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("Instances directory")
                    description: qsTr("Every instance keeps its own game directory in the versions folder.")

                    Label {
                        text: app.settings.dataDir + "/versions"
                        font.pointSize: theme.fontSizeSmall
                        font.family: "monospace"
                        color: theme.textMuted
                        elide: Text.ElideMiddle
                        Layout.maximumWidth: 360
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    AppButton {
                        label: qsTr("Open data folder")
                        iconName: "folder-open"
                        onClicked: app.openDataFolder()
                    }
                    Item { Layout.fillWidth: true }
                }
            }

            AppCard {
                Layout.fillWidth: true

                Label {
                    text: qsTr("Microsoft authentication")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Veyra uses Microsoft's device-code flow, so no client secret or redirect URI is needed. Register a public client application in Azure, enable “Allow public client flows”, and paste its application (client) ID here. Minecraft ownership is checked separately against Minecraft Services.")
                    font.pointSize: theme.fontSize
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                    lineHeight: 1.15
                }

                MessageBanner {
                    Layout.fillWidth: true
                    tone: "warning"
                    visible: app.settings.clientIdFromEnvironment
                    text: qsTr("The client ID is currently provided by VEYRA_MS_CLIENT_ID and overrides the value below.")
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("OAuth client ID")
                    description: app.settings.clientIdFromEnvironment
                                 ? qsTr("Environment override is active.")
                                 : qsTr("Public client application ID; not a secret.")

                    RowLayout {
                        spacing: theme.spaceS

                        TextField {
                            id: clientIdField
                            implicitWidth: 300
                            text: app.settings.clientId
                            enabled: !app.settings.clientIdFromEnvironment
                            placeholderText: qsTr("Azure application (client) ID")
                            font.pointSize: theme.fontSize
                            selectByMouse: true
                            background: Rectangle {
                                implicitHeight: theme.controlHeight
                                color: theme.surfaceAlt
                                border.width: 1
                                border.color: clientIdField.activeFocus ? theme.accent : theme.border
                                radius: theme.radius
                            }
                            onEditingFinished: app.settings.clientId = text.trim()
                        }

                        AppButton {
                            label: qsTr("Save")
                            enabled: !app.settings.clientIdFromEnvironment
                            onClicked: app.settings.clientId = clientIdField.text.trim()
                        }
                    }
                }

                StatusPill {
                    text: app.settings.effectiveClientId.length > 0
                          ? qsTr("Configured") : qsTr("Not configured")
                    tone: app.settings.effectiveClientId.length > 0 ? "positive" : "warning"
                    iconName: app.settings.effectiveClientId.length > 0 ? "dialog-ok-apply"
                                                                       : "dialog-warning"
                }
            }

            AppCard {
                Layout.fillWidth: true

                Label {
                    text: qsTr("Language")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("Interface language")
                    description: qsTr("The language of the launcher interface. The system language is used by default.")

                    ComboBox {
                        id: languageBox
                        implicitWidth: 200
                        model: [
                            { label: qsTr("System language"), value: "auto" },
                            { label: "English", value: "en" },
                            { label: "简体中文", value: "zh_CN" }
                        ]
                        textRole: "label"
                        onActivated: app.setUiLanguage(currentValue.value)

                        Component.onCompleted: {
                            for (var i = 0; i < languageBox.model.length; ++i) {
                                if (languageBox.model[i].value === app.settings.uiLanguage) {
                                    languageBox.currentIndex = i;
                                    break;
                                }
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Appearance")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("System color scheme")
                    description: qsTr("Veyra follows the Breeze palette and the system accent color. It does not override your theme.")

                    RowLayout {
                        spacing: theme.spaceS
                        Rectangle {
                            width: 20
                            height: 20
                            radius: 3
                            color: theme.accent
                            border.width: 1
                            border.color: theme.border
                        }
                        StatusPill {
                            text: theme.dark ? qsTr("Dark") : qsTr("Light")
                            tone: "neutral"
                        }
                    }
                }
            }

            AppCard {
                Layout.fillWidth: true

                Label {
                    text: qsTr("About Veyra")
                    font.pointSize: theme.fontSizeHeading
                    font.weight: Font.DemiBold
                    color: theme.text
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("Version")
                    description: qsTr("Veyra Launcher")
                    Label {
                        text: app.appVersion
                        font.pointSize: theme.fontSize
                        font.family: "monospace"
                        color: theme.textMuted
                    }
                }

                SettingRow {
                    Layout.fillWidth: true
                    title: qsTr("Platform")
                    description: qsTr("Linux-first, Qt 6 / QML desktop application")
                    Label {
                        text: Qt.platform.os
                        font.pointSize: theme.fontSize
                        color: theme.textMuted
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Current limitations: Java runtimes are not downloaded automatically; only official Mojang metadata is supported; mod loaders are not managed yet; Microsoft sign-in requires your own Azure client ID.")
                    font.pointSize: theme.fontSizeSmall
                    color: theme.textMuted
                    wrapMode: Text.Wrap
                    lineHeight: 1.15
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceS

                    AppButton {
                        label: qsTr("Open configuration folder")
                        iconName: "folder-open"
                        onClicked: app.openConfigFolder()
                    }
                    Item { Layout.fillWidth: true }
                    Label {
                        text: qsTr("Data: %1").arg(app.settings.dataDir)
                        font.pointSize: theme.fontSizeSmall
                        color: theme.textFaint
                        elide: Text.ElideMiddle
                        Layout.maximumWidth: 360
                    }
                }
            }

            Item { Layout.fillHeight: true; implicitHeight: 1 }
        }
    }
}
