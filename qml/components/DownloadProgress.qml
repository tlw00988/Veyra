import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A card that shows the progress of a download with its title, the details
// and the percentage.
AppCard {
    id: card

    property string title: ""
    property string detail: ""
    // A negative value means that the progress is not known yet.
    property real fraction: -1
    property bool busy: false
    property string cancelText: ""
    signal cancelClicked()

    visible: busy

    RowLayout {
        Layout.fillWidth: true
        spacing: theme.spaceS

        Icon {
            name: "view-download"
            iconSize: 18
            color: theme.accent
        }

        Label {
            Layout.fillWidth: true
            text: card.title
            font.pointSize: theme.fontSize
            color: theme.text
            elide: Text.ElideRight
        }

        Label {
            visible: card.fraction >= 0
            text: Math.round(card.fraction * 100) + "%"
            font.pointSize: theme.fontSizeSmall
            color: theme.textMuted
        }

        AppButton {
            visible: card.cancelText.length > 0
            label: card.cancelText
            variant: "quiet"
            onClicked: card.cancelClicked()
        }
    }

    ProgressBar {
        Layout.fillWidth: true
        from: 0
        to: 1
        value: card.fraction < 0 ? 0 : card.fraction
        indeterminate: card.fraction < 0
    }

    Label {
        Layout.fillWidth: true
        visible: card.detail.length > 0
        text: card.detail
        font.pointSize: theme.fontSizeSmall
        color: theme.textMuted
        wrapMode: Text.Wrap
    }
}
