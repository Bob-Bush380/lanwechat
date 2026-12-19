import QtQuick

// Shared avatar: sticker-like rounded square (~22% radius, no outline).
Rectangle {
    id: root
    property string source: ""
    property int size: 40
    property real radius: Math.min(24, Math.max(5, Math.round(size * 0.22)))
    // The avatar image already carries transparent rounded corners; keeping the
    // container transparent lets the row/list tone show through instead of a
    // pale square behind the corners on selected rows.
    color: "transparent"

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size
    clip: true

    Image {
        anchors.fill: parent
        source: root.source
        sourceSize.width: root.size * 2
        sourceSize.height: root.size * 2
        fillMode: Image.PreserveAspectCrop
        smooth: true
        cache: true
        asynchronous: false
    }
}