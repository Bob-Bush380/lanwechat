import QtQuick

// Shared dialog/popup surface: floating rounded card (10 px), quiet shadow,
// borderless in dark mode and hairline in light mode.
Item {
    id: root
    property real radius: theme.radiusXLarge
    property color fill: theme.surface
    property color edge: theme.dark ? theme.border : theme.controlBorder
    property bool elevated: true

    Rectangle {
        visible: root.elevated
        anchors.fill: card
        anchors.topMargin: 4
        anchors.bottomMargin: -4
        radius: root.radius
        color: theme.shadowColor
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