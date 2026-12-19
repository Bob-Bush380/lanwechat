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
    property int viewerSelStartBlock: -1
    property int viewerSelStartChar: 0
    property int viewerSelEndBlock: -1
    property int viewerSelEndChar: 0
    property int viewerHoverBlock: -1
    property var viewerSelectionRects: []
    property string viewerSelectedText: ""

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
    property bool ocrOpen: false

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

    function ocrCharWeight(ch) {
        var code = ch.charCodeAt(0)
        if ((code >= 0x2E80 && code <= 0x9FFF) ||
            (code >= 0xF900 && code <= 0xFAFF) ||
            (code >= 0xFF00 && code <= 0xFFEF))
            return 1.0
        if (ch === " " || ch === "i" || ch === "l" || ch === "I" || ch === "." || ch === "," || ch === ":")
            return 0.34
        if (ch === "W" || ch === "M" || ch === "w" || ch === "m")
            return 0.78
        return 0.54
    }

    function ocrCharCumWeights(str) {
        var cum = [0.0]
        var acc = 0.0
        for (var i = 0; i < str.length; ++i) {
            acc += ocrCharWeight(str.charAt(i))
            cum.push(acc)
        }
        return cum
    }

    function hitOcrBlock(nx, ny) {
        var blocks = bridge.viewerOcrBlocks
        if (!blocks || blocks.length === 0) return -1
        for (var i = 0; i < blocks.length; ++i) {
            var b = blocks[i]
            var padX = 0.004
            var padY = Math.max(0.004, b.h * 0.22)
            if (nx >= b.x - padX && nx <= b.x + b.w + padX &&
                ny >= b.y - padY && ny <= b.y + b.h + padY) {
                return i
            }
        }
        return -1
    }

    function nearestOcrBlock(nx, ny) {
        var blocks = bridge.viewerOcrBlocks
        if (!blocks || blocks.length === 0) return -1
        var hit = hitOcrBlock(nx, ny)
        if (hit >= 0) return hit
        var best = -1
        var bestScore = 1e18
        for (var i = 0; i < blocks.length; ++i) {
            var b = blocks[i]
            var cy = b.y + b.h * 0.5
            var dy = Math.abs(ny - cy)
            var dx = 0
            if (nx < b.x) dx = b.x - nx
            else if (nx > b.x + b.w) dx = nx - (b.x + b.w)
            // Strongly prefer blocks on the same horizontal band.
            var score = dy * 4.0 + dx
            if (score < bestScore) {
                bestScore = score
                best = i
            }
        }
        return best
    }

    function ocrCharIndexAt(block, nx) {
        if (!block || !block.text || block.text.length === 0 || block.w <= 0) return 0
        var ratio = Math.max(0, Math.min(1, (nx - block.x) / block.w))
        var cum = ocrCharCumWeights(block.text)
        var total = cum[cum.length - 1]
        if (total <= 0) return 0
        var target = ratio * total
        for (var i = 0; i < block.text.length; ++i) {
            var mid = (cum[i] + cum[i + 1]) * 0.5
            if (target < mid) return i
        }
        return block.text.length
    }

    function clearViewerTextSelection() {
        viewerSelStartBlock = -1
        viewerSelStartChar = 0
        viewerSelEndBlock = -1
        viewerSelEndChar = 0
        viewerSelectionRects = []
        viewerSelectedText = ""
    }

    function recomputeViewerSelection() {
        var blocks = bridge.viewerOcrBlocks
        if (!blocks || blocks.length === 0 || viewerSelStartBlock < 0 || viewerSelEndBlock < 0) {
            viewerSelectionRects = []
            viewerSelectedText = ""
            return
        }
        var b1 = viewerSelStartBlock, c1 = viewerSelStartChar
        var b2 = viewerSelEndBlock, c2 = viewerSelEndChar
        if (b1 > b2 || (b1 === b2 && c1 > c2)) {
            var tb = b1; b1 = b2; b2 = tb
            var tc = c1; c1 = c2; c2 = tc
        }
        if (b1 === b2 && c1 === c2) {
            viewerSelectionRects = []
            viewerSelectedText = ""
            return
        }
        var rects = []
        var textParts = []
        var lastLine = -1
        for (var i = b1; i <= b2 && i < blocks.length; ++i) {
            var b = blocks[i]
            var str = b.text || ""
            var sIdx = (i === b1) ? Math.max(0, Math.min(str.length, c1)) : 0
            var eIdx = (i === b2) ? Math.max(0, Math.min(str.length, c2)) : str.length
            if (eIdx <= sIdx) continue
            var piece = str.substring(sIdx, eIdx)
            if (textParts.length > 0) {
                textParts.push((b.line !== lastLine) ? "\n" : " ")
            }
            textParts.push(piece)
            lastLine = b.line
            var cum = ocrCharCumWeights(str)
            var total = cum[cum.length - 1]
            if (total > 0 && b.w > 0 && b.h > 0) {
                rects.push({
                    x: b.x + (cum[sIdx] / total) * b.w,
                    y: b.y,
                    w: ((cum[eIdx] - cum[sIdx]) / total) * b.w,
                    h: b.h
                })
            }
        }
        viewerSelectionRects = rects
        viewerSelectedText = textParts.join("")
    }

    function openViewerMenu(gx, gy) {
        if (!viewerCurrent) return
        var items = []
        if (viewerSelectedText.length > 0)
            items.push({ label: "复制选中文字 (Ctrl+C)", action: "copyText", danger: false })
        items.push({ label: "复制图片", action: "copy", danger: false })
        items.push({ label: "查看识别全文 (O)", action: "ocr", danger: false })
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
        if (action === "copyText") {
            if (viewerSelectedText.length > 0) {
                bridge.copyText(viewerSelectedText)
                bridge.sendToast("已复制选中文字", 0)
            }
        } else if (action === "copy") {
            if (bridge.copyImageFile(item.path)) bridge.sendToast("已复制图片到剪贴板", 0)
            else bridge.sendToast("无法复制图片", 1)
        } else if (action === "ocr") {
            bridge.showViewerOcrDialog()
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
        viewerHoverBlock = -1
        clearViewerTextSelection()
        viewerCurrent = viewerItems[viewerIndex] || null
        viewerOpen = true
        viewerRoot.forceActiveFocus()
        if (viewerCurrent && viewerCurrent.path) bridge.startViewerOcr(viewerCurrent.path)
    }

    function viewerGo(delta) {
        if (viewerItems.length === 0) return
        viewerIndex = (viewerIndex + delta + viewerItems.length) % viewerItems.length
        viewerCurrent = viewerItems[viewerIndex]
        viewerZoom = 1.0
        viewerRotation = 0
        viewerPanX = 0
        viewerPanY = 0
        viewerHoverBlock = -1
        clearViewerTextSelection()
        if (viewerCurrent && viewerCurrent.path) bridge.startViewerOcr(viewerCurrent.path)
    }

    onViewerOpenChanged: {
        if (!viewerOpen) {
            viewerHoverBlock = -1
            clearViewerTextSelection()
            bridge.clearViewerOcr()
        }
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
    onOcrOpenChanged: { if (ocrOpen) ocrDlg.open(); else ocrDlg.close() }

    Shortcut { sequence: "Ctrl+F"; onActivated: mainShell.openSearch() }
    Shortcut { sequence: "Ctrl+Alt+A"; onActivated: bridge.startScreenshot() }

    // -------- top bar: minimal chrome, only window controls --------
    Column {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            id: topBar
            width: parent.width
            height: 36
            color: theme.chrome

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                onPressed: { if (Window.window) Window.window.startSystemMove() }
                onDoubleClicked: bridge.toggleMaximize()
            }

            Row {
                anchors.right: parent.right
                anchors.top: parent.top
                height: 36

                Rectangle {
                    width: 40; height: 36
                    color: pinMouse.containsMouse ? theme.surfaceHover : "transparent"
                    Icon { anchors.centerIn: parent; name: bridge.alwaysOnTop ? "pin-filled" : "pin"; color: bridge.alwaysOnTop ? theme.accent : theme.textTertiary; size: 14 }
                    MouseArea { id: pinMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: bridge.setAlwaysOnTop(!bridge.alwaysOnTop) }
                }
                Rectangle {
                    width: 40; height: 36
                    color: minMouse.containsMouse ? theme.surfaceHover : "transparent"
                    Icon { anchors.centerIn: parent; name: "minus"; color: theme.textTertiary; size: 14 }
                    MouseArea { id: minMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: bridge.minimizeWindow() }
                }
                Rectangle {
                    width: 40; height: 36
                    color: maxMouse.containsMouse ? theme.surfaceHover : "transparent"
                    Icon { anchors.centerIn: parent; name: (Window.window && Window.window.visibility === Window.Maximized) ? "restore" : "maximize"; color: theme.textTertiary; size: 14 }
                    MouseArea { id: maxMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: bridge.toggleMaximize() }
                }
                Rectangle {
                    width: 40; height: 36
                    color: closeMouse.containsMouse ? theme.danger : "transparent"
                    Icon { anchors.centerIn: parent; name: "close"; color: closeMouse.containsMouse ? theme.accentText : theme.textTertiary; size: 14 }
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
            height: parent.height - 36
            spacing: 0

            // -------- nav rail: 60 px, chrome tone, active = accent icon only --------
            Rectangle {
                width: theme.navWidth
                height: parent.height
                color: theme.chrome

                Column {
                    anchors.top: parent.top
                    anchors.topMargin: 12
                    width: parent.width
                    spacing: 6

                    Avatar {
                        id: profileAvatar
                        anchors.horizontalCenter: parent.horizontalCenter
                        size: 36
                        source: bridge.avatarUrl(bridge.myId, false) + "?v=" + bridge.avatarRevision
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: mainShell.openProfileMenu(profileAvatar)
                        }
                    }

                    Item { width: 1; height: 6 }

                    Repeater {
                        model: [
                            { idx: 0, icon: "chat", active: "chat-filled", tip: "聊天" },
                            { idx: 1, icon: "contacts", active: "contacts-filled", tip: "通讯录" },
                            { idx: 2, icon: "folder", active: "folder-filled", tip: "聊天文件" }
                        ]
                        delegate: Item {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: 44; height: 44

                            Rectangle {
                                anchors.fill: parent
                                radius: theme.radiusLarge
                                color: navMouse.containsMouse && mainShell.page !== modelData.idx
                                       ? theme.surfaceHover : "transparent"
                            }
                            Icon {
                                anchors.centerIn: parent
                                name: mainShell.page === modelData.idx ? modelData.active : modelData.icon
                                color: mainShell.page === modelData.idx
                                       ? theme.accent
                                       : (navMouse.containsMouse ? theme.textPrimary : theme.textSecondary)
                                size: 22
                            }
                            Rectangle {
                                visible: modelData.idx === 0 && bridge.totalUnread > 0
                                width: badgeText.implicitWidth + 9
                                height: 15
                                radius: theme.radiusPill
                                x: 25; y: 3
                                color: theme.badge
                                border.width: 1.5
                                border.color: theme.chrome
                                Text {
                                    id: badgeText
                                    anchors.centerIn: parent
                                    text: bridge.totalUnread > 99 ? "99+" : String(bridge.totalUnread)
                                    color: theme.badgeText
                                    font.family: theme.fontFamily
                                    font.pixelSize: Math.max(9, theme.fontCaption - 3)
                                    font.weight: Font.Medium
                                }
                            }
                            Accessible.role: Accessible.Button
                            Accessible.name: modelData.tip
                            MouseArea {
                                id: navMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onEntered: navTipTimer.restart()
                                onExited: { navTipTimer.stop(); navTip.close() }
                                onClicked: { navTip.close(); mainShell.page = modelData.idx }
                            }
                            Timer {
                                id: navTipTimer
                                interval: theme.motionTooltip
                                repeat: false
                                onTriggered: if (navMouse.containsMouse) navTip.open()
                            }
                            Popup {
                                id: navTip
                                padding: 6
                                x: parent.width + 4
                                y: Math.round((parent.height - height) / 2)
                                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                                background: Rectangle {
                                    color: theme.tooltipBg
                                    radius: theme.radiusMedium
                                    border.width: 1
                                    border.color: theme.tooltipBorder
                                }
                                contentItem: Text {
                                    text: modelData.tip
                                    color: theme.tooltipText
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontCaption
                                }
                            }
                        }
                    }
                }

                Column {
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 16
                    width: parent.width
                    spacing: 8

                    Item {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 44; height: 44
                        Rectangle {
                            anchors.fill: parent
                            radius: theme.radiusLarge
                            color: setMouse.containsMouse && mainShell.page !== 3 ? theme.surfaceHover : "transparent"
                        }
                        Icon { anchors.centerIn: parent; name: mainShell.page === 3 ? "settings-filled" : "settings"; color: mainShell.page === 3 ? theme.accent : (setMouse.containsMouse ? theme.textPrimary : theme.textSecondary); size: 22 }
                        Accessible.role: Accessible.Button
                        Accessible.name: "设置"
                        MouseArea {
                            id: setMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onEntered: setTipTimer.restart()
                            onExited: { setTipTimer.stop(); setTip.close() }
                            onClicked: { setTip.close(); mainShell.page = 3 }
                        }
                        Timer {
                            id: setTipTimer
                            interval: theme.motionTooltip
                            repeat: false
                            onTriggered: if (setMouse.containsMouse) setTip.open()
                        }
                        Popup {
                            id: setTip
                            padding: 6
                            x: parent.width + 4
                            y: Math.round((parent.height - height) / 2)
                            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                            background: Rectangle {
                                color: theme.tooltipBg
                                radius: theme.radiusMedium
                                border.width: 1
                                border.color: theme.tooltipBorder
                            }
                            contentItem: Text {
                                text: "设置"
                                color: theme.tooltipText
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontCaption
                            }
                        }
                    }

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 7; height: 7; radius: 3.5
                        color: bridge.connectionOk ? theme.success : theme.offline
                    }
                }
            }

            // -------- content --------
            Rectangle {
                width: parent.width - theme.navWidth
                height: parent.height
                // Chrome behind pages so rounded panel corners blend into the
                // window frame instead of showing the canvas tone.
                color: theme.chrome

                Column {
                    anchors.fill: parent
                    spacing: 0

                    Rectangle {
                        width: parent.width
                        height: visible ? 28 : 0
                        visible: !bridge.connectionOk && bridge.connectionBannerText.length > 0
                        color: theme.subtleBg
                        Text {
                            anchors.centerIn: parent
                            width: parent.width - 24
                            horizontalAlignment: Text.AlignHCenter
                            text: bridge.connectionBannerText
                            color: (text.indexOf("失败") >= 0 || text.indexOf("断线") >= 0) ? theme.danger : theme.textSecondary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                        }
                    }

                    Item {
                        width: parent.width
                        height: parent.height - (bridge.connectionOk || bridge.connectionBannerText.length === 0 ? 0 : 28)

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
        width: 208
        padding: 4
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: theme.radiusLarge }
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
            width: parent.width
            spacing: 2
            Text {
                x: 8; height: 32
                verticalAlignment: Text.AlignVCenter
                width: parent.width - 16
                text: (bridge.myNick || bridge.myId) + "  (" + bridge.myId + ")"
                color: theme.textTertiary
                font.family: theme.fontFamily
                font.pixelSize: theme.fontCaption
                elide: Text.ElideRight
            }
            Item { width: parent.width; height: 2 }
            Repeater {
                model: [
                    { label: "编辑个人资料 / 分组", action: "profile" },
                    { label: "切换浅色/深色主题", action: "theme" },
                    { label: "退出登录", action: "logout" },
                    { label: "退出程序", action: "quit" }
                ]
                delegate: MenuItem {
                    text: modelData.label
                    onTriggered: {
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

    // -------- generic prompt --------
    Popup {
        id: promptDlg
        width: 380
        height: 214
        modal: true
        focus: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 20
        closePolicy: Popup.CloseOnEscape
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Column {
            spacing: 10
            Text { id: promptTitle; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontTitle; font.weight: Font.DemiBold }
            Text { id: promptLabel; color: theme.textSecondary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption }
            TextField { id: promptInput; width: parent.width; height: 40; onAccepted: promptOk.clicked() }
            Text { id: promptError; color: theme.danger; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton { height: 34; padH: 14; fontSize: theme.fontButton; kind: "ghost"; text: "取消"; onClicked: promptDlg.close() }
                AppButton {
                    id: promptOk
                    height: 34; padH: 16; fontSize: theme.fontButton; kind: "primary"; text: "确定"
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
        width: 360
        height: 196
        modal: true
        focus: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 20
        closePolicy: Popup.CloseOnEscape
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Column {
            spacing: 10
            Text { id: confirmTitle; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontTitle; font.weight: Font.DemiBold }
            Text { id: confirmText; width: parent.width; color: theme.textSecondary; font.family: theme.fontFamily; font.pixelSize: theme.fontSecondary; wrapMode: Text.WordWrap }
            Item { width: 1; height: 4 }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton { height: 34; padH: 14; fontSize: theme.fontButton; kind: "ghost"; text: "取消"; onClicked: confirmDlg.close() }
                AppButton {
                    id: confirmOk
                    height: 34; padH: 16; fontSize: theme.fontButton; kind: "danger"; text: "确定"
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

        Rectangle { anchors.fill: parent; color: theme.scrim }
        MouseArea { anchors.fill: parent; onClicked: mainShell.searchOpen = false }

        Rectangle {
            x: (parent.width - width) / 2
            y: 48
            width: Math.min(720, parent.width - 120)
            height: Math.min(600, parent.height - 100)
            radius: theme.radiusXLarge
            color: theme.surface
            border.width: 0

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
                        height: 32
                        Text { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: "搜索"; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontTitle; font.weight: Font.Medium }
                        IconButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "close"; tip: "关闭搜索"; iconColor: theme.textSecondary; size: 30; iconSize: 14; onClicked: mainShell.searchOpen = false }
                    }

                    SearchField {
                        id: searchInput
                        width: parent.width
                        height: theme.searchHeight
                        placeholder: "搜索联系人、群聊、消息与文件"
                        onEscapePressed: mainShell.searchOpen = false
                        onTextEdited: {
                            mainShell.searchText = searchInput.text
                            searchTimer.restart()
                        }
                    }

                    Row {
                        width: parent.width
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
                                height: 30; radius: theme.radiusMedium
                                color: mainShell.searchTab === modelData.id ? theme.accent
                                                                            : (tabMouse.containsMouse ? theme.accentSoft : "transparent")
                                border.width: 0
                                Text {
                                    id: tabLabel
                                    anchors.centerIn: parent
                                    text: modelData.id === "all" ? "全部"
                                          : (modelData.label + (mainShell.countSearchCategory(modelData.id) > 0 ? " " + mainShell.countSearchCategory(modelData.id) : ""))
                                    color: mainShell.searchTab === modelData.id ? theme.accentText : theme.textSecondary
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontCaption
                                    font.weight: Font.Medium
                                }
                                MouseArea {
                                    id: tabMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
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
                            color: theme.textTertiary
                            font.family: theme.fontFamily
                            font.pixelSize: Math.max(10, theme.fontCaption - 1)
                            font.weight: Font.Medium
                        }

                        Rectangle {
                            visible: modelData.kind !== "header"
                            anchors.fill: parent
                            anchors.leftMargin: 0
                            anchors.rightMargin: 0
                            radius: theme.radiusMedium
                            color: srMouse.containsMouse ? theme.surfaceHover : "transparent"

                            Rectangle {
                                id: srIconBox
                                x: 8
                                anchors.verticalCenter: parent.verticalCenter
                                width: 36; height: 36; radius: theme.radiusMedium
                                color: theme.subtleBg
                                visible: modelData.kind === "message" || modelData.kind === "file"
                                Icon {
                                    anchors.centerIn: parent
                                    name: modelData.kind === "file" ? "file" : "chat"
                                    color: theme.textSecondary
                                    size: 18
                                }
                            }
                            Avatar {
                                visible: modelData.kind === "contact" || modelData.kind === "group"
                                x: 8
                                anchors.verticalCenter: parent.verticalCenter
                                size: 36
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
                                    color: theme.textPrimary
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                }
                                Text {
                                    width: parent.width
                                    text: modelData.subtitle || ""
                                    color: theme.textSecondary
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontCaption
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

                Text {
                    anchors.centerIn: parent
                    visible: mainShell.searchText.trim().length > 0 && mainShell.searchModel.length === 0
                    text: "没有找到匹配结果"
                    color: theme.textTertiary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontSecondary
                }
            }
        }
    }
    Timer { id: searchTimer; interval: 220; onTriggered: bridge.searchChanged(mainShell.searchText) }

    // -------- chat info dialog --------
    Popup {
        id: chatInfoDlg
        width: 360
        height: chatInfoCol.implicitHeight + 40
        modal: true
        focus: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 22
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: mainShell.chatInfoOpen = false
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Column {
            id: chatInfoCol
            spacing: 12
            Row {
                spacing: 12
                Avatar {
                    size: 48
                    source: bridge.avatarUrl(bridge.chatInfo.peerId || "", false) + "?v=" + bridge.avatarRevision
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text { text: bridge.chatInfo.title || ""; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontTitle; font.weight: Font.DemiBold }
                    Text { visible: (bridge.chatInfo.peerId || "").length > 0; text: "账号：" + (bridge.chatInfo.peerId || ""); color: theme.textSecondary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption }
                }
            }
            Row {
                spacing: 8
                AppButton { height: 34; padH: 12; fontSize: theme.fontCaption; kind: "ghost"; text: "查找聊天内容"; onClicked: { mainShell.chatInfoOpen = false; mainShell.openSearch() } }
                AppButton { height: 34; padH: 12; fontSize: theme.fontCaption; kind: "ghost"; text: "聊天文件"; onClicked: { var c = bridge.chatInfo.convId; mainShell.chatInfoOpen = false; mainShell.openChatFiles(c) } }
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
                    height: 34; padH: 14; fontSize: theme.fontCaption; kind: "danger"; text: "删除会话"
                    onClicked: {
                        var c = bridge.chatInfo.convId
                        mainShell.chatInfoOpen = false
                        bridge.deleteConversation(c)
                    }
                }
                AppButton { anchors.right: parent.right; height: 34; padH: 14; fontSize: theme.fontCaption; kind: "ghost"; text: "关闭"; onClicked: mainShell.chatInfoOpen = false }
            }
        }
    }

    // -------- group info dialog --------
    Popup {
        id: groupInfoDlg
        width: 440
        height: Math.min(620, mainShell.height - 40)
        modal: true
        focus: true
        x: (mainShell.width - width) / 2
        y: Math.max(12, (mainShell.height - height) / 2)
        padding: 22
        closePolicy: Popup.CloseOnEscape
        onClosed: {
            mainShell.groupInfoOpen = false
            mainShell.groupAddOpen = false
        }
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusLarge }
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
                        Text { width: parent.width; text: bridge.groupInfo.name || "群聊信息"; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontPageTitle; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        Text { text: (bridge.groupInfo.memberCount || 0) + " 人 · 群 ID " + (bridge.groupInfo.groupId || "").substring(0, 8); color: theme.textSecondary; font.family: theme.fontFamily; font.pixelSize: theme.fontSecondary }
                    }
                    IconButton { icon: "close"; iconColor: theme.textSecondary; size: 30; iconSize: 14; onClicked: mainShell.groupInfoOpen = false }
                }
                Text { text: "群公告"; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontBody; font.weight: Font.Medium }
                Text {
                    width: parent.width
                    text: (bridge.groupInfo.announcement || "").length ? bridge.groupInfo.announcement : "暂无公告"
                    color: theme.textSecondary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontSecondary
                    wrapMode: Text.WordWrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
                Text { text: "成员"; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontBody; font.weight: Font.Medium }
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
                    radius: theme.radiusMedium
                    color: mainShell.groupSelectedMember === modelData.userId ? theme.accent
                           : (gmMouse.containsMouse ? theme.surfaceHover : "transparent")
                    Avatar {
                        x: 6; anchors.verticalCenter: parent.verticalCenter
                        size: 32
                        source: bridge.avatarUrl(modelData.avatarKey || "", false) + "?v=" + bridge.avatarRevision
                    }
                    Column {
                        anchors.left: parent.left; anchors.leftMargin: 48
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 1
                        Text { width: parent.width; text: modelData.name || ""; color: mainShell.groupSelectedMember === modelData.userId ? theme.accentText : theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontSecondary; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        Text { width: parent.width; text: modelData.roleLabel + " · " + modelData.userId; color: mainShell.groupSelectedMember === modelData.userId ? theme.accentText : theme.textTertiary; opacity: mainShell.groupSelectedMember === modelData.userId ? 0.82 : 1.0; font.family: theme.fontFamily; font.pixelSize: Math.max(10, theme.fontCaption - 1); elide: Text.ElideRight }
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
                    AppButton { height: 32; padH: 12; fontSize: theme.fontCaption; kind: "ghost"; text: "添加成员"; onClicked: { mainShell.groupAddSelected = ({}); mainShell.rebuildGroupAddCandidates(); mainShell.groupAddOpen = true } }
                    AppButton { height: 32; padH: 12; fontSize: theme.fontCaption; kind: "ghost"; text: "修改公告"; onClicked: mainShell.askText("修改群公告", "公告内容", bridge.groupInfo.announcement || "", false, function(t) { bridge.updateGroupAnnouncement(mainShell.activeGroupConvId, t) }) }
                    AppButton { height: 32; padH: 12; fontSize: theme.fontCaption; kind: "ghost"; text: "我的群昵称"; onClicked: mainShell.askText("我的群昵称", "昵称", bridge.groupInfo.myAlias || "", false, function(t) { bridge.updateGroupAlias(mainShell.activeGroupConvId, t) }) }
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
                            height: 32; padH: 12; fontSize: theme.fontCaption; kind: "danger"; text: "移出成员"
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
                            height: 32; padH: 12; fontSize: theme.fontCaption; kind: "danger"; text: "退出群聊"
                            onClicked: mainShell.askConfirm("退出群聊", "确定退出该群聊？", "退出", function() {
                                var c = mainShell.activeGroupConvId
                                mainShell.groupInfoOpen = false
                                bridge.groupLeave(c)
                            })
                        }
                        AppButton {
                            visible: bridge.groupInfo.isOwner === true
                            height: 32; padH: 12; fontSize: theme.fontCaption; kind: "danger"; text: "解散群聊"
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
        focus: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 20
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.groupAddOpen = false
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Item {
            width: groupAddDlg.availableWidth
            height: groupAddDlg.availableHeight

            Item {
                id: gaTop
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 30
                Text { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: "添加成员"; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontTitle; font.weight: Font.DemiBold }
                IconButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "close"; iconColor: theme.textSecondary; size: 28; iconSize: 13; onClicked: mainShell.groupAddOpen = false }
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
                    height: 44; radius: theme.radiusMedium
                    color: gaMouse.containsMouse ? theme.surfaceHover : "transparent"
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
                        color: theme.textPrimary
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontSecondary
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
                AppButton { height: 34; padH: 14; fontSize: theme.fontSecondary; kind: "ghost"; text: "取消"; onClicked: mainShell.groupAddOpen = false }
                AppButton {
                    height: 34; padH: 16; fontSize: theme.fontSecondary; kind: "primary"; text: "添加"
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
        focus: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 22
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.groupCreateOpen = false
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Item {
            width: groupCreateDlg.availableWidth
            height: groupCreateDlg.availableHeight

            Column {
                id: gcTop
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 10

                Text { text: "发起群聊"; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontPageTitle; font.weight: Font.DemiBold }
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
                        radius: theme.radiusMedium
                        color: gcMouse.containsMouse ? theme.surfaceHover : "transparent"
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
                        Avatar {
                            visible: rowShown
                            x: 38; anchors.verticalCenter: parent.verticalCenter
                            size: 30
                            source: rowShown ? (bridge.avatarUrl(model.avatarKey || model.userId, false) + "?v=" + bridge.avatarRevision) : ""
                        }
                        Text {
                            anchors.left: parent.left; anchors.leftMargin: 76
                            anchors.right: parent.right; anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: rowShown ? (model.title || model.userId) : ""
                            color: theme.textPrimary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontSecondary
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
                AppButton { height: 36; padH: 16; fontSize: theme.fontSecondary; kind: "ghost"; text: "取消"; onClicked: mainShell.groupCreateOpen = false }
                AppButton {
                    height: 36; padH: 18; fontSize: theme.fontSecondary; kind: "primary"; text: "创建"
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
        focus: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 24
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.addContactOpen = false
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Column {
            spacing: 10
            Text { text: "添加联系人"; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontPageTitle; font.weight: Font.DemiBold }
            Text { text: "搜索同一局域网内的用户，或直接输入对方 ID。"; color: theme.textTertiary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption }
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
                AppButton { id: addSearchBtn; height: 40; padH: 16; fontSize: theme.fontSecondary; kind: "ghost"; text: "搜索"; onClicked: bridge.directorySearch(addSearchInput.text) }
            }
            Rectangle {
                width: parent.width
                height: 170
                radius: theme.radiusMedium
                color: theme.surfaceAlt
                border.width: 0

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
                        height: 40; radius: theme.radiusMedium
                        color: acMouse.containsMouse && !modelData.exists ? theme.surfaceHover : "transparent"
                        opacity: modelData.exists ? 0.55 : 1.0
                        Text {
                            x: 10; anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 20
                            text: (modelData.nickname || modelData.userId) + "    @" + modelData.userId + (modelData.exists ? "  · 已是联系人" : "")
                            color: theme.textPrimary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontSecondary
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
                    color: theme.textTertiary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                }
            }
            TextField { id: addContactId; width: parent.width; height: 40; placeholder: "用户 ID" }
            TextField { id: addContactNick; width: parent.width; height: 40; placeholder: "备注昵称（可选）" }
            Text { text: "双方需连接同一个局域网服务器。"; color: theme.textTertiary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption }
            Row {
                anchors.right: parent.right
                spacing: 8
                AppButton { height: 36; padH: 16; fontSize: theme.fontSecondary; kind: "ghost"; text: "取消"; onClicked: mainShell.addContactOpen = false }
                AppButton {
                    height: 36; padH: 18; fontSize: theme.fontSecondary; kind: "primary"; text: "添加"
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
        focus: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 22
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.chatFilesOpen = false
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusLarge }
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
                    Text { anchors.left: parent.left; anchors.right: cfCloseBtn.left; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; text: bridge.chatFilesTitle; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontPageTitle; font.weight: Font.DemiBold; elide: Text.ElideRight }
                    IconButton { id: cfCloseBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "close"; iconColor: theme.textSecondary; size: 30; iconSize: 14; onClicked: mainShell.chatFilesOpen = false }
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
                            height: 34; radius: theme.radiusMedium
                            color: mainShell.chatFilesFilterKind === modelData.id ? theme.accent : theme.surfaceAlt
                            border.width: 0
                            Text { id: cfTab; anchors.centerIn: parent; text: modelData.label; color: mainShell.chatFilesFilterKind === modelData.id ? theme.accentText : theme.textSecondary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption; font.weight: Font.Medium }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { mainShell.chatFilesFilterKind = modelData.id; bridge.setChatFilesFilter(modelData.id, mainShell.chatFilesQuery) } }
                        }
                    }
                    AppButton { height: 34; padH: 12; fontSize: theme.fontCaption; kind: "ghost"; text: "刷新"; onClicked: bridge.loadChatFiles(mainShell.chatFilesTargetConv, mainShell.chatFilesScopeCurrent) }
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
                            width: cs1.implicitWidth + 24; height: 28; radius: theme.radiusMedium
                            color: mainShell.chatFilesScopeCurrent ? theme.accent : theme.surfaceAlt
                            border.width: 0
                            Text { id: cs1; anchors.centerIn: parent; text: "当前聊天"; color: mainShell.chatFilesScopeCurrent ? theme.accentText : theme.textSecondary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption; font.weight: Font.Medium }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { mainShell.chatFilesScopeCurrent = true; bridge.loadChatFiles(mainShell.chatFilesTargetConv, true) } }
                        }
                        Rectangle {
                            width: cs2.implicitWidth + 24; height: 28; radius: theme.radiusMedium
                            color: !mainShell.chatFilesScopeCurrent ? theme.accent : theme.surfaceAlt
                            border.width: 0
                            Text { id: cs2; anchors.centerIn: parent; text: "全部文件"; color: !mainShell.chatFilesScopeCurrent ? theme.accentText : theme.textSecondary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption; font.weight: Font.Medium }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { mainShell.chatFilesScopeCurrent = false; bridge.loadChatFiles(mainShell.chatFilesTargetConv, false) } }
                        }
                    }
                    Text { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: chatFilesList.count + " 项"; color: theme.textTertiary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption }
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
                    radius: theme.radiusMedium
                    color: theme.surfaceAlt
                    border.width: 0

                    Rectangle {
                        id: cfThumb
                        x: 10; anchors.verticalCenter: parent.verticalCenter
                        width: 44; height: 44; radius: theme.radiusMedium
                        color: theme.subtleBg
                        clip: true
                        Image { visible: model.isImage && model.imageUrl.length > 0; anchors.fill: parent; source: model.imageUrl; fillMode: Image.PreserveAspectCrop; asynchronous: true; cache: true }
                        Text { visible: !(model.isImage && model.imageUrl.length > 0); anchors.centerIn: parent; text: model.fileExt; color: theme.textSecondary; font.family: theme.fontFamily; font.pixelSize: model.fileExt.length >= 4 ? Math.max(10, theme.fontCaption - 2) : theme.fontCaption; font.weight: Font.Medium }
                    }
                    Column {
                        anchors.left: cfThumb.right; anchors.leftMargin: 10
                        anchors.right: cfActions.left; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        Text { width: parent.width; text: model.fileName; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontSecondary; font.weight: Font.DemiBold; elide: Text.ElideMiddle }
                        Text { width: parent.width; text: model.sizeText + " · " + model.stateText; color: model.failed ? theme.danger : theme.textTertiary; font.family: theme.fontFamily; font.pixelSize: Math.max(10, theme.fontCaption - 1); elide: Text.ElideRight }
                    }
                    Row {
                        id: cfActions
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 6
                        AppButton { visible: model.actionKind !== "none"; height: 28; padH: 10; fontSize: Math.max(10, theme.fontCaption - 1); kind: "ghost"; text: model.actionText; onClicked: bridge.attachmentAction(model.attachmentId, model.actionKind) }
                        AppButton { height: 28; padH: 10; fontSize: Math.max(10, theme.fontCaption - 1); kind: "ghost"; text: "打开"; onClicked: bridge.openAttachmentById(model.attachmentId) }
                        AppButton {
                            height: 28; padH: 10; fontSize: Math.max(10, theme.fontCaption - 1); kind: "ghost"; text: "另存为"
                            onClicked: {
                                mainShell.chatFilesSaveAid = model.attachmentId
                                saveFileDialog.currentFile = bridge.defaultSaveUrl(model.fileName)
                                saveFileDialog.open()
                            }
                        }
                        AppButton {
                            visible: mainShell.chatFilesScopeCurrent && mainShell.chatFilesTargetConv.length > 0
                            height: 28; padH: 10; fontSize: Math.max(10, theme.fontCaption - 1); kind: "ghost"; text: "定位"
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
        focus: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 20
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.forwardOpen = false
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Item {
            width: forwardDlg.availableWidth
            height: forwardDlg.availableHeight

            Item {
                id: fwTop
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 30
                Text { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: "转发图片"; color: theme.textPrimary; font.family: theme.fontFamily; font.pixelSize: theme.fontTitle; font.weight: Font.DemiBold }
                IconButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "close"; iconColor: theme.textSecondary; size: 28; iconSize: 13; onClicked: mainShell.forwardOpen = false }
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
                    height: 52; radius: theme.radiusMedium
                    color: fwMouse.containsMouse ? theme.surfaceHover : "transparent"
                    Avatar {
                        x: 6; anchors.verticalCenter: parent.verticalCenter
                        size: 36
                        source: bridge.avatarUrl(modelData.avatarKey || "", modelData.isGroup === true) + "?v=" + bridge.avatarRevision
                    }
                    Text {
                        anchors.left: parent.left; anchors.leftMargin: 52
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.title || modelData.convId
                        color: theme.textPrimary
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBody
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
            else if (event.key === Qt.Key_O && mainShell.viewerCurrent) { bridge.showViewerOcrDialog(); event.accepted = true }
            else if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_C) {
                if (mainShell.viewerSelectedText.length > 0) {
                    bridge.copyText(mainShell.viewerSelectedText)
                    bridge.sendToast("已复制选中文字", 0)
                } else if (mainShell.viewerCurrent) {
                    if (bridge.copyImageFile(mainShell.viewerCurrent.path)) bridge.sendToast("已复制图片到剪贴板", 0)
                }
                event.accepted = true
            } else if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_S) { viewerSaveDialog.open(); event.accepted = true }
            else if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_P) {
                if (mainShell.viewerCurrent) mainShell.openPrint(mainShell.viewerCurrent.path)
                event.accepted = true
            }
        }

        Rectangle { anchors.fill: parent; color: theme.overlayBg }

        Rectangle {
            id: viewerTop
            width: parent.width; height: 48
            color: theme.overlayBar
            Row {
                x: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                Text { anchors.verticalCenter: parent.verticalCenter; text: mainShell.viewerTitle; color: theme.overlayText; font.family: theme.fontFamily; font.pixelSize: theme.fontBody; font.weight: Font.Medium }
                Text { anchors.verticalCenter: parent.verticalCenter; visible: mainShell.viewerItems.length > 1; text: (mainShell.viewerIndex + 1) + " / " + mainShell.viewerItems.length; color: theme.overlayTextMuted; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption }
            }
            Row {
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                DarkButton { text: "旋转"; onClicked: mainShell.viewerRotation = (mainShell.viewerRotation + 90) % 360 }
                DarkButton { text: mainShell.viewerZoom === 1.0 ? "1:1" : "适应"; onClicked: { if (mainShell.viewerZoom === 1.0) mainShell.viewerZoom = 2.0; else { mainShell.viewerZoom = 1.0; mainShell.viewerPanX = 0; mainShell.viewerPanY = 0 } } }
                DarkButton { text: "复制"; onClicked: { if (mainShell.viewerCurrent && bridge.copyImageFile(mainShell.viewerCurrent.path)) bridge.sendToast("已复制图片到剪贴板", 0) } }
                DarkButton { text: bridge.viewerOcrBusy ? "识别中…" : "全文"; onClicked: { if (mainShell.viewerCurrent) bridge.showViewerOcrDialog() } }
                DarkButton { text: "转发"; onClicked: { if (mainShell.viewerCurrent) mainShell.openForward(mainShell.viewerCurrent.path) } }
                DarkButton { text: "打印"; onClicked: { if (mainShell.viewerCurrent) mainShell.openPrint(mainShell.viewerCurrent.path) } }
                DarkButton { text: "定位"; visible: mainShell.viewerCurrent && (mainShell.viewerCurrent.convId || "").length > 0; onClicked: { var c = mainShell.viewerCurrent.convId, u = mainShell.viewerCurrent.msgUuid; mainShell.viewerOpen = false; bridge.locateMessageInChat(c, u) } }
                DarkButton { text: "打开"; onClicked: { if (mainShell.viewerCurrent) bridge.openWithSystem(mainShell.viewerCurrent.path) } }
                DarkButton { text: "另存为"; onClicked: { if (mainShell.viewerCurrent) viewerSaveDialog.currentFile = bridge.defaultSaveUrl(mainShell.viewerCurrent.title || "image.png"); viewerSaveDialog.open() } }
                IconButton { icon: "close"; tip: "关闭"; iconColor: theme.overlayText; size: 32; iconSize: 15; hoverColor: theme.overlayHover; onClicked: mainShell.viewerOpen = false }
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

                readonly property real natW: implicitWidth > 0 ? implicitWidth : 1
                readonly property real natH: implicitHeight > 0 ? implicitHeight : 1
                readonly property real fitScale: Math.min(width / natW, height / natH)
                readonly property real dispW: natW * fitScale
                readonly property real dispH: natH * fitScale

                // Child of viewerImage so zoom, rotation, and pan align boxes pixel-for-pixel.
                Item {
                    id: ocrOverlay
                    x: (viewerImage.width - viewerImage.dispW) / 2
                    y: (viewerImage.height - viewerImage.dispH) / 2
                    width: viewerImage.dispW
                    height: viewerImage.dispH
                    visible: viewerImage.status === Image.Ready && bridge.viewerOcrBlocks.length > 0

                    // Faint hover tint on hovered text block
                    Repeater {
                        model: bridge.viewerOcrBlocks
                        delegate: Rectangle {
                            visible: index === mainShell.viewerHoverBlock && mainShell.viewerSelectedText.length === 0
                            x: modelData.x * ocrOverlay.width - 2
                            y: modelData.y * ocrOverlay.height - 1
                            width: modelData.w * ocrOverlay.width + 4
                            height: modelData.h * ocrOverlay.height + 2
                            radius: 2
                            color: theme.info
                            opacity: 0.14
                        }
                    }

                    // WeChat-style translucent blue selection highlights over recognized text
                    Repeater {
                        model: mainShell.viewerSelectionRects
                        delegate: Rectangle {
                            x: modelData.x * ocrOverlay.width - 1
                            y: modelData.y * ocrOverlay.height - 1
                            width: Math.max(2, modelData.w * ocrOverlay.width + 2)
                            height: Math.max(4, modelData.h * ocrOverlay.height + 2)
                            radius: 2
                            color: theme.info
                            opacity: 0.38
                        }
                    }
                }
            }

            property real lastX: 0
            property real lastY: 0
            property bool dragging: false
            property bool selectingText: false

            function toImageNorm(mouseItem, mx, my) {
                if (!ocrOverlay.visible || ocrOverlay.width <= 0 || ocrOverlay.height <= 0) return null
                var pt = mouseItem.mapToItem(ocrOverlay, mx, my)
                return { x: pt.x / ocrOverlay.width, y: pt.y / ocrOverlay.height }
            }

            MouseArea {
                id: viewerMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                cursorShape: viewerArea.selectingText || mainShell.viewerHoverBlock >= 0
                             ? Qt.IBeamCursor
                             : (viewerArea.dragging ? Qt.ClosedHandCursor : Qt.ArrowCursor)
                onPressed: function(mouse) {
                    if (mouse.button === Qt.RightButton) {
                        var mp = mapToItem(mainShell, mouse.x, mouse.y)
                        mainShell.openViewerMenu(mp.x, mp.y)
                        return
                    }
                    var norm = viewerArea.toImageNorm(viewerMouse, mouse.x, mouse.y)
                    if (norm) {
                        var hit = mainShell.hitOcrBlock(norm.x, norm.y)
                        if (hit >= 0) {
                            var blk = bridge.viewerOcrBlocks[hit]
                            var ch = mainShell.ocrCharIndexAt(blk, norm.x)
                            viewerArea.selectingText = true
                            viewerArea.dragging = false
                            mainShell.viewerSelStartBlock = hit
                            mainShell.viewerSelStartChar = ch
                            mainShell.viewerSelEndBlock = hit
                            mainShell.viewerSelEndChar = ch
                            mainShell.recomputeViewerSelection()
                            return
                        }
                    }
                    mainShell.clearViewerTextSelection()
                    viewerArea.selectingText = false
                    viewerArea.lastX = mouse.x
                    viewerArea.lastY = mouse.y
                    viewerArea.dragging = true
                }
                onPositionChanged: function(mouse) {
                    if (viewerArea.selectingText) {
                        if (!(mouse.buttons & Qt.LeftButton)) {
                            viewerArea.selectingText = false
                            return
                        }
                        var normSel = viewerArea.toImageNorm(viewerMouse, mouse.x, mouse.y)
                        if (normSel) {
                            var nb = mainShell.nearestOcrBlock(normSel.x, normSel.y)
                            if (nb >= 0) {
                                var b = bridge.viewerOcrBlocks[nb]
                                mainShell.viewerSelEndBlock = nb
                                mainShell.viewerSelEndChar = mainShell.ocrCharIndexAt(b, normSel.x)
                                mainShell.recomputeViewerSelection()
                            }
                        }
                        return
                    }
                    if (viewerArea.dragging) {
                        if (!(mouse.buttons & Qt.LeftButton)) {
                            viewerArea.dragging = false
                            return
                        }
                        mainShell.viewerPanX += mouse.x - viewerArea.lastX
                        mainShell.viewerPanY += mouse.y - viewerArea.lastY
                        viewerArea.lastX = mouse.x
                        viewerArea.lastY = mouse.y
                        return
                    }
                    var normHover = viewerArea.toImageNorm(viewerMouse, mouse.x, mouse.y)
                    mainShell.viewerHoverBlock = normHover ? mainShell.hitOcrBlock(normHover.x, normHover.y) : -1
                }
                onExited: {
                    if (!viewerArea.selectingText) mainShell.viewerHoverBlock = -1
                }
                onReleased: {
                    viewerArea.dragging = false
                    viewerArea.selectingText = false
                }
                onDoubleClicked: function(mouse) {
                    if (mouse.button !== Qt.LeftButton) return
                    var norm = viewerArea.toImageNorm(viewerMouse, mouse.x, mouse.y)
                    if (norm) {
                        var hit = mainShell.hitOcrBlock(norm.x, norm.y)
                        if (hit >= 0) {
                            var blk = bridge.viewerOcrBlocks[hit]
                            mainShell.viewerSelStartBlock = hit
                            mainShell.viewerSelStartChar = 0
                            mainShell.viewerSelEndBlock = hit
                            mainShell.viewerSelEndChar = (blk.text || "").length
                            mainShell.recomputeViewerSelection()
                            return
                        }
                    }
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
                icon: "back"; tip: "上一张"; iconColor: theme.overlayText; size: 40; iconSize: 22; hoverColor: theme.overlayHover
                onClicked: mainShell.viewerGo(-1)
            }
            IconButton {
                visible: mainShell.viewerItems.length > 1
                anchors.right: parent.right; anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                icon: "back"; tip: "下一张"; iconColor: theme.overlayText; size: 40; iconSize: 22; hoverColor: theme.overlayHover; rotation: 180
                onClicked: mainShell.viewerGo(1)
            }
        }

        Rectangle {
            id: viewerHint
            width: parent.width; height: 30
            anchors.bottom: parent.bottom
            color: theme.overlayBar
            Text {
                anchors.centerIn: parent
                text: bridge.viewerOcrBusy
                      ? "正在自动识别图片文字… · 滚轮缩放 · 拖动平移 · R 旋转 · Esc 关闭"
                      : (mainShell.viewerSelectedText.length > 0
                         ? ("已选中 " + mainShell.viewerSelectedText.length + " 字 · Ctrl+C 或右键复制文字 · 点击空白取消")
                         : (bridge.viewerOcrBlocks.length > 0
                            ? "已自动识别 · 拖选或双击图片文字即可复制 · 滚轮缩放 · R 旋转 · Esc 关闭"
                            : "滚轮缩放 · 拖动平移 · 双击 1:1 · R 旋转 · 右键菜单 · ←/→ 切换 · Esc 关闭"))
                color: theme.overlayTextMuted
                font.family: theme.fontFamily
                font.pixelSize: Math.max(10, theme.fontCaption - 1)
            }
        }
    }

    // image viewer context menu
    Popup {
        id: viewerMenu
        width: 208
        padding: 4
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Column {
            width: parent.width
            spacing: 2
            Repeater {
                model: mainShell.viewerMenuModel
                delegate: MenuItem {
                    text: modelData.label
                    onTriggered: mainShell.handleViewerMenuAction(modelData.action)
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
        focus: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 0
        closePolicy: Popup.CloseOnEscape
        onClosed: mainShell.printOpen = false
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface {
            radius: theme.radiusXLarge
            fill: theme.surface
            edge: theme.controlBorder
        }

        readonly property color cardColor: theme.surfaceAlt
        readonly property color cardEdge: theme.controlBorder
        readonly property color labelColor: theme.textPrimary
        readonly property color dividerColor: theme.border
        readonly property color fieldColor: theme.canvas
        readonly property color fieldEdge: theme.controlBorder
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
                    color: theme.textPrimary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontSecondary
                    font.weight: Font.Medium
                }
                IconButton {
                    anchors.right: parent.right; anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "close"; tip: "关闭打印"; iconColor: theme.textSecondary
                    size: 30; iconSize: 13
                    hoverColor: theme.dangerSoft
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
                    radius: theme.radiusMedium
                    color: theme.subtleBg
                    border.width: 1
                    border.color: printDlg.cardEdge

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
                        color: theme.shadowColor
                    }
                    Rectangle {
                        x: previewPane.sheetX
                        y: previewPane.sheetY
                        width: previewPane.sheetW
                        height: previewPane.sheetH
                        color: theme.overlayText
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
                            width: parent.width; height: 52; radius: theme.radiusMedium
                            color: printDlg.cardColor
                            border.width: 1
                            border.color: printDlg.cardEdge
                            Text {
                                anchors.left: parent.left; anchors.leftMargin: 16
                                anchors.verticalCenter: parent.verticalCenter
                                text: "打印机"
                                color: printDlg.labelColor
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontBody
                                font.weight: Font.DemiBold
                            }
                            Dropdown {
                                anchors.right: parent.right; anchors.rightMargin: 16
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(220, parent.width * 0.56); height: 34
                                options: mainShell.printPrinterOptions
                                currentId: mainShell.printPrinter
                                placeholder: "选择打印机"
                                fillColor: printDlg.fieldColor
                                edgeColor: printDlg.fieldEdge
                                textColor: theme.textPrimary
                                boxRadius: theme.radiusLarge
                                fontSize: theme.fontSecondary
                                onSelected: function(id) { mainShell.printPrinter = id }
                            }
                        }

                        // copies
                        Rectangle {
                            width: parent.width; height: 52; radius: theme.radiusMedium
                            color: printDlg.cardColor
                            border.width: 1
                            border.color: printDlg.cardEdge
                            Text {
                                anchors.left: parent.left; anchors.leftMargin: 16
                                anchors.verticalCenter: parent.verticalCenter
                                text: "份数"
                                color: printDlg.labelColor
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontBody
                                font.weight: Font.DemiBold
                            }
                            Rectangle {
                                anchors.right: parent.right; anchors.rightMargin: 16
                                anchors.verticalCenter: parent.verticalCenter
                                width: 96; height: 32; radius: theme.radiusLarge
                                color: printDlg.fieldColor
                                border.width: 1
                                border.color: printDlg.fieldEdge
                                Text {
                                    anchors.left: parent.left; anchors.leftMargin: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: String(mainShell.printCopies)
                                    color: theme.textPrimary
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontSecondary
                                }
                                Column {
                                    anchors.right: parent.right; anchors.rightMargin: 4
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 1
                                    Item {
                                        width: 20; height: 12
                                        Icon { anchors.centerIn: parent; name: "arrow-down"; rotation: 180; color: theme.textTertiary; size: 10 }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: mainShell.printCopies = Math.min(99, mainShell.printCopies + 1)
                                        }
                                    }
                                    Item {
                                        width: 20; height: 12
                                        Icon { anchors.centerIn: parent; name: "arrow-down"; color: theme.textTertiary; size: 10 }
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
                            width: parent.width; height: 96; radius: theme.radiusMedium
                            color: printDlg.cardColor
                            border.width: 1
                            border.color: printDlg.cardEdge
                            Item {
                                width: parent.width; height: 47
                                Text {
                                    anchors.left: parent.left; anchors.leftMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "纸张大小"
                                    color: printDlg.labelColor
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
                                    font.weight: Font.DemiBold
                                }
                                Dropdown {
                                    anchors.right: parent.right; anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.min(220, parent.width * 0.56); height: 34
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
                                    textColor: theme.textPrimary
                                    boxRadius: theme.radiusLarge
                                    fontSize: theme.fontSecondary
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
                                    font.pixelSize: theme.fontBody
                                    font.weight: Font.DemiBold
                                }
                                Dropdown {
                                    anchors.right: parent.right; anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.min(220, parent.width * 0.56); height: 34
                                    options: [{ id: "portrait", name: "竖排" }, { id: "landscape", name: "横排" }]
                                    currentId: mainShell.printLandscape ? "landscape" : "portrait"
                                    fillColor: printDlg.fieldColor
                                    edgeColor: printDlg.fieldEdge
                                    textColor: theme.textPrimary
                                    boxRadius: theme.radiusLarge
                                    fontSize: theme.fontSecondary
                                    onSelected: function(id) { mainShell.printLandscape = (id === "landscape") }
                                }
                            }
                        }

                        // auto fill + auto rotate
                        Rectangle {
                            width: parent.width; height: 96; radius: theme.radiusMedium
                            color: printDlg.cardColor
                            border.width: 1
                            border.color: printDlg.cardEdge
                            Item {
                                width: parent.width; height: 47
                                Text {
                                    anchors.left: parent.left; anchors.leftMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "自动填充"
                                    color: printDlg.labelColor
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontBody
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
                                    font.pixelSize: theme.fontBody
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
                        AppButton { width: 94; height: theme.buttonHeight; fontSize: theme.fontButton; kind: "ghost"; text: "取消"; onClicked: mainShell.printOpen = false }
                        AppButton {
                            width: 94; height: theme.buttonHeight; fontSize: theme.fontButton; kind: "primary"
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

    // -------- OCR result dialog --------
    Popup {
        id: ocrDlg
        width: Math.min(580, mainShell.width - 64)
        height: Math.min(480, mainShell.height - 64)
        modal: true
        focus: true
        x: (mainShell.width - width) / 2
        y: (mainShell.height - height) / 2
        padding: 0
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: mainShell.ocrOpen = false
        Overlay.modal: Rectangle { color: theme.scrim }
        background: DialogSurface {
            radius: theme.radiusXLarge
            fill: theme.surface
            edge: theme.controlBorder
        }

        Connections {
            target: bridge
            function onOcrStateChanged() {
                if (!bridge.ocrBusy) ocrTextEdit.text = bridge.ocrText
            }
        }
        onOpened: {
            ocrTextEdit.text = bridge.ocrText
            ocrTextEdit.forceActiveFocus()
        }

        contentItem: Item {
            width: ocrDlg.availableWidth
            height: ocrDlg.availableHeight

            // Header
            Item {
                id: ocrHeader
                width: parent.width
                height: 54

                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: 20
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 10
                    Rectangle {
                        width: 30; height: 30; radius: theme.radiusMedium
                        color: theme.accentSoft
                        anchors.verticalCenter: parent.verticalCenter
                        Icon { anchors.centerIn: parent; name: "ocr"; color: theme.accent; size: 17 }
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 1
                        Text {
                            text: "文字识别 (OCR)"
                            color: theme.textPrimary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBody
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: bridge.ocrBusy ? "正在进行多通道预处理与高精度识别…"
                                  : (bridge.ocrEngine.length > 0 ? ("引擎：" + bridge.ocrEngine) : "离线本地识别")
                            color: theme.textTertiary
                            font.family: theme.fontFamily
                            font.pixelSize: Math.max(10, theme.fontCaption - 1)
                        }
                    }
                }
                IconButton {
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "close"
                    tip: "关闭"
                    iconColor: theme.textSecondary
                    size: 30
                    iconSize: 14
                    hoverColor: theme.dangerSoft
                    onClicked: mainShell.ocrOpen = false
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: theme.border
                }
            }

            // Body
            Rectangle {
                id: ocrBodyCard
                anchors.top: ocrHeader.bottom
                anchors.bottom: ocrFooter.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 18
                radius: theme.radiusLarge
                color: theme.inputSurface
                border.width: 1
                border.color: ocrTextEdit.activeFocus ? theme.accent : theme.border

                Column {
                    anchors.centerIn: parent
                    visible: bridge.ocrBusy
                    spacing: 12
                    width: parent.width - 48
                    BusyIndicator {
                        anchors.horizontalCenter: parent.horizontalCenter
                        running: bridge.ocrBusy
                        width: 32; height: 32
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "正在优化图像对比度并识别文字，请稍候…"
                        color: theme.textSecondary
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontSecondary
                    }
                }

                Column {
                    anchors.centerIn: parent
                    visible: !bridge.ocrBusy && bridge.ocrError.length > 0
                    spacing: 8
                    width: parent.width - 48
                    Text {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        text: "未能完成识别"
                        color: theme.danger
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBody
                        font.weight: Font.Medium
                    }
                    Text {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        text: bridge.ocrError
                        color: theme.textSecondary
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                        wrapMode: Text.WordWrap
                        lineHeight: 1.45
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: !bridge.ocrBusy && bridge.ocrError.length === 0 && ocrTextEdit.text.length === 0
                    text: "未在图片中检测到可识别的文字"
                    color: theme.textTertiary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontSecondary
                }

                Flickable {
                    id: ocrFlick
                    anchors.fill: parent
                    anchors.margins: 12
                    visible: !bridge.ocrBusy && bridge.ocrError.length === 0 && ocrTextEdit.text.length > 0
                    clip: true
                    contentWidth: width
                    contentHeight: Math.max(height, ocrTextEdit.implicitHeight + 8)
                    boundsBehavior: Flickable.StopAtBounds
                    WheelFix { targetFlick: ocrFlick; stepPx: 72 }
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    TextEdit {
                        id: ocrTextEdit
                        width: ocrFlick.width
                        color: theme.textPrimary
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentText
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBody
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        selectByMouse: true
                    }
                }
            }

            // Footer
            Item {
                id: ocrFooter
                anchors.bottom: parent.bottom
                width: parent.width
                height: 58

                Rectangle {
                    anchors.top: parent.top
                    width: parent.width
                    height: 1
                    color: theme.border
                }

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 20
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !bridge.ocrBusy && bridge.ocrError.length === 0 && ocrTextEdit.text.length > 0
                    text: ocrTextEdit.text.length + " 字"
                    color: theme.textTertiary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                }

                Row {
                    anchors.right: parent.right
                    anchors.rightMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    AppButton {
                        height: theme.buttonHeight
                        padH: 14
                        fontSize: theme.fontSecondary
                        kind: "ghost"
                        text: "重新识别"
                        enabled: !bridge.ocrBusy && bridge.ocrImagePath.length > 0
                        onClicked: bridge.recognizeImageText(bridge.ocrImagePath)
                    }
                    AppButton {
                        height: theme.buttonHeight
                        padH: 14
                        fontSize: theme.fontSecondary
                        kind: "ghost"
                        text: "填入输入框"
                        visible: bridge.hasConversation
                        enabled: !bridge.ocrBusy && ocrTextEdit.text.length > 0
                        onClicked: {
                            bridge.insertTextIntoComposer(ocrTextEdit.text)
                            mainShell.ocrOpen = false
                        }
                    }
                    AppButton {
                        height: theme.buttonHeight
                        padH: 16
                        fontSize: theme.fontSecondary
                        kind: "primary"
                        text: "复制全部"
                        enabled: !bridge.ocrBusy && ocrTextEdit.text.length > 0
                        onClicked: {
                            bridge.copyText(ocrTextEdit.text)
                            bridge.sendToast("已复制识别结果", 0)
                        }
                    }
                    AppButton {
                        height: theme.buttonHeight
                        padH: 14
                        fontSize: theme.fontSecondary
                        kind: "ghost"
                        text: "关闭"
                        onClicked: mainShell.ocrOpen = false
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
            mainShell.lastConvId = bridge.currentConvId
            // Re-selecting the already-open conversation (e.g. clicking that
            // contact again from Contacts or "发送消息") must still jump back
            // to the chat page.
            if (bridge.currentConvId.length > 0) mainShell.page = 0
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
                        mainShell.shotWindow.ocrRequested.connect(function(p) {
                            bridge.recognizeImageText(p)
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
        function onOcrDialogRequested() {
            mainShell.ocrOpen = true
        }
        function onDirectoryResultsChanged() { }
        function onProfileChanged() { }
    }

    Component.onCompleted: mainShell.lastConvId = bridge.currentConvId
}
