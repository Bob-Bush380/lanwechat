import QtQuick

Rectangle {
    id: root
    property string text: ""
    property string kind: "ghost"   // primary | ghost | danger | link | send
    property bool enabled: true
    property bool ready: true
    property int fontSize: 14
    property int padH: 18
    property int minWidth: 0
    property bool loading: false
    signal clicked()

    implicitHeight: 40
    implicitWidth: Math.max(minWidth, label.implicitWidth + padH * 2)
    radius: height / 2
    opacity: enabled ? 1.0 : 0.55

    color: {
        if (kind === "primary") return mouse.pressed ? Qt.darker(theme.accent, 1.15) : (mouse.containsMouse ? theme.accentHover : theme.accent)
        if (kind === "send") return ready ? (mouse.pressed ? Qt.darker(theme.accent, 1.15) : (mouse.containsMouse ? theme.accentHover : theme.accent)) : theme.hoverBg
        if (kind === "danger") return mouse.containsMouse ? (theme.dark ? "#3A1E1E" : "#FDECEC") : "transparent"
        if (kind === "ghost") return mouse.containsMouse ? theme.hoverBg : theme.cardBg
        return "transparent"
    }
    border.width: kind === "ghost" || kind === "danger" ? 1 : 0
    border.color: kind === "danger" ? theme.danger : theme.border

    Text {
        id: label
        anchors.centerIn: parent
        text: root.loading ? "请稍候…" : root.text
        color: {
            if (kind === "primary") return "#FFFFFF"
            if (kind === "send") return root.ready ? "#FFFFFF" : theme.muted
            if (kind === "danger") return theme.danger
            if (kind === "link") return theme.accent
            return theme.subText
        }
        font.pixelSize: root.fontSize
        font.family: theme.fontFamily
        font.weight: Font.DemiBold
        font.underline: kind === "link" && mouse.containsMouse
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: root.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
