import QtQuick

// Shared menu row: 34 px high, 6 px radius, quiet neutral hover.
Rectangle {
    id: root
    property string text: ""
    property bool danger: false
    property bool checked: false
    signal triggered()

    width: parent ? parent.width : 176
    height: 34
    radius: theme.radiusMedium
    color: (rowMouse.containsMouse || root.checked)
           ? (root.danger ? theme.dangerSoft : theme.accentSoft)
           : "transparent"

    Text {
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.right: checkMark.visible ? checkMark.left : parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: root.text
        color: root.danger ? theme.danger
                          : ((root.checked || rowMouse.containsMouse) ? theme.accent : theme.textPrimary)
        font.family: theme.fontFamily
        font.pixelSize: theme.fontSecondary
        font.weight: theme.fontWeight
        elide: Text.ElideRight
    }

    Icon {
        id: checkMark
        visible: root.checked
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        name: "check"
        color: theme.accent
        size: 14
    }

    MouseArea {
        id: rowMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.triggered()
    }
}