import QtQuick

// Shared empty state: soft rounded icon plate, title and one-line guidance.
Column {
    id: root
    property string icon: "chat"
    property string title: ""
    property string description: ""
    spacing: theme.space8
    width: parent ? parent.width : 320

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        width: 56
        height: 56
        radius: theme.radiusXLarge
        color: theme.accentSoft
        Icon {
            anchors.centerIn: parent
            name: root.icon
            color: theme.accent
            size: 26
        }
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        text: root.title
        color: theme.textPrimary
        font.family: theme.fontFamily
        font.pixelSize: theme.fontTitle
        font.weight: Font.Medium
    }

    Text {
        visible: root.description.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width, 380)
        horizontalAlignment: Text.AlignHCenter
        text: root.description
        color: theme.textSecondary
        font.family: theme.fontFamily
        font.pixelSize: theme.fontSecondary
        wrapMode: Text.WordWrap
    }
}