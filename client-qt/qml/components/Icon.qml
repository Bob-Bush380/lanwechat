import QtQuick

Item {
    id: root
    property string name: ""
    property string color: theme.textPrimary
    property int size: 20
    implicitWidth: size
    implicitHeight: size

    Image {
        anchors.centerIn: parent
        width: root.size
        height: root.size
        sourceSize.width: root.size
        sourceSize.height: root.size
        fillMode: Image.PreserveAspectFit
        smooth: true
        asynchronous: false
        source: root.name.length > 0 ? bridge.iconUrl(root.name, root.color) : ""
    }
}
