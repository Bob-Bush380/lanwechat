import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import "components"

Item {
    id: settingsPage
    anchors.fill: parent
    property var host: null
    property int category: 0

    property string draftNick: ""
    property string draftAvatar: ""
    property string draftGroupId: ""
    property bool dirty: false
    property bool loading: false
    property string backupUrl: ""
    property string importUrl: ""
    property var promptCallback: null
    property bool promptPassword: false

    readonly property var categories: [
        { icon: "contacts", label: "个人资料", title: "个人资料", desc: "账号昵称、分组与头像" },
        { icon: "sun", label: "外观", title: "外观", desc: "外观模式与主题色，切换后即时生效" },
        { icon: "chat", label: "聊天", title: "聊天", desc: "消息发送、窗口关闭与系统通知" },
        { icon: "wifi", label: "服务器", title: "服务器", desc: "当前连接的局域网中继服务器" },
        { icon: "folder", label: "数据管理", title: "数据管理", desc: "本地数据目录与备份恢复" },
        { icon: "logout", label: "账号", title: "账号", desc: "退出当前账号登录" }
    ]

    function loadProfile() {
        var info = bridge.profileInfo
        loading = true
        draftNick = info.nickname || ""
        draftAvatar = info.avatar || ""
        draftGroupId = info.groupId || ""
        nickField.text = draftNick
        loading = false
        dirty = false
        bridge.setDraftAvatar(draftNick, draftAvatar)
    }

    function updatePreview() {
        bridge.setDraftAvatar(draftNick, draftAvatar)
    }

    function openPrompt(title, label, initial, password, cb) {
        promptTitle.text = title
        promptLabel.text = label
        promptInput.text = initial || ""
        promptPassword = password
        promptInput.password = password
        promptError.text = ""
        promptCallback = cb
        promptDlg.open()
        promptInput.input.forceActiveFocus()
    }

    onCategoryChanged: flick.contentY = 0

    Rectangle { anchors.fill: parent; color: theme.canvas }

    Row {
        anchors.fill: parent
        spacing: 0

        // ---------------- category rail: panel tone, no divider ----------------
        Rectangle {
            width: 200
            height: parent.height
            color: theme.panel
            topLeftRadius: theme.radiusXLarge
            antialiasing: true

            Column {
                x: 10
                y: 18
                width: parent.width - 20
                spacing: 3

                Text {
                    x: 10
                    height: 36
                    verticalAlignment: Text.AlignVCenter
                    text: "设置"
                    color: theme.textPrimary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontPageTitle
                    font.weight: Font.Medium
                }
                Item { width: 1; height: 6 }

                Repeater {
                    model: settingsPage.categories
                    delegate: Rectangle {
                        width: parent.width
                        height: 40
                        radius: theme.radiusLarge
                        color: settingsPage.category === index
                               ? theme.accent
                               : (catMouse.containsMouse ? theme.accentSoft : "transparent")
                        Icon {
                            x: 10
                            anchors.verticalCenter: parent.verticalCenter
                            name: modelData.icon
                            color: settingsPage.category === index ? theme.accentText : theme.textSecondary
                            size: 18
                        }
                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: 38
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.label
                            color: settingsPage.category === index ? theme.accentText : theme.textSecondary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBody
                            font.weight: theme.fontWeight
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: catMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: settingsPage.category = index
                        }
                    }
                }
            }
        }

        // ---------------- content on canvas ----------------
        Item {
            width: settingsPage.width - 200
            height: settingsPage.height

            Flickable {
                id: flick
                anchors.fill: parent
                clip: true
                contentWidth: width
                contentHeight: contentCol.height + 64
                boundsBehavior: Flickable.StopAtBounds
                WheelFix { stepPx: 110 }
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                Column {
                    id: contentCol
                    x: Math.max(28, Math.floor((flick.width - width) / 2))
                    y: 20
                    width: Math.min(720, flick.width - 56)
                    spacing: 14

                    Column {
                        width: parent.width
                        spacing: 3
                        Text {
                            text: settingsPage.categories[settingsPage.category].title
                            color: theme.textPrimary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontPageTitle
                            font.weight: Font.Medium
                        }
                        Text {
                            text: settingsPage.categories[settingsPage.category].desc
                            color: theme.textTertiary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                        }
                    }

                    // ---------------- profile ----------------
                    Rectangle {
                        visible: settingsPage.category === 0
                        width: parent.width
                        height: profileCol.implicitHeight + 40
                        radius: theme.radiusXLarge
                        color: theme.surface
                        border.width: 1
                        border.color: theme.border

                        Column {
                            id: profileCol
                            x: 20
                            y: 20
                            width: parent.width - 40
                            spacing: 14

                            Row {
                                width: parent.width
                                spacing: 14

                                Avatar {
                                    size: 56
                                    source: bridge.avatarUrl("__draft__", false) + "?v=" + bridge.avatarRevision
                                }
                                Column {
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 4
                                    Text {
                                        text: "账号：" + (bridge.myId.length ? bridge.myId : "未登录")
                                        color: theme.textPrimary
                                        font.family: theme.fontFamily
                                        font.pixelSize: theme.fontBody
                                        font.weight: Font.Medium
                                    }
                                    Text {
                                        text: "在局域网内显示的昵称、分组与头像"
                                        color: theme.textTertiary
                                        font.family: theme.fontFamily
                                        font.pixelSize: theme.fontCaption
                                    }
                                }
                            }

                            Rectangle { width: parent.width; height: 1; color: theme.border }

                            Row {
                                width: parent.width
                                spacing: 12
                                Text {
                                    width: 48
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "昵称"
                                    color: theme.textSecondary
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontSecondary
                                }
                                TextField {
                                    id: nickField
                                    width: Math.min(320, parent.width - 60)
                                    height: 38
                                    fillColor: theme.surfaceAlt
                                    placeholder: "输入显示昵称"
                                    Connections {
                                        target: nickField.input
                                        function onTextChanged() {
                                            if (settingsPage.loading) return
                                            settingsPage.dirty = true
                                            settingsPage.draftNick = nickField.text
                                            settingsPage.updatePreview()
                                        }
                                    }
                                }
                            }

                            Row {
                                width: parent.width
                                spacing: 12
                                Text {
                                    width: 48
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "分组"
                                    color: theme.textSecondary
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontSecondary
                                }
                                Dropdown {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.max(120, Math.min(240, parent.width - 48 - newGroupBtn.width - 24))
                                    height: 38
                                    options: bridge.profileGroups
                                    currentId: settingsPage.draftGroupId
                                    onSelected: function(id) {
                                        settingsPage.draftGroupId = id
                                        settingsPage.dirty = true
                                    }
                                }
                                AppButton {
                                    id: newGroupBtn
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: 34
                                    padH: 14
                                    fontSize: theme.fontSecondary
                                    kind: "ghost"
                                    text: "新建分组"
                                    onClicked: settingsPage.openPrompt("新建分组", "分组名称", "", false, function(t) {
                                        if (t && t.trim().length) {
                                            bridge.createContactGroup(t.trim())
                                        }
                                    })
                                }
                            }

                            Rectangle { width: parent.width; height: 1; color: theme.border }

                            Item {
                                width: parent.width
                                height: 34
                                Text {
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "选择头像"
                                    color: theme.textPrimary
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
                                    font.weight: Font.Medium
                                }
                                Row {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 8
                                    AppButton {
                                        height: 30; padH: 12; fontSize: theme.fontCaption; kind: "ghost"; text: "上传图片…"
                                        onClicked: avatarDialog.open()
                                    }
                                    AppButton {
                                        height: 30; padH: 12; fontSize: theme.fontCaption; kind: "ghost"; text: "恢复默认"
                                        onClicked: {
                                            settingsPage.draftAvatar = ""
                                            settingsPage.dirty = true
                                            settingsPage.updatePreview()
                                        }
                                    }
                                }
                            }

                            Flow {
                                width: parent.width
                                spacing: 8
                                Repeater {
                                    model: bridge.presetAvatarList
                                    delegate: Rectangle {
                                        width: 46
                                        height: 46
                                        radius: theme.radiusLarge
                                        color: "transparent"
                                        border.width: settingsPage.draftAvatar === modelData.id ? 2 : (avMouse.containsMouse ? 1 : 0)
                                        border.color: settingsPage.draftAvatar === modelData.id ? theme.accent : theme.controlBorder

                                        Avatar {
                                            anchors.centerIn: parent
                                            size: 40
                                            source: bridge.avatarUrl(modelData.id, false) + "?v=" + bridge.avatarRevision
                                        }
                                        Rectangle {
                                            visible: settingsPage.draftAvatar === modelData.id
                                            anchors.right: parent.right
                                            anchors.bottom: parent.bottom
                                            anchors.rightMargin: -1
                                            anchors.bottomMargin: -1
                                            width: 17; height: 17; radius: 8.5
                                            color: theme.accent
                                            border.width: 2
                                            border.color: theme.surface
                                            Icon { anchors.centerIn: parent; name: "check"; color: theme.accentText; size: 9 }
                                        }
                                        MouseArea {
                                            id: avMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                settingsPage.draftAvatar = modelData.id
                                                settingsPage.dirty = true
                                                settingsPage.updatePreview()
                                            }
                                        }
                                    }
                                }
                            }

                            Item {
                                width: parent.width
                                height: 38
                                AppButton {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: 34
                                    padH: 18
                                    fontSize: theme.fontButton
                                    kind: "primary"
                                    text: "保存个人资料"
                                    onClicked: {
                                        if (settingsPage.draftNick.trim().length === 0) {
                                            bridge.sendToast("昵称不能为空", 1)
                                            return
                                        }
                                        settingsPage.dirty = false
                                        bridge.saveProfile(settingsPage.draftNick, settingsPage.draftAvatar, settingsPage.draftGroupId)
                                    }
                                }
                            }
                        }
                    }

                    // ---------------- appearance ----------------
                    Rectangle {
                        visible: settingsPage.category === 1
                        width: parent.width
                        height: appearanceCol.implicitHeight + 8
                        radius: theme.radiusXLarge
                        color: theme.surface
                        border.width: 1
                        border.color: theme.border

                        Column {
                            id: appearanceCol
                            x: 20
                            y: 4
                            width: parent.width - 40

                            Item {
                                width: parent.width
                                height: 56
                                Text {
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "外观模式"
                                    color: theme.textPrimary
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
                                }

                                Rectangle {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 148
                                    height: 34
                                    radius: theme.radiusLarge
                                    color: theme.subtleBg
                                    border.width: 1
                                    border.color: theme.border

                                    Row {
                                        x: 3
                                        y: 3
                                        spacing: 2
                                        Repeater {
                                            model: [{ id: "light", label: "浅色" }, { id: "dark", label: "深色" }]
                                            delegate: Rectangle {
                                                readonly property bool active: (modelData.id === "dark") === theme.dark
                                                width: 70
                                                height: 28
                                                radius: theme.radiusMedium
                                                color: active ? theme.accent : "transparent"
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: modelData.label
                                                    color: parent.active ? theme.accentText : theme.textSecondary
                                                    font.family: theme.fontFamily
                                                    font.pixelSize: theme.fontSecondary
                                                    font.weight: theme.fontWeight
                                                }
                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: bridge.applyTheme(modelData.id)
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            Rectangle { width: parent.width; height: 1; color: theme.border }

                            Item {
                                width: parent.width
                                height: 86
                                Text {
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "主题色"
                                    color: theme.textPrimary
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
                                }
                                Row {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 6
                                    Repeater {
                                        model: theme.accentChoices
                                        delegate: Item {
                                            id: accentOption
                                            width: 52
                                            height: 66
                                            readonly property bool selected: theme.accentId === modelData.id
                                            Rectangle {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                y: 2
                                                width: 36
                                                height: 36
                                                radius: theme.radiusXLarge
                                                color: "transparent"
                                                border.width: accentOption.selected ? 2 : (accentMouse.containsMouse ? 1 : 0)
                                                border.color: accentOption.selected ? theme.accent : theme.controlBorder
                                                Rectangle {
                                                    anchors.centerIn: parent
                                                    width: 28
                                                    height: 28
                                                    radius: theme.radiusLarge
                                                    color: modelData.color
                                                    border.width: 0
                                                    Icon {
                                                        visible: accentOption.selected
                                                        anchors.centerIn: parent
                                                        name: "check"
                                                        color: modelData.textColor || theme.accentText
                                                        size: 15
                                                    }
                                                }
                                            }
                                            Text {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                y: 42
                                                text: modelData.name
                                                color: accentOption.selected ? theme.accent : theme.textSecondary
                                                font.family: theme.fontFamily
                                                font.pixelSize: Math.max(10, theme.fontCaption - 1)
                                                font.weight: theme.fontWeight
                                            }
                                            MouseArea {
                                                id: accentMouse
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: bridge.applyAccentColor(modelData.id)
                                            }
                                        }
                                    }
                                }
                            }

                            Rectangle { width: parent.width; height: 1; color: theme.border }

                            Item {
                                width: parent.width
                                height: 76
                                Column {
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 3
                                    Text {
                                        text: "字体大小"
                                        color: theme.textPrimary
                                        font.family: theme.fontFamily
                                        font.pixelSize: theme.fontBody
                                    }
                                    Text {
                                        text: "调整界面与聊天文字大小"
                                        color: theme.textTertiary
                                        font.family: theme.fontFamily
                                        font.pixelSize: theme.fontCaption
                                    }
                                }
                                Rectangle {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 212
                                    height: 34
                                    radius: theme.radiusLarge
                                    color: theme.subtleBg
                                    border.width: 1
                                    border.color: theme.border

                                    Row {
                                        x: 3
                                        y: 3
                                        spacing: 2
                                        Repeater {
                                            model: theme.fontSizeChoices
                                            delegate: Rectangle {
                                                readonly property bool selected: theme.fontSizeId === modelData.id
                                                width: 50
                                                height: 28
                                                radius: theme.radiusMedium
                                                color: selected ? theme.accent
                                                               : (fsMouse.containsMouse ? theme.surfaceHover : "transparent")
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: modelData.name
                                                    color: parent.selected ? theme.accentText : theme.textSecondary
                                                    font.family: theme.fontFamily
                                                    font.pixelSize: theme.fontCaption
                                                    font.weight: theme.fontWeight
                                                }
                                                MouseArea {
                                                    id: fsMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: theme.setFontSize(modelData.id)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // ---------------- chat ----------------
                    Rectangle {
                        visible: settingsPage.category === 2
                        width: parent.width
                        height: chatCol.implicitHeight + 8
                        radius: theme.radiusXLarge
                        color: theme.surface
                        border.width: 1
                        border.color: theme.border

                        Column {
                            id: chatCol
                            x: 20
                            y: 4
                            width: parent.width - 40

                            Item {
                                width: parent.width; height: 46
                                Check {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width
                                    label: "按 Enter 发送消息（Shift+Enter 换行）"
                                    checked: bridge.enterSends
                                    onToggled: function(v) { bridge.setEnterSends(v) }
                                }
                            }
                            Rectangle { width: parent.width; height: 1; color: theme.border }
                            Item {
                                width: parent.width; height: 46
                                Check {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width
                                    label: "关闭窗口时最小化到托盘"
                                    checked: bridge.closeToTray
                                    onToggled: function(v) { bridge.setCloseToTray(v) }
                                }
                            }
                            Rectangle { width: parent.width; height: 1; color: theme.border }
                            Item {
                                width: parent.width; height: 46
                                Check {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width
                                    label: "收到新消息时显示系统通知"
                                    checked: bridge.notifications
                                    onToggled: function(v) { bridge.setNotifications(v) }
                                }
                            }
                        }
                    }

                    // ---------------- server ----------------
                    Rectangle {
                        visible: settingsPage.category === 3
                        width: parent.width
                        height: serverCol.implicitHeight + 40
                        radius: theme.radiusXLarge
                        color: theme.surface
                        border.width: 1
                        border.color: theme.border

                        Column {
                            id: serverCol
                            x: 20
                            y: 20
                            width: parent.width - 40
                            spacing: 10

                            Text {
                                text: "当前服务器"
                                color: theme.textTertiary
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontCaption
                            }
                            Text {
                                width: parent.width
                                text: bridge.settingsServer.length ? bridge.settingsServer : "未设置"
                                color: theme.textPrimary
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontBody
                                wrapMode: Text.WrapAnywhere
                            }
                            Item { width: 1; height: 4 }
                            AppButton {
                                height: 34; padH: 14; fontSize: theme.fontSecondary; kind: "ghost"; text: "切换服务器"
                                onClicked: host.askConfirm("切换服务器", "登录后无法直接切换服务器，需要先退出当前账号并在登录页重新选择服务器。是否退出登录？", "退出登录", function() { bridge.logout() })
                            }
                        }
                    }

                    // ---------------- data ----------------
                    Rectangle {
                        visible: settingsPage.category === 4
                        width: parent.width
                        height: dataCol.implicitHeight + 40
                        radius: theme.radiusXLarge
                        color: theme.surface
                        border.width: 1
                        border.color: theme.border

                        Column {
                            id: dataCol
                            x: 20
                            y: 20
                            width: parent.width - 40
                            spacing: 12

                            Text {
                                width: parent.width
                                text: "当前账号存储目录：" + (bridge.dataDir.length ? bridge.dataDir : "加载中…")
                                color: theme.textPrimary
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontSecondary
                                wrapMode: Text.WrapAnywhere
                            }
                            Flow {
                                width: parent.width
                                spacing: 8
                                AppButton { height: 34; padH: 14; fontSize: theme.fontSecondary; kind: "ghost"; text: "打开数据目录"; onClicked: bridge.openDataDir() }
                                AppButton { height: 34; padH: 14; fontSize: theme.fontSecondary; kind: "ghost"; text: "导出身份密钥备份"; onClicked: exportDialog.open() }
                                AppButton { height: 34; padH: 14; fontSize: theme.fontSecondary; kind: "ghost"; text: "导入备份"; onClicked: importDialog.open() }
                                AppButton { height: 34; padH: 14; fontSize: theme.fontSecondary; kind: "ghost"; text: "导出完整迁移备份…"; onClicked: exportMigrationDialog.open() }
                                AppButton { height: 34; padH: 14; fontSize: theme.fontSecondary; kind: "ghost"; text: "上传完整迁移备份"; onClicked: settingsPage.openPrompt("上传完整迁移备份", "设置独立备份密码（至少 8 位）", "", true, function(pass) { bridge.uploadMigrationBackup(pass, true) }) }
                                AppButton { height: 34; padH: 14; fontSize: theme.fontSecondary; kind: "ghost"; text: "从服务器恢复…"; onClicked: settingsPage.openPrompt("从服务器恢复迁移备份", "输入备份密码（覆盖本地数据前会自动备份）", "", true, function(pass) { bridge.restoreMigrationBackupFromServer(bridge.myId, pass) }) }
                            }
                            Rectangle { width: parent.width; height: 1; color: theme.border }
                            Text {
                                width: parent.width
                                text: "身份密钥备份仅保存身份私钥，用于兼容旧版 .lanwx；完整迁移备份额外包含 SPK/OPK、Double Ratchet 会话、群组密钥、本地数据库密钥与本地聊天快照，用于换机恢复历史消息。"
                                color: theme.textSecondary
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontCaption
                                wrapMode: Text.Wrap
                            }
                            Text {
                                width: parent.width
                                text: "备份密码独立于登录密码，只在本地用于加密备份；服务器只存储密文。备份密码遗忘后无法恢复，服务器也无法帮助找回。"
                                color: theme.danger
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontCaption
                                wrapMode: Text.Wrap
                            }
                            Text {
                                width: parent.width
                                text: "聊天数据库（chat_data）与收发文件（chat_files）按账号分目录保存在文档/lanchat下；恢复完整迁移备份前会自动将原 chat_data 备份到数据目录的 _restore_backups 下以便回滚。"
                                color: theme.textTertiary
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontCaption
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    // ---------------- account ----------------
                    Rectangle {
                        visible: settingsPage.category === 5
                        width: parent.width
                        height: accountCol.implicitHeight + 40
                        radius: theme.radiusXLarge
                        color: theme.surface
                        border.width: 1
                        border.color: theme.border

                        Column {
                            id: accountCol
                            x: 20
                            y: 20
                            width: parent.width - 40
                            spacing: 12

                            Text {
                                width: parent.width
                                text: "退出后将停止接收新消息，本机聊天记录与文件仍保留在当前设备。"
                                color: theme.textSecondary
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontSecondary
                                wrapMode: Text.Wrap
                            }
                            AppButton {
                                height: 34; padH: 16; fontSize: theme.fontButton; kind: "danger"; text: "退出登录"
                                onClicked: bridge.logout()
                            }
                        }
                    }

                    Text {
                        text: bridge.versionText
                        color: theme.textTertiary
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                    }
                }
            }
        }
    }

    Component.onCompleted: loadProfile()
    onVisibleChanged: {
        if (visible) {
            flick.contentY = 0
            if (!dirty) loadProfile()
        }
    }

    Connections {
        target: bridge
        function onProfileChanged() {
            if (!settingsPage.dirty && !settingsPage.loading) settingsPage.loadProfile()
        }
    }

    // prompt dialog
    Popup {
        id: promptDlg
        width: 380
        height: 220
        modal: true
        focus: true
        x: (settingsPage.width - width) / 2
        y: (settingsPage.height - height) / 2
        padding: 20
        closePolicy: Popup.CloseOnEscape
        onOpened: promptInput.input.forceActiveFocus()
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusXLarge }

        contentItem: Column {
            spacing: 10
            Text {
                id: promptTitle
                color: theme.textPrimary
                font.family: theme.fontFamily
                font.pixelSize: theme.fontTitle
                font.weight: Font.Medium
            }
            Text {
                id: promptLabel
                width: parent.width
                color: theme.textSecondary
                font.family: theme.fontFamily
                font.pixelSize: theme.fontCaption
                wrapMode: Text.Wrap
            }
            TextField {
                id: promptInput
                width: parent.width
                height: 38
                onAccepted: promptOk.clicked()
            }
            Text {
                id: promptError
                color: theme.danger
                font.family: theme.fontFamily
                font.pixelSize: theme.fontCaption
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton { height: 34; padH: 14; fontSize: theme.fontButton; kind: "ghost"; text: "取消"; onClicked: promptDlg.close() }
                AppButton {
                    id: promptOk
                    height: 34; padH: 16; fontSize: theme.fontButton; kind: "primary"; text: "确定"
                    onClicked: {
                        var t = promptInput.text
                        if (settingsPage.promptPassword && t.length < 8) {
                            promptError.text = "口令至少 8 位"
                            return
                        }
                        if (!settingsPage.promptPassword && t.trim().length === 0) {
                            promptError.text = "不能为空"
                            return
                        }
                        var cb = settingsPage.promptCallback
                        promptDlg.close()
                        if (cb) cb(t)
                    }
                }
            }
        }
    }

    FileDialog {
        id: avatarDialog
        title: "选择头像图片"
        fileMode: FileDialog.OpenFile
        nameFilters: ["图片文件 (*.png *.jpg *.jpeg *.webp *.bmp)"]
        onAccepted: {
            var spec = bridge.pickAvatarFromUrl(selectedFile)
            if (spec.length > 0) {
                settingsPage.draftAvatar = spec
                settingsPage.dirty = true
                settingsPage.updatePreview()
            }
        }
    }
    FileDialog {
        id: exportDialog
        title: "导出身份密钥备份"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "lanwx"
        nameFilters: ["邻犀备份 (*.lanwx)"]
        onAccepted: {
            settingsPage.backupUrl = selectedFile
            settingsPage.openPrompt("设置身份备份口令", "旧版身份备份口令（至少 8 位）", "", true, function(pass) {
                bridge.exportBackup(pass, settingsPage.backupUrl)
            })
        }
    }
    FileDialog {
        id: exportMigrationDialog
        title: "导出完整迁移备份"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "lanwx"
        nameFilters: ["邻犀完整迁移备份 (*.lanwx)"]
        onAccepted: {
            settingsPage.backupUrl = selectedFile
            settingsPage.openPrompt("设置独立备份密码", "完整迁移备份密码（至少 8 位，勿与登录密码相同）", "", true, function(pass) {
                bridge.exportMigrationBackup(pass, settingsPage.backupUrl)
            })
        }
    }
    FileDialog {
        id: importDialog
        title: "导入备份（身份密钥 / 完整迁移）"
        fileMode: FileDialog.OpenFile
        nameFilters: ["邻犀备份 (*.lanwx)"]
        onAccepted: {
            settingsPage.importUrl = selectedFile
            settingsPage.openPrompt("输入备份口令或密码", "输入对应备份的密码", "", true, function(pass) {
                bridge.importBackup(settingsPage.importUrl, pass)
            })
        }
    }
}