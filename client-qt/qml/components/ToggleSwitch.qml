import QtQuick

Item {
    id: root
    property bool checked: false
    signal toggled(bool checked)

    width: 40
    height: 22

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: root.checked ? theme.accent : theme.offline
        opacity: root.checked ? 1.0 : 0.45
        Behavior on color { ColorAnimation { duration: theme.motionFast } }
    }

    Rectangle {
        width: 16
        height: 16
        radius: 8
        y: 3
        x: root.checked ? root.width - width - 3 : 3
        color: theme.controlKnob
        Behavior on x { NumberAnimation { duration: theme.motionFast; easing.type: Easing.OutCubic } }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            root.checked = !root.checked
            root.toggled(root.checked)
        }
    }
}