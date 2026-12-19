import QtQuick

// Compact text button used on dark overlay bars (image viewer, screenshot toolbar).
Rectangle {
    id: root
    property string text: ""
    property bool active: false
    property color baseColor: theme.overlayBar
    signal clicked()

    implicitWidth: label.implicitWidth + 20
    implicitHeight: 28
    radius: theme.radiusMedium
    color: active ? theme.accent : (mouse.containsMouse ? theme.overlayHover : "transparent")

    Text {
        id: label
        anchors.centerIn: parent
        text: root.text
        color: root.active ? theme.accentText : theme.overlayText
        font.family: theme.fontFamily
        font.pixelSize: theme.fontCaption
        font.weight: Font.Medium
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}