import QtQuick

Rectangle {
    id: root
    property string fileName: ""
    property string fileExt: ""
    property string stateText: ""
    property real progress: 0
    property bool showProgress: false
    property string actionText: ""
    property string actionKind: "none"
    property bool failed: false
    property bool unavailable: false
    signal openClicked()
    signal actionClicked()

    height: 74
    radius: 11
    color: theme.cardBg
    border.width: 1
    border.color: theme.border

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        onClicked: root.openClicked()
    }

    Rectangle {
        id: badge
        x: 12
        y: 12
        width: 34
        height: 42
        radius: 7
        color: theme.accentSoft

        Text {
            anchors.centerIn: parent
            text: root.fileExt
            color: theme.accent
            font.family: theme.fontFamily
            font.pixelSize: root.fileExt.length >= 4 ? 9 : 11
            font.weight: Font.DemiBold
        }
    }

    Column {
        anchors.left: badge.right
        anchors.leftMargin: 10
        anchors.right: actionBtn.left
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        spacing: 3

        Text {
            width: parent.width
            text: root.fileName
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: 13
            font.weight: Font.DemiBold
            elide: Text.ElideMiddle
        }
        Text {
            width: parent.width
            text: root.stateText
            color: (root.failed || root.unavailable) ? theme.danger : theme.muted
            font.family: theme.fontFamily
            font.pixelSize: 11
            elide: Text.ElideRight
        }
    }

    AppButton {
        id: actionBtn
        visible: root.actionText.length > 0 && root.actionKind !== "none"
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        height: 28
        padH: 10
        fontSize: 12
        kind: "ghost"
        text: root.actionText
        onClicked: root.actionClicked()
    }

    Rectangle {
        visible: root.showProgress
        anchors.left: badge.right
        anchors.leftMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
        height: 4
        radius: 2
        color: theme.border

        Rectangle {
            width: parent.width * Math.max(0, Math.min(1, root.progress))
            height: parent.height
            radius: 2
            color: root.failed ? theme.danger : theme.accent
        }
    }

}
