import QtQuick

// Filled, rounded search field (34 px high, 8 px radius) with built-in clear.
Rectangle {
    id: root
    property alias text: input.text
    property alias input: input
    property string placeholder: ""
    property bool clearable: true
    signal accepted()
    signal textEdited()
    signal cleared()
    signal escapePressed()

    implicitHeight: theme.searchHeight
    color: theme.searchFill
    radius: theme.radiusLarge
    border.width: 1
    border.color: input.activeFocus ? theme.accent : theme.searchBorder
    clip: true

    Behavior on border.color { ColorAnimation { duration: theme.motionFast } }

    Icon {
        id: searchIcon
        x: 10
        anchors.verticalCenter: parent.verticalCenter
        name: "search"
        color: theme.textTertiary
        size: 15
    }

    TextInput {
        id: input
        anchors.left: searchIcon.right
        anchors.leftMargin: 7
        anchors.right: clearBtn.visible ? clearBtn.left : parent.right
        anchors.rightMargin: clearBtn.visible ? 2 : 10
        anchors.verticalCenter: parent.verticalCenter
        color: theme.textPrimary
        font.family: theme.fontFamily
        font.pixelSize: theme.fontSecondary
        selectionColor: theme.accent
        selectedTextColor: theme.accentText
        clip: true
        selectByMouse: true
        onTextChanged: root.textEdited()
        onAccepted: root.accepted()
        Keys.onEscapePressed: function(event) {
            if (input.text.length > 0) {
                input.text = ""
                root.cleared()
                event.accepted = true
            } else {
                root.escapePressed()
                event.accepted = false
            }
        }
    }

    Text {
        visible: input.text.length === 0 && input.preeditText.length === 0
        anchors.left: input.left
        anchors.verticalCenter: parent.verticalCenter
        text: root.placeholder
        color: theme.textTertiary
        font.family: theme.fontFamily
        font.pixelSize: theme.fontSecondary
    }

    IconButton {
        id: clearBtn
        visible: root.clearable && input.text.length > 0
        anchors.right: parent.right
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        icon: "close"
        iconColor: theme.textTertiary
        iconSize: 10
        size: 24
        tip: "清空"
        onClicked: {
            input.text = ""
            root.cleared()
            input.forceActiveFocus()
        }
    }
}