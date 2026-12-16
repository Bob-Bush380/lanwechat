import QtQuick

Rectangle {
    property string title: ""
    default property alias content: body.data

    width: parent ? parent.width : 600
    height: col.height + 42
    radius: 18
    color: theme.cardBg
    border.width: 1
    border.color: theme.border

    Column {
        id: col
        x: 24
        y: 20
        width: parent.width - 48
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
