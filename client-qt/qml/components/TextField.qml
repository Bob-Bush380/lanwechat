import QtQuick

Rectangle {
    id: root
    property alias text: input.text
    property alias input: input
    property string placeholder: ""
    property bool password: false
    property bool readOnly: false
    property bool roundPill: true
    property int fontSize: 14
    property color fillColor: theme.cardBg
    property color borderColor: theme.controlBorder
    signal accepted()
    signal editingFinished()

    implicitHeight: 42
    radius: roundPill ? height / 2 : 12
    color: readOnly ? "transparent" : fillColor
    border.width: readOnly ? 0 : 1
    border.color: input.activeFocus ? theme.accent : borderColor
    clip: true

    Text {
        anchors.left: parent.left
        anchors.leftMargin: root.roundPill ? 16 : 12
        anchors.right: parent.right
        anchors.rightMargin: root.roundPill ? 16 : 12
        anchors.verticalCenter: parent.verticalCenter
        visible: input.text.length === 0 && input.preeditText.length === 0
        text: root.placeholder
        color: theme.muted
        font.pixelSize: root.fontSize
        font.family: theme.fontFamily
        elide: Text.ElideRight
    }

    TextInput {
        id: input
        anchors.left: parent.left
        anchors.leftMargin: root.roundPill ? 16 : 12
        anchors.right: parent.right
        anchors.rightMargin: root.roundPill ? 16 : 12
        anchors.verticalCenter: parent.verticalCenter
        color: theme.text
        font.pixelSize: root.fontSize
        font.family: theme.fontFamily
        selectionColor: theme.accent
        selectedTextColor: "#FFFFFF"
        echoMode: root.password ? TextInput.Password : TextInput.Normal
        readOnly: root.readOnly
        clip: true
        selectByMouse: true
        onAccepted: root.accepted()
        onEditingFinished: root.editingFinished()
    }
}
