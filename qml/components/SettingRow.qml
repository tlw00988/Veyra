import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: row

    property string title
    property string description
    default property alias controlData: controlHost.data

    Layout.fillWidth: true
    spacing: theme.spaceL

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2

        Label {
            text: row.title
            font.pointSize: theme.fontSize
            color: theme.text
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Label {
            visible: row.description.length > 0
            text: row.description
            font.pointSize: theme.fontSizeSmall
            color: theme.textMuted
            wrapMode: Text.Wrap
            lineHeight: 1.15
            Layout.fillWidth: true
        }
    }

    Item {
        id: controlHost
        implicitWidth: childrenRect.width
        implicitHeight: childrenRect.height
        Layout.alignment: Qt.AlignVCenter
    }
}
