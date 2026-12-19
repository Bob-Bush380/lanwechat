import QtQuick
import QtQuick.Controls

// Shared button: compact rounded rect (6 px), quiet filled surfaces, no outlines.
Rectangle {
    id: root
    property string text: ""
    property string kind: "ghost"   // primary | ghost | danger | link | send
    property bool enabled: true
    property bool ready: true
    property int fontSize: theme.fontButton
    property int padH: 14
    property int minWidth: 0
    property bool loading: false
    property string tip: ""
    signal clicked()

    implicitHeight: theme.buttonHeight
    implicitWidth: Math.max(minWidth, label.implicitWidth + padH * 2)
    radius: theme.radiusMedium
    opacity: enabled ? 1.0 : 0.45

    color: {
        if (kind === "primary") return mouse.containsMouse || mouse.pressed ? theme.accentHover : theme.accent
        if (kind === "send") {
            if (!ready) return theme.surfaceAlt
            return mouse.containsMouse || mouse.pressed ? theme.accentHover : theme.accent
        }
        if (kind === "danger") return mouse.containsMouse || mouse.pressed ? theme.dangerSoft : theme.surfaceAlt
        if (kind === "ghost") return mouse.containsMouse || mouse.pressed ? theme.surfaceHover : theme.surfaceAlt
        return "transparent"
    }
    border.width: kind === "ghost" || kind === "danger" || (kind === "send" && !ready) ? 1 : 0
    border.color: {
        if (kind === "ghost") return mouse.containsMouse || mouse.pressed ? theme.accent : theme.controlBorder
        if (kind === "danger") return mouse.containsMouse || mouse.pressed ? theme.danger : theme.controlBorder
        return theme.controlBorder
    }

    Behavior on color { ColorAnimation { duration: theme.motionFast } }
    Behavior on border.color { ColorAnimation { duration: theme.motionFast } }

    Text {
        id: label
        anchors.centerIn: parent
        text: root.loading ? "请稍候…" : root.text
        color: {
            if (kind === "primary") return theme.accentText
            if (kind === "send") return root.ready ? theme.accentText : theme.textTertiary
            if (kind === "danger") return theme.danger
            if (kind === "link") return theme.accent
            return theme.textPrimary
        }
        font.pixelSize: root.fontSize
        font.family: theme.fontFamily
        font.weight: Font.Medium
        font.underline: kind === "link" && mouse.containsMouse
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: root.enabled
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
        x: Math.round((root.width - width) / 2)
        y: (root.mapToItem(null, 0, 0).y < 110) ? root.height + 6 : -height - 6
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