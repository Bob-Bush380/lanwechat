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

    // ---- Left brand panel: soft accent-tinted gradient with refined ambience ----
    Rectangle {
        id: brand
        width: Math.min(448, Math.max(352, Math.round(root.width * 0.44)))
        height: parent.height
        clip: true
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: theme.brandPanel }
            GradientStop { position: 1.0; color: theme.panel }
        }

        // Subtle ambient washes (no heavy thick-stroke donut rings)
        Rectangle {
            width: 340; height: 340; radius: 170
            x: parent.width - 170
            y: -140
            color: theme.accent
            opacity: theme.dark ? 0.09 : 0.06
        }
        Rectangle {
            width: 280; height: 280; radius: 140
            x: -110
            y: parent.height - 150
            color: theme.accent
            opacity: theme.dark ? 0.07 : 0.05
        }
        // Delicate hairline geometric accent rings
        Rectangle {
            width: 260; height: 260; radius: 130
            x: parent.width - 110
            y: parent.height - 130
            color: "transparent"
            border.width: 1
            border.color: theme.accent
            opacity: theme.dark ? 0.22 : 0.14
        }
        Rectangle {
            width: 180; height: 180; radius: 90
            x: parent.width - 70
            y: parent.height - 90
            color: "transparent"
            border.width: 1
            border.color: theme.accent
            opacity: theme.dark ? 0.16 : 0.10
        }

        Column {
            x: 42
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -10
            width: parent.width - 84
            spacing: 0

            Row {
                spacing: 13
                Rectangle {
                    width: 48
                    height: 48
                    radius: theme.radiusXLarge + 2
                    color: theme.accentSoft
                    border.width: 1
                    border.color: theme.accent
                    Rectangle {
                        anchors.centerIn: parent
                        width: 40
                        height: 40
                        radius: theme.radiusXLarge
                        color: theme.accent
                        Icon { anchors.centerIn: parent; name: "chat"; color: theme.accentText; size: 22 }
                    }
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text {
                        text: "邻犀"
                        color: theme.brandOn
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontPageTitle + 4
                        font.weight: Font.DemiBold
                    }
                    Text {
                        text: "LAN WECHAT"
                        color: theme.brandMuted
                        font.family: theme.fontFamily
                        font.pixelSize: Math.max(10, theme.fontCaption - 1)
                        font.weight: Font.Medium
                        font.letterSpacing: 1.6
                    }
                }
            }

            Item { width: 1; height: 34 }

            Text {
                width: parent.width
                text: "局域网里的\n私密对话。"
                color: theme.brandOn
                font.family: theme.fontFamily
                font.pixelSize: theme.fontPageTitle + 10
                font.weight: Font.DemiBold
                lineHeight: 1.18
                wrapMode: Text.WordWrap
            }
            Item { width: 1; height: 12 }
            Text {
                width: parent.width
                text: "消息与文件端到端加密，仅在可信设备之间直连流转。同一局域网自动发现中继，无需公网账号。"
                color: theme.brandMuted
                font.family: theme.fontFamily
                font.pixelSize: theme.fontSecondary
                lineHeight: 1.55
                wrapMode: Text.WordWrap
            }

            Item { width: 1; height: 28 }

            Column {
                width: parent.width
                spacing: 10
                Repeater {
                    model: [
                        { icon: "shield", title: "端到端加密", desc: "X3DH · Double Ratchet · Sender Keys" },
                        { icon: "wifi",   title: "局域网直连", desc: "自动发现中继，离线密文补发" },
                        { icon: "key",    title: "本地优先存储", desc: "按账号隔离，敏感字段加密落盘" }
                    ]
                    delegate: Item {
                        width: parent.width
                        height: 58

                        Rectangle {
                            anchors.fill: parent
                            radius: theme.radiusLarge
                            color: theme.surface
                            opacity: theme.dark ? 0.62 : 0.82
                            border.width: 1
                            border.color: theme.border
                        }

                        Row {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 12

                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 32
                                height: 32
                                radius: theme.radiusMedium
                                color: theme.accentSoft
                                Icon { anchors.centerIn: parent; name: modelData.icon; color: theme.accent; size: 16 }
                            }
                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 32 - 12
                                spacing: 2
                                Text {
                                    text: modelData.title
                                    color: theme.brandOn
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontSecondary
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    width: parent.width
                                    text: modelData.desc
                                    color: theme.brandMuted
                                    font.family: theme.fontFamily
                                    font.pixelSize: Math.max(10, theme.fontCaption - 1)
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
        }

        Row {
            x: 42
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 24
            spacing: 8
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 6; height: 6; radius: 3
                color: theme.accent
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "LAN WECHAT 0.1.0 · 本地优先"
                color: theme.brandMuted
                opacity: 0.85
                font.family: theme.fontFamily
                font.pixelSize: Math.max(10, theme.fontCaption - 1)
            }
        }

        Rectangle {
            anchors.right: parent.right
            width: 1
            height: parent.height
            color: theme.border
            opacity: 0.85
        }
    }

    // ---- Right form panel: elevated rounded card centered on canvas ----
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
            contentHeight: Math.max(height, formCardWrap.implicitHeight + 92)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                policy: formFlick.contentHeight > formFlick.height + 1 ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
            }

            Item {
                id: formCardWrap
                width: Math.min(404, formFlick.width - 56)
                implicitHeight: formCard.implicitHeight
                x: Math.round((formFlick.width - width) / 2)
                y: Math.max(46, Math.round((formFlick.height - implicitHeight) / 2) + 8)

                // Soft grounded card shadow
                Rectangle {
                    x: 2; y: 6
                    width: formCard.width - 4
                    height: formCard.height
                    radius: formCard.radius
                    color: theme.shadowColor
                    opacity: theme.dark ? 0.55 : 0.7
                }

                Rectangle {
                    id: formCard
                    width: parent.width
                    implicitHeight: formCol.implicitHeight + 56
                    height: implicitHeight
                    radius: theme.radiusXLarge + 4
                    color: theme.surface
                    border.width: 1
                    border.color: theme.border

                    Column {
                        id: formCol
                        x: 28
                        y: 28
                        width: parent.width - 56
                        spacing: 0

                        Text {
                            text: root.registerMode ? "创建账号" : "欢迎回来"
                            color: theme.textPrimary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontPageTitle + 4
                            font.weight: Font.DemiBold
                        }
                        Item { width: 1; height: 5 }
                        Text {
                            width: parent.width
                            text: root.registerMode ? "账号资料与密钥仅保存在本机设备" : "使用本机账号登录，局域网服务器自动发现"
                            color: theme.textTertiary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                            wrapMode: Text.WordWrap
                        }
                        Item { width: 1; height: 18 }

                        // Server status pill bar
                        Rectangle {
                            id: serverPill
                            width: parent.width
                            height: 36
                            radius: theme.radiusLarge
                            color: theme.subtleBg
                            border.width: 1
                            border.color: theme.border

                            Row {
                                anchors.left: parent.left
                                anchors.leftMargin: 11
                                anchors.right: switchServerBtn.left
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 7

                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 7; height: 7; radius: 3.5
                                    color: bridge.discovering
                                           ? theme.warning
                                           : (bridge.serverAddr.length > 0 ? theme.success : theme.offline)
                                }
                                Text {
                                    width: Math.max(40, parent.width - 14)
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: bridge.discovering ? "正在搜索局域网服务器…" : bridge.discoveryStatus
                                    color: theme.textSecondary
                                    font.family: theme.fontFamily
                                    font.pixelSize: Math.max(10, theme.fontCaption - 1)
                                    elide: Text.ElideRight
                                }
                            }

                            AppButton {
                                id: switchServerBtn
                                anchors.right: parent.right
                                anchors.rightMargin: 4
                                anchors.verticalCenter: parent.verticalCenter
                                height: 28
                                padH: 10
                                fontSize: Math.max(10, theme.fontCaption - 1)
                                kind: "ghost"
                                text: "切换"
                                onClicked: {
                                    serverAddrField.text = bridge.serverAddr
                                    bridge.clearLoginError()
                                    serverDialog.open()
                                }
                            }
                        }

                        Item { width: 1; height: 18 }

                        Text { text: "账号"; color: theme.textSecondary; font.pixelSize: theme.fontCaption; font.weight: Font.Medium; font.family: theme.fontFamily }
                        Item { width: 1; height: 6 }
                        TextField {
                            id: idField
                            width: parent.width
                            height: 40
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
                            height: 40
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
                            height: visible ? 40 : 0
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
                            height: visible ? 40 : 0
                            placeholder: "显示给联系人的昵称"
                            onAccepted: root.submit()
                        }
                        Item { width: 1; height: root.registerMode ? 14 : 6 }

                        Text {
                            width: parent.width
                            text: bridge.loginError
                            visible: text.length > 0
                            color: theme.danger
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                            wrapMode: Text.WordWrap
                        }
                        Item { width: 1; height: bridge.loginError.length > 0 ? 10 : 8 }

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

                        Item { width: 1; height: 14 }

                        Row {
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: 6
                            AppButton {
                                height: 28
                                padH: 6
                                fontSize: theme.fontCaption
                                kind: "link"
                                text: root.registerMode ? "已有账号？返回登录" : "没有账号？创建一个"
                                enabled: !bridge.loginBusy
                                onClicked: {
                                    root.registerMode = !root.registerMode
                                    bridge.clearLoginError()
                                }
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: "·"
                                color: theme.textTertiary
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontCaption
                            }
                            AppButton {
                                height: 28
                                padH: 6
                                fontSize: theme.fontCaption
                                kind: "link"
                                text: "从备份恢复"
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
                    }
                }
            }
        }

        // Uniform top-right window controls matching MainShell chrome
        Row {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.topMargin: 8
            anchors.rightMargin: 10
            spacing: 2

            Rectangle {
                width: 34; height: 30; radius: theme.radiusMedium
                color: themeBtnMouse.containsMouse ? theme.surfaceHover : "transparent"
                Icon { anchors.centerIn: parent; name: theme.dark ? "sun" : "moon"; color: theme.textSecondary; size: 15 }
                MouseArea {
                    id: themeBtnMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: theme.toggle()
                }
            }
            Rectangle {
                width: 34; height: 30; radius: theme.radiusMedium
                color: minBtnMouse.containsMouse ? theme.surfaceHover : "transparent"
                Icon { anchors.centerIn: parent; name: "minus"; color: theme.textSecondary; size: 14 }
                MouseArea {
                    id: minBtnMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: bridge.minimizeWindow()
                }
            }
            Rectangle {
                width: 34; height: 30; radius: theme.radiusMedium
                color: closeBtnMouse.containsMouse ? theme.danger : "transparent"
                Icon { anchors.centerIn: parent; name: "close"; color: closeBtnMouse.containsMouse ? theme.accentText : theme.textSecondary; size: 14 }
                MouseArea {
                    id: closeBtnMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { if (Window.window) Window.window.close() }
                }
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
        width: Math.min(490, root.width - 48)
        height: Math.max(400, restoreCol.implicitHeight + 56)
        x: (root.width - width) / 2
        y: (root.height - height) / 2
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        padding: 24
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusXLarge }

        contentItem: Column {
            id: restoreCol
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