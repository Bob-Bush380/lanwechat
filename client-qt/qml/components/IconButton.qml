import QtQuick
import QtQuick.Controls
import QtQuick.Window

// Shared icon button: soft rounded hover plate, optional circular outline, themed tooltip.
Rectangle {
    id: root
    property string icon: ""
    property string tip: ""
    property string accessibleName: ""
    property color iconColor: theme.icon
    property int iconSize: 18
    property int size: theme.iconButtonSize
    property bool bordered: false
    property bool round: false
    property bool active: false
    property bool hoverEnabled: true
    // Tooltip placement: "auto" shows the tip on the right side, or on the
    // left when the button sits near the window's right edge. Never below.
    property string tipSide: "auto"
    readonly property bool tipOnLeft: {
        if (tipSide === "left") return true
        if (tipSide === "right") return false
        const win = Window.window
        if (!win) return false
        const p = root.mapToItem(null, root.width, 0)
        return p.x > win.width - 160
    }
    property color activeColor: theme.accentSoft
    property color hoverColor: theme.surfaceHover
    signal clicked()

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size
    radius: round ? size / 2 : theme.radiusMedium
    color: active ? activeColor : (mouse.containsMouse && hoverEnabled ? hoverColor : "transparent")
    border.width: bordered ? 1 : 0
    border.color: round ? theme.textTertiary : theme.border
    opacity: enabled ? 1.0 : 0.45

    Behavior on color { ColorAnimation { duration: theme.motionFast } }

    Icon {
        anchors.centerIn: parent
        name: root.icon
        color: root.iconColor
        size: root.iconSize
    }

    Accessible.role: Accessible.Button
    Accessible.name: root.accessibleName.length > 0 ? root.accessibleName : (root.tip.length > 0 ? root.tip : root.icon)

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: root.hoverEnabled
        cursorShape: Qt.PointingHandCursor
        onEntered: { if (root.tip.length > 0) tipTimer.restart() }
        onExited: { tipTimer.stop(); tipPopup.close() }
        onClicked: { tipPopup.close(); root.clicked() }
    }

    Timer {
        id: tipTimer
        interval: theme.motionTooltip
        repeat: false
        onTriggered: { if (mouse.containsMouse && root.tip.length > 0) tipPopup.open() }
    }

    Popup {
        id: tipPopup
        padding: 6
        x: root.tipOnLeft ? -width - 8 : root.width + 8
        y: Math.round((root.height - height) / 2)
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        background: Rectangle {
            color: theme.tooltipBg
            radius: theme.radiusMedium
            border.width: 1
            border.color: theme.tooltipBorder
        }
        contentItem: Text {
            text: root.tip
            color: theme.tooltipText
            font.family: theme.fontFamily
            font.pixelSize: theme.fontCaption
        }
    }
}