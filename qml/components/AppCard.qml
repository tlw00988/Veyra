import QtQuick
import QtQuick.Layouts

Rectangle {
    id: card

    property int padding: theme.spaceL
    default property alias contentData: contentColumn.data

    color: theme.surface
    border.width: 1
    border.color: theme.border
    radius: theme.radius
    implicitHeight: contentColumn.implicitHeight + padding * 2

    ColumnLayout {
        id: contentColumn
        anchors.fill: parent
        anchors.margins: card.padding
        spacing: theme.spaceM
    }
}
