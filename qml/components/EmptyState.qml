import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    property string iconName: "applications-games"
    property string title
    property string description
    property string actionText
    property string secondaryText
    property bool actionEnabled: true
    signal actionClicked()
    signal secondaryClicked()

    implicitHeight: column.implicitHeight + theme.spaceXl * 2

    ColumnLayout {
        id: column
        anchors.centerIn: parent
        width: Math.min(parent.width - theme.spaceL * 2, 460)
        spacing: theme.spaceM

        Icon {
            name: root.iconName
            iconSize: 34
            color: theme.textFaint
            Layout.alignment: Qt.AlignHCenter
        }

        Label {
            text: root.title
            font.pointSize: theme.fontSizeHeading
            font.weight: Font.DemiBold
            color: theme.text
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Label {
            visible: root.description.length > 0
            text: root.description
            font.pointSize: theme.fontSize
            color: theme.textMuted
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            lineHeight: 1.15
            Layout.fillWidth: true
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: theme.spaceS
            spacing: theme.spaceS

            AppButton {
                visible: root.actionText.length > 0
                label: root.actionText
                variant: "primary"
                enabled: root.actionEnabled
                onClicked: root.actionClicked()
            }

            AppButton {
                visible: root.secondaryText.length > 0
                label: root.secondaryText
                onClicked: root.secondaryClicked()
            }
        }
    }
}
