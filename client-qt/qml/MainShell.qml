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

    onWidthChanged: repositionProfileMenu()
    onHeightChanged: repositionProfileMenu()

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
    property string printPrinter: ""
    property var printPrinterOptions: []
    property var viewerMenuModel: []

    property string saveAid: ""
    property var shotWindow: null
    property bool screenshotPending: false

    function goPage(index) { page = index }
    function stageExternalFile(path) {
        page = 0
        chatsPage.stageExternalFile(path)
    }

    function findScrollAncestor(item) {
        var p = item ? item.parent : null
        while (p) {
            if (p.contentX !== undefined && p.contentY !== undefined) return p
            p = p.parent
        }
        return null
    }

    function positionPopupNear(popup, anchor, gap, margin) {
        if (!popup || !anchor) return
        gap = gap === undefined ? 8 : gap
        margin = margin === undefined ? 8 : margin
        var pos = anchor.mapToItem(mainShell, 0, 0)
        var ax = pos.x
        var ay = pos.y
        var aw = anchor.width
        var ah = anchor.height
        var pw = popup.width > 0 ? popup.width : popup.implicitWidth
        var ph = Math.max(popup.height, popup.implicitHeight)
        var vw = mainShell.width
        var vh = mainShell.height
        if (pw <= 0) pw = popup.width
        // Prefer right side; flip left when right side lacks space.
        var spaceRight = vw - (ax + aw) - gap - margin
        var spaceLeft = ax - gap - margin
        var x
        if (spaceRight >= pw) x = ax + aw + gap
        else if (spaceLeft >= pw) x = ax - pw - gap
        else if (spaceRight >= spaceLeft) x = ax + aw + gap
        else x = ax - pw - gap
        x = Math.max(margin, Math.min(x, Math.max(margin, vw - pw - margin)))
        // Align top with trigger; shift up above bottom edge and when near bottom.
        var y = ay
        if (y + ph > vh - margin) {
            if (ay + ah - ph >= margin) y = ay + ah - ph
            else y = vh - ph - margin
        }
        if (y < margin) y = margin
        popup.x = Math.round(x)
        popup.y = Math.round(y)
    }

    function openProfileMenu(anchor) {
        profileMenu.anchorItem = anchor
        profileMenu.scrollTarget = findScrollAncestor(anchor)
        positionPopupNear(profileMenu, anchor, 10, 8)
        profileMenu.open()
        Qt.callLater(repositionProfileMenu)
    }

    function repositionProfileMenu() {
        if (!profileMenu || !profileMenu.opened) return
        positionPopupNear(profileMenu, profileMenu.anchorItem, 10, 8)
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
        var list = bridge.printers()
        var opts = []
        var selected = ""
        var defaultName = bridge.defaultPrinterName()
        for (var i = 0; i < list.length; ++i) {
            var p = list[i]
            opts.push({ id: p.id, name: p.name })
            if (p.isDefault === true || p.id === defaultName) selected = p.id
        }
        if (selected.length === 0 && opts.length > 0) selected = opts[0].id
        opts.push({ id: "__EXPORT_PDF__", name: "导出为 PDF..." })
        if (selected.length === 0) selected = "__EXPORT_PDF__"
        printPrinterOptions = opts
        printPrinter = selected
        printOpen = true
    }

    function runPrintOrExport() {
        if (printPath.length === 0) return
        if (printPrinter === "__EXPORT_PDF__") {
            var name = printPath.replace(/\\/g, "/").split("/").pop().replace(/\.[^.]+$/, "")
            if (name.length === 0) name = "print"
            printPdfDialog.currentFile = bridge.defaultSaveUrl(name + ".pdf")
            printPdfDialog.open()
            return
        }
        if (bridge.printImage(printPath, printPrinter, printCopies, printPaper,
                              printLandscape, printAutoFill, printAutoRotate))
            printOpen = false
    }

    function openViewerMenu(gx, gy) {
        if (!viewerCurrent) return
        var items = []
        items.push({ label: "复制", action: "copy", danger: false })
        items.push({ label: "打印", action: "print", danger: false })
        items.push({ label: "转发…", action: "forward", danger: false })
        if ((viewerCurrent.convId || "").length > 0 && (viewerCurrent.msgUuid || "").length > 0)
            items.push({ label: "定位到聊天位置", action: "locate", danger: false })
        items.push({ label: "另存为…", action: "save", danger: false })
        items.push({ label: "使用系统默认方式打开", action: "open", danger: false })
        items.push({ label: "在文件夹中显示", action: "folder", danger: false })
        items.push({ label: "旋转 90°", action: "rotate", danger: false })
        items.push({ label: "关闭", action: "close", danger: false })
        viewerMenuModel = items
        viewerMenu.open()
        viewerMenu.x = Math.max(8, Math.min(mainShell.width - viewerMenu.width - 8, gx))
        viewerMenu.y = Math.max(8, Math.min(mainShell.height - viewerMenu.height - 8, gy))
    }

    function handleViewerMenuAction(action) {
        viewerMenu.close()
        if (!viewerCurrent) return
        var item = viewerCurrent
        if (action === "copy") {
            if (bridge.copyImageFile(item.path)) bridge.sendToast("已复制图片到剪贴板", 0)
            else bridge.sendToast("无法复制图片", 1)
        } else if (action === "print") {
            mainShell.openPrint(item.path)
        } else if (action === "forward") {
            mainShell.openForward(item.path)
        } else if (action === "locate") {
            var cid = item.convId || ""
            var uuid = item.msgUuid || ""
            mainShell.viewerOpen = false
            if (cid.length > 0 && uuid.length > 0) bridge.locateMessageInChat(cid, uuid)
        } else if (action === "save") {
            viewerSaveDialog.currentFile = bridge.defaultSaveUrl(item.title || "image.png")
            viewerSaveDialog.open()
        } else if (action === "open") {
            bridge.openWithSystem(item.path)
        } else if (action === "folder") {
            bridge.openInFolder(item.path)
        } else if (action === "rotate") {
            mainShell.viewerRotation = (mainShell.viewerRotation + 90) % 360
        } else if (action === "close") {
            mainShell.viewerOpen = false
        }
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
            color: theme.topBar

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: theme.border
            }

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                onPressed: { if (Window.window) Window.window.startSystemMove() }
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
                    color: theme.onTopBar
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
                height: 43

                Rectangle {
                    width: 46; height: 43
                    color: pinMouse.containsMouse ? theme.hoverBg : "transparent"
                    Icon { anchors.centerIn: parent; name: bridge.alwaysOnTop ? "pin-filled" : "pin"; color: bridge.alwaysOnTop ? theme.accent : theme.onTopBarMuted; size: 15 }
                    MouseArea { id: pinMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: bridge.setAlwaysOnTop(!bridge.alwaysOnTop) }
                }
                Rectangle {
                    width: 46; height: 43
                    color: minMouse.containsMouse ? theme.hoverBg : "transparent"
                    Icon { anchors.centerIn: parent; name: "minus"; color: theme.onTopBarMuted; size: 15 }
                    MouseArea { id: minMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: bridge.minimizeWindow() }
                }
                Rectangle {
                    width: 46; height: 43
                    color: maxMouse.containsMouse ? theme.hoverBg : "transparent"
                    Icon { anchors.centerIn: parent; name: (Window.window && Window.window.visibility === Window.Maximized) ? "restore" : "maximize"; color: theme.onTopBarMuted; size: 15 }
                    MouseArea { id: maxMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: bridge.toggleMaximize() }
                }
                Rectangle {
                    width: 46; height: 43
                    color: closeMouse.containsMouse ? "#D70015" : "transparent"
                    Icon { anchors.centerIn: parent; name: "close"; color: closeMouse.containsMouse ? "#FFFFFF" : theme.onTopBarMuted; size: 15 }
                    MouseArea {
                        id: closeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (Window.window) Window.window.close()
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
                    anchors.top: parent.top
                    anchors.topMargin: 16
                    width: parent.width
                    spacing: 10

                    Image {
                        id: profileAvatar
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 40; height: 40
                        sourceSize.width: 40; sourceSize.height: 40
                        source: bridge.avatarUrl(bridge.myId, false) + "?v=" + bridge.avatarRevision
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: mainShell.openProfileMenu(profileAvatar)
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
                }

                Column {
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 28
                    width: parent.width
                    spacing: 14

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
        property Item anchorItem: null
        property Item scrollTarget: null
        width: 210
        padding: 6
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: 12 }
        onOpened: mainShell.repositionProfileMenu()
        onHeightChanged: { if (opened) mainShell.repositionProfileMenu() }
        Connections {
            target: profileMenu.anchorItem
            function onXChanged() { mainShell.repositionProfileMenu() }
            function onYChanged() { mainShell.repositionProfileMenu() }
            function onWidthChanged() { mainShell.repositionProfileMenu() }
            function onHeightChanged() { mainShell.repositionProfileMenu() }
        }
        Connections {
            target: profileMenu.scrollTarget
            function onContentXChanged() { mainShell.repositionProfileMenu() }
            function onContentYChanged() { mainShell.repositionProfileMenu() }
        }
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
        background: DialogSurface { radius: 18 }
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
        background: DialogSurface { radius: 18 }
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

            Item {
                anchors.fill: parent
                anchors.margins: 20

                Column {
                    id: searchTop
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 12

                    Item {
                        width: parent.width
                        height: 36
                        Text { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: "搜索"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 21; font.weight: Font.DemiBold }
                        IconButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "close"; iconColor: theme.subText; size: 32; iconSize: 15; onClicked: mainShell.searchOpen = false }
                    }

                    TextField {
                        id: searchInput
                        width: parent.width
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
                        width: parent.width
                        spacing: 8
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
                                height: 30; radius: 15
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
                }

                ListView {
                    id: searchList
                    anchors.top: searchTop.bottom
                    anchors.topMargin: 12
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    clip: true
                    model: mainShell.searchModel
                    spacing: 2
                    boundsBehavior: Flickable.StopAtBounds
                    WheelFix {}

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
        background: DialogSurface { radius: 18 }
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
            Item {
                width: parent.width
                height: 34
                AppButton {
                    anchors.left: parent.left
                    height: 34; padH: 14; fontSize: 12; kind: "danger"; text: "删除会话"
                    onClicked: {
                        var c = bridge.chatInfo.convId
                        mainShell.chatInfoOpen = false
                        bridge.deleteConversation(c)
                    }
                }
                AppButton { anchors.right: parent.right; height: 34; padH: 14; fontSize: 12; kind: "ghost"; text: "关闭"; onClicked: mainShell.chatInfoOpen = false }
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
        background: DialogSurface { radius: 18 }
        contentItem: Item {
            width: groupInfoDlg.availableWidth
            height: groupInfoDlg.availableHeight

            Column {
                id: giTop
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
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
            }

            ListView {
                id: giList
                anchors.top: giTop.bottom
                anchors.topMargin: 8
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: giBottom.top
                anchors.bottomMargin: 12
                clip: true
                model: bridge.groupInfo.members || []
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                WheelFix {}
                delegate: Rectangle {
                    width: ListView.view ? ListView.view.width : 380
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
            Column {
                id: giBottom
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 10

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
        background: DialogSurface { radius: 16 }
        contentItem: Item {
            width: groupAddDlg.availableWidth
            height: groupAddDlg.availableHeight

            Item {
                id: gaTop
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 30
                Text { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: "添加成员"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 19; font.weight: Font.DemiBold }
                IconButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "close"; iconColor: theme.subText; size: 28; iconSize: 13; onClicked: mainShell.groupAddOpen = false }
            }
            ListView {
                anchors.top: gaTop.bottom
                anchors.topMargin: 10
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: gaFooter.top
                anchors.bottomMargin: 12
                clip: true
                model: mainShell.groupAddCandidates
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                WheelFix {}
                delegate: Rectangle {
                    width: ListView.view ? ListView.view.width : 320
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
                id: gaFooter
                anchors.bottom: parent.bottom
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
        background: DialogSurface { radius: 18 }
        contentItem: Item {
            width: groupCreateDlg.availableWidth
            height: groupCreateDlg.availableHeight

            Column {
                id: gcTop
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 10

                Text { text: "发起群聊"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 24; font.weight: Font.DemiBold }
                TextField { id: groupNameInput; width: parent.width; height: 42; placeholder: "群聊名称（默认：群聊）" }
                TextField {
                    id: groupSearchInput
                    width: parent.width; height: 40
                    placeholder: "搜索联系人"
                    Connections { target: groupSearchInput.input; function onTextChanged() { mainShell.groupCreateQuery = groupSearchInput.text } }
                }
            }

            ListView {
                id: gcList
                anchors.top: gcTop.bottom
                anchors.topMargin: 10
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: gcFooter.top
                anchors.bottomMargin: 12
                clip: true
                model: bridge.contactsModel
                spacing: 0
                boundsBehavior: Flickable.StopAtBounds
                WheelFix {}

                delegate: Item {
                    readonly property bool rowShown: (model.isHeader !== true) && (model.isSelf !== true) &&
                        (mainShell.groupCreateQuery.length === 0 || (model.title || "").toLowerCase().indexOf(mainShell.groupCreateQuery.toLowerCase()) >= 0)
                    width: gcList.width
                    visible: rowShown
                    clip: true
                    height: rowShown ? 46 : 0

                    Rectangle {
                        visible: rowShown
                        anchors.fill: parent
                        anchors.topMargin: 1
                        anchors.bottomMargin: 1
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
                            visible: rowShown
                            x: 38; anchors.verticalCenter: parent.verticalCenter
                            width: 30; height: 30
                            sourceSize.width: 30; sourceSize.height: 30
                            source: rowShown ? (bridge.avatarUrl(model.avatarKey || model.userId, false) + "?v=" + bridge.avatarRevision) : ""
                        }
                        Text {
                            anchors.left: parent.left; anchors.leftMargin: 76
                            anchors.right: parent.right; anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: rowShown ? (model.title || model.userId) : ""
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
                id: gcFooter
                anchors.bottom: parent.bottom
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
        background: DialogSurface { radius: 18 }
        contentItem: Column {
            spacing: 10
            Text { text: "添加联系人"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 26; font.weight: Font.DemiBold }
            Text { text: "搜索同一局域网内的用户，或直接输入对方 ID。"; color: theme.muted; font.family: theme.fontFamily; font.pixelSize: 12 }
            Row {
                width: parent.width
                spacing: 8
                TextField {
                    id: addSearchInput
                    width: Math.max(120, parent.width - addSearchBtn.width - 8)
                    height: 40
                    placeholder: "搜索用户 ID 或昵称"
                    onAccepted: bridge.directorySearch(addSearchInput.text)
                    Connections { target: addSearchInput.input; function onTextChanged() { addSearchTimer.restart() } }
                }
                AppButton { id: addSearchBtn; height: 40; padH: 16; fontSize: 13; kind: "ghost"; text: "搜索"; onClicked: bridge.directorySearch(addSearchInput.text) }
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
                    boundsBehavior: Flickable.StopAtBounds
                    WheelFix {}
                    delegate: Rectangle {
                        width: ListView.view ? ListView.view.width : 360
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
        background: DialogSurface { radius: 18 }
        contentItem: Item {
            width: chatFilesDlg.availableWidth
            height: chatFilesDlg.availableHeight

            Column {
                id: cfTop
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 12

                Item {
                    width: parent.width
                    height: 32
                    Text { anchors.left: parent.left; anchors.right: cfCloseBtn.left; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; text: bridge.chatFilesTitle; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 22; font.weight: Font.DemiBold; elide: Text.ElideRight }
                    IconButton { id: cfCloseBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "close"; iconColor: theme.subText; size: 30; iconSize: 14; onClicked: mainShell.chatFilesOpen = false }
                }
                Row {
                    width: parent.width
                    spacing: 8
                    TextField {
                        id: chatFilesSearch
                        width: Math.max(140, parent.width - 260)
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
                Item {
                    visible: mainShell.chatFilesTargetConv.length > 0
                    width: parent.width
                    height: visible ? 30 : 0
                    Row {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8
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
                    }
                    Text { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: chatFilesList.count + " 项"; color: theme.muted; font.family: theme.fontFamily; font.pixelSize: 12 }
                }
            }

            ListView {
                id: chatFilesList
                anchors.top: cfTop.bottom
                anchors.topMargin: 12
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                clip: true
                model: bridge.chatFilesModel
                spacing: 6
                boundsBehavior: Flickable.StopAtBounds
                WheelFix {}
                delegate: Rectangle {
                    width: ListView.view ? ListView.view.width : 600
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
                                saveFileDialog.currentFile = bridge.defaultSaveUrl(model.fileName)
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
        background: DialogSurface { radius: 18 }
        contentItem: Item {
            width: forwardDlg.availableWidth
            height: forwardDlg.availableHeight

            Item {
                id: fwTop
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 30
                Text { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: "转发图片"; color: theme.text; font.family: theme.fontFamily; font.pixelSize: 20; font.weight: Font.DemiBold }
                IconButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "close"; iconColor: theme.subText; size: 28; iconSize: 13; onClicked: mainShell.forwardOpen = false }
            }
            ListView {
                anchors.top: fwTop.bottom
                anchors.topMargin: 10
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                clip: true
                model: bridge.forwardTargets
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                WheelFix {}
                delegate: Rectangle {
                    width: ListView.view ? ListView.view.width : 330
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
            if (event.key === Qt.Key_Escape && mainShell.printOpen) { mainShell.printOpen = false; event.accepted = true }
            else if (event.key === Qt.Key_Escape) { mainShell.viewerOpen = false; event.accepted = true }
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
                DarkButton { text: "另存为"; onClicked: { if (mainShell.viewerCurrent) viewerSaveDialog.currentFile = bridge.defaultSaveUrl(mainShell.viewerCurrent.title || "image.png"); viewerSaveDialog.open() } }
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
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onPressed: function(mouse) {
                    if (mouse.button === Qt.RightButton) {
                        var mp = mapToItem(mainShell, mouse.x, mouse.y)
                        mainShell.openViewerMenu(mp.x, mp.y)
                        return
                    }
                    viewerArea.lastX = mouse.x
                    viewerArea.lastY = mouse.y
                    viewerArea.dragging = true
                }
                onPositionChanged: function(mouse) {
                    if (!viewerArea.dragging) return
                    if (!(mouse.buttons & Qt.LeftButton)) {
                        viewerArea.dragging = false
                        return
                    }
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
                text: "滚轮缩放 · 拖动平移 · 双击 1:1 · R 旋转 · 右键菜单 · ←/→ 切换 · Esc 关闭"
                color: "#99FFFFFF"
                font.family: theme.fontFamily
                font.pixelSize: 11
            }
        }
    }

    // image viewer context menu
    Popup {
        id: viewerMenu
        width: 208
        padding: 6
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: 12 }
        contentItem: Column {
            spacing: 2
            Repeater {
                model: mainShell.viewerMenuModel
                delegate: Rectangle {
                    width: 196; height: 34; radius: 8
                    color: vmMouse.containsMouse ? theme.accent : "transparent"
                    Text {
                        anchors.left: parent.left; anchors.leftMargin: 12
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.label
                        color: vmMouse.containsMouse ? "#FFFFFF" : theme.text
                        font.family: theme.fontFamily
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                    MouseArea {
                        id: vmMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: mainShell.handleViewerMenuAction(modelData.action)
                    }
                }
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

    // -------- print dialog (WeChat-style layout) --------
    Popup {
        id: printDlg
        width: Math.min(860, mainShell.width - 60)
        height: Math.min(620, mainShell.height - 60)
        modal: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 0
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.printOpen = false
        Overlay.modal: Rectangle { color: "#66000000" }
        background: DialogSurface {
            radius: 14
            fill: theme.dark ? "#1B1B1C" : "#F5F5F7"
            edge: theme.dark ? "#2A2A2C" : "#D2D2D7"
        }

        readonly property color cardColor: theme.dark ? "#252527" : "#FFFFFF"
        readonly property color cardEdge: theme.dark ? "#272729" : "#E0E0E0"
        readonly property color labelColor: theme.dark ? "#E8E8EA" : "#1D1D1F"
        readonly property color dividerColor: theme.dark ? "#272729" : "#E0E0E0"
        readonly property color fieldColor: theme.dark ? "#272729" : "#FAFAFC"
        readonly property color fieldEdge: theme.dark ? "#3A3A3C" : "#D2D2D7"
        readonly property var baseMm: {
            if (mainShell.printPaper === "A3") return [297, 420]
            if (mainShell.printPaper === "A5") return [148, 210]
            if (mainShell.printPaper === "B5") return [176, 250]
            if (mainShell.printPaper === "Letter") return [216, 279]
            return [210, 297]
        }
        readonly property var sheetMm: mainShell.printLandscape
                                        ? [Math.max(baseMm[0], baseMm[1]), Math.min(baseMm[0], baseMm[1])]
                                        : [Math.min(baseMm[0], baseMm[1]), Math.max(baseMm[0], baseMm[1])]

        contentItem: Item {
            width: printDlg.availableWidth
            height: printDlg.availableHeight

            Item {
                id: printHeader
                width: parent.width
                height: 42
                Text {
                    anchors.left: parent.left; anchors.leftMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    text: "打印"
                    color: theme.dark ? "#D2D2D7" : "#3A3A3C"
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }
                IconButton {
                    anchors.right: parent.right; anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "close"; iconColor: theme.dark ? "#CCCCCC" : "#1D1D1F"
                    size: 30; iconSize: 12
                    hoverColor: "#D70015"
                    onClicked: mainShell.printOpen = false
                }
            }

            Row {
                anchors.top: printHeader.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 16
                anchors.rightMargin: 18
                anchors.bottomMargin: 18
                spacing: 18

                // left: paper preview
                Rectangle {
                    id: previewPane
                    width: Math.floor((parent.width - 18) * 5 / 12)
                    height: parent.height
                    radius: 10
                    color: theme.dark ? "#1D1D1F" : "#E0E0E0"
                    border.width: 1
                    border.color: theme.dark ? "#2A2A2C" : "#D2D2D7"

                    readonly property real availW: Math.max(10, width - 44)
                    readonly property real availH: Math.max(10, height - 44)
                    readonly property real scale: Math.min(availW / printDlg.sheetMm[0], availH / printDlg.sheetMm[1])
                    readonly property real sheetW: printDlg.sheetMm[0] * scale
                    readonly property real sheetH: printDlg.sheetMm[1] * scale
                    readonly property real sheetX: (width - sheetW) / 2
                    readonly property real sheetY: (height - sheetH) / 2

                    Image {
                        id: printProbe
                        visible: false
                        source: mainShell.printPath.length ? bridge.fileUrl(mainShell.printPath) : ""
                        asynchronous: true
                    }
                    readonly property bool imgWide: printProbe.implicitWidth > printProbe.implicitHeight
                    readonly property bool pageWide: sheetW > sheetH
                    readonly property bool rotateImage: mainShell.printAutoRotate && (imgWide !== pageWide)

                    Rectangle {
                        x: previewPane.sheetX + 2
                        y: previewPane.sheetY + 4
                        width: previewPane.sheetW
                        height: previewPane.sheetH
                        color: theme.dark ? "#60000000" : "#22000000"
                    }
                    Rectangle {
                        x: previewPane.sheetX
                        y: previewPane.sheetY
                        width: previewPane.sheetW
                        height: previewPane.sheetH
                        color: "#FFFFFF"
                        clip: true

                        Item {
                            anchors.fill: parent
                            anchors.margins: mainShell.printAutoFill ? 0 : Math.min(parent.width, parent.height) * 0.045
                            clip: true
                            Image {
                                anchors.centerIn: parent
                                width: previewPane.rotateImage ? parent.height : parent.width
                                height: previewPane.rotateImage ? parent.width : parent.height
                                source: mainShell.printPath.length ? bridge.fileUrl(mainShell.printPath) : ""
                                fillMode: mainShell.printAutoFill ? Image.PreserveAspectCrop : Image.PreserveAspectFit
                                rotation: previewPane.rotateImage ? 90 : 0
                                transformOrigin: Item.Center
                                smooth: true
                                asynchronous: true
                            }
                        }
                    }
                }

                // right: settings cards + action buttons
                Item {
                    width: parent.width - previewPane.width - 18
                    height: parent.height

                    Column {
                        width: parent.width
                        spacing: 12

                        // printer
                        Rectangle {
                            width: parent.width; height: 52; radius: 10
                            color: printDlg.cardColor
                            border.width: 1; border.color: printDlg.cardEdge
                            Text {
                                anchors.left: parent.left; anchors.leftMargin: 16
                                anchors.verticalCenter: parent.verticalCenter
                                text: "打印机"
                                color: printDlg.labelColor
                                font.family: theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Dropdown {
                                anchors.right: parent.right; anchors.rightMargin: 16
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(220, parent.width * 0.56); height: 32
                                options: mainShell.printPrinterOptions
                                currentId: mainShell.printPrinter
                                placeholder: "选择打印机"
                                fillColor: printDlg.fieldColor
                                edgeColor: printDlg.fieldEdge
                                textColor: theme.text
                                boxRadius: 11
                                fontSize: 13
                                onSelected: function(id) { mainShell.printPrinter = id }
                            }
                        }

                        // copies
                        Rectangle {
                            width: parent.width; height: 52; radius: 10
                            color: printDlg.cardColor
                            border.width: 1; border.color: printDlg.cardEdge
                            Text {
                                anchors.left: parent.left; anchors.leftMargin: 16
                                anchors.verticalCenter: parent.verticalCenter
                                text: "份数"
                                color: printDlg.labelColor
                                font.family: theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Rectangle {
                                anchors.right: parent.right; anchors.rightMargin: 16
                                anchors.verticalCenter: parent.verticalCenter
                                width: 96; height: 32; radius: 11
                                color: printDlg.fieldColor
                                border.width: 1; border.color: printDlg.fieldEdge
                                Text {
                                    anchors.left: parent.left; anchors.leftMargin: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: String(mainShell.printCopies)
                                    color: theme.text
                                    font.family: theme.fontFamily
                                    font.pixelSize: 13
                                }
                                Column {
                                    anchors.right: parent.right; anchors.rightMargin: 4
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 1
                                    Item {
                                        width: 20; height: 12
                                        Icon { anchors.centerIn: parent; name: "arrow-down"; rotation: 180; color: theme.muted; size: 10 }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: mainShell.printCopies = Math.min(99, mainShell.printCopies + 1)
                                        }
                                    }
                                    Item {
                                        width: 20; height: 12
                                        Icon { anchors.centerIn: parent; name: "arrow-down"; color: theme.muted; size: 10 }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: mainShell.printCopies = Math.max(1, mainShell.printCopies - 1)
                                        }
                                    }
                                }
                            }
                        }

                        // paper size + orientation
                        Rectangle {
                            width: parent.width; height: 96; radius: 10
                            color: printDlg.cardColor
                            border.width: 1; border.color: printDlg.cardEdge
                            Item {
                                width: parent.width; height: 47
                                Text {
                                    anchors.left: parent.left; anchors.leftMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "纸张大小"
                                    color: printDlg.labelColor
                                    font.family: theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                                Dropdown {
                                    anchors.right: parent.right; anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.min(220, parent.width * 0.56); height: 32
                                    options: [
                                        { id: "A4", name: "A4 (210 x 297mm)" },
                                        { id: "A3", name: "A3 (297 x 420mm)" },
                                        { id: "A5", name: "A5 (148 x 210mm)" },
                                        { id: "B5", name: "B5 (176 x 250mm)" },
                                        { id: "Letter", name: "Letter (216 x 279mm)" }
                                    ]
                                    currentId: mainShell.printPaper
                                    fillColor: printDlg.fieldColor
                                    edgeColor: printDlg.fieldEdge
                                    textColor: theme.text
                                    boxRadius: 11
                                    fontSize: 13
                                    onSelected: function(id) { mainShell.printPaper = id }
                                }
                            }
                            Rectangle { y: 47; x: 16; width: parent.width - 32; height: 1; color: printDlg.dividerColor }
                            Item {
                                y: 48; width: parent.width; height: 47
                                Text {
                                    anchors.left: parent.left; anchors.leftMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "纸张方向"
                                    color: printDlg.labelColor
                                    font.family: theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                                Dropdown {
                                    anchors.right: parent.right; anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.min(220, parent.width * 0.56); height: 32
                                    options: [{ id: "portrait", name: "竖排" }, { id: "landscape", name: "横排" }]
                                    currentId: mainShell.printLandscape ? "landscape" : "portrait"
                                    fillColor: printDlg.fieldColor
                                    edgeColor: printDlg.fieldEdge
                                    textColor: theme.text
                                    boxRadius: 11
                                    fontSize: 13
                                    onSelected: function(id) { mainShell.printLandscape = (id === "landscape") }
                                }
                            }
                        }

                        // auto fill + auto rotate
                        Rectangle {
                            width: parent.width; height: 96; radius: 10
                            color: printDlg.cardColor
                            border.width: 1; border.color: printDlg.cardEdge
                            Item {
                                width: parent.width; height: 47
                                Text {
                                    anchors.left: parent.left; anchors.leftMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "自动填充"
                                    color: printDlg.labelColor
                                    font.family: theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                                ToggleSwitch {
                                    anchors.right: parent.right; anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    checked: mainShell.printAutoFill
                                    onToggled: function(v) { mainShell.printAutoFill = v }
                                }
                            }
                            Rectangle { y: 47; x: 16; width: parent.width - 32; height: 1; color: printDlg.dividerColor }
                            Item {
                                y: 48; width: parent.width; height: 47
                                Text {
                                    anchors.left: parent.left; anchors.leftMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "自动旋转"
                                    color: printDlg.labelColor
                                    font.family: theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                                ToggleSwitch {
                                    anchors.right: parent.right; anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    checked: mainShell.printAutoRotate
                                    onToggled: function(v) { mainShell.printAutoRotate = v }
                                }
                            }
                        }
                    }

                    Row {
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        spacing: 10
                        AppButton { width: 94; height: 34; fontSize: 13; kind: "ghost"; text: "取消"; onClicked: mainShell.printOpen = false }
                        AppButton {
                            width: 94; height: 34; fontSize: 13; kind: "primary"
                            text: mainShell.printPrinter === "__EXPORT_PDF__" ? "导出" : "打印"
                            onClicked: mainShell.runPrintOrExport()
                        }
                    }
                }
            }
        }
    }

    FileDialog {
        id: printPdfDialog
        title: "导出为 PDF"
        fileMode: FileDialog.SaveFile
        nameFilters: ["PDF 文件 (*.pdf)"]
        defaultSuffix: "pdf"
        onAccepted: {
            if (mainShell.printPath.length > 0 &&
                bridge.exportImagePdf(mainShell.printPath, selectedFile, mainShell.printPaper,
                                      mainShell.printLandscape, mainShell.printAutoFill, mainShell.printAutoRotate))
                mainShell.printOpen = false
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
            if (!Window.window) return
            if (Window.window.visibility === Window.Minimized) Window.window.showNormal()
            else Window.window.show()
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
