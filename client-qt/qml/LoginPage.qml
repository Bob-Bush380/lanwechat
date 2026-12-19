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
        color: theme.canvas
    }

    // Drag anywhere on the login window background outside interactive inputs/buttons
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        onPressed: { if (Window.window) Window.window.startSystemMove() }
    }

    // ---- Left brand panel: accent-tinted surface (never plain white/black) ----
    Rectangle {
        id: brand
        width: Math.min(460, Math.max(340, Math.round(root.width * 0.43)))
        height: parent.height
        color: theme.brandPanel
        clip: true

        // Restrained decorative rings in the brand hue.
        Rectangle {
            width: 300; height: 300; radius: 150
            x: parent.width - 150
            y: parent.height - 190
            color: "transparent"
            border.width: 42
            border.color: theme.accent
            opacity: theme.dark ? 0.10 : 0.07
        }
        Rectangle {
            width: 132; height: 132; radius: 66
            x: -46
            y: -44
            color: "transparent"
            border.width: 22
            border.color: theme.accent
            opacity: theme.dark ? 0.10 : 0.07
        }

        Column {
            x: 48
            y: 44
            width: parent.width - 96
            spacing: 0

            Row {
                spacing: 12
                Rectangle {
                    width: 42
                    height: 42
                    radius: theme.radiusXLarge
                    color: theme.accent
                    Icon { anchors.centerIn: parent; name: "chat"; color: theme.accentText; size: 23 }
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 1
                    Text {
                        text: "邻犀"
                        color: theme.brandOn
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontPageTitle + 4
                        font.weight: Font.Medium
                    }
                    Text {
                        text: "LAN WECHAT"
                        color: theme.brandMuted
                        font.family: theme.fontFamily
                        font.pixelSize: Math.max(10, theme.fontCaption - 1)
                        font.weight: theme.fontWeight
                        font.letterSpacing: 1.5
                    }
                }
            }

            Item { width: 1; height: 42 }

            Text {
                width: parent.width
                text: "局域网里的\n私密对话。"
                color: theme.brandOn
                font.family: theme.fontFamily
                font.pixelSize: theme.fontPageTitle + 8
                font.weight: Font.Medium
                lineHeight: 1.18
                wrapMode: Text.WordWrap
            }
            Item { width: 1; height: 12 }
            Text {
                width: parent.width
                text: "消息与文件端到端加密，只在本机与可信设备之间流动。同一局域网内自动发现中继服务器，不依赖公网账号。"
                color: theme.brandMuted
                font.family: theme.fontFamily
                font.pixelSize: theme.fontSecondary
                lineHeight: 1.55
                wrapMode: Text.WordWrap
            }

            Item { width: 1; height: 30 }

            Column {
                width: parent.width
                spacing: 16
                Repeater {
                    model: [
                        ["端到端加密", "X3DH · Double Ratchet · Sender Keys"],
                        ["局域网直连", "自动发现中继，离线密文补发"],
                        ["本地数据存储", "按账号隔离，敏感字段加密落盘"]
                    ]
                    delegate: Row {
                        width: parent.width
                        spacing: 12
                        Rectangle {
                            y: 1
                            width: 24
                            height: 24
                            radius: 12
                            color: theme.accent
                            Icon { anchors.centerIn: parent; name: "check"; color: theme.accentText; size: 13 }
                        }
                        Column {
                            width: parent.width - 24 - 12
                            spacing: 2
                            Text {
                                text: modelData[0]
                                color: theme.brandOn
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontBody
                                font.weight: Font.Medium
                            }
                            Text {
                                width: parent.width
                                text: modelData[1]
                                color: theme.brandMuted
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontCaption
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
        }

        Text {
            x: 48
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 26
            text: "LAN WECHAT 0.1.0 · 本地优先"
            color: theme.brandMuted
            opacity: 0.8
            font.family: theme.fontFamily
            font.pixelSize: Math.max(10, theme.fontCaption - 1)
        }
    }

    // ---- Right form panel: canvas tone, scrollable so large fonts never clip ----
    Rectangle {
        id: formPanel
        x: brand.width
        width: parent.width - brand.width
        height: parent.height
        color: theme.canvas

        Flickable {
            id: formFlick
            anchors.fill: parent
            contentWidth: width
            contentHeight: Math.max(height, formCol.implicitHeight + 100)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                policy: formFlick.contentHeight > formFlick.height + 1 ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
            }

            Column {
                id: formCol
                x: (formFlick.width - width) / 2
                y: 46
                width: Math.min(368, formFlick.width - 96)
                spacing: 0

            Text {
                text: root.registerMode ? "创建账号" : "登录"
                color: theme.textPrimary
                font.family: theme.fontFamily
                font.pixelSize: theme.fontPageTitle + 6
                font.weight: Font.Medium
            }
            Item { width: 1; height: 6 }
            Text {
                text: root.registerMode ? "账号资料将保存在本机" : "使用本机账号登录，服务器自动发现"
                color: theme.textTertiary
                font.family: theme.fontFamily
                font.pixelSize: theme.fontSecondary
            }
            Item { width: 1; height: 18 }

            Row {
                width: parent.width
                spacing: 6
                Text {
                    width: parent.width - 34
                    anchors.verticalCenter: parent.verticalCenter
                    text: bridge.discovering ? "正在搜索局域网服务器…" : bridge.discoveryStatus
                    color: theme.textTertiary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                    elide: Text.ElideRight
                }
                IconButton {
                    icon: "settings"
                    tip: "服务器设置"
                    size: 26
                    iconSize: 15
                    iconColor: theme.accent
                    onClicked: {
                        serverAddrField.text = bridge.serverAddr
                        bridge.clearLoginError()
                        serverDialog.open()
                    }
                }
            }
            Item { width: 1; height: 8 }

            Text { text: "账号"; color: theme.textSecondary; font.pixelSize: theme.fontCaption; font.weight: Font.Medium; font.family: theme.fontFamily }
            Item { width: 1; height: 6 }
            TextField {
                id: idField
                width: parent.width
                height: 42
                placeholder: "用户 ID，2-32 位字母/数字/._-"
                onAccepted: root.submit()
            }
            Item { width: 1; height: 12 }

            Text {
                text: root.registerMode ? "设置密码" : "密码"
                color: theme.textSecondary
                font.pixelSize: theme.fontCaption
                font.weight: Font.Medium
                font.family: theme.fontFamily
            }
            Item { width: 1; height: 6 }
            TextField {
                id: passwordField
                width: parent.width
                height: 42
                password: true
                placeholder: root.registerMode ? "至少 6 位" : (bridge.passwordSet ? "输入本机登录密码" : "首次登录将设置本机密码")
                onAccepted: root.submit()
            }
            Item { width: 1; height: 12 }

            Text { visible: root.registerMode; text: "确认密码"; color: theme.textSecondary; font.pixelSize: theme.fontCaption; font.weight: Font.Medium; font.family: theme.fontFamily }
            Item { visible: root.registerMode; width: 1; height: 6 }
            TextField {
                id: confirmField
                visible: root.registerMode
                width: parent.width
                height: visible ? 42 : 0
                password: true
                placeholder: "再次输入密码"
                onAccepted: root.submit()
            }
            Item { visible: root.registerMode; width: 1; height: 12 }

            Text { visible: root.registerMode; text: "昵称"; color: theme.textSecondary; font.pixelSize: theme.fontCaption; font.weight: Font.Medium; font.family: theme.fontFamily }
            Item { visible: root.registerMode; width: 1; height: 6 }
            TextField {
                id: nickField
                visible: root.registerMode
                width: parent.width
                height: visible ? 42 : 0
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
                font.pixelSize: theme.fontCaption
                wrapMode: Text.WordWrap
            }
            Item { width: 1; height: visible ? 10 : 0 }

            AppButton {
                width: parent.width
                height: 42
                fontSize: theme.fontBody
                kind: "primary"
                text: root.registerMode ? "创建并登录" : "登录"
                loading: bridge.loginBusy
                enabled: !bridge.loginBusy
                onClicked: root.submit()
            }
            Item { width: 1; height: 10 }
            Item {
                width: parent.width
                height: 32
                AppButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    height: 32
                    padH: 8
                    fontSize: theme.fontSecondary
                    kind: "link"
                    text: root.registerMode ? "已有账号？返回登录" : "没有账号？创建一个"
                    enabled: !bridge.loginBusy
                    onClicked: {
                        root.registerMode = !root.registerMode
                        bridge.clearLoginError()
                    }
                }
            }
            Item {
                width: parent.width
                height: 32
                AppButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    height: 32
                    padH: 8
                    fontSize: theme.fontSecondary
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
            }
            Item { width: 1; height: 8 }
            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: "消息记录仅保存在本地设备"
                color: theme.textTertiary
                font.family: theme.fontFamily
                font.pixelSize: theme.fontCaption
            }
            }
        }

        Row {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.topMargin: 8
            anchors.rightMargin: 10
            spacing: 2

            IconButton {
                icon: theme.dark ? "sun" : "moon"
                tip: theme.dark ? "切换浅色外观" : "切换深色外观"
                iconColor: theme.textSecondary
                iconSize: 17
                size: 32
                onClicked: theme.toggle()
            }
            IconButton {
                icon: "minus"
                tip: "最小化"
                iconColor: theme.textSecondary
                iconSize: 16
                size: 32
                onClicked: bridge.minimizeWindow()
            }
            IconButton {
                icon: "close"
                tip: "关闭"
                iconColor: theme.textSecondary
                iconSize: 16
                size: 32
                onClicked: { if (Window.window) Window.window.close() }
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
        width: Math.min(440, root.width - 48)
        height: Math.max(300, serverCol.implicitHeight + 56)
        x: (root.width - width) / 2
        y: (root.height - height) / 2
        modal: true
        focus: true
        closePolicy: Popup.NoAutoClose
        padding: 24

        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusXLarge }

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
                    color: theme.textPrimary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontTitle
                    font.weight: Font.Medium
                }
                Text {
                    width: parent.width
                    text: "请确认服务器已启动并与本机在同一局域网。仅支持 IPv4 地址（例如 192.168.1.10:8443）。"
                    color: theme.textSecondary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                    wrapMode: Text.WordWrap
                }
                Text {
                    width: parent.width
                    text: bridge.discovering ? "正在搜索局域网服务器…" : bridge.discoveryStatus
                    color: theme.textTertiary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                    wrapMode: Text.WordWrap
                }
                TextField {
                    id: serverAddrField
                    width: parent.width
                    height: 40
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
                    font.pixelSize: theme.fontCaption
                    visible: text.length > 0
                    wrapMode: Text.WordWrap
                }
                Item {
                    width: parent.width
                    height: 38
                    AppButton {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        height: theme.buttonHeight; padH: 14; fontSize: theme.fontSecondary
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
                            height: theme.buttonHeight; padH: 14; fontSize: theme.fontSecondary
                            kind: "ghost"
                            text: "取消"
                            onClicked: serverDialog.close()
                        }
                        AppButton {
                            height: theme.buttonHeight; padH: 16; fontSize: theme.fontSecondary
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
        width: Math.min(460, root.width - 48)
        height: 400
        x: (root.width - width) / 2
        y: (root.height - height) / 2
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        padding: 24
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusXLarge }

        contentItem: Column {
            spacing: 10
            Text {
                text: "从备份恢复迁移数据"
                color: theme.textPrimary
                font.family: theme.fontFamily
                font.pixelSize: theme.fontTitle
                font.weight: Font.Medium
            }
            Text {
                width: parent.width
                text: "从服务器下载或选择本地完整迁移备份，输入独立的备份密码解密并恢复密钥材料与本地聊天数据。备份密码遗忘后无法恢复，服务器也无法找回。"
                color: theme.textSecondary
                font.family: theme.fontFamily
                font.pixelSize: theme.fontCaption
                wrapMode: Text.WordWrap
            }
            Text { text: "账号 ID（从服务器恢复时必填）"; color: theme.textSecondary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption; font.weight: Font.Medium }
            TextField {
                id: restoreUserId
                width: parent.width
                height: 40
                placeholder: "例如 alice"
            }
            Text { text: "备份密码（与登录密码相互独立）"; color: theme.textSecondary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption; font.weight: Font.Medium }
            TextField {
                id: restorePass
                width: parent.width
                height: 40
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
                font.pixelSize: theme.fontCaption
                wrapMode: Text.WordWrap
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton {
                    height: theme.buttonHeight; padH: 14; fontSize: theme.fontSecondary; kind: "ghost"; text: "取消"
                    onClicked: restoreDialog.close()
                }
                AppButton {
                    height: theme.buttonHeight; padH: 14; fontSize: theme.fontSecondary; kind: "ghost"; text: "选择本地备份文件…"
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
                    height: theme.buttonHeight; padH: 16; fontSize: theme.fontSecondary; kind: "primary"; text: "从服务器恢复"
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