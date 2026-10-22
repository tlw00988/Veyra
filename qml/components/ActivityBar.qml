import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A slim bar that shows the download that is currently running, no matter
// where it was started.
Rectangle {
    id: bar

    property string title: ""
    property string detail: ""
    // A negative value means that the progress is not known yet.
    property real fraction: -1

    implicitHeight: 58
    color: theme.surface

    Rectangle {
        anchors.top: parent.top
        width: parent.width
        height: 1
        color: theme.border
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: theme.spaceL
        anchors.rightMargin: theme.spaceL
        spacing: theme.spaceM

        Icon {
            name: "view-download"
            iconSize: 20
            color: theme.accent
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Label {
                Layout.fillWidth: true
                text: bar.title
                font.pointSize: theme.fontSize
                color: theme.text
                elide: Text.ElideRight
            }

            Label {
                Layout.fillWidth: true
                visible: bar.detail.length > 0
                text: bar.detail
                font.pointSize: theme.fontSizeSmall
                color: theme.textMuted
                elide: Text.ElideRight
            }
        }

        ProgressBar {
            Layout.preferredWidth: 240
            from: 0
            to: 1
            value: bar.fraction < 0 ? 0 : bar.fraction
            indeterminate: bar.fraction < 0
        }

        Label {
            Layout.preferredWidth: 46
            horizontalAlignment: Text.AlignRight
            text: bar.fraction < 0 ? "" : Math.round(bar.fraction * 100) + "%"
            font.pointSize: theme.fontSizeSmall
            color: theme.textMuted
        }
    }
}
