import QtQuick

Item {
    id: root
    property bool checked: false
    signal toggled(bool checked)

    width: 44
    height: 24

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: root.checked ? theme.accent : (theme.dark ? "#4A4A4D" : "#CCCCCC")
        Behavior on color { ColorAnimation { duration: 110 } }
    }

    Rectangle {
        width: 18
        height: 18
        radius: 9
        y: 3
        x: root.checked ? root.width - width - 3 : 3
        color: "#FFFFFF"
        border.width: 1
        border.color: "#1F000000"
        Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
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
