import QtQuick
import QtQuick.Controls

Item {
    id: root
    property var options: []       // [{ id: "", name: "..." }]
    property string currentId: ""
    property string placeholder: ""
    property bool open: false
    property color fillColor: theme.cardBg
    property color edgeColor: theme.controlBorder
    property color textColor: theme.text
    property color mutedColor: theme.muted
    property real boxRadius: height / 2
    property int fontSize: 14
    implicitHeight: 40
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

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 16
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
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            name: "arrow-down"
            color: root.mutedColor
            size: 14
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
        y: box.height + 6
        width: box.width
        padding: 6
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: 12 }
        onClosed: root.open = false

        contentItem: ListView {
            clip: true
            implicitHeight: Math.min(300, contentHeight)
            model: root.options
            boundsBehavior: Flickable.StopAtBounds
            WheelFix {}
            delegate: Rectangle {
                width: pop.width - 12
                height: 36
                radius: 8
                color: optMouse.containsMouse || String(modelData.id) === String(root.currentId)
                           ? theme.hoverBg : "transparent"
                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.name
                    color: String(modelData.id) === String(root.currentId) ? theme.accent : theme.text
                    font.pixelSize: 14
                    font.family: theme.fontFamily
                    font.weight: String(modelData.id) === String(root.currentId) ? Font.DemiBold : Font.Normal
                    elide: Text.ElideRight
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
