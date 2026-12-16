import QtQuick

Rectangle {
    id: root
    property string icon: ""
    property string iconColor: theme.text
    property int iconSize: 18
    property int size: 34
    property bool bordered: false
    property bool active: false
    property bool hoverEnabled: true
    property color activeColor: theme.accentSoft
    property color hoverColor: theme.hoverBg
    signal clicked()

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size
    radius: size / 2
    color: active ? activeColor : (mouse.containsMouse ? hoverColor : "transparent")
    border.width: bordered ? 1 : 0
    border.color: theme.controlBorder

    Icon {
        anchors.centerIn: parent
        name: root.icon
        color: root.iconColor
        size: root.iconSize
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: root.hoverEnabled
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
