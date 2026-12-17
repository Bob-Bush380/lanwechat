import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Window
import "components"

Item {
    id: root
    anchors.fill: parent
    property bool registerMode: !bridge.accountExists
    property alias idText: idField.text
    property alias passwordText: passwordField.text
    property alias confirmText: confirmField.text
    property alias nickText: nickField.text
    property string restorePassphrase: ""

    function submit() {
        if (registerMode)
            bridge.submitRegister(idField.text, nickField.text, passwordField.text, confirmField.text)
        else
            bridge.submitLogin(idField.text, passwordField.text)
    }

    function syncMode() {
        if (bridge.accountExists) registerMode = false
        else registerMode = true
    }

    Rectangle {
        anchors.fill: parent
        color: theme.windowBg
    }

    // Drag anywhere on the login window background outside interactive inputs/buttons
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        onPressed: { if (Window.window) Window.window.startSystemMove() }
    }

    // ---- Left brand panel (WeChat-style half-screen accent panel) ----
    Rectangle {
        id: brand
        width: root.width / 2
        height: parent.height
        color: theme.accent
        clip: true

        Rectangle {
            width: parent.width * 0.9
            height: width
            radius: width / 2
            x: parent.width - width * 0.58
            y: -height * 0.34
            color: "#12FFFFFF"
        }
        Rectangle {
            width: parent.width * 0.64
            height: width
            radius: width / 2
            x: -width * 0.36
            y: parent.height - height * 0.62
            color: "#0EFFFFFF"
        }

        Item {
            anchors.fill: parent
            anchors.leftMargin: 56
            anchors.rightMargin: 52

            Rectangle {
                x: 0
                y: 62
                width: 54
                height: 54
                radius: 15
                color: "#FFFFFF"
                Icon { anchors.centerIn: parent; name: "chat"; color: theme.accent; size: 30 }
            }
            Text {
                x: 0; y: 140
                text: "LAN WECHAT"
                color: "#C7FFFFFF"
                font.family: theme.fontFamily
                font.pixelSize: 11
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
            }
            Text {
                x: 0; y: 164
                text: "邻犀"
                color: "#FFFFFF"
                font.family: theme.fontFamily
                font.pixelSize: 44
                font.weight: Font.DemiBold
                font.letterSpacing: -0.9
            }
            Text {
                x: 0; y: 236
                width: brand.width - 108
                text: "局域网里的私密对话。"
                color: "#F5FFFFFF"
                font.family: theme.fontFamily
                font.pixelSize: 23
                wrapMode: Text.WordWrap
            }
            Text {
                x: 0; y: 302
                width: brand.width - 116
                text: "消息与文件端到端加密，只在本机与可信设备之间流动。同一局域网内自动发现中继服务器，不依赖公网账号。"
                color: "#D1FFFFFF"
                font.family: theme.fontFamily
                font.pixelSize: 14
                lineHeight: 1.35
                wrapMode: Text.WordWrap
            }

            Column {
                x: 0
                y: 400
                width: brand.width - 108
                spacing: 14
                Repeater {
                    model: [
                        ["端到端加密", "X3DH · Double Ratchet · Sender Keys"],
                        ["局域网直连", "自动发现中继，离线密文补发"],
                        ["本地数据存储", "按账号隔离，敏感字段加密落盘"]
                    ]
                    delegate: Item {
                        width: parent.width
                        height: 62
                        Text {
                            x: 0; y: 2
                            text: modelData[0]
                            color: "#FFFFFF"
                            font.family: theme.fontFamily
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        Text {
                            x: 0; y: 24
                            text: modelData[1]
                            color: "#BFFFFFFF"
                            font.family: theme.fontFamily
                            font.pixelSize: 12
                        }
                        Rectangle {
                            x: 0; y: 50
                            width: parent.width - 8
                            height: 1
                            color: "#30FFFFFF"
                        }
                    }
                }
            }

            Text {
                x: 0
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 38
                text: "LAN WECHAT 0.1.0 · 本地优先"
                color: "#A6FFFFFF"
                font.family: theme.fontFamily
                font.pixelSize: 11
            }
        }
    }

    // explicit hairline split between brand and form panels
    Rectangle {
        x: root.width / 2
        width: 1
        height: parent.height
        color: theme.border
    }

    // ---- Right form panel ----
    Rectangle {
        id: formPanel
        x: root.width / 2 + 1
        width: parent.width - root.width / 2 - 1
        height: parent.height
        color: theme.sidebarBg

        Row {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.topMargin: 8
            anchors.rightMargin: 10
            spacing: 2

            IconButton {
                icon: theme.dark ? "sun" : "moon"
                iconColor: theme.dark ? "#2997FF" : theme.accent
                iconSize: 18
                size: 36
                bordered: true
                hoverColor: theme.hoverBg
                onClicked: theme.toggle()
            }
            IconButton {
                icon: "minus"
                iconColor: theme.subText
                iconSize: 16
                size: 36
                hoverColor: theme.hoverBg
                onClicked: bridge.minimizeWindow()
            }
            IconButton {
                icon: "close"
                iconColor: theme.subText
                iconSize: 16
                size: 36
                hoverColor: theme.danger
                onClicked: { if (Window.window) Window.window.close() }
            }
        }

        Column {
            x: 64
            width: parent.width - 128
            y: 48
            spacing: 0

            Text {
                text: root.registerMode ? "创建账号" : "登录"
                color: theme.text
                font.family: theme.fontFamily
                font.pixelSize: 34
                font.weight: Font.DemiBold
                font.letterSpacing: -0.4
            }
            Item { width: 1; height: 8 }
            Text {
                text: root.registerMode ? "账号资料将保存在本机" : "使用本机账号登录，服务器自动发现"
                color: theme.subText
                font.family: theme.fontFamily
                font.pixelSize: 14
            }
            Item { width: 1; height: 20 }

            Row {
                width: parent.width
                spacing: 6
                Text {
                    width: parent.width - 34
                    anchors.verticalCenter: parent.verticalCenter
                    text: bridge.discovering ? "正在搜索局域网服务器…" : bridge.discoveryStatus
                    color: theme.muted
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    wrapMode: Text.NoWrap
                }
                IconButton {
                    icon: "settings"
                    size: 26
                    iconSize: 14
                    iconColor: theme.accent
                    onClicked: {
                        serverAddrField.text = bridge.serverAddr
                        bridge.clearLoginError()
                        serverDialog.open()
                    }
                }
            }
            Item { width: 1; height: 4 }

            Text { text: "账号"; color: theme.subText; font.pixelSize: 12; font.weight: Font.DemiBold; font.family: theme.fontFamily }
            Item { width: 1; height: 6 }
            TextField {
                id: idField
                width: parent.width
                height: 44
                placeholder: "用户 ID，2-32 位字母/数字/._-"
                onAccepted: root.submit()
            }
            Item { width: 1; height: 12 }

            Text {
                text: root.registerMode ? "设置密码" : "密码"
                color: theme.subText
                font.pixelSize: 12
                font.weight: Font.DemiBold
                font.family: theme.fontFamily
            }
            Item { width: 1; height: 6 }
            TextField {
                id: passwordField
                width: parent.width
                height: 44
                password: true
                placeholder: root.registerMode ? "至少 6 位" : (bridge.passwordSet ? "输入本机登录密码" : "首次登录将设置本机密码")
                onAccepted: root.submit()
            }
            Item { width: 1; height: 12 }

            Text { visible: root.registerMode; text: "确认密码"; color: theme.subText; font.pixelSize: 12; font.weight: Font.DemiBold; font.family: theme.fontFamily }
            Item { visible: root.registerMode; width: 1; height: 6 }
            TextField {
                id: confirmField
                visible: root.registerMode
                width: parent.width
                height: visible ? 44 : 0
                password: true
                placeholder: "再次输入密码"
                onAccepted: root.submit()
            }
            Item { visible: root.registerMode; width: 1; height: 12 }

            Text { visible: root.registerMode; text: "昵称"; color: theme.subText; font.pixelSize: 12; font.weight: Font.DemiBold; font.family: theme.fontFamily }
            Item { visible: root.registerMode; width: 1; height: 6 }
            TextField {
                id: nickField
                visible: root.registerMode
                width: parent.width
                height: visible ? 44 : 0
                placeholder: "显示给联系人的昵称"
                onAccepted: root.submit()
            }
            Item { width: 1; height: 16 }

            Text {
                width: parent.width
                text: bridge.loginError
                visible: text.length > 0
                color: theme.danger
                font.family: theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
            Item { width: 1; height: visible ? 10 : 0 }

            AppButton {
                width: parent.width
                height: 46
                kind: "primary"
                text: root.registerMode ? "创建并登录" : "登录"
                loading: bridge.loginBusy
                enabled: !bridge.loginBusy
                onClicked: root.submit()
            }
            Item { width: 1; height: 12 }
            AppButton {
                anchors.horizontalCenter: parent.horizontalCenter
                kind: "link"
                text: root.registerMode ? "已有账号？返回登录" : "没有账号？创建一个"
                enabled: !bridge.loginBusy
                onClicked: {
                    root.registerMode = !root.registerMode
                    bridge.clearLoginError()
                }
            }
            Item { width: 1; height: 8 }
            AppButton {
                anchors.horizontalCenter: parent.horizontalCenter
                kind: "link"
                text: "从备份恢复迁移数据"
                enabled: !bridge.loginBusy
                onClicked: {
                    restoreUserId.text = bridge.myId.length ? bridge.myId : idField.text
                    restorePass.text = ""
                    restorePassphrase = ""
                    restoreError.text = ""
                    restoreDialog.open()
                }
            }
            Item { width: 1; height: 12 }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: "消息记录仅保存在本地设备"
                color: theme.muted
                font.family: theme.fontFamily
                font.pixelSize: 12
            }
        }
    }

    Component.onCompleted: {
        idField.text = bridge.myId
        nickField.text = bridge.myNick || ""
        syncMode()
    }

    Connections {
        target: bridge
        function onLoginShown() {
            idField.text = bridge.myId
            nickField.text = bridge.myNick || ""
            passwordField.text = ""
            confirmField.text = ""
            registerMode = !bridge.accountExists
        }
        function onServerDialogRequested() {
            serverAddrField.text = bridge.serverAddr
            serverDialog.open()
        }
    }

    // ---- Server dialog ----
    Popup {
        id: serverDialog
        width: Math.min(460, root.width - 48)
        height: Math.max(330, serverCol.implicitHeight + 52)
        x: (root.width - width) / 2
        y: (root.height - height) / 2
        modal: true
        closePolicy: Popup.NoAutoClose
        padding: 26

        Overlay.modal: Rectangle { color: "#66000000" }
        background: DialogSurface { radius: 18 }

        contentItem: Item {
            width: serverDialog.availableWidth
            implicitWidth: serverDialog.availableWidth
            implicitHeight: serverCol.implicitHeight
            Column {
                id: serverCol
                width: parent.width
                spacing: 10

                Text {
                    text: "查找服务器"
                    color: theme.text
                    font.family: theme.fontFamily
                    font.pixelSize: 21
                    font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width
                    text: "请确认服务器已启动并与本机在同一局域网。仅支持 IPv4 地址（例如 192.168.1.10:8443）。"
                    color: theme.muted
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                Text {
                    width: parent.width
                    text: bridge.discovering ? "正在搜索局域网服务器…" : bridge.discoveryStatus
                    color: theme.subText
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }
                TextField {
                    id: serverAddrField
                    width: parent.width
                    height: 42
                    placeholder: "例如 192.168.1.10:8443"
                    onAccepted: {
                        bridge.setServerManual(serverAddrField.text)
                        if (bridge.loginError.length === 0) serverDialog.close()
                    }
                }
                Text {
                    width: parent.width
                    text: bridge.loginError
                    color: theme.danger
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                    visible: text.length > 0
                    wrapMode: Text.WordWrap
                }
                Item {
                    width: parent.width
                    height: 38
                    AppButton {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        height: 36; padH: 14; fontSize: 13
                        kind: "ghost"
                        text: "重新搜索"
                        onClicked: {
                            bridge.clearLoginError()
                            bridge.discoverServers()
                        }
                    }
                    Row {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8
                        AppButton {
                            height: 36; padH: 14; fontSize: 13
                            kind: "ghost"
                            text: "取消"
                            onClicked: serverDialog.close()
                        }
                        AppButton {
                            height: 36; padH: 16; fontSize: 13
                            kind: "primary"
                            text: "使用此地址"
                            onClicked: {
                                bridge.setServerManual(serverAddrField.text)
                                if (bridge.loginError.length === 0) serverDialog.close()
                            }
                        }
                    }
                }
            }
        }
    }

    // ---- Restore from encrypted migration backup (new device) ----
    Popup {
        id: restoreDialog
        width: Math.min(480, root.width - 48)
        height: 390
        x: (root.width - width) / 2
        y: (root.height - height) / 2
        modal: true
        closePolicy: Popup.CloseOnEscape
        padding: 26
        Overlay.modal: Rectangle { color: "#66000000" }
        background: DialogSurface { radius: 18 }

        contentItem: Column {
            spacing: 10
            Text {
                text: "从备份恢复迁移数据"
                color: theme.text
                font.family: theme.fontFamily
                font.pixelSize: 21
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                text: "从服务器下载或选择本地完整迁移备份，输入独立的备份密码解密并恢复密钥材料与本地聊天数据。备份密码遗忘后无法恢复，服务器也无法找回。"
                color: theme.muted
                font.family: theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
            Text { text: "账号 ID（从服务器恢复时必填）"; color: theme.subText; font.family: theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold }
            TextField {
                id: restoreUserId
                width: parent.width
                height: 42
                placeholder: "例如 alice"
            }
            Text { text: "备份密码（与登录密码相互独立）"; color: theme.subText; font.family: theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold }
            TextField {
                id: restorePass
                width: parent.width
                height: 42
                password: true
                placeholder: "至少 8 位"
                onTextChanged: root.restorePassphrase = text
                onAccepted: restoreServerBtn.clicked()
            }
            Text {
                id: restoreError
                width: parent.width
                color: theme.danger
                font.family: theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton {
                    height: 36; padH: 14; fontSize: 13; kind: "ghost"; text: "取消"
                    onClicked: restoreDialog.close()
                }
                AppButton {
                    height: 36; padH: 14; fontSize: 13; kind: "ghost"; text: "选择本地备份文件…"
                    onClicked: {
                        if (restorePassphrase.length < 8) {
                            restoreError.text = "备份密码至少 8 位"
                            return
                        }
                        restoreFileDialog.open()
                    }
                }
                AppButton {
                    id: restoreServerBtn
                    height: 36; padH: 16; fontSize: 13; kind: "primary"; text: "从服务器恢复"
                    onClicked: {
                        if (restoreUserId.text.trim().length === 0) {
                            restoreError.text = "请输入要恢复的账号 ID"
                            return
                        }
                        if (restorePassphrase.length < 8) {
                            restoreError.text = "备份密码至少 8 位"
                            return
                        }
                        restoreDialog.close()
                        bridge.restoreMigrationBackupFromServer(restoreUserId.text.trim(), restorePassphrase)
                    }
                }
            }
        }
    }

    FileDialog {
        id: restoreFileDialog
        title: "选择完整迁移备份文件"
        fileMode: FileDialog.OpenFile
        nameFilters: ["邻犀备份 (*.lanwx)"]
        onAccepted: {
            if (root.restorePassphrase.length < 8) {
                restoreDialog.open()
                restoreError.text = "备份密码至少 8 位"
                return
            }
            restoreDialog.close()
            bridge.importBackup(selectedFile, root.restorePassphrase)
        }
    }
}
