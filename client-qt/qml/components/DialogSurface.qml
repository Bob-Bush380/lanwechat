import QtQuick

// Shared dialog/popup surface: off-white card, firmer border and a soft
// two-layer shadow so floating panels separate cleanly from white content.
Item {
    id: root
    property real radius: 16
    property color fill: theme.cardBg
    property color edge: theme.dark ? "#4A4A50" : "#CFD2D9"
    property bool elevated: true

    Rectangle {
        visible: root.elevated
        anchors.fill: card
        anchors.leftMargin: -1
        anchors.rightMargin: -1
        anchors.topMargin: 1
        anchors.bottomMargin: -6
        radius: root.radius + 3
        color: theme.dark ? "#59000000" : "#14000000"
    }
    Rectangle {
        visible: root.elevated
        anchors.fill: card
        anchors.leftMargin: 0
        anchors.rightMargin: 0
        anchors.topMargin: 2
        anchors.bottomMargin: -3
        radius: root.radius + 1
        color: theme.dark ? "#73000000" : "#1A000000"
    }
    Rectangle {
        id: card
        anchors.fill: parent
        radius: root.radius
        color: root.fill
        border.width: 1
        border.color: root.edge
    }
}
