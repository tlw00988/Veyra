import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: control

    property string label
    property string iconName
    property string variant: "secondary"

    implicitHeight: theme.controlHeight
    implicitWidth: Math.max(84, contentRow.implicitWidth + 24)
    leftPadding: 12
    rightPadding: 12
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: label
    Accessible.role: Accessible.Button

    readonly property color foreground: {
        if (!enabled)
            return theme.textFaint;
        if (variant === "primary")
            return theme.onAccent;
        if (variant === "destructive")
            return theme.critical;
        if (variant === "quiet")
            return theme.text;
        return theme.text;
    }

    readonly property color baseColor: {
        if (variant === "primary")
            return theme.accent;
        if (variant === "quiet")
            return "transparent";
        return theme.surface;
    }

    contentItem: RowLayout {
        id: contentRow
        spacing: 6
        anchors.centerIn: parent

        Icon {
            visible: control.iconName.length > 0
            name: control.iconName
            iconSize: 16
            color: control.foreground
        }

        Label {
            text: control.label
            font.pointSize: theme.fontSize
            color: control.foreground
            elide: Text.ElideRight
        }
    }

    background: Rectangle {
        radius: theme.radius
        color: {
            if (!control.enabled)
                return control.variant === "quiet" ? "transparent" : theme.surfaceAlt;
            if (control.pressed)
                return control.variant === "primary" ? Qt.darker(theme.accent, 1.18)
                                                      : theme.surfaceAlt;
            if (control.hovered && control.variant !== "primary")
                return control.variant === "quiet" ? theme.hover : theme.hover;
            return control.baseColor;
        }
        border.width: control.activeFocus
                      || control.variant === "secondary"
                      || control.variant === "destructive" ? 1 : 0
        border.color: {
            if (control.activeFocus)
                return control.variant === "primary" ? theme.onAccent : theme.accent;
            if (control.variant === "destructive")
                return theme.critical;
            return theme.border;
        }
    }
}
