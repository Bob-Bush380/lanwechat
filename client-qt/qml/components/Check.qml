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
        spacing: 10

        Rectangle {
            id: box
            width: 18
            height: 18
            radius: 5
            anchors.verticalCenter: parent.verticalCenter
            color: root.checked ? theme.accent : "transparent"
            border.width: 1.5
            border.color: root.checked ? theme.accent : theme.controlBorder

            Icon {
                anchors.centerIn: parent
                name: "check"
                color: "#FFFFFF"
                size: 12
                visible: root.checked
            }
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.label
            color: theme.text
            font.pixelSize: 14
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
