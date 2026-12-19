import QtQuick

// Shared file message card: rounded tonal card (8 px), no outline, 4 px progress.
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

    height: 72
    radius: theme.radiusLarge
    color: cardMouse.containsMouse ? theme.surfaceHover : theme.surface
    border.width: 1
    border.color: cardMouse.containsMouse ? theme.controlBorder : theme.border

    Behavior on color { ColorAnimation { duration: theme.motionFast } }
    Behavior on border.color { ColorAnimation { duration: theme.motionFast } }

    MouseArea {
        id: cardMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton
        onClicked: root.openClicked()
    }

    Rectangle {
        id: badge
        x: 10
        y: 16
        width: 34
        height: 38
        radius: theme.radiusMedium
        color: theme.accentSoft

        Text {
            anchors.centerIn: parent
            text: root.fileExt
            color: theme.accent
            font.family: theme.fontFamily
            font.pixelSize: root.fileExt.length >= 4 ? 9 : 11
            font.weight: Font.Medium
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
            color: theme.textPrimary
            font.family: theme.fontFamily
            font.pixelSize: theme.fontSecondary
            font.weight: Font.Medium
            elide: Text.ElideMiddle
        }
        Text {
            width: parent.width
            text: root.stateText
            color: (root.failed || root.unavailable) ? theme.danger : theme.textTertiary
            font.family: theme.fontFamily
            font.pixelSize: theme.fontCaption
            elide: Text.ElideRight
        }
    }

    AppButton {
        id: actionBtn
        visible: root.actionText.length > 0 && root.actionKind !== "none"
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        height: 26
        padH: 10
        fontSize: theme.fontCaption
        kind: "ghost"
        text: root.actionText
        onClicked: root.actionClicked()
    }

    Rectangle {
        visible: root.showProgress
        anchors.left: badge.right
        anchors.leftMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
        height: theme.progressHeight
        radius: height / 2
        color: theme.border

        Rectangle {
            width: parent.width * Math.max(0, Math.min(1, root.progress))
            height: parent.height
            radius: height / 2
            color: root.failed ? theme.danger : theme.accent
        }
    }
}