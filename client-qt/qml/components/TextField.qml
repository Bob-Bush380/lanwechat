import QtQuick

// Shared form field: filled rounded rect (8 px), accent focus ring, no idle outline.
Rectangle {
    id: root
    property alias text: input.text
    property alias input: input
    property string placeholder: ""
    property bool password: false
    property bool readOnly: false
    property bool roundPill: false
    property int fontSize: theme.fontBody
    property color fillColor: theme.inputSurface
    signal accepted()
    signal editingFinished()

    implicitHeight: 38
    radius: theme.radiusLarge
    color: readOnly ? "transparent" : fillColor
    border.width: readOnly ? 0 : 1
    border.color: input.activeFocus ? theme.accent : theme.controlBorder
    clip: true

    Behavior on border.color { ColorAnimation { duration: theme.motionFast } }

    Text {
        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        visible: input.text.length === 0 && input.preeditText.length === 0
        text: root.placeholder
        color: theme.textTertiary
        font.pixelSize: root.fontSize
        font.family: theme.fontFamily
        elide: Text.ElideRight
    }

    TextInput {
        id: input
        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        color: theme.textPrimary
        font.pixelSize: root.fontSize
        font.family: theme.fontFamily
        selectionColor: theme.accent
        selectedTextColor: theme.accentText
        echoMode: root.password ? TextInput.Password : TextInput.Normal
        readOnly: root.readOnly
        clip: true
        selectByMouse: true
        onAccepted: root.accepted()
        onEditingFinished: root.editingFinished()
    }
}