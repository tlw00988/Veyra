import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: header

    property string title
    property string subtitle
    default property alias actions: actionRow.data

    implicitHeight: Math.max(48, textColumn.implicitHeight)

    RowLayout {
        anchors.fill: parent
        spacing: theme.spaceL

        ColumnLayout {
            id: textColumn
            Layout.fillWidth: true
            spacing: 2

            Label {
                text: header.title
                font.pointSize: theme.fontSizeTitle
                font.weight: Font.DemiBold
                color: theme.text
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Label {
                visible: header.subtitle.length > 0
                text: header.subtitle
                font.pointSize: theme.fontSize
                color: theme.textMuted
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
        }

        RowLayout {
            id: actionRow
            spacing: theme.spaceS
            Layout.alignment: Qt.AlignVCenter
        }
    }
}
