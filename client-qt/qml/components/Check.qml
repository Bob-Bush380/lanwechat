import QtQuick

Item {
    id: root
    property bool checked: false
    property string label: ""
    signal toggled(bool checked)

    implicitWidth: parent ? parent.width : 300
    implicitHeight: 30

    Row {
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        spacing: theme.space8

        Rectangle {
            id: box
            width: 16
            height: 16
            radius: 4
            anchors.verticalCenter: parent.verticalCenter
            color: root.checked ? theme.accent : "transparent"
            border.width: 1
            border.color: root.checked ? theme.accent : theme.offline

            Behavior on color { ColorAnimation { duration: theme.motionFast } }

            Icon {
                anchors.centerIn: parent
                name: "check"
                color: theme.accentText
                size: 11
                visible: root.checked
            }
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.label
            color: theme.textPrimary
            font.pixelSize: theme.fontBody
            font.family: theme.fontFamily
        }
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