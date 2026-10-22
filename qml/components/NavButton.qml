import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: control

    property string iconName
    property string label
    property bool selected: false

    implicitHeight: 36
    implicitWidth: 180
    leftPadding: 10
    rightPadding: 10
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: label
    Accessible.role: Accessible.Button

    contentItem: RowLayout {
        spacing: 10

        Icon {
            name: control.iconName
            iconSize: 18
            color: control.selected ? theme.accent : theme.textMuted
        }

        Label {
            text: control.label
            font.pointSize: theme.fontSize
            font.weight: control.selected ? Font.DemiBold : Font.Normal
            color: theme.text
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
    }

    background: Rectangle {
        radius: theme.radius
        color: control.selected ? theme.selection : (control.hovered ? theme.hover : "transparent")
        border.width: control.activeFocus ? 1 : 0
        border.color: theme.accent
    }
}
