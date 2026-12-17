import QtQuick

Rectangle {
    property string title: ""
    default property alias content: body.data

    width: parent ? parent.width : 600
    height: col.implicitHeight + 42
    radius: 18
    color: theme.cardBg
    border.width: 1
    border.color: theme.border
    clip: true

    Column {
        id: col
        anchors.top: parent.top
        anchors.topMargin: 20
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 24
        anchors.rightMargin: 24
        spacing: 12

        Text {
            text: title
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: 17
            font.weight: Font.DemiBold
        }
        Column {
            id: body
            width: parent.width
            spacing: 10
        }
    }
}
