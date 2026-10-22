import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: pill

    property string text
    property string tone: "neutral"
    property string iconName

    readonly property color accentColor: tone === "positive" ? theme.positive
                                         : tone === "warning" ? theme.warning
                                         : tone === "critical" ? theme.critical
                                         : theme.textMuted

    implicitHeight: 22
    implicitWidth: layout.implicitWidth + 14
    radius: 3
    color: tone === "neutral" ? theme.surfaceAlt
                              : Qt.rgba(accentColor.r, accentColor.g, accentColor.b,
                                        theme.dark ? 0.16 : 0.09)
    border.width: 1
    border.color: tone === "neutral" ? theme.border
                                     : Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.35)

    RowLayout {
        id: layout
        anchors.centerIn: parent
        spacing: 4

        Icon {
            visible: pill.iconName.length > 0
            name: pill.iconName
            iconSize: 12
            color: pill.accentColor
        }

        Label {
            text: pill.text
            font.pointSize: theme.fontSizeSmall
            color: pill.tone === "neutral" ? theme.textMuted : pill.accentColor
            elide: Text.ElideRight
        }
    }
}
