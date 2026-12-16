import QtQuick

Rectangle {
    id: root
    property string text: ""
    property bool active: false
    property color baseColor: "#E61D1D1F"
    signal clicked()

    implicitWidth: label.implicitWidth + 22
    implicitHeight: 30
    radius: 9
    color: active ? theme.accent : (mouse.containsMouse ? "#33FFFFFF" : "transparent")

    Text {
        id: label
        anchors.centerIn: parent
        text: root.text
        color: "#FFFFFF"
        font.family: theme.fontFamily
        font.pixelSize: 12
        font.weight: Font.DemiBold
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
