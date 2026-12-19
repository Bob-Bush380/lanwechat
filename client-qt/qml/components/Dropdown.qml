import QtQuick
import QtQuick.Controls

// Shared dropdown: filled 8 px field, floating menu with 6 px row radius.
Item {
    id: root
    property var options: []       // [{ id: "", name: "..." }]
    property string currentId: ""
    property string placeholder: ""
    property bool open: false
    property color fillColor: theme.surfaceAlt
    property color edgeColor: theme.controlBorder
    property color textColor: theme.textPrimary
    property color mutedColor: theme.textTertiary
    property real boxRadius: theme.radiusLarge
    property int fontSize: theme.fontSecondary
    implicitHeight: theme.buttonHeight
    signal selected(string id)

    function currentName() {
        for (var i = 0; i < options.length; ++i) {
            if (String(options[i].id) === String(currentId)) return options[i].name
        }
        return placeholder
    }

    Rectangle {
        id: box
        anchors.fill: parent
        radius: root.boxRadius
        color: root.fillColor
        border.width: 1
        border.color: root.open ? theme.accent : root.edgeColor

        Behavior on border.color { ColorAnimation { duration: theme.motionFast } }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.right: arrow.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            text: root.currentName()
            color: root.currentName() === root.placeholder ? root.mutedColor : root.textColor
            font.pixelSize: root.fontSize
            font.family: theme.fontFamily
            elide: Text.ElideRight
        }
        Icon {
            id: arrow
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            name: "arrow-down"
            color: theme.textTertiary
            size: 13
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.open = !root.open
    }
    onOpenChanged: {
        if (open) pop.open()
        else pop.close()
    }

    Popup {
        id: pop
        y: box.height + 4
        width: box.width
        focus: true
        padding: 4
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: theme.radiusLarge }
        onClosed: root.open = false

        contentItem: ListView {
            clip: true
            implicitHeight: Math.min(300, contentHeight)
            model: root.options
            boundsBehavior: Flickable.StopAtBounds
            WheelFix {}
            delegate: Rectangle {
                width: pop.width - 8
                height: 34
                radius: theme.radiusMedium
                color: String(modelData.id) === String(root.currentId) ? theme.accentSoft
                       : (optMouse.containsMouse ? theme.surfaceHover : "transparent")
                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.right: optCheck.visible ? optCheck.left : parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.name
                    color: String(modelData.id) === String(root.currentId) ? theme.accent : theme.textPrimary
                    font.pixelSize: root.fontSize
                    font.family: theme.fontFamily
                    font.weight: theme.fontWeight
                    elide: Text.ElideRight
                }
                Icon {
                    id: optCheck
                    visible: String(modelData.id) === String(root.currentId)
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    name: "check"
                    color: theme.accent
                    size: 13
                }
                MouseArea {
                    id: optMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        root.open = false
                        root.selected(modelData.id)
                    }
                }
            }
        }
    }
}