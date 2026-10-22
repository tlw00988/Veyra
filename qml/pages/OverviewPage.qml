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

    property var active: app.activeInstance
    property var activeJava: app.activeInstanceJava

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
                title: qsTr("Overview")
                subtitle: qsTr("Your Minecraft installation at a glance.")
            }

            MessageBanner {
                Layout.fillWidth: true
                text: app.launchError
                actionText: app.launchError.length > 0 ? qsTr("Open log") : ""
                onActionClicked: app.openGameLog()
            }

            MessageBanner {
                visible: app.installer.running
                Layout.fillWidth: true
                tone: "info"
                text: app.installer.running
                      ? qsTr("%1 — %2").arg(app.installer.stage).arg(app.installer.detail)
                      : ""
                actionText: app.installer.running ? qsTr("Show details") : ""
                onActionClicked: page.navigateRequested("instances")
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.instances.count === 0

                EmptyState {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    title: qsTr("No Minecraft instances yet")
                    description: qsTr("Install an official Minecraft: Java Edition version to create your first isolated game instance.")
                    actionText: qsTr("Install Minecraft")
                    onActionClicked: page.navigateRequested("instances")
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.instances.count > 0 && page.active.instanceId !== undefined

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceL

                    Rectangle {
                        width: 44
                        height: 44
                        radius: theme.radius
                        color: theme.surfaceAlt
                        border.width: 1
                        border.color: theme.border

                        Icon {
                            anchors.centerIn: parent
                            name: "applications-games"
                            iconSize: 26
                            color: theme.accent
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        RowLayout {
                            spacing: theme.spaceS
                            Label {
                                text: page.active.name || qsTr("Unnamed instance")
                                font.pointSize: theme.fontSizeHeading
                                font.weight: Font.DemiBold
                                color: theme.text
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            StatusPill {
                                text: typeLabel(page.active.versionType)
                                tone: "neutral"
                            }
                        }

                        Label {
                            text: qsTr("Minecraft %1 · Last played: %2")
                                      .arg(page.active.versionId || "")
                                      .arg(page.active.lastPlayedText || qsTr("never"))
                            font.pointSize: theme.fontSize
                            color: theme.textMuted
                            elide: Text.ElideRight
                            Layout.fillWidth: true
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
                        label: qsTr("Folder")
                        iconName: "folder-open"
                        onClicked: app.openInstanceFolder(page.active.instanceId)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: theme.spaceL
                visible: app.instances.count > 0

                AppCard {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 420

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: theme.spaceM

                        Icon {
                            name: "utilities-terminal"
                            iconSize: 22
                            color: page.activeJava.ready ? theme.positive : theme.warning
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
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        StatusPill {
                            text: page.activeJava.ready ? qsTr("Ready") : qsTr("Unavailable")
                            tone: page.activeJava.ready ? "positive" : "warning"
                            iconName: page.activeJava.ready ? "dialog-ok-apply" : "dialog-warning"
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: theme.spaceS
                        AppButton {
                            label: qsTr("Java settings")
                            onClicked: page.navigateRequested("settings")
                        }
                        AppButton {
                            label: qsTr("Detect again")
                            iconName: "view-refresh"
                            enabled: !app.java.detecting
                            onClicked: app.detectJava()
                        }
                    }
                }

                AppCard {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 420

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: theme.spaceM

                        Icon {
                            name: "user-identity"
                            iconSize: 22
                            color: app.accounts.signedIn ? theme.positive : theme.warning
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: !app.accounts.signedIn ? qsTr("Microsoft account")
                                      : (app.accounts.offlineMode ? qsTr("Offline session")
                                         : (app.accounts.accountType === qsTr("Yggdrasil")
                                            ? qsTr("Third party account")
                                            : qsTr("Microsoft account")))
                                font.pointSize: theme.fontSizeHeading
                                font.weight: Font.DemiBold
                                color: theme.text
                            }
                            Label {
                                text: app.accounts.signedIn ? app.accounts.playerName
                                                            : qsTr("Not signed in")
                                font.pointSize: theme.fontSize
                                color: theme.text
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Label {
                                text: app.accounts.signedIn
                                      ? (app.accounts.offlineMode
                                         ? qsTr("Local session, no online features")
                                         : (app.accounts.accountType === qsTr("Yggdrasil")
                                            ? qsTr("Third party account")
                                            : (app.accounts.ownsMinecraft
                                               ? qsTr("Java Edition ownership verified")
                                               : qsTr("Ownership not verified"))))
                                      : (app.accounts.clientIdConfigured
                                         ? qsTr("Sign in to launch online")
                                         : qsTr("Microsoft sign-in not configured"))
                                font.pointSize: theme.fontSizeSmall
                                color: app.accounts.signedIn && !app.accounts.canPlay
                                       ? theme.warning : theme.textMuted
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        StatusPill {
                            text: app.accounts.signedIn ? qsTr("Signed in") : qsTr("Signed out")
                            tone: app.accounts.signedIn ? "positive" : "neutral"
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: theme.spaceS
                        AppButton {
                            label: qsTr("Account settings")
                            onClicked: page.navigateRequested("accounts")
                        }
                        AppButton {
                            visible: !app.accounts.signedIn
                            label: qsTr("Sign in")
                            variant: "primary"
                            enabled: app.accounts.clientIdConfigured
                            onClicked: app.signInMicrosoft()
                        }
                    }
                }
            }

            AppCard {
                Layout.fillWidth: true
                visible: app.instances.count > 0 || app.versions.hasData

                RowLayout {
                    Layout.fillWidth: true
                    spacing: theme.spaceM

                    Icon {
                        name: "drive-harddisk"
                        iconSize: 22
                        color: theme.textMuted
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            text: qsTr("Launcher data")
                            font.pointSize: theme.fontSizeHeading
                            font.weight: Font.DemiBold
                            color: theme.text
                        }
                        Label {
                            text: qsTr("%1 instance(s) · %2")
                                      .arg(app.instances.count)
                                      .arg(app.versions.hasData
                                           ? qsTr("Latest release %1").arg(app.versions.latestRelease)
                                           : qsTr("Version list not loaded"))
                            font.pointSize: theme.fontSize
                            color: theme.textMuted
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Label {
                            text: app.settings.dataDir
                            font.pointSize: theme.fontSizeSmall
                            font.family: "monospace"
                            color: theme.textFaint
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                    }

                    AppButton {
                        label: qsTr("Open data folder")
                        iconName: "folder-open"
                        onClicked: app.openDataFolder()
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: app.statusMessage.length > 0
                text: app.statusMessage
                font.pointSize: theme.fontSizeSmall
                color: theme.textMuted
                elide: Text.ElideRight
            }

            Item {
                Layout.fillHeight: true
                implicitHeight: 1
            }
        }
    }
}
