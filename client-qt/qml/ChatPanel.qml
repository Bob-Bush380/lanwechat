import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import "components"

Item {
    id: chatPanel
    clip: true

    Rectangle {
        anchors.fill: parent
        color: theme.canvas
    }

    property var host: null
    property var replyTarget: null
    property var staged: []
    property var menuMessage: null
    property bool atBottom: true
    property string pendingHighlight: ""
    property bool loadingOlder: false
    // Composer height: 0 = auto-fit to content; >0 = height chosen by dragging the top edge.
    property real composerUserHeight: 0
    property real composerDragStartY: 0
    property real composerDragStartH: 0
    property real composerLastPressMs: 0
    property string peerAvatarKey: bridge.currentIsGroup
                               ? bridge.currentConvId
                               : (bridge.currentConvId.indexOf("direct:") === 0
                                  ? bridge.currentConvId.substring(7) : bridge.currentConvId)

    readonly property var recentEmojis: ["😂", "👌", "😭", "💔", "😅", "👍", "😘", "🙏", "😴", "😲"]
    readonly property var emojiGroups: [
        { tab: "😀", items: ["🙂","😀","😁","😂","😃","😄","😅","😆","😉","😊","😋","😎","😍","😘","🥰","😗","🤗","🤔","😐","😑","😶","🙄","😏","😣","😥","😮","🤐","😯","😪","😫","🥱","😴","😌","😛","😜","😝","🤤","😒","😓","😔","😕","🙃","🤑","😲","🙁","😖","😞","😟","😤","😢","😭","😨","😩","🤯","😬","😰","😱","🥵","😳","🤪","😵","🥴","😡","🤬","😷","🤒","🤕","🥺","🥳","🤡"] },
        { tab: "❤️", items: ["❤️","🧡","💛","💚","💙","💜","🖤","🤍","💔","💕","💞","💓","💗","💖","💘","💝","💢","💥","💦","💨"] },
        { tab: "👍", items: ["👍","👎","👌","✌️","🤞","🤟","🤘","🤙","👋","🤚","🖐️","👏","🙌","🤝","🙏","💪","✊","👊","☝️","🫶"] },
        { tab: "🎉", items: ["🎉","🎊","🎁","🎂","🎈","✨","🔥","⭐","🌟","💯","🌹","🥀","🍀","☀️","🌙","🌈","☕","🍺","🥂","🍉"] }
    ]
    property int emojiCategory: 0

    function setReply(uuid, name, preview, imageUrl) {
        if (!uuid) return
        if (replyTarget && replyTarget.uuid === uuid) {
            inputArea.forceActiveFocus()
            return
        }
        replyTarget = { uuid: uuid, name: name, preview: preview, imageUrl: imageUrl || "" }
        inputArea.forceActiveFocus()
    }

    function clearReply() { replyTarget = null }

    function openStagedAt(index) {
        var item = staged[index]
        if (!item || !item.path) return
        if (item.isImage) {
            var items = []
            var current = 0
            for (var i = 0; i < staged.length; ++i) {
                var s = staged[i]
                if (!s.isImage) continue
                if (i === index) current = items.length
                items.push({
                    path: s.path,
                    url: bridge.fileUrl(s.path),
                    title: s.name,
                    convId: "",
                    msgUuid: "",
                    attachmentId: ""
                })
            }
            if (host && host.openViewer) host.openViewer(items, current, item.name)
            else bridge.openWithSystem(item.path)
        } else {
            bridge.openWithSystem(item.path)
        }
    }

    function addStagedPaths(paths) {
        var list = staged.slice()
        var existing = {}
        for (var k = 0; k < list.length; ++k) existing[list[k].path] = true
        for (var i = 0; i < paths.length; ++i) {
            var p = paths[i]
            if (!p || existing[p]) continue
            if (list.length >= 20) {
                bridge.sendToast("最多暂存 20 个文件", 1)
                break
            }
            var name = p.replace(/\\/g, "/").split("/").pop()
            var low = name.toLowerCase()
            var isImg = /\.(png|jpg|jpeg|gif|webp|bmp)$/.test(low)
            list.push({ path: p, name: name, isImage: isImg, key: p + "_" + Date.now() + "_" + i })
            existing[p] = true
        }
        staged = list
    }

    function addStagedUrls(urls) {
        var paths = []
        for (var i = 0; i < urls.length; ++i) paths.push(bridge.localPath(String(urls[i])))
        addStagedPaths(paths)
    }

    function addStagedFiles(files) {
        var paths = []
        for (var i = 0; i < files.length; ++i) {
            var u = String(files[i])
            paths.push(bridge.localPath(u))
        }
        addStagedPaths(paths)
    }

    function removeStaged(index) {
        var list = staged.slice()
        list.splice(index, 1)
        staged = list
    }

    function clearStaged() { staged = [] }

    function sendNow() {
        var text = inputArea.text
        var hasText = text.trim().length > 0
        if (!hasText && staged.length === 0) return
        if (bridge.currentConvId.length === 0) return
        if (hasText) {
            bridge.sendText(text, replyTarget ? replyTarget.uuid : "")
        }
        if (staged.length > 0) {
            var paths = []
            for (var i = 0; i < staged.length; ++i) paths.push(staged[i].path)
            bridge.sendLocalPaths(paths)
        }
        inputArea.text = ""
        staged = []
        replyTarget = null
        emojiPop.close()
        inputArea.forceActiveFocus()
    }

    function openMessageMenu(msg, gx, gy) {
        menuMessage = msg
        var items = []
        if (msg.hasAttachment && msg.isImage) {
            items.push({ label: "复制图片", action: "copyImage", danger: false })
            items.push({ label: "识别文字", action: "ocr", danger: false })
        }
        if (msg.text && msg.text.length > 0)
            items.push({ label: msg.hasAttachment && msg.isImage ? "复制文字" : "复制", action: "copy", danger: false })
        if (!msg.hasReply)
            items.push({ label: "引用", action: "reply", danger: false })
        if (msg.hasAttachment) {
            items.push({ label: msg.isImage ? "查看图片" : "打开文件", action: "open", danger: false })
            items.push({ label: "另存为…", action: "save", danger: false })
            if (msg.canReveal) items.push({ label: "打开所在文件夹", action: "reveal", danger: false })
            if (msg.actionKind === "pause") {
                items.push({ label: "暂停传输", action: "pause", danger: false })
                items.push({ label: "取消传输", action: "cancelFile", danger: false })
            } else if (msg.actionKind === "resume") {
                items.push({ label: "继续传输", action: "resume", danger: false })
                items.push({ label: "取消传输", action: "cancelFile", danger: false })
            } else if (msg.actionKind === "retry") {
                items.push({ label: "重试传输", action: "retry", danger: false })
            }
            if (msg.transferUnavailable && !msg.isMine)
                items.push({ label: "请求对方重发", action: "requestResend", danger: false })
        }
        items.push({ label: "删除", action: "delete", danger: true })
        msgMenu.model = items
        msgMenu.open()
        msgMenu.x = Math.max(8, Math.min(chatPanel.width - msgMenu.width - 8, gx))
        msgMenu.y = Math.max(8, Math.min(chatPanel.height - msgMenu.height - 8, gy))
    }

    function handleMenuAction(action) {
        var m = menuMessage
        msgMenu.close()
        if (!m) return
        if (action === "copy") bridge.copyText(m.text)
        else if (action === "copyImage") {
            var src = (m.imageUrl && m.imageUrl.length > 0) ? bridge.localPath(m.imageUrl) : (m.localPath || "")
            if (src.length > 0 && bridge.copyImageFile(src))
                bridge.sendToast("已复制图片到剪贴板", 0)
            else
                bridge.sendToast("无法复制图片", 1)
        }
        else if (action === "ocr") {
            var ocrSrc = (m.imageUrl && m.imageUrl.length > 0) ? bridge.localPath(m.imageUrl) : (m.localPath || "")
            if (ocrSrc.length > 0) bridge.recognizeImageText(ocrSrc)
            else bridge.recognizeAttachmentText(m.attachmentId)
        }
        else if (action === "reply") {
            if (m.hasReply) return
            setReply(m.msgUuid, m.senderName || "对方", m.text && m.text.length ? m.text : (m.hasAttachment ? (m.isImage ? "[图片]" : "[文件]") : "[消息]"), m.isImage ? (m.imageUrl || "") : "")
        }
        else if (action === "open") bridge.openAttachmentById(m.attachmentId)
        else if (action === "save") {
            saveAid = m.attachmentId
            saveDialog.currentFile = bridge.defaultSaveUrl(bridge.attachmentFileName(m.attachmentId))
            saveDialog.open()
        } else if (action === "reveal") bridge.openInFolder(m.localPath)
        else if (action === "pause" || action === "resume" || action === "retry" || action === "cancelFile") {
            var kind = action === "cancelFile" ? "cancel" : action
            bridge.attachmentAction(m.attachmentId, kind)
        } else if (action === "requestResend") {
            // Optional convenience: pre-fill a resend request; never auto-sends.
            var rname = (m.fileName && m.fileName.length > 0) ? m.fileName : "文件"
            inputArea.text = "「" + rname + "」已超过服务器 7 天保留期，无法下载，请重新发送一下，谢谢。"
            inputArea.cursorPosition = inputArea.length
            inputArea.forceActiveFocus()
        } else if (action === "delete") bridge.deleteMessage(m.msgUuid)
    }

    function scrollToUuid(uuid) {
        var row = bridge.messageRow(uuid)
        if (row < 0) return
        messageList.positionViewAtIndex(row, ListView.Center)
        pendingHighlight = uuid
        highlightTimer.restart()
    }

    property string saveAid: ""
    property bool suppressDraft: false

    Connections {
        target: bridge
        function onConversationSwitched(convId) {
            draftTimer.stop()
            replyTarget = null
            staged = []
            emojiPop.close()
            msgMenu.close()
            suppressDraft = true
            inputArea.text = ""
            suppressDraft = false
            if (bridge.hasConversation) inputArea.forceActiveFocus()
        }
        function onScrollToBottomRequested() {
            Qt.callLater(function() { messageList.positionViewAtEnd() })
        }
        function onScrollToMessageRequested(uuid) {
            Qt.callLater(function() { chatPanel.scrollToUuid(uuid) })
        }
        function onRestoreComposerTextRequested(convId, text) {
            if (convId === bridge.currentConvId && inputArea.text.length === 0) {
                draftTimer.stop()
                suppressDraft = true
                inputArea.text = text
                inputArea.cursorPosition = inputArea.length
                suppressDraft = false
            }
        }
        function onFocusComposerRequested() {
            if (bridge.hasConversation) inputArea.forceActiveFocus()
        }
        function onSendFromComposerRequested() { chatPanel.sendNow() }
        function onInsertComposerTextRequested(text) {
            if (!bridge.hasConversation || !text || text.length === 0) return
            var pos = inputArea.cursorPosition
            if (pos < 0 || pos > inputArea.length) pos = inputArea.length
            inputArea.insert(pos, text)
            inputArea.forceActiveFocus()
        }
    }

    Timer {
        id: draftTimer
        interval: 450
        repeat: false
        onTriggered: { if (bridge.hasConversation) bridge.saveDraft(inputArea.text) }
    }

    Timer {
        id: highlightTimer
        interval: 2200
        repeat: false
        onTriggered: bridge.clearMessageHighlight()
    }

    DropArea {
        anchors.fill: parent
        onDropped: function(drop) {
            if (drop.hasUrls) {
                chatPanel.addStagedUrls(drop.urls)
                chatPanel.staged = chatPanel.staged.slice(0)
                drop.accept()
            }
        }
    }

    // ---------------- empty state ----------------
    Item {
        anchors.fill: parent
        visible: !bridge.hasConversation

        EmptyState {
            anchors.centerIn: parent
            width: Math.min(parent.width - 64, 380)
            icon: "chat"
            title: "邻犀"
            description: "选择一个会话开始聊天，或按 Ctrl+F 查找内容"
        }
    }

    // ---------------- chat page ----------------
    Column {
        anchors.fill: parent
        visible: bridge.hasConversation
        spacing: 0

        // minimal single-line header on canvas tone (no divider)
        Item {
            id: chatHeader
            width: parent.width
            height: theme.chatHeaderHeight

            Row {
                anchors.left: parent.left
                anchors.leftMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                Text {
                    id: convTitle
                    text: bridge.currentConvTitle
                    color: theme.textPrimary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontTitle - 1
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                    width: Math.min(implicitWidth, chatHeader.width - 150 - (groupSub.visible ? groupSub.implicitWidth + 8 : 0))
                }
                Text {
                    id: groupSub
                    visible: bridge.currentIsGroup
                    anchors.baseline: convTitle.baseline
                    text: bridge.currentConvSubtitle
                    color: theme.textTertiary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                }
            }

            Row {
                id: headerActions
                anchors.right: parent.right
                anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                IconButton {
                    icon: "search"
                    tip: "搜索聊天"
                    iconColor: theme.textSecondary
                    iconSize: 19
                    size: 32
                    onClicked: host.openSearch()
                }
                IconButton {
                    icon: "more"
                    tip: "聊天信息"
                    iconColor: theme.textSecondary
                    iconSize: 21
                    size: 32
                    onClicked: host.openChatInfo(bridge.currentConvId, bridge.currentIsGroup)
                }
            }
        }

        // messages
        Item {
            width: parent.width
            height: parent.height - theme.chatHeaderHeight - composer.height

            ListView {
                id: messageList
                anchors.fill: parent
                clip: true
                model: bridge.messagesModel
                spacing: 0
                boundsBehavior: Flickable.StopAtBounds
                WheelFix { targetFlick: messageList; stepPx: 110 }
                cacheBuffer: 600
                property real prevContentH: 0
                property real prevContentY: 0
                property bool prependingOlder: false
                property real lastViewportH: -1
                property bool adjustingViewport: false
                Connections {
                    target: bridge.messagesModel
                    function onRowsAboutToBeInserted(parent, first, last) {
                        if (first === 0 && messageList.count > 0 && !chatPanel.atBottom) {
                            messageList.prevContentH = messageList.contentHeight
                            messageList.prevContentY = messageList.contentY
                            messageList.prependingOlder = true
                        }
                    }
                    function onRowsInserted(parent, first, last) {
                        if (messageList.prependingOlder) {
                            Qt.callLater(function() {
                                messageList.contentY = Math.max(messageList.originY, messageList.prevContentY + (messageList.contentHeight - messageList.prevContentH))
                                messageList.prependingOlder = false
                            })
                        }
                    }
                }
                onAtYBeginningChanged: {
                    if (atYBeginning && bridge.hasConversation) bridge.loadMoreMessages()
                }
                onHeightChanged: {
                    if (height <= 0) return
                    if (lastViewportH < 0) {
                        lastViewportH = height
                        return
                    }
                    var dh = height - lastViewportH
                    lastViewportH = height
                    if (Math.abs(dh) < 0.5) return
                    var minY = originY
                    var maxY = Math.max(originY, originY + contentHeight - height)
                    adjustingViewport = true
                    if (chatPanel.atBottom) {
                        contentY = maxY
                    } else {
                        contentY = Math.max(minY, Math.min(maxY, contentY - dh))
                    }
                    adjustingViewport = false
                    chatPanel.atBottom = (contentY + height >= originY + contentHeight - 40)
                }
                onContentYChanged: {
                    if (adjustingViewport) return
                    chatPanel.atBottom = (contentY + height >= originY + contentHeight - 40)
                }
                onContentHeightChanged: {
                    if (chatPanel.atBottom && !prependingOlder) Qt.callLater(function() { messageList.positionViewAtEnd() })
                }

                delegate: Item {
                    id: msgDelegate
                    width: messageList.width
                    height: outer.height + (model.showTime ? 30 : 10)

                    readonly property bool mine: model.isMine
                    readonly property bool system: model.isSystem
                    readonly property real maxBubble: Math.min(520, width * 0.68)
                    readonly property bool standaloneImage: model.hasAttachment && model.isImage && !model.hasReply && (!model.text || model.text.length === 0)
                    readonly property bool standaloneFile: model.hasAttachment && !model.isImage && !model.hasReply && (!model.text || model.text.length === 0)
                    readonly property real measuredTextW: Math.min(Math.max(24, textMetrics.advanceWidth + 2), Math.max(24, maxBubble - 24))
                    readonly property real quoteW: model.hasReply ? Math.min(maxBubble, model.replyImageUrl.length > 0 ? 200 : 260) : 0
                    readonly property real embedImgW: (model.hasAttachment && model.isImage && !standaloneImage) ? Math.min(220, maxBubble - 20) : 0
                    readonly property real embedFileW: (model.hasAttachment && !model.isImage && !standaloneFile) ? Math.min(250, maxBubble - 20) : 0
                    readonly property real contentW: Math.max(measuredTextW, Math.max(embedImgW, embedFileW))
                    readonly property real bubbleW: standaloneImage ? Math.min(model.imageW, maxBubble)
                        : standaloneFile ? Math.min(250, maxBubble)
                        : Math.min(maxBubble, Math.max(42, contentW + 24))
                    readonly property real rowW: Math.max(bubbleW, quoteW)
                    readonly property real displayImageW: Math.min(model.imageW, maxBubble)
                    readonly property real displayImageH: model.imageW > 0 ? displayImageW * model.imageH / model.imageW : 150
                    readonly property bool bubbleTextSingleLine: (model.text || "").indexOf("\n") < 0 && textMetrics.advanceWidth <= Math.max(24, maxBubble - 26)
                    readonly property real bubbleBodyH: standaloneImage ? displayImageH
                        : standaloneFile ? 72
                        : Math.max(36, innerColumn.implicitHeight + 18)
                    readonly property bool showStatus: mine && (model.sending || model.failed)

                    TextMetrics {
                        id: textMetrics
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontBody
                        text: model.text || ""
                    }

                    Text {
                        visible: model.showTime
                        anchors.top: parent.top
                        anchors.topMargin: 8
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: model.timeText
                        color: theme.textTertiary
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontCaption
                    }

                    Item {
                        id: outer
                        y: (model.showTime ? 30 : 6)
                        width: parent.width
                        height: Math.max(36, mainColumn.y + mainColumn.height)

                        // avatar
                        Avatar {
                            id: msgAvatar
                            visible: !msgDelegate.system
                            x: msgDelegate.mine ? parent.width - 20 - 36 : 20
                            y: 0
                            size: 36
                            source: bridge.avatarUrl(msgDelegate.mine ? bridge.myId : model.senderId, false) + "?v=" + bridge.avatarRevision
                            MouseArea {
                                anchors.fill: parent
                                enabled: !msgDelegate.system && !msgDelegate.mine
                                acceptedButtons: Qt.LeftButton
                                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: {
                                    if (model.senderId && model.senderId !== bridge.myId)
                                        bridge.openDirectChat(model.senderId, model.senderName || model.senderId)
                                }
                            }
                        }

                        Column {
                            id: mainColumn
                            x: msgDelegate.system ? 0
                               : (msgDelegate.mine ? outer.width - 20 - 36 - 10 - msgDelegate.rowW
                                                   : 20 + 36 + 10)
                            y: 0
                            width: msgDelegate.system ? outer.width : msgDelegate.rowW
                            spacing: 4

                            // system note
                            Rectangle {
                                visible: msgDelegate.system
                                width: Math.min(outer.width - 40, sysText.implicitWidth + 20)
                                height: 24
                                x: (outer.width - width) / 2
                                radius: theme.radiusMedium
                                color: theme.subtleBg
                                Text {
                                    id: sysText
                                    anchors.centerIn: parent
                                    text: model.text
                                    color: theme.textTertiary
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontCaption
                                }
                            }

                            // sender name
                            Text {
                                visible: model.showSenderName
                                text: model.senderName
                                color: theme.textTertiary
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontCaption
                                height: visible ? 16 : 0
                            }

                            // bubble area
                            Item {
                                id: bubbleWrapper
                                visible: !msgDelegate.system
                                width: parent.width
                                height: bubbleHost.height

                            Item {
                                id: bubbleHost
                                x: msgDelegate.mine ? parent.width - width : 0
                                width: msgDelegate.bubbleW
                                height: msgDelegate.bubbleBodyH

                                // standalone image
                                Rectangle {
                                    visible: msgDelegate.standaloneImage
                                    anchors.fill: parent
                                    radius: theme.radiusLarge
                                    clip: true
                                    color: theme.surfaceAlt
                                    border.width: 1
                                    border.color: theme.border

                                    Image {
                                        anchors.fill: parent
                                        source: model.imageUrl
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        cache: true
                                        visible: model.imageUrl.length > 0
                                    }
                                    Rectangle {
                                        visible: model.showProgress
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        height: 22
                                        color: theme.overlayBar
                                        Text {
                                            anchors.centerIn: parent
                                            text: model.transferState === "paused" ? ("已暂停 " + Math.round(model.transferProgress * 100) + "%")
                                                                                    : (Math.round(model.transferProgress * 100) + "%")
                                            color: theme.overlayText
                                            font.pixelSize: Math.max(10, theme.fontCaption - 1)
                                            font.family: theme.fontFamily
                                        }
                                    }
                                    Rectangle {
                                        visible: model.transferState === "failed" || model.transferUnavailable
                                        anchors.fill: parent
                                        color: theme.overlayBar
                                        Icon {
                                            visible: !model.transferUnavailable
                                            anchors.centerIn: parent
                                            name: "retry"
                                            color: theme.overlayText
                                            size: 28
                                        }
                                        Text {
                                            visible: model.transferUnavailable
                                            anchors.centerIn: parent
                                            text: "已过期 · 附件不可用"
                                            color: theme.overlayText
                                            font.family: theme.fontFamily
                                            font.pixelSize: theme.fontCaption
                                            font.weight: Font.Medium
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                        onClicked: function(mouse) {
                                            if (mouse.button === Qt.RightButton) {
                                                var mp = mapToItem(chatPanel, mouse.x, mouse.y)
                                                chatPanel.openMessageMenu(model, mp.x, mp.y)
                                            }
                                            else
                                                bridge.openAttachmentById(model.attachmentId)
                                        }
                                        onDoubleClicked: {
                                            if (model.hasReply) return
                                            chatPanel.setReply(model.msgUuid, model.senderName || "对方", "[图片]", model.imageUrl)
                                        }
                                    }
                                }

                                // standalone file
                                FileCard {
                                    visible: msgDelegate.standaloneFile
                                    anchors.fill: parent
                                    fileName: model.fileName
                                    fileExt: model.fileExt
                                    stateText: model.transferText
                                    progress: model.transferProgress
                                    showProgress: model.showProgress
                                    actionText: model.actionText
                                    actionKind: model.actionKind
                                    unavailable: model.transferUnavailable
                                    failed: model.failed || (model.transferState === "failed" && !model.transferUnavailable)
                                    onOpenClicked: {
                                        if (model.actionKind !== "none") bridge.attachmentAction(model.attachmentId, model.actionKind)
                                        else bridge.openAttachmentById(model.attachmentId)
                                    }
                                    onActionClicked: bridge.attachmentAction(model.attachmentId, model.actionKind)
                                }

                                // regular bubble: flat tone, 8 px radius, no tail, no border
                                Rectangle {
                                    visible: !msgDelegate.standaloneImage && !msgDelegate.standaloneFile
                                    anchors.fill: parent
                                    radius: theme.radiusLarge
                                    color: msgDelegate.mine ? theme.messageOutgoing : theme.messageIncoming
                                    border.width: !msgDelegate.mine && !theme.dark ? 1 : 0
                                    border.color: theme.border

                                    Column {
                                        id: innerColumn
                                        x: 12
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.verticalCenterOffset: msgDelegate.bubbleTextSingleLine ? 0 : 1
                                        width: parent.width - 24
                                        spacing: 6

                                        Text {
                                            visible: model.text && model.text.length > 0
                                            width: parent.width
                                            text: model.text
                                            color: msgDelegate.mine ? theme.messageOutgoingText : theme.messageIncomingText
                                            font.family: theme.fontFamily
                                            font.pixelSize: theme.fontBody
                                            wrapMode: Text.Wrap
                                            lineHeightMode: Text.ProportionalHeight
                                            lineHeight: msgDelegate.bubbleTextSingleLine ? 1.0 : 1.35
                                            verticalAlignment: Text.AlignVCenter
                                            textFormat: Text.PlainText
                                        }

                                        // embedded image
                                        Rectangle {
                                            visible: model.hasAttachment && model.isImage && !msgDelegate.standaloneImage
                                            width: parent.width
                                            height: 150
                                            radius: theme.radiusMedium
                                            clip: true
                                            color: theme.surfaceAlt
                                            border.width: 1
                                            border.color: theme.border
                                            Image {
                                                anchors.fill: parent
                                                source: model.imageUrl
                                                fillMode: Image.PreserveAspectCrop
                                                asynchronous: true
                                            }
                                            MouseArea {
                                                anchors.fill: parent
                                                onClicked: bridge.openAttachmentById(model.attachmentId)
                                            }
                                            Rectangle {
                                                visible: model.transferUnavailable
                                                anchors.fill: parent
                                                color: theme.overlayBar
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: "已过期 · 附件不可用"
                                                    color: theme.overlayText
                                                    font.family: theme.fontFamily
                                                    font.pixelSize: theme.fontCaption
                                                    font.weight: Font.Medium
                                                }
                                            }
                                        }

                                        // embedded file
                                        FileCard {
                                            visible: model.hasAttachment && !model.isImage && !msgDelegate.standaloneFile
                                            width: parent.width
                                            height: 72
                                            fileName: model.fileName
                                            fileExt: model.fileExt
                                            stateText: model.transferText
                                            progress: model.transferProgress
                                            showProgress: model.showProgress
                                            actionText: model.actionText
                                            actionKind: model.actionKind
                                            unavailable: model.transferUnavailable
                                            failed: model.failed || (model.transferState === "failed" && !model.transferUnavailable)
                                            onOpenClicked: {
                                                if (model.actionKind !== "none") bridge.attachmentAction(model.attachmentId, model.actionKind)
                                                else bridge.openAttachmentById(model.attachmentId)
                                            }
                                            onActionClicked: bridge.attachmentAction(model.attachmentId, model.actionKind)
                                        }
                                    }
                                }

                                // bubble interactions
                                MouseArea {
                                    anchors.fill: parent
                                    z: -1
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: function(mouse) {
                                        if (mouse.button === Qt.RightButton) {
                                            var mp = mapToItem(chatPanel, mouse.x, mouse.y)
                                            chatPanel.openMessageMenu(model, mp.x, mp.y)
                                        }
                                    }
                                    onDoubleClicked: {
                                        if (model.hasReply) return
                                        if (model.hasAttachment && (!model.text || model.text.length === 0)) return
                                        chatPanel.setReply(model.msgUuid, model.senderName || "对方", model.text && model.text.length ? model.text : (model.isImage ? "[图片]" : "[文件]"), model.isImage ? (model.imageUrl || "") : "")
                                    }
                                }
                            }
                            }

                            // quoted message preview (below the bubble)
                            Item {
                                visible: model.hasReply && !msgDelegate.system
                                width: parent.width
                                height: visible ? quoteBlock.height : 0

                                Item {
                                    id: quoteBlock
                                    x: msgDelegate.mine ? parent.width - width : 0
                                    width: msgDelegate.quoteW
                                    height: visible ? (model.replyImageUrl.length > 0 ? 72 : 28) : 0
                                    readonly property bool hasImg: model.replyImageUrl.length > 0
                                    readonly property string senderLabel: (model.replySenderName && model.replySenderName.length > 0 ? model.replySenderName : (msgDelegate.mine ? "我" : "对方")) + "："

                                    Rectangle {
                                        width: 2
                                        height: parent.height - 2
                                        y: 1
                                        radius: 1
                                        x: msgDelegate.mine ? parent.width - 2 : 0
                                        color: theme.quoteBar
                                    }

                                    Text {
                                        visible: quoteBlock.hasImg
                                        anchors.left: parent.left
                                        anchors.leftMargin: msgDelegate.mine ? 2 : 12
                                        anchors.right: quoteThumb.left
                                        anchors.rightMargin: 8
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: quoteBlock.senderLabel + (model.replyPreview.length > 0 && model.replyPreview !== "[图片]" ? model.replyPreview : "")
                                        horizontalAlignment: msgDelegate.mine ? Text.AlignRight : Text.AlignLeft
                                        color: theme.textTertiary
                                        font.family: theme.fontFamily
                                        font.pixelSize: theme.fontCaption
                                        elide: Text.ElideRight
                                    }

                                    Rectangle {
                                        id: quoteThumb
                                        visible: quoteBlock.hasImg
                                        anchors.right: parent.right
                                        anchors.rightMargin: msgDelegate.mine ? 12 : 2
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: visible ? 50 : 0
                                        height: visible ? 66 : 0
                                        radius: theme.radiusMedium
                                        clip: true
                                        color: theme.surfaceAlt
                                        Image {
                                            anchors.fill: parent
                                            source: quoteThumb.visible ? model.replyImageUrl : ""
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                            cache: true
                                        }
                                    }

                                    Text {
                                        visible: !quoteBlock.hasImg
                                        anchors.left: parent.left
                                        anchors.leftMargin: msgDelegate.mine ? 2 : 12
                                        anchors.right: parent.right
                                        anchors.rightMargin: msgDelegate.mine ? 12 : 2
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: quoteBlock.senderLabel + (model.replyPreview.length > 0 ? model.replyPreview : "[消息]")
                                        horizontalAlignment: msgDelegate.mine ? Text.AlignRight : Text.AlignLeft
                                        color: theme.textTertiary
                                        font.family: theme.fontFamily
                                        font.pixelSize: theme.fontCaption
                                        elide: Text.ElideRight
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: function(mouse) {
                                            if (mouse.button === Qt.RightButton) {
                                                var mp = mapToItem(chatPanel, mouse.x, mouse.y)
                                                chatPanel.openMessageMenu(model, mp.x, mp.y)
                                            } else if (model.replyToUuid && model.replyToUuid.length > 0) {
                                                bridge.locateMessageInChat(bridge.currentConvId, model.replyToUuid)
                                            }
                                        }
                                        onDoubleClicked: function(mouse) {
                                            mouse.accepted = true
                                        }
                                    }
                                }
                            }

                            // send status
                            Item {
                                visible: msgDelegate.showStatus
                                width: parent.width
                                height: visible ? 16 : 0
                                Text {
                                    anchors.right: parent.right
                                    anchors.rightMargin: model.failed ? 18 : 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: model.sending ? "发送中…" : "发送失败"
                                    color: model.failed ? theme.danger : theme.textTertiary
                                    font.family: theme.fontFamily
                                    font.pixelSize: Math.max(10, theme.fontCaption - 1)
                                }
                                Icon {
                                    visible: model.failed
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    name: "retry"
                                    color: theme.danger
                                    size: 13
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    visible: model.failed
                                    onClicked: {
                                        if (model.hasAttachment) bridge.attachmentAction(model.attachmentId, "retry")
                                        else bridge.sendText(model.text, "")
                                    }
                                }
                            }
                        }
                    }
                }
            }

            IconButton {
                visible: !chatPanel.atBottom && bridge.hasConversation
                anchors.right: parent.right
                anchors.rightMargin: 20
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 14
                icon: "arrow-down"
                tip: "回到底部"
                iconColor: theme.textSecondary
                iconSize: 16
                size: 34
                bordered: true
                round: true
                hoverColor: theme.surfaceHover
                onClicked: messageList.positionViewAtEnd()
            }
        }

        // ---------------- composer: floating rounded outline card ----------------
        Item {
            id: composer
            width: parent.width
            height: composerPanel.height + 20

            // Fixed chrome = paddings + optional reply/staged rows + toolbar + gaps.
            readonly property real fixedHeight: 20
                + (replyBanner.visible ? replyBanner.height + composerCol.spacing : 0)
                + (stagedBox.visible ? stagedBox.height + composerCol.spacing : 0)
                + composerCol.spacing + composerToolbar.height
            readonly property real baseHeight: fixedHeight + 44
            readonly property real autoHeight: fixedHeight + Math.min(112, Math.max(44, inputArea.contentHeight))
            readonly property real maxHeight: Math.max(baseHeight + 60, chatPanel.height - theme.chatHeaderHeight - 140)
            readonly property real targetHeight: Math.min(maxHeight, Math.max(baseHeight,
                chatPanel.composerUserHeight > 0 ? chatPanel.composerUserHeight : autoHeight))

            Rectangle {
                id: composerPanel
                x: 12
                y: 8
                width: parent.width - 24
                height: composer.targetHeight
                radius: theme.radiusXLarge
                color: theme.composerBg
                border.width: 1
                border.color: resizeMouse.containsMouse || resizeMouse.pressed ? theme.accent : (inputArea.activeFocus ? theme.controlBorder : theme.composerBorder)
                Behavior on border.color { ColorAnimation { duration: theme.motionFast } }

                Column {
                    id: composerCol
                    x: 12
                    y: 10
                    width: parent.width - 24
                    height: parent.height - 20
                    spacing: 6

                    // reply banner
                    Rectangle {
                        id: replyBanner
                        visible: chatPanel.replyTarget !== null
                        readonly property bool hasThumb: chatPanel.replyTarget !== null &&
                                                         (chatPanel.replyTarget.imageUrl || "").length > 0
                        width: parent.width
                        height: visible ? (hasThumb ? 42 : 26) : 0
                        radius: theme.radiusMedium
                        color: theme.subtleBg

                        Rectangle {
                            width: 2
                            height: parent.height - 8
                            y: 4; x: 0
                            color: theme.accent
                            radius: 1
                        }
                        Text {
                            anchors.left: parent.left; anchors.leftMargin: 10
                            anchors.right: replyThumb.visible ? replyThumb.left : closeReply.left
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: chatPanel.replyTarget
                                  ? (chatPanel.replyTarget.name + "：" + chatPanel.replyTarget.preview)
                                  : ""
                            color: theme.textSecondary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                            elide: Text.ElideRight
                        }
                        Rectangle {
                            id: replyThumb
                            visible: replyBanner.hasThumb
                            anchors.right: closeReply.left
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            width: visible ? 30 : 0
                            height: visible ? 30 : 0
                            radius: theme.radiusSmall
                            clip: true
                            color: theme.surfaceAlt
                            Image {
                                anchors.fill: parent
                                source: replyThumb.visible ? chatPanel.replyTarget.imageUrl : ""
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                                sourceSize.width: 60
                                sourceSize.height: 60
                            }
                        }
                        IconButton {
                            id: closeReply
                            anchors.right: parent.right
                            anchors.rightMargin: 2
                            anchors.verticalCenter: parent.verticalCenter
                            icon: "close"; size: 22; iconSize: 11; iconColor: theme.textTertiary; tip: "取消引用"
                            onClicked: chatPanel.clearReply()
                        }
                    }

                    // staged files
                    Item {
                        id: stagedBox
                        visible: chatPanel.staged.length > 0
                        width: parent.width
                        height: visible ? 96 : 0

                        Item {
                            id: stagedHead
                            width: parent.width
                            height: 20
                            Text {
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                text: "待发送 " + chatPanel.staged.length + " 个文件"
                                color: theme.textTertiary
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontCaption
                            }
                            AppButton {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                height: 22; padH: 8; fontSize: Math.max(10, theme.fontCaption - 1); kind: "link"; text: "清空"
                                onClicked: chatPanel.clearStaged()
                            }
                        }

                        ListView {
                            anchors.top: stagedHead.bottom
                            anchors.topMargin: 4
                            width: parent.width
                            height: 70
                            orientation: ListView.Horizontal
                            spacing: 8
                            clip: true
                            model: chatPanel.staged
                            delegate: Rectangle {
                                width: 68; height: 68
                                radius: theme.radiusMedium
                                color: theme.surfaceAlt
                                border.width: 0

                                MouseArea {
                                    id: stageMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: chatPanel.openStagedAt(index)
                                }

                                Image {
                                    visible: modelData.isImage
                                    anchors.fill: parent
                                    anchors.margins: 2
                                    source: bridge.fileUrl(modelData.path)
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    cache: true
                                }
                                Column {
                                    visible: !modelData.isImage
                                    anchors.centerIn: parent
                                    spacing: 3
                                    Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "file"; color: theme.icon; size: 20 }
                                    Text {
                                        width: 58
                                        horizontalAlignment: Text.AlignHCenter
                                        text: modelData.name
                                        color: theme.textSecondary
                                        font.family: theme.fontFamily
                                        font.pixelSize: Math.max(9, theme.fontCaption - 3)
                                        elide: Text.ElideMiddle
                                    }
                                }
                                Rectangle {
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 3
                                    width: 16; height: 16; radius: 8
                                    color: theme.overlayBar
                                    Icon { anchors.centerIn: parent; name: "close"; color: theme.overlayText; size: 9 }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: chatPanel.removeStaged(index)
                                    }
                                }
                            }
                        }
                    }

                    // input area (fills the remaining height of the composer card)
                    Item {
                        id: inputBox
                        width: parent.width
                        height: Math.max(44, composerCol.height - replyBanner.height - stagedBox.height - composerToolbar.height
                                         - composerCol.spacing * (1 + (replyBanner.visible ? 1 : 0) + (stagedBox.visible ? 1 : 0)))

                        Text {
                            visible: inputArea.text.length === 0 && inputArea.preeditText.length === 0 && !inputArea.activeFocus
                            x: 2; y: 2
                            text: chatPanel.replyTarget ? "输入回复内容…" : "输入消息…"
                            color: theme.textTertiary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBody
                        }
                        TextEdit {
                            id: inputArea
                            objectName: "chatInput"
                            anchors.fill: parent
                            color: theme.textPrimary
                            selectionColor: theme.accent
                            selectedTextColor: theme.accentText
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontBody
                            wrapMode: TextEdit.Wrap
                            textFormat: TextEdit.PlainText
                            clip: true
                            onTextChanged: {
                                if (!bridge.hasConversation || chatPanel.suppressDraft) return
                                draftTimer.restart()
                            }
                            Keys.onPressed: function(event) {
                                var isPaste = (event.key === Qt.Key_V && (event.modifiers & Qt.ControlModifier))
                                           || (event.key === Qt.Key_Insert && (event.modifiers & Qt.ShiftModifier))
                                if (isPaste) {
                                    var files = bridge.clipboardFiles()
                                    if (files && files.length > 0) {
                                        chatPanel.addStagedPaths(files)
                                        event.accepted = true
                                        return
                                    }
                                    if (bridge.clipboardHasImage() && bridge.sendImageFromClipboard()) {
                                        event.accepted = true
                                        return
                                    }
                                } else if (event.key === Qt.Key_Escape && chatPanel.replyTarget !== null) {
                                    chatPanel.clearReply()
                                    event.accepted = true
                                }
                            }
                        }
                    }

                    // toolbar inside the composer card
                    Item {
                        id: composerToolbar
                        width: parent.width
                        height: 30

                        Row {
                            anchors.left: parent.left
                            anchors.leftMargin: -4
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2

                            IconButton { id: emojiBtn; icon: "emoji"; tip: "表情"; iconColor: theme.textSecondary; size: 30; iconSize: 19; onClicked: { emojiPop.open(); inputArea.forceActiveFocus() } }
                            IconButton { icon: "image"; tip: "发送图片"; iconColor: theme.textSecondary; size: 30; iconSize: 18; onClicked: imageDialog.open() }
                            IconButton { icon: "file"; tip: "发送文件"; iconColor: theme.textSecondary; size: 30; iconSize: 18; onClicked: fileDialog.open() }
                            IconButton { icon: "scissors"; tip: "截图"; iconColor: theme.textSecondary; size: 30; iconSize: 18; onClicked: { var p = bridge.startScreenshot(); if (p && p.length) chatPanel.addStagedPaths([p]) } }
                            IconButton { icon: "folder"; tip: "聊天文件"; iconColor: theme.textSecondary; size: 30; iconSize: 18; onClicked: host.openChatFiles(bridge.currentConvId) }
                        }

                        AppButton {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            width: 64
                            height: 30
                            padH: 0
                            kind: "send"
                            fontSize: theme.fontSecondary
                            text: "发送"
                            ready: inputArea.text.trim().length > 0 || chatPanel.staged.length > 0
                            onClicked: chatPanel.sendNow()
                        }
                    }
                }
            }

            // top-edge drag handle: resize the composer card height (double-click = auto)
            Item {
                id: composerResizeHandle
                x: composerPanel.x
                y: composerPanel.y - 3
                width: composerPanel.width
                height: 11
                z: 30

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 3
                    width: resizeMouse.containsMouse || resizeMouse.pressed ? 40 : 30
                    height: 3
                    radius: 1.5
                    color: resizeMouse.containsMouse || resizeMouse.pressed ? theme.accent : theme.border
                    opacity: resizeMouse.containsMouse || resizeMouse.pressed ? 1.0 : 0.85
                }
                MouseArea {
                    id: resizeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    preventStealing: true
                    cursorShape: Qt.SizeVerCursor
                    onPressed: function(mouse) {
                        var now = Date.now()
                        var quickSecond = (now - chatPanel.composerLastPressMs) < 350
                        chatPanel.composerLastPressMs = now
                        if (quickSecond) {
                            // Double-click: restore auto-fit height.
                            chatPanel.composerUserHeight = 0
                            return
                        }
                        var p = mapToItem(chatPanel, mouse.x, mouse.y)
                        chatPanel.composerDragStartY = p.y
                        chatPanel.composerDragStartH = composerPanel.height
                    }
                    onPositionChanged: function(mouse) {
                        if (!pressed) return
                        var p = mapToItem(chatPanel, mouse.x, mouse.y)
                        var dy = p.y - chatPanel.composerDragStartY
                        chatPanel.composerUserHeight = Math.min(composer.maxHeight,
                            Math.max(composer.baseHeight, chatPanel.composerDragStartH - dy))
                    }
                    onDoubleClicked: chatPanel.composerUserHeight = 0
                }
            }
        }
    }

    // emoji panel
    Popup {
        id: emojiPop
        width: 420
        height: 372
        x: Math.max(16, Math.min(chatPanel.width - width - 16, emojiBtn.mapToItem(chatPanel, 0, 0).x - 12))
        y: chatPanel.height - height - composer.height - 8
        padding: 0
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: theme.radiusXLarge }
        contentItem: Item {
            Column {
                anchors.fill: parent
                anchors.margins: 1
                spacing: 0

                Flickable {
                    width: parent.width
                    height: parent.height - 40
                    clip: true
                    contentWidth: width
                    contentHeight: emojiCol.height + 16
                    boundsBehavior: Flickable.StopAtBounds
                    WheelFix { stepPx: 84 }
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    Column {
                        id: emojiCol
                        width: emojiPop.width - 24
                        x: 12
                        spacing: 6

                        Text { y: 8; text: "最近使用"; color: theme.textTertiary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption; font.weight: Font.Medium }
                        Flow {
                            width: parent.width
                            spacing: 2
                            Repeater {
                                model: chatPanel.recentEmojis
                                delegate: Rectangle {
                                    width: 36; height: 36; radius: theme.radiusMedium
                                    color: emojiMouse.containsMouse ? theme.surfaceHover : "transparent"
                                    Text { anchors.centerIn: parent; text: modelData; font.pixelSize: theme.fontPageTitle + 6; font.family: "Segoe UI Emoji, Apple Color Emoji, Noto Color Emoji" }
                                    MouseArea { id: emojiMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { inputArea.insert(inputArea.cursorPosition, modelData); emojiPop.close(); inputArea.forceActiveFocus() } }
                                }
                            }
                        }
                        Text { text: "所有表情"; color: theme.textTertiary; font.family: theme.fontFamily; font.pixelSize: theme.fontCaption; font.weight: Font.Medium }
                        Flow {
                            width: parent.width
                            spacing: 2
                            Repeater {
                                model: chatPanel.emojiGroups[chatPanel.emojiCategory].items
                                delegate: Rectangle {
                                    width: 36; height: 36; radius: theme.radiusMedium
                                    color: emojiMouse2.containsMouse ? theme.surfaceHover : "transparent"
                                    Text { anchors.centerIn: parent; text: modelData; font.pixelSize: theme.fontPageTitle + 6; font.family: "Segoe UI Emoji, Apple Color Emoji, Noto Color Emoji" }
                                    MouseArea { id: emojiMouse2; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { inputArea.insert(inputArea.cursorPosition, modelData); emojiPop.close(); inputArea.forceActiveFocus() } }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 40
                    color: theme.subtleBg
                    radius: theme.radiusMedium

                    Row {
                        anchors.centerIn: parent
                        spacing: 4
                        Repeater {
                            model: chatPanel.emojiGroups
                            delegate: Rectangle {
                                width: 40; height: 28; radius: theme.radiusMedium
                                color: index === chatPanel.emojiCategory ? theme.accentSoft : (catMouse.containsMouse ? theme.surfaceHover : "transparent")
                                border.width: index === chatPanel.emojiCategory ? 1 : 0
                                border.color: theme.accent
                                Text { anchors.centerIn: parent; text: modelData.tab; font.pixelSize: theme.fontPageTitle; font.family: "Segoe UI Emoji, Apple Color Emoji, Noto Color Emoji" }
                                MouseArea { id: catMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: chatPanel.emojiCategory = index }
                            }
                        }
                    }
                }
            }
        }
    }

    // message context menu
    Popup {
        id: msgMenu
        width: 176
        padding: 4
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        property var model: []
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Column {
            width: parent.width
            spacing: 2
            Repeater {
                model: msgMenu.model
                delegate: MenuItem {
                    text: modelData.label
                    danger: modelData.danger
                    onTriggered: chatPanel.handleMenuAction(modelData.action)
                }
            }
        }
    }

    FileDialog {
        id: imageDialog
        title: "选择图片"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["图片 (*.png *.jpg *.jpeg *.gif *.webp *.bmp)"]
        onAccepted: chatPanel.addStagedUrls(selectedFiles)
    }
    FileDialog {
        id: fileDialog
        title: "选择文件"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["所有文件 (*)"]
        onAccepted: chatPanel.addStagedUrls(selectedFiles)
    }
    FileDialog {
        id: saveDialog
        title: "保存文件"
        fileMode: FileDialog.SaveFile
        onAccepted: {
            if (chatPanel.saveAid.length > 0) bridge.saveAttachmentToUrl(chatPanel.saveAid, selectedFile)
        }
    }
}