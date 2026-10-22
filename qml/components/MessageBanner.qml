import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: banner

    property string text
    property string tone: "critical"
    property string actionText
    signal actionClicked()

    readonly property color accentColor: tone === "positive" ? theme.positive
                                         : tone === "warning" ? theme.warning
                                         : tone === "info" ? theme.accent
                                         : theme.critical

    visible: text.length > 0
    implicitHeight: text.length > 0 ? content.implicitHeight + theme.spaceM * 2 : 0
    color: Qt.rgba(accentColor.r, accentColor.g, accentColor.b, theme.dark ? 0.16 : 0.09)
    border.width: 1
    border.color: Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.45)
    radius: theme.radius

    RowLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.margins: theme.spaceM
        spacing: theme.spaceS

        Icon {
            name: banner.tone === "positive" ? "dialog-ok-apply"
                : banner.tone === "warning" ? "dialog-warning"
                : banner.tone === "info" ? "dialog-information"
                : "dialog-error"
            iconSize: 18
            color: banner.accentColor
            Layout.alignment: Qt.AlignTop
        }

        Label {
            text: banner.text
            color: theme.text
            font.pointSize: theme.fontSize
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        AppButton {
            visible: banner.actionText.length > 0
            label: banner.actionText
            variant: "quiet"
            onClicked: banner.actionClicked()
        }
    }
}
