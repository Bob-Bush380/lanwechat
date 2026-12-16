import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Window
import "components"

Item {
    id: mainShell
    anchors.fill: parent
    property int page: 0
    property string lastConvId: ""

    // -------- prompt / confirm shared dialogs --------
    property var promptCallback: null
    property var confirmCallback: null
    property bool promptPassword: false

    // search
    property bool searchOpen: false
    property string searchText: ""
    property string searchTab: "all"
    property var searchModel: []

    // chat info
    property bool chatInfoOpen: false
    property bool chatInfoPin: false
    property bool chatInfoMute: false

    // group
    property bool groupInfoOpen: false
    property string activeGroupConvId: ""
    property string groupSelectedMember: ""
    property bool groupAddOpen: false
    property var groupAddCandidates: []
    property var groupAddSelected: ({})

    // group create
    property bool groupCreateOpen: false
    property string groupCreateQuery: ""
    property var groupCreateSelected: ({})

    // add contact
    property bool addContactOpen: false
    property var addContactResults: []

    // chat files
    property bool chatFilesOpen: false
    property string chatFilesTargetConv: ""
    property bool chatFilesScopeCurrent: true
    property string chatFilesFilterKind: "all"
    property string chatFilesQuery: ""
    property string chatFilesSaveAid: ""

    // forward
    property bool forwardOpen: false
    property string forwardPath: ""

    // image viewer
    property bool viewerOpen: false
    property var viewerItems: []
    property int viewerIndex: 0
    property string viewerTitle: ""
    property var viewerCurrent: null
    property real viewerZoom: 1.0
    property real viewerRotation: 0
    property real viewerPanX: 0
    property real viewerPanY: 0

    // print
    property bool printOpen: false
    property string printPath: ""
    property int printCopies: 1
    property bool printLandscape: false
    property string printPaper: "A4"
    property bool printAutoFill: false
    property bool printAutoRotate: true

    property string saveAid: ""
    property var shotWindow: null
    property bool screenshotPending: false

    function goPage(index) { page = index }
    function stageExternalFile(path) {
        page = 0
        chatsPage.stageExternalFile(path)
    }

    function askText(title, label, initial, password, cb) {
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

    function askConfirm(title, text, confirmLabel, cb) {
        confirmTitle.text = title
        confirmText.text = text
        confirmOk.text = confirmLabel || "确定"
        confirmCallback = cb
        confirmDlg.open()
    }

    function openSearch() {
        searchOpen = true
        searchTab = "all"
        searchInput.text = ""
        bridge.searchChanged("")
        searchInput.input.forceActiveFocus()
    }

    function openChatInfo(convId, isGroup) {
        if (isGroup) { openGroupInfo(convId); return }
        bridge.requestChatInfo(convId)
        chatInfoPin = bridge.chatInfo.pinned === true
        chatInfoMute = bridge.chatInfo.muted === true
        chatInfoOpen = true
    }

    function openGroupInfo(convId) {
        activeGroupConvId = convId
        groupSelectedMember = ""
        bridge.requestGroupInfo(convId)
        groupInfoOpen = true
    }

    function openGroupCreate() {
        groupCreateQuery = ""
        groupCreateSelected = ({})
        groupNameInput.text = ""
        groupSearchInput.text = ""
        groupCreateOpen = true
        groupNameInput.input.forceActiveFocus()
    }

    function openAddContact() {
        addContactOpen = true
        addContactId.text = ""
        addContactNick.text = ""
        addSearchInput.text = ""
        bridge.directorySearch("")
    }

    function openChatFiles(convId) {
        if (!convId || convId.length === 0) return
        chatFilesTargetConv = convId
        chatFilesScopeCurrent = true
        chatFilesFilterKind = "all"
        chatFilesQuery = ""
        chatFilesSearch.text = ""
        bridge.setChatFilesFilter("all", "")
        bridge.loadChatFiles(convId, true)
        chatFilesOpen = true
    }

    function openForward(path) {
        forwardPath = path
        bridge.prepareForwardTargets()
        forwardOpen = true
    }

    function openPrint(path) {
        printPath = path
        printCopies = 1
        printLandscape = false
        printPaper = "A4"
        printAutoFill = false
        printAutoRotate = true
        printOpen = true
    }

    function openViewer(items, index, title) {
        viewerItems = items
        viewerIndex = Math.max(0, Math.min(items.length - 1, index))
        viewerTitle = title || ""
        viewerZoom = 1.0
        viewerRotation = 0
        viewerPanX = 0
        viewerPanY = 0
        viewerCurrent = viewerItems[viewerIndex] || null
        viewerOpen = true
        viewerRoot.forceActiveFocus()
    }

    function viewerGo(delta) {
        if (viewerItems.length === 0) return
        viewerIndex = (viewerIndex + delta + viewerItems.length) % viewerItems.length
        viewerCurrent = viewerItems[viewerIndex]
        viewerZoom = 1.0
        viewerRotation = 0
        viewerPanX = 0
        viewerPanY = 0
    }

    function countSearchCategory(cat) {
        var n = 0
        for (var i = 0; i < bridge.searchResults.length; ++i)
            if (bridge.searchResults[i].category === cat && bridge.searchResults[i].kind !== "header") ++n
        return n
    }

    function rebuildSearchView() {
        var out = []
        for (var i = 0; i < bridge.searchResults.length; ++i) {
            var it = bridge.searchResults[i]
            if (searchTab === "all" || it.category === searchTab) out.push(it)
        }
        searchModel = out
    }

    function rebuildGroupAddCandidates() {
        var src = bridge.groupMemberCandidates(activeGroupConvId)
        var out = []
        for (var i = 0; i < src.length; ++i) out.push(src[i])
        groupAddCandidates = out
    }


    onChatInfoOpenChanged: { if (chatInfoOpen) chatInfoDlg.open(); else chatInfoDlg.close() }
    onGroupInfoOpenChanged: { if (groupInfoOpen) groupInfoDlg.open(); else groupInfoDlg.close() }
    onGroupAddOpenChanged: { if (groupAddOpen) groupAddDlg.open(); else groupAddDlg.close() }
    onGroupCreateOpenChanged: { if (groupCreateOpen) groupCreateDlg.open(); else groupCreateDlg.close() }
    onAddContactOpenChanged: { if (addContactOpen) addContactDlg.open(); else addContactDlg.close() }
    onChatFilesOpenChanged: { if (chatFilesOpen) chatFilesDlg.open(); else chatFilesDlg.close() }
    onForwardOpenChanged: { if (forwardOpen) forwardDlg.open(); else forwardDlg.close() }
    onPrintOpenChanged: { if (printOpen) printDlg.open(); else printDlg.close() }

    Shortcut { sequence: "Ctrl+F"; onActivated: mainShell.openSearch() }
    Shortcut { sequence: "Ctrl+Alt+A"; onActivated: bridge.startScreenshot() }

    // -------- top bar --------
    Column {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            id: topBar
            width: parent.width
            height: 44
            color: "#000000"

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                onPressed: Window.window.startSystemMove()
                onDoubleClicked: bridge.toggleMaximize()
            }

            Row {
                x: 18
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                Rectangle {
                    width: 22; height: 22; radius: 6
                    color: theme.accent
                    Icon { anchors.centerIn: parent; name: "chat"; color: "#FFFFFF"; size: 14 }
                }
                Text {
                    text: "邻犀"
                    color: "#FFFFFF"
                    font.family: theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "局域网 · 端到端加密"
                    color: theme.onTopBarMuted
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                }
            }

            Row {
                anchors.right: parent.right
                anchors.top: parent.top
                height: 44

                Rectangle {
                    width: 46; height: 44
                    color: pinMouse.containsMouse ? "#24FFFFFF" : "transparent"
                    Icon { anchors.centerIn: parent; name: bridge.alwaysOnTop ? "pin-filled" : "pin"; color: bridge.alwaysOnTop ? "#2997FF" : "#CCCCCC"; size: 15 }
                    MouseArea { id: pinMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: bridge.setAlwaysOnTop(!bridge.alwaysOnTop) }
                }
                Rectangle {
                    width: 46; height: 44
                    color: minMouse.containsMouse ? "#24FFFFFF" : "transparent"
                    Icon { anchors.centerIn: parent; name: "minus"; color: "#CCCCCC"; size: 15 }
                    MouseArea { id: minMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: bridge.minimizeWindow() }
                }
                Rectangle {
                    width: 46; height: 44
                    color: maxMouse.containsMouse ? "#24FFFFFF" : "transparent"
                    Icon { anchors.centerIn: parent; name: Window.window.visibility === Window.Maximized ? "restore" : "maximize"; color: "#CCCCCC"; size: 15 }
                    MouseArea { id: maxMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: bridge.toggleMaximize() }
                }
                Rectangle {
                    width: 46; height: 44
                    color: closeMouse.containsMouse ? "#D70015" : "transparent"
                    Icon { anchors.centerIn: parent; name: "close"; color: "#CCCCCC"; size: 15 }
                    MouseArea {
                        id: closeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (bridge.closeToTray && bridge.trayAvailable && Window.window.visible) {
                                Window.window.hide()
                            } else {
                                bridge.quitApp()
                            }
                        }
                    }
                }
            }
        }

        Row {
            width: parent.width
            height: parent.height - 44
            spacing: 0

            // -------- nav rail --------
            Rectangle {
                width: 76
                height: parent.height
                color: theme.sidebarBg

                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: theme.border }

                Column {
                    x: 0
                    y: 16
                    width: parent.width
                    spacing: 10

                    Image {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 40; height: 40
                        sourceSize.width: 40; sourceSize.height: 40
                        source: bridge.avatarUrl(bridge.myId, false) + "?v=" + bridge.avatarRevision
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: profileMenu.open()
                        }
                    }

                    Item { width: 1; height: 4 }

                    Repeater {
                        model: [
                            { idx: 0, icon: "chat", active: "chat-filled", tip: "聊天" },
                            { idx: 1, icon: "contacts", active: "contacts-filled", tip: "通讯录" },
                            { idx: 2, icon: "folder", active: "folder-filled", tip: "聊天文件" }
                        ]
                        delegate: Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 44; height: 44; radius: 14
                            color: mainShell.page === modelData.idx ? theme.accentSoft
                                                                    : (navMouse.containsMouse ? theme.hoverBg : "transparent")
                            Icon {
                                anchors.centerIn: parent
                                name: mainShell.page === modelData.idx ? modelData.active : modelData.icon
                                color: mainShell.page === modelData.idx ? theme.accent : theme.muted
                                size: 22
                            }
                            Rectangle {
                                visible: modelData.idx === 0 && bridge.totalUnread > 0
                                width: badgeText.implicitWidth + 10
                                height: 16
                                radius: 8
                                x: 26; y: 2
                                color: theme.badge
                                border.width: 1.5
                                border.color: theme.sidebarBg
                                Text {
                                    id: badgeText
                                    anchors.centerIn: parent
                                    text: bridge.totalUnread > 99 ? "99+" : String(bridge.totalUnread)
                                    color: "#FFFFFF"
                                    font.family: theme.fontFamily
                                    font.pixelSize: 9
                                    font.weight: Font.DemiBold
                                }
                            }
                            MouseArea {
                                id: navMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: mainShell.page = modelData.idx
                            }
                        }
                    }

                    Item { width: 1; height: Math.max(0, mainShell.height - 44 - 16 - 40 - 4 - 3 * 54 - 70) }

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 44; height: 44; radius: 14
                        color: mainShell.page === 3 ? theme.accentSoft : (setMouse.containsMouse ? theme.hoverBg : "transparent")
                        Icon { anchors.centerIn: parent; name: mainShell.page === 3 ? "settings-filled" : "settings"; color: mainShell.page === 3 ? theme.accent : theme.muted; size: 22 }
                        MouseArea { id: setMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: mainShell.page = 3 }
                    }

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 8; height: 8; radius: 4
                        color: bridge.connectionOk ? theme.accent : theme.muted
                    }
                }
            }

            // -------- content --------
            Rectangle {
                width: parent.width - 76
                height: parent.height
                color: theme.windowBg

                Column {
                    anchors.fill: parent
                    spacing: 0

                    Text {
                        width: parent.width
                        height: visible ? 24 : 0
                        visible: !bridge.connectionOk && bridge.connectionBannerText.length > 0
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        text: bridge.connectionBannerText
                        color: (text.indexOf("失败") >= 0 || text.indexOf("断线") >= 0) ? theme.danger : theme.accent
                        font.family: theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    Item {
                        width: parent.width
                        height: parent.height - (bridge.connectionOk || bridge.connectionBannerText.length === 0 ? 0 : 24)

                        ChatsPage { id: chatsPage; anchors.fill: parent; visible: mainShell.page === 0; host: mainShell }
                        ContactsPage { id: contactsPage; anchors.fill: parent; visible: mainShell.page === 1; host: mainShell }
                        FilesPage { id: filesPage; anchors.fill: parent; visible: mainShell.page === 2; host: mainShell }
                        SettingsPage { id: settingsPage; anchors.fill: parent; visible: mainShell.page === 3; host: mainShell }
                    }
                }
            }
        }
    }

    // profile menu
    Popup {
        id: profileMenu
        x: 68
        y: mainShell.height - 280
        width: 210
        padding: 6
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: Rectangle { color: theme.cardBg; border.width: 1; border.color: theme.border; radius: 12 }
        contentItem: Column {
            spacing: 2
            Text {
                x: 10; height: 34
                verticalAlignment: Text.AlignVCenter
                width: 190
                text: (bridge.myNick || bridge.myId) + "  (" + bridge.myId + ")"
                color: theme.muted
                font.family: theme.fontFamily
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            Rectangle { width: parent.width; height: 1; color: theme.divider }
            Repeater {
                model: [
                    { label: "编辑个人资料 / 分组", action: "profile" },
                    { label: "切换浅色/深色主题", action: "theme" },
                    { label: "退出登录", action: "logout" },
                    { label: "退出程序", action: "quit" }
                ]
                delegate: Rectangle {
                    width: 190; height: 34; radius: 8
                    color: pmMouse.containsMouse ? theme.accent : "transparent"
                    Text {
                        anchors.left: parent.left; anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.label
                        color: pmMouse.containsMouse ? "#FFFFFF" : theme.text
                        font.family: theme.fontFamily
                        font.pixelSize: 14
                    }
                    MouseArea {
                        id: pmMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            profileMenu.close()
                            if (modelData.action === "profile") mainShell.page = 3
                            else if (modelData.action === "theme") bridge.toggleTheme()
                            else if (modelData.action === "logout") bridge.logout()
                            else if (modelData.action === "quit") bridge.quitApp()
                        }
                    }
                }
            }
        }
    }

    // -------- generic prompt --------
    Popup {
        id: promptDlg
        width: 400
        height: 220
        modal: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 24
        closePolicy: Popup.CloseOnEscape
        Overlay.modal: Rectangle { color: "#66000000" }
        background: Rectangle { color: theme.cardBg; border.width: 1; border.color: theme.border; radius: 18 }
        contentItem: Column {
            spacing: 10
            Text { id: promptTitle; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 19; font.weight: Font.DemiBold }
            Text { id: promptLabel; color: theme.muted; font.family: theme.fontFamily; font.pixelSize: 12 }
            TextField { id: promptInput; width: parent.width; height: 42; onAccepted: promptOk.clicked() }
            Text { id: promptError; color: theme.danger; font.family: theme.fontFamily; font.pixelSize: 12 }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton { height: 34; padH: 14; fontSize: 13; kind: "ghost"; text: "取消"; onClicked: promptDlg.close() }
                AppButton {
                    id: promptOk
                    height: 34; padH: 16; fontSize: 13; kind: "primary"; text: "确定"
                    onClicked: {
                        var t = promptInput.text
                        if (mainShell.promptPassword && t.length < 8) { promptError.text = "口令至少 8 位"; return }
                        if (!mainShell.promptPassword && t.trim().length === 0) { promptError.text = "不能为空"; return }
                        var cb = mainShell.promptCallback
                        promptDlg.close()
                        if (cb) cb(t)
                    }
                }
            }
        }
    }

    // -------- generic confirm --------
    Popup {
        id: confirmDlg
        width: 380
        height: 200
        modal: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 24
        closePolicy: Popup.CloseOnEscape
        Overlay.modal: Rectangle { color: "#66000000" }
        background: Rectangle { color: theme.cardBg; border.width: 1; border.color: theme.border; radius: 18 }
        contentItem: Column {
            spacing: 10
            Text { id: confirmTitle; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 19; font.weight: Font.DemiBold }
            Text { id: confirmText; width: parent.width; color: theme.subText; font.family: theme.fontFamily; font.pixelSize: 13; wrapMode: Text.WordWrap }
            Item { width: 1; height: 4 }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton { height: 34; padH: 14; fontSize: 13; kind: "ghost"; text: "取消"; onClicked: confirmDlg.close() }
                AppButton {
                    id: confirmOk
                    height: 34; padH: 16; fontSize: 13; kind: "danger"; text: "确定"
                    onClicked: {
                        var cb = mainShell.confirmCallback
                        confirmDlg.close()
                        if (cb) cb()
                    }
                }
            }
        }
    }

    // -------- search overlay --------
    Item {
        anchors.fill: parent
        visible: mainShell.searchOpen
        z: 80

        Rectangle { anchors.fill: parent; color: "#80000000" }
        MouseArea { anchors.fill: parent; onClicked: mainShell.searchOpen = false }

        Rectangle {
            x: (parent.width - width) / 2
            y: 48
            width: Math.min(720, parent.width - 120)
            height: Math.min(600, parent.height - 100)
            radius: 18
            color: theme.cardBg
            border.width: 1
            border.color: theme.border

            MouseArea { anchors.fill: parent }

            Column {
                anchors.fill: parent
                anchors.margins: 2
                spacing: 0

                Item {
                    width: parent.width
                    height: 58
                    Text { x: 22; anchors.verticalCenter: parent.verticalCenter; text: "搜索"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 21; font.weight: Font.DemiBold }
                    IconButton { anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter; icon: "close"; iconColor: theme.subText; size: 32; iconSize: 15; onClicked: mainShell.searchOpen = false }
                }

                TextField {
                    id: searchInput
                    x: 20
                    width: parent.width - 40
                    height: 42
                    placeholder: "搜索联系人、群聊、消息与文件"
                    Keys.onEscapePressed: mainShell.searchOpen = false
                    Connections {
                        target: searchInput.input
                        function onTextChanged() {
                            mainShell.searchText = searchInput.text
                            searchTimer.restart()
                        }
                    }
                }

                Row {
                    x: 20
                    y: 112
                    spacing: 6
                    Repeater {
                        model: [
                            { id: "all", label: "全部" },
                            { id: "contacts", label: "联系人" },
                            { id: "groups", label: "群聊" },
                            { id: "messages", label: "消息" },
                            { id: "files", label: "文件" }
                        ]
                        delegate: Rectangle {
                            width: tabLabel.implicitWidth + 24
                            height: 28; radius: 14
                            color: mainShell.searchTab === modelData.id ? theme.accentSoft : theme.searchBg
                            border.width: 1
                            border.color: mainShell.searchTab === modelData.id ? theme.accent : "transparent"
                            Text {
                                id: tabLabel
                                anchors.centerIn: parent
                                text: modelData.id === "all" ? "全部"
                                      : (modelData.label + (mainShell.countSearchCategory(modelData.id) > 0 ? " " + mainShell.countSearchCategory(modelData.id) : ""))
                                color: mainShell.searchTab === modelData.id ? theme.accent : theme.muted
                                font.family: theme.fontFamily
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: { mainShell.searchTab = modelData.id; mainShell.rebuildSearchView() }
                            }
                        }
                    }
                }

                ListView {
                    x: 12
                    y: 148
                    width: parent.width - 24
                    height: parent.height - 160
                    clip: true
                    model: mainShell.searchModel
                    spacing: 2
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: Item {
                        width: searchList.width
                        height: modelData.kind === "header" ? 28 : 52

                        Text {
                            visible: modelData.kind === "header"
                            x: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.kind === "header" ? modelData.title : ""
                            color: theme.muted
                            font.family: theme.fontFamily
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }

                        Rectangle {
                            visible: modelData.kind !== "header"
                            anchors.fill: parent
                            anchors.leftMargin: 4
                            anchors.rightMargin: 4
                            radius: 11
                            color: srMouse.containsMouse ? theme.hoverBg : "transparent"

                            Rectangle {
                                id: srIconBox
                                x: 8
                                anchors.verticalCenter: parent.verticalCenter
                                width: 36; height: 36; radius: 16
                                color: theme.accentSoft
                                visible: modelData.kind === "message" || modelData.kind === "file"
                                Icon {
                                    anchors.centerIn: parent
                                    name: modelData.kind === "file" ? "file" : (modelData.isGroup ? "chat" : "chat")
                                    color: theme.accent
                                    size: 18
                                }
                            }
                            Image {
                                visible: modelData.kind === "contact" || modelData.kind === "group"
                                x: 8
                                anchors.verticalCenter: parent.verticalCenter
                                width: 36; height: 36
                                sourceSize.width: 36; sourceSize.height: 36
                                source: bridge.avatarUrl(modelData.avatarKey || "", modelData.isGroup === true) + "?v=" + bridge.avatarRevision
                            }
                            Column {
                                anchors.left: parent.left
                                anchors.leftMargin: 54
                                anchors.right: parent.right
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2
                                Text {
                                    width: parent.width
                                    text: modelData.title || ""
                                    color: theme.text
                                    font.family: theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }
                                Text {
                                    width: parent.width
                                    text: modelData.subtitle || ""
                                    color: theme.subText
                                    font.family: theme.fontFamily
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                            }
                            MouseArea {
                                id: srMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                enabled: modelData.kind !== "header"
                                onClicked: {
                                    bridge.openSearchResult(modelData)
                                    mainShell.searchOpen = false
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Timer { id: searchTimer; interval: 220; onTriggered: bridge.searchChanged(mainShell.searchText) }

    // -------- chat info dialog --------
    Popup {
        id: chatInfoDlg
        width: 360
        height: 360
        modal: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 22
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: mainShell.chatInfoOpen = false
        Overlay.modal: Rectangle { color: "#66000000" }
        background: Rectangle { color: theme.cardBg; border.width: 1; border.color: theme.border; radius: 18 }
        contentItem: Column {
            spacing: 12
            Row {
                spacing: 12
                Image {
                    width: 48; height: 48
                    sourceSize.width: 48; sourceSize.height: 48
                    source: bridge.avatarUrl(bridge.chatInfo.peerId || "", false) + "?v=" + bridge.avatarRevision
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text { text: bridge.chatInfo.title || ""; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 16; font.weight: Font.DemiBold }
                    Text { visible: (bridge.chatInfo.peerId || "").length > 0; text: "账号：" + (bridge.chatInfo.peerId || ""); color: theme.subText; font.family: theme.fontFamily; font.pixelSize: 12 }
                }
            }
            Row {
                spacing: 8
                AppButton { height: 34; padH: 12; fontSize: 12; kind: "ghost"; text: "查找聊天内容"; onClicked: { mainShell.chatInfoOpen = false; mainShell.openSearch() } }
                AppButton { height: 34; padH: 12; fontSize: 12; kind: "ghost"; text: "聊天文件"; onClicked: { var c = bridge.chatInfo.convId; mainShell.chatInfoOpen = false; mainShell.openChatFiles(c) } }
            }
            Check {
                label: "置顶聊天"
                checked: mainShell.chatInfoPin
                onToggled: function(v) {
                    mainShell.chatInfoPin = v
                    bridge.setConversationFlags(bridge.chatInfo.convId, mainShell.chatInfoPin, mainShell.chatInfoMute)
                }
            }
            Check {
                label: "消息免打扰"
                checked: mainShell.chatInfoMute
                onToggled: function(v) {
                    mainShell.chatInfoMute = v
                    bridge.setConversationFlags(bridge.chatInfo.convId, mainShell.chatInfoPin, mainShell.chatInfoMute)
                }
            }
            Item { width: 1; height: 20 }
            Row {
                width: parent.width
                AppButton {
                    height: 34; padH: 14; fontSize: 12; kind: "danger"; text: "删除会话"
                    onClicked: {
                        var c = bridge.chatInfo.convId
                        mainShell.chatInfoOpen = false
                        bridge.deleteConversation(c)
                    }
                }
                Item { width: parent.width - 190; height: 1 }
                AppButton { height: 34; padH: 14; fontSize: 12; kind: "ghost"; text: "关闭"; onClicked: mainShell.chatInfoOpen = false }
            }
        }
    }

    // -------- group info dialog --------
    Popup {
        id: groupInfoDlg
        width: 440
        height: 640
        modal: true
        x: (mainShell.width - width) / 2
        y: Math.max(12, (mainShell.height - height) / 2)
        padding: 22
        closePolicy: Popup.CloseOnEscape
        onClosed: {
            mainShell.groupInfoOpen = false
            mainShell.groupAddOpen = false
        }
        Overlay.modal: Rectangle { color: "#66000000" }
        background: Rectangle { color: theme.cardBg; border.width: 1; border.color: theme.border; radius: 18 }
        contentItem: Column {
            spacing: 10
            Row {
                width: parent.width
                Column {
                    width: parent.width - 44
                    spacing: 3
                    Text { width: parent.width; text: bridge.groupInfo.name || "群聊信息"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 26; font.weight: Font.DemiBold; elide: Text.ElideRight }
                    Text { text: (bridge.groupInfo.memberCount || 0) + " 人 · 群 ID " + (bridge.groupInfo.groupId || "").substring(0, 8); color: theme.subText; font.family: theme.fontFamily; font.pixelSize: 13 }
                }
                IconButton { icon: "close"; iconColor: theme.subText; size: 30; iconSize: 14; onClicked: mainShell.groupInfoOpen = false }
            }
            Text { text: "群公告"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 15; font.weight: Font.DemiBold }
            Text {
                width: parent.width
                text: (bridge.groupInfo.announcement || "").length ? bridge.groupInfo.announcement : "暂无公告"
                color: theme.subText
                font.family: theme.fontFamily
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Text { text: "成员"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 15; font.weight: Font.DemiBold }
            ListView {
                width: parent.width
                height: 210
                clip: true
                model: bridge.groupInfo.members || []
                spacing: 2
                delegate: Rectangle {
                    width: parent ? parent.width : 380
                    height: 46
                    radius: 10
                    color: mainShell.groupSelectedMember === modelData.userId ? theme.accentSoft
                           : (gmMouse.containsMouse ? theme.hoverBg : "transparent")
                    Image {
                        x: 6; anchors.verticalCenter: parent.verticalCenter
                        width: 32; height: 32
                        sourceSize.width: 32; sourceSize.height: 32
                        source: bridge.avatarUrl(modelData.avatarKey || "", false) + "?v=" + bridge.avatarRevision
                    }
                    Column {
                        anchors.left: parent.left; anchors.leftMargin: 48
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 1
                        Text { width: parent.width; text: modelData.name || ""; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 13; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        Text { width: parent.width; text: modelData.roleLabel + " · " + modelData.userId; color: theme.muted; font.family: theme.fontFamily; font.pixelSize: 11; elide: Text.ElideRight }
                    }
                    MouseArea {
                        id: gmMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: mainShell.groupSelectedMember = modelData.userId
                    }
                }
            }
            Row {
                spacing: 6
                AppButton { height: 32; padH: 12; fontSize: 12; kind: "ghost"; text: "添加成员"; onClicked: { mainShell.groupAddSelected = ({}); mainShell.rebuildGroupAddCandidates(); mainShell.groupAddOpen = true } }
                AppButton { height: 32; padH: 12; fontSize: 12; kind: "ghost"; text: "修改公告"; onClicked: mainShell.askText("修改群公告", "公告内容", bridge.groupInfo.announcement || "", false, function(t) { bridge.updateGroupAnnouncement(mainShell.activeGroupConvId, t) }) }
                AppButton { height: 32; padH: 12; fontSize: 12; kind: "ghost"; text: "我的群昵称"; onClicked: mainShell.askText("我的群昵称", "昵称", bridge.groupInfo.myAlias || "", false, function(t) { bridge.updateGroupAlias(mainShell.activeGroupConvId, t) }) }
            }
            Item {
                width: parent.width
                height: 32

                Row {
                    anchors.left: parent.left
                    height: parent.height
                    spacing: 8
                    AppButton {
                        visible: bridge.groupInfo.isOwner === true || bridge.groupInfo.canManage === true
                        enabled: mainShell.groupSelectedMember.length > 0 && mainShell.groupSelectedMember !== bridge.myId
                        height: 32; padH: 12; fontSize: 12; kind: "danger"; text: "移出成员"
                        onClicked: {
                            var id = mainShell.groupSelectedMember
                            if (id.length === 0) return
                            bridge.groupRemoveMember(mainShell.activeGroupConvId, id)
                            mainShell.groupSelectedMember = ""
                        }
                    }
                }
                Row {
                    anchors.right: parent.right
                    height: parent.height
                    spacing: 8
                    AppButton {
                        height: 32; padH: 12; fontSize: 12; kind: "danger"; text: "退出群聊"
                        onClicked: mainShell.askConfirm("退出群聊", "确定退出该群聊？", "退出", function() {
                            var c = mainShell.activeGroupConvId
                            mainShell.groupInfoOpen = false
                            bridge.groupLeave(c)
                        })
                    }
                    AppButton {
                        visible: bridge.groupInfo.isOwner === true
                        height: 32; padH: 12; fontSize: 12; kind: "danger"; text: "解散群聊"
                        onClicked: mainShell.askConfirm("解散群聊", "解散后所有成员将被移出，且无法恢复。确定解散？", "解散", function() {
                            var c = mainShell.activeGroupConvId
                            mainShell.groupInfoOpen = false
                            bridge.groupDissolve(c)
                        })
                    }
                }
            }
        }
    }

    // group add member picker
    Popup {
        id: groupAddDlg
        width: 360
        height: 430
        modal: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 20
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.groupAddOpen = false
        Overlay.modal: Rectangle { color: "#66000000" }
        background: Rectangle { color: theme.cardBg; border.width: 1; border.color: theme.border; radius: 16 }
        contentItem: Column {
            spacing: 10
            Row {
                width: parent.width
                Text { text: "添加成员"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 19; font.weight: Font.DemiBold }
                Item { width: parent.width - 60; height: 1 }
                IconButton { icon: "close"; iconColor: theme.subText; size: 28; iconSize: 13; onClicked: mainShell.groupAddOpen = false }
            }
            ListView {
                width: parent.width
                height: parent.height - 100
                clip: true
                model: mainShell.groupAddCandidates
                spacing: 2
                delegate: Rectangle {
                    width: parent ? parent.width : 320
                    height: 44; radius: 9
                    color: gaMouse.containsMouse ? theme.hoverBg : "transparent"
                    Check {
                        anchors.left: parent.left; anchors.leftMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        label: ""
                        checked: mainShell.groupAddSelected[modelData.userId] === true
                        onToggled: function(v) {
                            var m = {}
                            for (var k in mainShell.groupAddSelected) m[k] = mainShell.groupAddSelected[k]
                            m[modelData.userId] = v
                            mainShell.groupAddSelected = m
                        }
                    }
                    Text {
                        anchors.left: parent.left; anchors.leftMargin: 40
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: (modelData.title || modelData.userId) + "  @" + modelData.userId
                        color: theme.text
                        font.family: theme.fontFamily
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                    MouseArea {
                        id: gaMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        z: -1
                        onClicked: {
                            var m = {}
                            for (var k in mainShell.groupAddSelected) m[k] = mainShell.groupAddSelected[k]
                            m[modelData.userId] = !(m[modelData.userId] === true)
                            mainShell.groupAddSelected = m
                        }
                    }
                }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton { height: 34; padH: 14; fontSize: 13; kind: "ghost"; text: "取消"; onClicked: mainShell.groupAddOpen = false }
                AppButton {
                    height: 34; padH: 16; fontSize: 13; kind: "primary"; text: "添加"
                    onClicked: {
                        var ids = []
                        for (var k in mainShell.groupAddSelected) if (mainShell.groupAddSelected[k] === true) ids.push(k)
                        if (ids.length === 0) return
                        mainShell.groupAddOpen = false
                        bridge.groupAddMembers(mainShell.activeGroupConvId, ids)
                    }
                }
            }
        }
    }

    // -------- group create dialog --------
    Popup {
        id: groupCreateDlg
        width: 400
        height: 520
        modal: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 22
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.groupCreateOpen = false
        Overlay.modal: Rectangle { color: "#66000000" }
        background: Rectangle { color: theme.cardBg; border.width: 1; border.color: theme.border; radius: 18 }
        contentItem: Column {
            spacing: 10
            Text { text: "发起群聊"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 24; font.weight: Font.DemiBold }
            TextField { id: groupNameInput; width: parent.width; height: 42; placeholder: "群聊名称（默认：群聊）" }
            TextField {
                id: groupSearchInput
                width: parent.width; height: 40
                placeholder: "搜索联系人"
                Connections { target: groupSearchInput.input; function onTextChanged() { mainShell.groupCreateQuery = groupSearchInput.text } }
            }
            ListView {
                width: parent.width
                height: parent.height - 200
                clip: true
                model: bridge.contactsModel
                spacing: 2
                delegate: Item {
                    width: parent ? parent.width : 350
                    height: if (isHeader || isSelf) 0
                            else if (mainShell.groupCreateQuery.length > 0 && model.title.indexOf(mainShell.groupCreateQuery) < 0) 0
                            else 44
                    Rectangle {
                        anchors.fill: parent
                        radius: 9
                        color: gcMouse.containsMouse ? theme.hoverBg : "transparent"
                        Check {
                            anchors.left: parent.left; anchors.leftMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            label: ""
                            checked: mainShell.groupCreateSelected[model.userId] === true
                            onToggled: function(v) {
                                var m = {}
                                for (var k in mainShell.groupCreateSelected) m[k] = mainShell.groupCreateSelected[k]
                                m[model.userId] = v
                                mainShell.groupCreateSelected = m
                            }
                        }
                        Image {
                            x: 38; anchors.verticalCenter: parent.verticalCenter
                            width: 30; height: 30
                            sourceSize.width: 30; sourceSize.height: 30
                            source: bridge.avatarUrl(model.avatarKey || model.userId, false) + "?v=" + bridge.avatarRevision
                        }
                        Text {
                            anchors.left: parent.left; anchors.leftMargin: 76
                            anchors.right: parent.right; anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: model.title || model.userId
                            color: theme.text
                            font.family: theme.fontFamily
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: gcMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            z: -1
                            onClicked: {
                                var m = {}
                                for (var k in mainShell.groupCreateSelected) m[k] = mainShell.groupCreateSelected[k]
                                m[model.userId] = !(m[model.userId] === true)
                                mainShell.groupCreateSelected = m
                            }
                        }
                    }
                }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton { height: 36; padH: 16; fontSize: 13; kind: "ghost"; text: "取消"; onClicked: mainShell.groupCreateOpen = false }
                AppButton {
                    height: 36; padH: 18; fontSize: 13; kind: "primary"; text: "创建"
                    onClicked: {
                        var ids = []
                        for (var k in mainShell.groupCreateSelected) if (mainShell.groupCreateSelected[k] === true) ids.push(k)
                        var name = groupNameInput.text.trim()
                        mainShell.groupCreateOpen = false
                        bridge.createGroup(name, ids)
                    }
                }
            }
        }
    }

    // -------- add contact dialog --------
    Popup {
        id: addContactDlg
        width: 450
        height: 500
        modal: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 24
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.addContactOpen = false
        Overlay.modal: Rectangle { color: "#66000000" }
        background: Rectangle { color: theme.cardBg; border.width: 1; border.color: theme.border; radius: 18 }
        contentItem: Column {
            spacing: 10
            Text { text: "添加联系人"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 26; font.weight: Font.DemiBold }
            Text { text: "搜索同一局域网内的用户，或直接输入对方 ID。"; color: theme.muted; font.family: theme.fontFamily; font.pixelSize: 12 }
            Row {
                width: parent.width
                spacing: 8
                TextField {
                    id: addSearchInput
                    width: parent.width - 82
                    height: 40
                    placeholder: "搜索用户 ID 或昵称"
                    onAccepted: bridge.directorySearch(addSearchInput.text)
                    Connections { target: addSearchInput.input; function onTextChanged() { addSearchTimer.restart() } }
                }
                AppButton { height: 40; padH: 16; fontSize: 13; kind: "ghost"; text: "搜索"; onClicked: bridge.directorySearch(addSearchInput.text) }
            }
            Rectangle {
                width: parent.width
                height: 170
                radius: 12
                color: theme.searchBg
                border.width: 1
                border.color: theme.border

                ListView {
                    anchors.fill: parent
                    anchors.margins: 4
                    clip: true
                    model: bridge.directoryResults
                    spacing: 2
                    delegate: Rectangle {
                        width: parent ? parent.width : 360
                        height: 42; radius: 8
                        color: acMouse.containsMouse && !modelData.exists ? theme.hoverBg : "transparent"
                        opacity: modelData.exists ? 0.55 : 1.0
                        Text {
                            x: 10; anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 20
                            text: (modelData.nickname || modelData.userId) + "    @" + modelData.userId + (modelData.exists ? "  · 已是联系人" : "")
                            color: theme.text
                            font.family: theme.fontFamily
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: acMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !modelData.exists
                            onClicked: {
                                addContactId.text = modelData.userId
                                addContactNick.text = modelData.nickname || ""
                            }
                        }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: bridge.directoryResults.length === 0
                    text: "没有找到匹配的用户"
                    color: theme.muted
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                }
            }
            TextField { id: addContactId; width: parent.width; height: 40; placeholder: "用户 ID" }
            TextField { id: addContactNick; width: parent.width; height: 40; placeholder: "备注昵称（可选）" }
            Text { text: "双方需连接同一个局域网服务器。"; color: theme.muted; font.family: theme.fontFamily; font.pixelSize: 12 }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton { height: 36; padH: 16; fontSize: 13; kind: "ghost"; text: "取消"; onClicked: mainShell.addContactOpen = false }
                AppButton {
                    height: 36; padH: 18; fontSize: 13; kind: "primary"; text: "添加"
                    onClicked: {
                        if (addContactId.text.trim().length === 0) return
                        bridge.addContact(addContactId.text.trim(), addContactNick.text.trim())
                        mainShell.addContactOpen = false
                    }
                }
            }
        }
    }
    Timer { id: addSearchTimer; interval: 250; onTriggered: bridge.directorySearch(addSearchInput.text) }

    // -------- chat files dialog --------
    Popup {
        id: chatFilesDlg
        width: Math.min(780, mainShell.width - 80)
        height: Math.min(620, mainShell.height - 100)
        modal: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 22
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.chatFilesOpen = false
        Overlay.modal: Rectangle { color: "#66000000" }
        background: Rectangle { color: theme.cardBg; border.width: 1; border.color: theme.border; radius: 18 }
        contentItem: Column {
            spacing: 10
            Row {
                width: parent.width
                Text { width: parent.width - 40; text: bridge.chatFilesTitle; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 22; font.weight: Font.DemiBold; elide: Text.ElideRight }
                IconButton { icon: "close"; iconColor: theme.subText; size: 30; iconSize: 14; onClicked: mainShell.chatFilesOpen = false }
            }
            Row {
                width: parent.width
                spacing: 8
                TextField {
                    id: chatFilesSearch
                    width: parent.width - 360
                    height: 34
                    placeholder: "搜索文件名"
                    Connections { target: chatFilesSearch.input; function onTextChanged() { mainShell.chatFilesQuery = chatFilesSearch.text; bridge.setChatFilesFilter(mainShell.chatFilesFilterKind, mainShell.chatFilesQuery) } }
                }
                Repeater {
                    model: [{ id: "all", label: "全部" }, { id: "files", label: "文件" }, { id: "images", label: "图片" }]
                    delegate: Rectangle {
                        width: cfTab.implicitWidth + 24
                        height: 34; radius: 12
                        color: mainShell.chatFilesFilterKind === modelData.id ? theme.accentSoft : theme.searchBg
                        border.width: 1
                        border.color: mainShell.chatFilesFilterKind === modelData.id ? theme.accent : "transparent"
                        Text { id: cfTab; anchors.centerIn: parent; text: modelData.label; color: mainShell.chatFilesFilterKind === modelData.id ? theme.accent : theme.muted; font.family: theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { mainShell.chatFilesFilterKind = modelData.id; bridge.setChatFilesFilter(modelData.id, mainShell.chatFilesQuery) } }
                    }
                }
                AppButton { height: 34; padH: 12; fontSize: 12; kind: "ghost"; text: "刷新"; onClicked: bridge.loadChatFiles(mainShell.chatFilesTargetConv, mainShell.chatFilesScopeCurrent) }
            }
            Row {
                visible: mainShell.chatFilesTargetConv.length > 0
                spacing: 6
                Rectangle {
                    width: cs1.implicitWidth + 24; height: 28; radius: 14
                    color: mainShell.chatFilesScopeCurrent ? theme.accentSoft : theme.searchBg
                    border.width: 1; border.color: mainShell.chatFilesScopeCurrent ? theme.accent : "transparent"
                    Text { id: cs1; anchors.centerIn: parent; text: "当前聊天"; color: mainShell.chatFilesScopeCurrent ? theme.accent : theme.muted; font.family: theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { mainShell.chatFilesScopeCurrent = true; bridge.loadChatFiles(mainShell.chatFilesTargetConv, true) } }
                }
                Rectangle {
                    width: cs2.implicitWidth + 24; height: 28; radius: 14
                    color: !mainShell.chatFilesScopeCurrent ? theme.accentSoft : theme.searchBg
                    border.width: 1; border.color: !mainShell.chatFilesScopeCurrent ? theme.accent : "transparent"
                    Text { id: cs2; anchors.centerIn: parent; text: "全部文件"; color: !mainShell.chatFilesScopeCurrent ? theme.accent : theme.muted; font.family: theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { mainShell.chatFilesScopeCurrent = false; bridge.loadChatFiles(mainShell.chatFilesTargetConv, false) } }
                }
                Item { width: parent.width - 180; height: 1 }
                Text { anchors.verticalCenter: parent.verticalCenter; text: bridge.chatFilesModel.rowCount() + " 项"; color: theme.muted; font.family: theme.fontFamily; font.pixelSize: 12 }
            }
            ListView {
                width: parent.width
                height: parent.height - 140
                clip: true
                model: bridge.chatFilesModel
                spacing: 6
                delegate: Rectangle {
                    width: parent ? parent.width : 600
                    height: 70
                    radius: 12
                    color: theme.searchBg
                    border.width: 1
                    border.color: theme.border

                    Rectangle {
                        id: cfThumb
                        x: 10; anchors.verticalCenter: parent.verticalCenter
                        width: 44; height: 44; radius: 9
                        color: theme.accentSoft
                        clip: true
                        Image { visible: model.isImage && model.imageUrl.length > 0; anchors.fill: parent; source: model.imageUrl; fillMode: Image.PreserveAspectCrop; asynchronous: true; cache: true }
                        Text { visible: !(model.isImage && model.imageUrl.length > 0); anchors.centerIn: parent; text: model.fileExt; color: theme.accent; font.family: theme.fontFamily; font.pixelSize: model.fileExt.length >= 4 ? 9 : 11; font.weight: Font.DemiBold }
                    }
                    Column {
                        anchors.left: cfThumb.right; anchors.leftMargin: 10
                        anchors.right: cfActions.left; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        Text { width: parent.width; text: model.fileName; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 13; font.weight: Font.DemiBold; elide: Text.ElideMiddle }
                        Text { width: parent.width; text: model.sizeText + " · " + model.stateText; color: model.failed ? theme.danger : theme.muted; font.family: theme.fontFamily; font.pixelSize: 11; elide: Text.ElideRight }
                    }
                    Row {
                        id: cfActions
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 6
                        AppButton { visible: model.actionKind !== "none"; height: 28; padH: 10; fontSize: 11; kind: "ghost"; text: model.actionText; onClicked: bridge.attachmentAction(model.attachmentId, model.actionKind) }
                        AppButton { height: 28; padH: 10; fontSize: 11; kind: "ghost"; text: "打开"; onClicked: bridge.openAttachmentById(model.attachmentId) }
                        AppButton {
                            height: 28; padH: 10; fontSize: 11; kind: "ghost"; text: "另存为"
                            onClicked: {
                                mainShell.chatFilesSaveAid = model.attachmentId
                                saveFileDialog.currentFile = bridge.fileUrl(model.fileName)
                                saveFileDialog.open()
                            }
                        }
                        AppButton {
                            visible: mainShell.chatFilesScopeCurrent && mainShell.chatFilesTargetConv.length > 0
                            height: 28; padH: 10; fontSize: 11; kind: "ghost"; text: "定位"
                            onClicked: {
                                var c = mainShell.chatFilesTargetConv
                                var u = model.msgUuid
                                mainShell.chatFilesOpen = false
                                bridge.locateMessageInChat(c, u)
                            }
                        }
                    }
                }
            }
        }
    }

    // -------- forward dialog --------
    Popup {
        id: forwardDlg
        width: 380
        height: 480
        modal: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 20
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.forwardOpen = false
        Overlay.modal: Rectangle { color: "#66000000" }
        background: Rectangle { color: theme.cardBg; border.width: 1; border.color: theme.border; radius: 18 }
        contentItem: Column {
            spacing: 10
            Row {
                width: parent.width
                Text { text: "转发图片"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 20; font.weight: Font.DemiBold }
                Item { width: parent.width - 60; height: 1 }
                IconButton { icon: "close"; iconColor: theme.subText; size: 28; iconSize: 13; onClicked: mainShell.forwardOpen = false }
            }
            ListView {
                width: parent.width
                height: parent.height - 56
                clip: true
                model: bridge.forwardTargets
                spacing: 2
                delegate: Rectangle {
                    width: parent ? parent.width : 330
                    height: 52; radius: 10
                    color: fwMouse.containsMouse ? theme.hoverBg : "transparent"
                    Image {
                        x: 6; anchors.verticalCenter: parent.verticalCenter
                        width: 36; height: 36
                        sourceSize.width: 36; sourceSize.height: 36
                        source: bridge.avatarUrl(modelData.avatarKey || "", modelData.isGroup === true) + "?v=" + bridge.avatarRevision
                    }
                    Text {
                        anchors.left: parent.left; anchors.leftMargin: 52
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.title || modelData.convId
                        color: theme.text
                        font.family: theme.fontFamily
                        font.pixelSize: 14
                        elide: Text.ElideRight
                    }
                    MouseArea {
                        id: fwMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            bridge.forwardImage(mainShell.forwardPath, modelData.convId)
                            mainShell.forwardOpen = false
                        }
                    }
                }
            }
        }
    }

    // -------- image viewer overlay --------
    Item {
        id: viewerRoot
        anchors.fill: parent
        visible: mainShell.viewerOpen
        z: 150
        focus: mainShell.viewerOpen
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Escape) { mainShell.viewerOpen = false; event.accepted = true }
            else if (event.key === Qt.Key_Left) { mainShell.viewerGo(-1); event.accepted = true }
            else if (event.key === Qt.Key_Right) { mainShell.viewerGo(1); event.accepted = true }
            else if (event.key === Qt.Key_R) { mainShell.viewerRotation = (mainShell.viewerRotation + 90) % 360; event.accepted = true }
            else if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_C) {
                if (mainShell.viewerCurrent) { if (bridge.copyImageFile(mainShell.viewerCurrent.path)) bridge.sendToast("已复制图片到剪贴板", 0) }
                event.accepted = true
            } else if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_S) { viewerSaveDialog.open(); event.accepted = true }
            else if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_P) {
                if (mainShell.viewerCurrent) mainShell.openPrint(mainShell.viewerCurrent.path)
                event.accepted = true
            }
        }

        Rectangle { anchors.fill: parent; color: "#0B0B0C" }

        Rectangle {
            id: viewerTop
            width: parent.width; height: 50
            color: "#CC1D1D1F"
            Row {
                x: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                Text { anchors.verticalCenter: parent.verticalCenter; text: mainShell.viewerTitle; color: "#FFFFFF"; font.family: theme.fontFamily; font.pixelSize: 14; font.weight: Font.DemiBold }
                Text { anchors.verticalCenter: parent.verticalCenter; visible: mainShell.viewerItems.length > 1; text: (mainShell.viewerIndex + 1) + " / " + mainShell.viewerItems.length; color: "#B3FFFFFF"; font.family: theme.fontFamily; font.pixelSize: 12 }
            }
            Row {
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                DarkButton { text: "旋转"; onClicked: mainShell.viewerRotation = (mainShell.viewerRotation + 90) % 360 }
                DarkButton { text: mainShell.viewerZoom === 1.0 ? "1:1" : "适应"; onClicked: { if (mainShell.viewerZoom === 1.0) mainShell.viewerZoom = 2.0; else { mainShell.viewerZoom = 1.0; mainShell.viewerPanX = 0; mainShell.viewerPanY = 0 } } }
                DarkButton { text: "复制"; onClicked: { if (mainShell.viewerCurrent && bridge.copyImageFile(mainShell.viewerCurrent.path)) bridge.sendToast("已复制图片到剪贴板", 0) } }
                DarkButton { text: "转发"; onClicked: { if (mainShell.viewerCurrent) mainShell.openForward(mainShell.viewerCurrent.path) } }
                DarkButton { text: "打印"; onClicked: { if (mainShell.viewerCurrent) mainShell.openPrint(mainShell.viewerCurrent.path) } }
                DarkButton { text: "定位"; visible: mainShell.viewerCurrent && (mainShell.viewerCurrent.convId || "").length > 0; onClicked: { var c = mainShell.viewerCurrent.convId, u = mainShell.viewerCurrent.msgUuid; mainShell.viewerOpen = false; bridge.locateMessageInChat(c, u) } }
                DarkButton { text: "打开"; onClicked: { if (mainShell.viewerCurrent) bridge.openWithSystem(mainShell.viewerCurrent.path) } }
                DarkButton { text: "另存为"; onClicked: viewerSaveDialog.open() }
                IconButton { icon: "close"; iconColor: "#FFFFFF"; size: 32; iconSize: 15; hoverColor: "#33FFFFFF"; onClicked: mainShell.viewerOpen = false }
            }
        }

        Item {
            id: viewerArea
            anchors.top: viewerTop.bottom
            anchors.bottom: viewerHint.top
            anchors.left: parent.left
            anchors.right: parent.right
            clip: true

            Image {
                id: viewerImage
                x: mainShell.viewerPanX
                y: mainShell.viewerPanY
                width: viewerArea.width
                height: viewerArea.height
                fillMode: Image.PreserveAspectFit
                source: mainShell.viewerCurrent ? mainShell.viewerCurrent.url : ""
                scale: mainShell.viewerZoom
                rotation: mainShell.viewerRotation
                transformOrigin: Item.Center
                smooth: true
                asynchronous: false
            }

            property real lastX: 0
            property real lastY: 0
            property bool dragging: false
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                onPressed: function(mouse) {
                    viewerArea.lastX = mouse.x
                    viewerArea.lastY = mouse.y
                    viewerArea.dragging = true
                }
                onPositionChanged: function(mouse) {
                    if (!viewerArea.dragging) return
                    mainShell.viewerPanX += mouse.x - viewerArea.lastX
                    mainShell.viewerPanY += mouse.y - viewerArea.lastY
                    viewerArea.lastX = mouse.x
                    viewerArea.lastY = mouse.y
                }
                onReleased: viewerArea.dragging = false
                onDoubleClicked: {
                    if (mainShell.viewerZoom === 1.0) mainShell.viewerZoom = 2.0
                    else { mainShell.viewerZoom = 1.0; mainShell.viewerPanX = 0; mainShell.viewerPanY = 0 }
                }
                onWheel: function(wheel) {
                    var factor = wheel.angleDelta.y > 0 ? 1.15 : 1/1.15
                    mainShell.viewerZoom = Math.max(0.25, Math.min(6.0, mainShell.viewerZoom * factor))
                }
            }

            IconButton {
                visible: mainShell.viewerItems.length > 1
                anchors.left: parent.left; anchors.leftMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                icon: "back"; iconColor: "#FFFFFF"; size: 40; iconSize: 22; hoverColor: "#33FFFFFF"
                onClicked: mainShell.viewerGo(-1)
            }
            IconButton {
                visible: mainShell.viewerItems.length > 1
                anchors.right: parent.right; anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                icon: "back"; iconColor: "#FFFFFF"; size: 40; iconSize: 22; hoverColor: "#33FFFFFF"; rotation: 180
                onClicked: mainShell.viewerGo(1)
            }
        }

        Rectangle {
            id: viewerHint
            width: parent.width; height: 32
            anchors.bottom: parent.bottom
            color: "#CC1D1D1F"
            Text {
                anchors.centerIn: parent
                text: "滚轮缩放 · 拖动平移 · 双击 1:1 · R 旋转 · ←/→ 切换 · Esc 关闭"
                color: "#99FFFFFF"
                font.family: theme.fontFamily
                font.pixelSize: 11
            }
        }
    }
    FileDialog {
        id: viewerSaveDialog
        title: "另存为"
        fileMode: FileDialog.SaveFile
        onAccepted: {
            if (mainShell.viewerCurrent && bridge.copyFileTo(mainShell.viewerCurrent.path, selectedFile)) {
                bridge.sendToast("已保存到 " + bridge.localPath(selectedFile), 0)
            }
        }
    }

    // -------- print dialog --------
    Popup {
        id: printDlg
        width: 640
        height: 600
        modal: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 22
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.printOpen = false
        Overlay.modal: Rectangle { color: "#66000000" }
        background: Rectangle { color: theme.cardBg; border.width: 1; border.color: theme.border; radius: 18 }
        contentItem: Column {
            spacing: 12
            Row {
                width: parent.width
                Text { text: "打印预览"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 21; font.weight: Font.DemiBold }
                Item { width: parent.width - 60; height: 1 }
                IconButton { icon: "close"; iconColor: theme.subText; size: 28; iconSize: 13; onClicked: mainShell.printOpen = false }
            }
            Rectangle {
                width: parent.width
                height: 320
                radius: 12
                color: theme.dark ? "#0B0B0C" : "#E9E9ED"
                Image {
                    anchors.fill: parent
                    anchors.margins: 14
                    source: mainShell.printPath.length ? bridge.fileUrl(mainShell.printPath) : ""
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                }
            }
            Row {
                spacing: 16
                Row {
                    spacing: 6
                    Text { anchors.verticalCenter: parent.verticalCenter; text: "份数"; color: theme.subText; font.family: theme.fontFamily; font.pixelSize: 13 }
                    AppButton { height: 30; padH: 10; fontSize: 13; kind: "ghost"; text: "−"; onClicked: mainShell.printCopies = Math.max(1, mainShell.printCopies - 1) }
                    Text { anchors.verticalCenter: parent.verticalCenter; width: 24; horizontalAlignment: Text.AlignHCenter; text: mainShell.printCopies; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 14; font.weight: Font.DemiBold }
                    AppButton { height: 30; padH: 10; fontSize: 13; kind: "ghost"; text: "+"; onClicked: mainShell.printCopies = Math.min(99, mainShell.printCopies + 1) }
                }
                Row {
                    spacing: 6
                    Text { anchors.verticalCenter: parent.verticalCenter; text: "纸张"; color: theme.subText; font.family: theme.fontFamily; font.pixelSize: 13 }
                    Dropdown {
                        width: 110; height: 32
                        options: [{ id: "A4", name: "A4" }, { id: "A5", name: "A5" }, { id: "B5", name: "B5" }, { id: "Letter", name: "Letter" }]
                        currentId: mainShell.printPaper
                        onSelected: function(id) { mainShell.printPaper = id }
                    }
                }
                Row {
                    spacing: 6
                    Text { anchors.verticalCenter: parent.verticalCenter; text: "方向"; color: theme.subText; font.family: theme.fontFamily; font.pixelSize: 13 }
                    AppButton { height: 30; padH: 12; fontSize: 12; kind: mainShell.printLandscape ? "ghost" : "primary"; text: "纵向"; onClicked: mainShell.printLandscape = false }
                    AppButton { height: 30; padH: 12; fontSize: 12; kind: mainShell.printLandscape ? "primary" : "ghost"; text: "横向"; onClicked: mainShell.printLandscape = true }
                }
            }
            Row {
                spacing: 24
                Check { label: "自动旋转"; checked: mainShell.printAutoRotate; onToggled: function(v) { mainShell.printAutoRotate = v } }
                Check { label: "填满页面"; checked: mainShell.printAutoFill; onToggled: function(v) { mainShell.printAutoFill = v } }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton { height: 36; padH: 16; fontSize: 13; kind: "ghost"; text: "取消"; onClicked: mainShell.printOpen = false }
                AppButton {
                    height: 36; padH: 20; fontSize: 13; kind: "primary"; text: "打印"
                    onClicked: {
                        bridge.printImage(mainShell.printPath, mainShell.printCopies, mainShell.printLandscape,
                                          mainShell.printPaper, mainShell.printAutoFill, mainShell.printAutoRotate)
                        mainShell.printOpen = false
                    }
                }
            }
        }
    }

    // shared save dialog
    FileDialog {
        id: saveFileDialog
        title: "保存文件"
        fileMode: FileDialog.SaveFile
        onAccepted: {
            if (mainShell.chatFilesSaveAid.length > 0) {
                bridge.saveAttachmentToUrl(mainShell.chatFilesSaveAid, selectedFile)
                mainShell.chatFilesSaveAid = ""
            }
        }
    }

    // -------- bridge signals --------
    Connections {
        target: bridge
        function onCurrentConversationChanged() {
            if (bridge.currentConvId !== mainShell.lastConvId) {
                mainShell.lastConvId = bridge.currentConvId
                if (bridge.currentConvId.length > 0) mainShell.page = 0
            }
        }
        function onOpenConversationRequested(convId, msgUuid) {
            bridge.selectConversation(convId, msgUuid)
            mainShell.page = 0
        }
        function onActivateWindowRequested() {
            Window.window.show()
            Window.window.raise()
            Window.window.requestActivate()
        }
        function onOpenImageViewerRequested(items, index, title) {
            mainShell.openViewer(items, index, title)
        }
        function onScreenshotReady(path, x, y, w, h) {
            if (!mainShell.shotWindow) {
                var comp = Qt.createComponent("qrc:/qml/ScreenshotOverlay.qml")
                if (comp.status === Component.Ready) {
                    mainShell.shotWindow = comp.createObject(null, {})
                    if (mainShell.shotWindow) {
                        mainShell.shotWindow.captured.connect(function(p) {
                            mainShell.stageExternalFile(p)
                        })
                    }
                }
            }
            if (mainShell.shotWindow) mainShell.shotWindow.open(path, x, y, w, h)
            else bridge.endScreenshot()
        }
        function onSearchResultsChanged() {
            mainShell.rebuildSearchView()
        }
        function onChatInfoChanged() {
            if (mainShell.chatInfoOpen) {
                mainShell.chatInfoPin = bridge.chatInfo.pinned === true
                mainShell.chatInfoMute = bridge.chatInfo.muted === true
            }
        }
        function onGroupInfoChanged() {
            if (bridge.groupInfo && (bridge.groupInfo.convId || "").length > 0) {
                mainShell.activeGroupConvId = bridge.groupInfo.convId
            }
        }
        function onDirectoryResultsChanged() { }
        function onProfileChanged() { }
    }

    Component.onCompleted: mainShell.lastConvId = bridge.currentConvId
}
