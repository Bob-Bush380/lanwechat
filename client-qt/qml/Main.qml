import QtQuick
import QtQuick.Window
import QtQuick.Controls
import "components"

Window {
    id: appWindow
    visible: true
    flags: Qt.Window | Qt.FramelessWindowHint
    color: theme.roundedWindow ? "transparent" : theme.windowBg
    title: "邻犀"
    width: 420
    height: 196
    property bool mainSized: false

    function applyScreen() {
        if (bridge.screen !== "main" &&
            (visibility === Window.Maximized || visibility === Window.FullScreen)) {
            showNormal()
        }
        maximumWidth = 16777215
        maximumHeight = 16777215
        minimumWidth = 0
        minimumHeight = 0
        if (bridge.screen === "splash") {
            width = 420
            height = 196
            minimumWidth = 420
            maximumWidth = 420
            minimumHeight = 196
            maximumHeight = 196
        } else if (bridge.screen === "login") {
            width = 960
            height = 668
            minimumWidth = 960
            maximumWidth = 960
            minimumHeight = 668
            maximumHeight = 668
        } else {
            minimumWidth = 980
            minimumHeight = 700
            if (!mainSized) {
                width = 1180
                height = 780
                mainSized = true
            }
        }
        x = Math.max(0, Math.round((Screen.width - width) / 2))
        y = Math.max(0, Math.round((Screen.height - height) / 2))
    }

    onClosing: function(close) {
        if (bridge.quitting) {
            close.accepted = true
            return
        }
        if (bridge.closeToTray && bridge.trayAvailable) {
            close.accepted = false
            appWindow.hide()
            return
        }
        close.accepted = false
        bridge.quitApp()
    }

    Component.onCompleted: {
        bridge.attachWindow(appWindow)
        applyScreen()
    }

    Connections {
        target: bridge
        function onScreenChanged() { appWindow.applyScreen() }
        function onActivateWindowRequested() {
            if (appWindow.visibility === Window.Minimized) appWindow.showNormal()
            else appWindow.show()
            appWindow.raise()
            appWindow.requestActivate()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: theme.windowBg
        radius: (appWindow.visibility === Window.Maximized || appWindow.visibility === Window.FullScreen)
                ? 0 : theme.windowRadius
    }

    // Crisp outer border frame above pages (z: 9999) so light windows stand out against white apps
    Rectangle {
        anchors.fill: parent
        z: 9999
        color: "transparent"
        radius: (appWindow.visibility === Window.Maximized || appWindow.visibility === Window.FullScreen)
                ? 0 : theme.windowRadius
        border.width: (appWindow.visibility === Window.Maximized || appWindow.visibility === Window.FullScreen) ? 0 : 1
        border.color: theme.windowBorder
    }

    Loader {
        id: pageLoader
        anchors.fill: parent
        sourceComponent: bridge.screen === "login" ? loginComponent
                         : (bridge.screen === "main" ? mainComponent : splashComponent)
    }

    Component {
        id: splashComponent
        Item {
            anchors.fill: parent

            Column {
                x: 34
                y: 28
                spacing: 6

                Rectangle {
                    width: 52; height: 52; radius: 14
                    color: theme.accent
                    Icon { anchors.centerIn: parent; name: "chat"; color: "#FFFFFF"; size: 28 }
                }
                Item { width: 1; height: 2 }
                Text {
                    text: "邻犀"
                    color: theme.text
                    font.family: theme.fontFamily
                    font.pixelSize: 28
                    font.weight: Font.DemiBold
                    font.letterSpacing: -0.4
                }
                Text {
                    text: "局域网即时通讯 · 端到端加密"
                    color: theme.muted
                    font.family: theme.fontFamily
                    font.pixelSize: 13
                }
                Item { width: 1; height: 6 }
                Text {
                    text: bridge.splashStatus + ".".repeat(splashDots.dots)
                    color: theme.accent
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                }
            }
            Timer {
                id: splashDots
                property int dots: 0
                interval: 400
                running: true
                repeat: true
                onTriggered: dots = (dots + 1) % 4
            }
        }
    }

    Component {
        id: loginComponent
        LoginPage {}
    }

    Component {
        id: mainComponent
        MainShell {}
    }

    // frameless resize edges
    Item {
        anchors.fill: parent
        z: 900
        visible: appWindow.visibility !== Window.Maximized && appWindow.visibility !== Window.FullScreen
        Rectangle { width: 5; height: parent.height; anchors.left: parent.left; color: "transparent"
            MouseArea { anchors.fill: parent; cursorShape: Qt.SizeHorCursor; onPressed: appWindow.startSystemResize(Qt.LeftEdge) } }
        Rectangle { width: 5; height: parent.height; anchors.right: parent.right; color: "transparent"
            MouseArea { anchors.fill: parent; cursorShape: Qt.SizeHorCursor; onPressed: appWindow.startSystemResize(Qt.RightEdge) } }
        Rectangle { height: 5; width: parent.width; anchors.top: parent.top; color: "transparent"
            MouseArea { anchors.fill: parent; cursorShape: Qt.SizeVerCursor; onPressed: appWindow.startSystemResize(Qt.TopEdge) } }
        Rectangle { height: 5; width: parent.width; anchors.bottom: parent.bottom; color: "transparent"
            MouseArea { anchors.fill: parent; cursorShape: Qt.SizeVerCursor; onPressed: appWindow.startSystemResize(Qt.BottomEdge) } }
        Rectangle { width: 10; height: 10; anchors.left: parent.left; anchors.top: parent.top; color: "transparent"
            MouseArea { anchors.fill: parent; cursorShape: Qt.SizeFDiagCursor; onPressed: appWindow.startSystemResize(Qt.LeftEdge | Qt.TopEdge) } }
        Rectangle { width: 10; height: 10; anchors.right: parent.right; anchors.top: parent.top; color: "transparent"
            MouseArea { anchors.fill: parent; cursorShape: Qt.SizeBDiagCursor; onPressed: appWindow.startSystemResize(Qt.RightEdge | Qt.TopEdge) } }
        Rectangle { width: 10; height: 10; anchors.left: parent.left; anchors.bottom: parent.bottom; color: "transparent"
            MouseArea { anchors.fill: parent; cursorShape: Qt.SizeBDiagCursor; onPressed: appWindow.startSystemResize(Qt.LeftEdge | Qt.BottomEdge) } }
        Rectangle { width: 10; height: 10; anchors.right: parent.right; anchors.bottom: parent.bottom; color: "transparent"
            MouseArea { anchors.fill: parent; cursorShape: Qt.SizeFDiagCursor; onPressed: appWindow.startSystemResize(Qt.RightEdge | Qt.BottomEdge) } }
    }

    // global toast
    Rectangle {
        id: toastBox
        z: 2000
        visible: opacity > 0.01
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 56
        width: Math.min(parent.width - 48, toastText.implicitWidth + 36)
        height: 40
        radius: 12
        opacity: 0
        color: toastLevel === 1 ? "#F2D70015" : "#F21D1D1F"
        border.width: 1
        border.color: "#26FFFFFF"

        Text {
            id: toastText
            anchors.centerIn: parent
            width: parent.width - 24
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            color: "#FFFFFF"
            font.family: theme.fontFamily
            font.pixelSize: 13
        }
        Timer {
            id: toastTimer
            interval: 2400
            onTriggered: toastBox.opacity = 0
        }
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }
    property int toastLevel: 0
    Connections {
        target: bridge
        function onToast(text, level) {
            toastText.text = text
            appWindow.toastLevel = level
            toastBox.opacity = 1
            toastTimer.restart()
        }
    }
}
