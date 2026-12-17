import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import "components"

Item {
    id: settingsPage
    anchors.fill: parent
    property var host: null

    property string draftNick: ""
    property string draftAvatar: ""
    property string draftGroupId: ""
    property bool dirty: false
    property bool loading: false
    property string backupUrl: ""
    property string importUrl: ""
    property var promptCallback: null
    property bool promptPassword: false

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
    }

    Rectangle { anchors.fill: parent; color: theme.windowBg }

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: contentCol.height + 70
        boundsBehavior: Flickable.StopAtBounds
        WheelFix { stepPx: 110 }
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: contentCol
            x: Math.max(40, (flick.width - width) / 2)
            y: 18
            width: Math.min(920, flick.width - 80)
            spacing: 20

            Column {
                width: parent.width
                spacing: 6
                Text {
                    text: "设置"
                    color: theme.text
                    font.family: theme.fontFamily
                    font.pixelSize: 34
                    font.weight: Font.DemiBold
                    font.letterSpacing: -0.4
                }
                Text {
                    text: "个人资料、外观、聊天、服务器与数据管理"
                    color: theme.muted
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                }
            }

            // ---------------- profile ----------------
            SettingsCard {
                title: "个人资料"

                Row {
                    width: parent.width
                    spacing: 16

                    Image {
                        width: 64; height: 64
                        sourceSize.width: 64; sourceSize.height: 64
                        source: bridge.avatarUrl("__draft__", false) + "?v=" + bridge.avatarRevision
                    }

                    Column {
                        width: parent.width - 80
                        spacing: 8

                        Text {
                            text: "账号：" + (bridge.myId.length ? bridge.myId : "未登录")
                            color: theme.subText
                            font.family: theme.fontFamily
                            font.pixelSize: 14
                        }

                        Row {
                            width: parent.width
                            spacing: 8
                            Text {
                                width: 44
                                anchors.verticalCenter: parent.verticalCenter
                                text: "昵称"
                                color: theme.subText
                                font.family: theme.fontFamily
                                font.pixelSize: 13
                            }
                            TextField {
                                id: nickField
                                width: parent.width - 52
                                height: 44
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
                            height: 40
                            spacing: 8
                            Text {
                                width: 44
                                anchors.verticalCenter: parent.verticalCenter
                                text: "分组"
                                color: theme.subText
                                font.family: theme.fontFamily
                                font.pixelSize: 13
                            }
                            Dropdown {
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.max(120, parent.width - 44 - newGroupBtn.width - 16)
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
                                height: 36; padH: 16; minWidth: 108; fontSize: 13
                                kind: "ghost"
                                text: "新建分组"
                                onClicked: settingsPage.openPrompt("新建分组", "分组名称", "", false, function(t) {
                                    if (t && t.trim().length) {
                                        bridge.createContactGroup(t.trim())
                                    }
                                })
                            }
                        }
                    }
                }

                Item {
                    width: parent.width
                    height: 36
                    Text {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: "选择头像"
                        color: theme.subText
                        font.family: theme.fontFamily
                        font.pixelSize: 14
                    }
                    Row {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8
                        AppButton {
                            height: 36; padH: 16; minWidth: 108; fontSize: 13; kind: "ghost"; text: "上传图片…"
                            onClicked: avatarDialog.open()
                        }
                        AppButton {
                            height: 36; padH: 16; minWidth: 108; fontSize: 13; kind: "ghost"; text: "恢复默认"
                            onClicked: {
                                settingsPage.draftAvatar = ""
                                settingsPage.dirty = true
                                settingsPage.updatePreview()
                            }
                        }
                    }
                }

                Grid {
                    columns: 8
                    spacing: 8
                    Repeater {
                        model: bridge.presetAvatarList
                        delegate: Rectangle {
                            width: 50; height: 50
                            radius: 25
                            color: "transparent"
                            border.width: settingsPage.draftAvatar === modelData.id ? 2 : 0
                            border.color: theme.accent

                            Image {
                                anchors.centerIn: parent
                                width: 44; height: 44
                                sourceSize.width: 44; sourceSize.height: 44
                                source: bridge.avatarUrl(modelData.id, false) + "?v=" + bridge.avatarRevision
                            }
                            MouseArea {
                                anchors.fill: parent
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
                        height: 36; padH: 18; minWidth: 120; fontSize: 13; kind: "primary"; text: "保存个人资料"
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

            // ---------------- appearance ----------------
            SettingsCard {
                title: "外观"

                Item {
                    width: parent.width
                    height: 38
                    Text {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: "外观模式"
                        color: theme.text
                        font.family: theme.fontFamily
                        font.pixelSize: 14
                    }

                    Rectangle {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: 176; height: 36; radius: 18
                        color: theme.panelBg
                        border.width: 1
                        border.color: theme.border

                        Row {
                            anchors.centerIn: parent
                            spacing: 4
                            Repeater {
                                model: [{ id: "light", label: "浅色" }, { id: "dark", label: "深色" }]
                                delegate: Rectangle {
                                    width: 82; height: 28; radius: 14
                                    readonly property bool active: (modelData.id === "dark") === theme.dark
                                    color: active ? theme.cardBg : "transparent"
                                    border.width: active ? 1 : 0
                                    border.color: theme.accent
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: parent.active ? theme.accent : theme.muted
                                        font.family: theme.fontFamily
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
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

                Item {
                    width: parent.width
                    height: 62
                    Text {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: "主题色"
                        color: theme.text
                        font.family: theme.fontFamily
                        font.pixelSize: 14
                    }
                    Row {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 10
                        Repeater {
                            model: [
                                { id: "green", name: "微信绿", color: "#07C160" },
                                { id: "blue", name: "经典蓝", color: "#0066CC" },
                                { id: "purple", name: "暮光紫", color: "#7C5CFF" },
                                { id: "orange", name: "活力橙", color: "#F5732C" },
                                { id: "rose", name: "玫瑰红", color: "#E94F86" }
                            ]
                            delegate: Item {
                                id: accentOption
                                width: 50
                                height: 56
                                readonly property bool selected: theme.accentId === modelData.id
                                Rectangle {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: 2
                                    width: 32; height: 32; radius: 16
                                    color: "transparent"
                                    border.width: accentOption.selected ? 2 : 0
                                    border.color: modelData.color
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: 24; height: 24; radius: 12
                                        color: modelData.color
                                        Icon {
                                            visible: accentOption.selected
                                            anchors.centerIn: parent
                                            name: "check"
                                            color: "#FFFFFF"
                                            size: 13
                                        }
                                    }
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: 38
                                    text: modelData.name
                                    color: accentOption.selected ? theme.accent : theme.muted
                                    font.family: theme.fontFamily
                                    font.pixelSize: 11
                                    font.weight: accentOption.selected ? Font.DemiBold : Font.Normal
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: bridge.applyAccentColor(modelData.id)
                                }
                            }
                        }
                    }
                }
            }

            // ---------------- chat ----------------
            SettingsCard {
                title: "聊天"

                Check {
                    label: "按 Enter 发送消息（Shift+Enter 换行）"
                    checked: bridge.enterSends
                    onToggled: function(v) { bridge.setEnterSends(v) }
                }
                Check {
                    label: "关闭窗口时最小化到托盘"
                    checked: bridge.closeToTray
                    onToggled: function(v) { bridge.setCloseToTray(v) }
                }
                Check {
                    label: "收到新消息时显示系统通知"
                    checked: bridge.notifications
                    onToggled: function(v) { bridge.setNotifications(v) }
                }
            }

            // ---------------- server ----------------
            SettingsCard {
                title: "服务器"

                Text {
                    width: parent.width
                    text: bridge.settingsServer.length ? bridge.settingsServer : "未设置"
                    color: theme.subText
                    font.family: theme.fontFamily
                    font.pixelSize: 14
                    wrapMode: Text.WrapAnywhere
                }
                AppButton {
                    height: 36; padH: 16; minWidth: 108; fontSize: 13; kind: "ghost"; text: "切换服务器"
                    onClicked: bridge.sendToast("请退出登录后，在登录页选择新服务器", 0)
                }
            }

            // ---------------- data ----------------
            SettingsCard {
                title: "数据管理"

                Text {
                    width: parent.width
                    text: "当前账号存储目录：" + (bridge.dataDir.length ? bridge.dataDir : "加载中…")
                    color: theme.subText
                    font.family: theme.fontFamily
                    font.pixelSize: 14
                    wrapMode: Text.WrapAnywhere
                }
                Row {
                    spacing: 8
                    AppButton { height: 36; padH: 16; minWidth: 112; fontSize: 13; kind: "ghost"; text: "打开数据目录"; onClicked: bridge.openDataDir() }
                    AppButton { height: 36; padH: 16; minWidth: 126; fontSize: 13; kind: "ghost"; text: "导出身份密钥备份"; onClicked: exportDialog.open() }
                    AppButton { height: 36; padH: 16; minWidth: 112; fontSize: 13; kind: "ghost"; text: "导入备份"; onClicked: importDialog.open() }
                }
                Row {
                    spacing: 8
                    AppButton { height: 36; padH: 16; minWidth: 138; fontSize: 13; kind: "ghost"; text: "导出完整迁移备份…"; onClicked: exportMigrationDialog.open() }
                    AppButton { height: 36; padH: 16; minWidth: 138; fontSize: 13; kind: "ghost"; text: "上传完整迁移备份"; onClicked: settingsPage.openPrompt("上传完整迁移备份", "设置独立备份密码（至少 8 位）", "", true, function(pass) { bridge.uploadMigrationBackup(pass, true) }) }
                    AppButton { height: 36; padH: 16; minWidth: 118; fontSize: 13; kind: "ghost"; text: "从服务器恢复…"; onClicked: settingsPage.openPrompt("从服务器恢复迁移备份", "输入备份密码（覆盖本地数据前会自动备份）", "", true, function(pass) { bridge.restoreMigrationBackupFromServer(bridge.myId, pass) }) }
                }
                Text {
                    width: parent.width
                    text: "身份密钥备份仅保存身份私钥，用于兼容旧版 .lanwx；完整迁移备份额外包含 SPK/OPK、Double Ratchet 会话、群组密钥、本地数据库密钥与本地聊天快照，用于换机恢复历史消息。"
                    color: theme.muted
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                Text {
                    width: parent.width
                    text: "备份密码独立于登录密码，只在本地用于加密备份；服务器只存储密文。备份密码遗忘后无法恢复，服务器也无法帮助找回。"
                    color: theme.danger
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                Text {
                    width: parent.width
                    text: "聊天数据库（chat_data）与收发文件（chat_files）按账号分目录保存在文档/lanchat下；恢复完整迁移备份前会自动将原 chat_data 备份到数据目录的 _restore_backups 下以便回滚。"
                    color: theme.muted
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }

            // ---------------- account ----------------
            SettingsCard {
                title: "账号"
                AppButton {
                    height: 36; padH: 16; minWidth: 108; fontSize: 13; kind: "danger"; text: "退出登录"
                    onClicked: bridge.logout()
                }
            }

            Text {
                text: bridge.versionText
                color: theme.muted
                font.family: theme.fontFamily
                font.pixelSize: 12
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
        width: 400
        height: 230
        modal: true
        x: (settingsPage.width - width) / 2
        y: (settingsPage.height - height) / 2
        padding: 24
        closePolicy: Popup.CloseOnEscape
        onOpened: promptInput.input.forceActiveFocus()
        Overlay.modal: Rectangle { color: "#66000000" }
        background: DialogSurface { radius: 18 }

        contentItem: Column {
            spacing: 10
            Text {
                id: promptTitle
                color: theme.text
                font.family: theme.fontFamily
                font.pixelSize: 19
                font.weight: Font.DemiBold
            }
            Text {
                id: promptLabel
                color: theme.muted
                font.family: theme.fontFamily
                font.pixelSize: 12
            }
            TextField {
                id: promptInput
                width: parent.width
                height: 42
                onAccepted: promptOk.clicked()
            }
            Text {
                id: promptError
                color: theme.danger
                font.family: theme.fontFamily
                font.pixelSize: 12
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton { height: 34; padH: 14; fontSize: 13; kind: "ghost"; text: "取消"; onClicked: promptDlg.close() }
                AppButton {
                    id: promptOk
                    height: 34; padH: 16; fontSize: 13; kind: "primary"; text: "确定"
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
