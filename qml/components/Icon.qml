import QtQuick

Item {
    id: root

    property string name
    property int iconSize: 18
    property color color: theme.text

    implicitWidth: iconSize
    implicitHeight: iconSize

    Image {
        anchors.fill: parent
        source: "image://breeze/" + encodeURIComponent(root.name)
                + "?color=" + encodeURIComponent(root.color.toString())
        sourceSize.width: root.iconSize * 2
        sourceSize.height: root.iconSize * 2
        fillMode: Image.PreserveAspectFit
        smooth: true
        asynchronous: false
    }
}
