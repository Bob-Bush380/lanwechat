import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import "components"

Item {
    id: chatPanel
    clip: true

    Rectangle {
        anchors.fill: parent
        color: theme.chatBg
    }

    property var host: null
    property var replyTarget: null
    property var staged: []
    property var menuMessage: null
    property bool atBottom: true
    property string pendingHighlight: ""
    property bool loadingOlder: false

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
        if (msg.hasAttachment && msg.isImage)
            items.push({ label: "复制图片", action: "copyImage", danger: false })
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

        Column {
            anchors.centerIn: parent
            spacing: 10

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 64; height: 64; radius: 18
                color: theme.accentSoft
                Icon { anchors.centerIn: parent; name: "chat"; color: theme.accent; size: 32 }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "邻犀"
                color: theme.text
                font.family: theme.fontFamily
                font.pixelSize: 21
                font.weight: Font.DemiBold
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "选择一个会话开始聊天，或按 Ctrl+F 查找内容"
                color: theme.muted
                font.family: theme.fontFamily
                font.pixelSize: 13
            }
        }
    }

    // ---------------- chat page ----------------
    Column {
        anchors.fill: parent
        visible: bridge.hasConversation
        spacing: 0

        // title bar
        Item {
            width: parent.width
            height: 58

            Column {
                x: 24
                anchors.verticalCenter: parent.verticalCenter
                spacing: 1
                Text {
                    text: bridge.currentConvTitle
                    color: theme.text
                    font.family: theme.fontFamily
                    font.pixelSize: 21
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.2
                    elide: Text.ElideRight
                    width: Math.min(implicitWidth, chatPanel.width * 0.5)
                }
                Text {
                    text: bridge.currentConvSubtitle
                    color: theme.muted
                    font.family: theme.fontFamily
                    font.pixelSize: 12
                }
            }

            Row {
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                IconButton { icon: "search"; iconColor: theme.subText; iconSize: 18; size: 34; onClicked: host.openSearch() }
                IconButton { icon: "more"; iconColor: theme.subText; iconSize: 20; size: 34; onClicked: host.openChatInfo(bridge.currentConvId, bridge.currentIsGroup) }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: theme.divider
            }
        }

        // messages
        Item {
            width: parent.width
            height: parent.height - 58 - composer.height

            ListView {
                id: messageList
                anchors.fill: parent
                anchors.leftMargin: 0
                anchors.rightMargin: 0
                clip: true
                model: bridge.messagesModel
                spacing: 0
                boundsBehavior: Flickable.StopAtBounds
                WheelFix { targetFlick: messageList; stepPx: 110 }
                cacheBuffer: 600
                property real prevContentH: 0
                property real prevContentY: 0
                property bool prependingOlder: false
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
                                messageList.contentY = Math.max(0, messageList.prevContentY + (messageList.contentHeight - messageList.prevContentH))
                                messageList.prependingOlder = false
                            })
                        }
                    }
                }
                onAtYBeginningChanged: {
                    if (atYBeginning && bridge.hasConversation) bridge.loadMoreMessages()
                }
                onContentYChanged: {
                    chatPanel.atBottom = (contentY + height >= contentHeight - 40)
                }
                onContentHeightChanged: {
                    if (chatPanel.atBottom && !prependingOlder) Qt.callLater(function() { messageList.positionViewAtEnd() })
                }

                delegate: Item {
                    id: msgDelegate
                    width: messageList.width
                    height: outer.height + (model.showTime ? 26 : 0) + 14

                    readonly property bool mine: model.isMine
                    readonly property bool system: model.isSystem
                    readonly property real maxBubble: Math.min(480, width * 0.62)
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
                    readonly property real bubbleBodyH: standaloneImage ? displayImageH
                        : standaloneFile ? 74
                        : innerColumn.implicitHeight + 18
                    readonly property bool showStatus: mine && (model.sending || model.failed)

                    TextMetrics {
                        id: textMetrics
                        font.family: theme.fontFamily
                        font.pixelSize: 15
                        text: model.text || ""
                    }

                    Text {
                        visible: model.showTime
                        anchors.top: parent.top
                        anchors.topMargin: 6
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: model.timeText
                        color: theme.muted
                        font.family: theme.fontFamily
                        font.pixelSize: 11
                    }

                    Rectangle {
                        anchors.fill: outer
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        radius: 10
                        visible: model.highlighted
                        color: theme.accentSoft
                    }

                    Item {
                        id: outer
                        y: (model.showTime ? 26 : 6)
                        width: parent.width
                        height: Math.max(36, mainColumn.y + mainColumn.height)

                        // avatar
                        Image {
                            id: msgAvatar
                            visible: !msgDelegate.system
                            x: msgDelegate.mine ? parent.width - 20 - 36 : 20
                            y: 0
                            width: 36; height: 36
                            sourceSize.width: 36; sourceSize.height: 36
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
                            spacing: 5

                            // system pill
                            Rectangle {
                                visible: msgDelegate.system
                                width: Math.min(outer.width - 40, sysText.implicitWidth + 24)
                                height: 26
                                x: (outer.width - width) / 2
                                radius: 13
                                color: theme.hoverBg
                                Text {
                                    id: sysText
                                    anchors.centerIn: parent
                                    text: model.text
                                    color: theme.muted
                                    font.family: theme.fontFamily
                                    font.pixelSize: 12
                                }
                            }

                            // sender name
                            Text {
                                visible: model.showSenderName
                                text: model.senderName
                                color: theme.subText
                                font.family: theme.fontFamily
                                font.pixelSize: 11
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
                                    radius: 11
                                    clip: true
                                    color: theme.dark ? "#2A2A2C" : "#E0E0E0"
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
                                        height: 24
                                        color: "#A0000000"
                                        Text {
                                            anchors.centerIn: parent
                                            text: model.transferState === "paused" ? ("已暂停 " + Math.round(model.transferProgress * 100) + "%")
                                                                                    : (Math.round(model.transferProgress * 100) + "%")
                                            color: "white"
                                            font.pixelSize: 11
                                            font.family: theme.fontFamily
                                        }
                                    }
                                    Rectangle {
                                        visible: model.transferState === "failed" || model.transferUnavailable
                                        anchors.fill: parent
                                        color: "#99000000"
                                        Icon {
                                            visible: !model.transferUnavailable
                                            anchors.centerIn: parent
                                            name: "retry"
                                            color: "#FFFFFF"
                                            size: 28
                                        }
                                        Text {
                                            visible: model.transferUnavailable
                                            anchors.centerIn: parent
                                            text: "已过期 · 附件不可用"
                                            color: "#FFFFFF"
                                            font.family: theme.fontFamily
                                            font.pixelSize: 12
                                            font.weight: Font.DemiBold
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

                                // regular bubble
                                Rectangle {
                                    visible: !msgDelegate.standaloneImage && !msgDelegate.standaloneFile
                                    x: 0; y: 2
                                    width: parent.width; height: parent.height
                                    radius: 18
                                    color: theme.dark ? "#40000000" : "#12000000"
                                }

                                Rectangle {
                                    visible: !msgDelegate.standaloneImage && !msgDelegate.standaloneFile
                                    anchors.fill: parent
                                    radius: 18
                                    color: msgDelegate.mine ? theme.bubbleMine : theme.bubbleOther
                                    border.width: 1
                                    border.color: msgDelegate.mine
                                                 ? (theme.dark ? "#5A2997FF" : "#780055B3")
                                                 : theme.controlBorder

                                    Column {
                                        id: innerColumn
                                        x: 12
                                        y: 9
                                        width: parent.width - 24
                                        spacing: 6

                                        Text {
                                            visible: model.text && model.text.length > 0
                                            width: parent.width
                                            text: model.text
                                            color: msgDelegate.mine ? theme.bubbleTextMine : theme.bubbleTextOther
                                            font.family: theme.fontFamily
                                            font.pixelSize: 15
                                            font.letterSpacing: -0.15
                                            wrapMode: Text.Wrap
                                            lineHeight: 1.25
                                            textFormat: Text.PlainText
                                        }

                                        // embedded image
                                        Rectangle {
                                            visible: model.hasAttachment && model.isImage && !msgDelegate.standaloneImage
                                            width: parent.width
                                            height: 150
                                            radius: 11
                                            clip: true
                                            color: theme.dark ? "#2A2A2C" : "#E0E0E0"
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
                                                color: "#99000000"
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: "已过期 · 附件不可用"
                                                    color: "#FFFFFF"
                                                    font.family: theme.fontFamily
                                                    font.pixelSize: 12
                                                    font.weight: Font.DemiBold
                                                }
                                            }
                                        }

                                        // embedded file
                                        FileCard {
                                            visible: model.hasAttachment && !model.isImage && !msgDelegate.standaloneFile
                                            width: parent.width
                                            height: 74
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

                                // WeChat-style speech bubble tail
                                Rectangle {
                                    visible: !msgDelegate.standaloneImage && !msgDelegate.standaloneFile
                                    width: 9; height: 9
                                    radius: 2
                                    rotation: 45
                                    x: msgDelegate.mine ? parent.width - 5 : -4
                                    y: 14
                                    color: msgDelegate.mine ? theme.bubbleMine : theme.bubbleOther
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

                            // WeChat-style quoted message preview (below the bubble)
                            Item {
                                visible: model.hasReply && !msgDelegate.system
                                width: parent.width
                                height: visible ? quoteBlock.height : 0

                                Item {
                                    id: quoteBlock
                                    x: msgDelegate.mine ? parent.width - width : 0
                                    width: msgDelegate.quoteW
                                    height: visible ? (model.replyImageUrl.length > 0 ? 74 : 30) : 0
                                    readonly property bool hasImg: model.replyImageUrl.length > 0
                                    readonly property string senderLabel: (model.replySenderName && model.replySenderName.length > 0 ? model.replySenderName : (msgDelegate.mine ? "我" : "对方")) + "："

                                    Rectangle {
                                        width: 2
                                        height: parent.height - 2
                                        y: 1
                                        radius: 1
                                        x: msgDelegate.mine ? parent.width - 2 : 0
                                        color: theme.dark ? "#4A4A4D" : "#C6C9CF"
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
                                        color: theme.muted
                                        font.family: theme.fontFamily
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                    }

                                    Rectangle {
                                        id: quoteThumb
                                        visible: quoteBlock.hasImg
                                        anchors.right: parent.right
                                        anchors.rightMargin: msgDelegate.mine ? 12 : 2
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: visible ? 52 : 0
                                        height: visible ? 68 : 0
                                        radius: 4
                                        clip: true
                                        color: theme.dark ? "#2A2A2C" : "#E0E0E3"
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
                                        color: theme.muted
                                        font.family: theme.fontFamily
                                        font.pixelSize: 13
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
                                    color: model.failed ? theme.danger : theme.muted
                                    font.family: theme.fontFamily
                                    font.pixelSize: 10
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

            // highlight ring overlay is handled by subtle background not needed; scroll bottom button
            IconButton {
                visible: !chatPanel.atBottom && bridge.hasConversation
                anchors.right: parent.right
                anchors.rightMargin: 24
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 16
                icon: "arrow-down"
                iconColor: theme.subText
                iconSize: 16
                size: 36
                bordered: true
                hoverColor: theme.hoverBg
                onClicked: messageList.positionViewAtEnd()
            }
        }

        // ---------------- composer ----------------
        Item {
            id: composer
            width: parent.width
            height: composerCard.height + 24

            Rectangle {
                x: 18
                y: 10
                width: parent.width - 36
                height: composerCard.height
                radius: 20
                color: theme.dark ? "#66000000" : "#14000000"
            }

            Rectangle {
                id: composerCard
                x: 16
                y: 6
                width: parent.width - 32
                height: composerCol.height + 24
                radius: 18
                color: theme.inputBg
                border.width: 1
                border.color: theme.controlBorder

                Column {
                    id: composerCol
                    x: 14
                    y: 12
                    width: parent.width - 28
                    spacing: 8

                    // reply banner
                    Rectangle {
                        id: replyBanner
                        visible: chatPanel.replyTarget !== null
                        readonly property bool hasThumb: chatPanel.replyTarget !== null &&
                                                         (chatPanel.replyTarget.imageUrl || "").length > 0
                        width: parent.width
                        height: visible ? (hasThumb ? 46 : 28) : 0
                        radius: 6
                        color: theme.dark ? "#1AFFFFFF" : "#0A000000"

                        Rectangle {
                            width: 2.5
                            height: parent.height - 8
                            y: 4; x: 0
                            color: theme.accent
                            radius: 1.2
                        }
                        Text {
                            anchors.left: parent.left; anchors.leftMargin: 11
                            anchors.right: replyThumb.visible ? replyThumb.left : closeReply.left
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: chatPanel.replyTarget
                                  ? (chatPanel.replyTarget.name + "：" + chatPanel.replyTarget.preview)
                                  : ""
                            color: theme.muted
                            font.family: theme.fontFamily
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        Rectangle {
                            id: replyThumb
                            visible: replyBanner.hasThumb
                            anchors.right: closeReply.left
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            width: visible ? 34 : 0
                            height: visible ? 34 : 0
                            radius: 4
                            clip: true
                            color: theme.dark ? "#2A2A2C" : "#FFFFFF"
                            border.width: visible ? 1 : 0
                            border.color: theme.border
                            Image {
                                anchors.fill: parent
                                source: replyThumb.visible ? chatPanel.replyTarget.imageUrl : ""
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: true
                                sourceSize.width: 68
                                sourceSize.height: 68
                            }
                        }
                        IconButton {
                            id: closeReply
                            anchors.right: parent.right
                            anchors.rightMargin: 2
                            anchors.verticalCenter: parent.verticalCenter
                            icon: "close"; size: 22; iconSize: 12; iconColor: theme.muted
                            onClicked: chatPanel.clearReply()
                        }
                    }

                    // staged files
                    Item {
                        visible: chatPanel.staged.length > 0
                        width: parent.width
                        height: visible ? 112 : 0

                        Item {
                            id: stagedHead
                            width: parent.width
                            height: 22
                            Text {
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                text: "待发送 " + chatPanel.staged.length + " 个文件"
                                color: theme.muted
                                font.family: theme.fontFamily
                                font.pixelSize: 12
                            }
                            AppButton {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                height: 22; padH: 10; fontSize: 11; kind: "link"; text: "清空"
                                onClicked: chatPanel.clearStaged()
                            }
                        }

                        ListView {
                            anchors.top: stagedHead.bottom
                            anchors.topMargin: 4
                            width: parent.width
                            height: 82
                            orientation: ListView.Horizontal
                            spacing: 8
                            clip: true
                            model: chatPanel.staged
                            delegate: Rectangle {
                                width: 80; height: 80
                                radius: 11
                                color: theme.cardBg
                                border.width: 1
                                border.color: stageMouse.containsMouse ? theme.accent : theme.controlBorder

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
                                    anchors.margins: 3
                                    source: bridge.fileUrl(modelData.path)
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    cache: true
                                }
                                Column {
                                    visible: !modelData.isImage
                                    anchors.centerIn: parent
                                    spacing: 3
                                    Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "file"; color: theme.accent; size: 24 }
                                    Text {
                                        width: 66
                                        horizontalAlignment: Text.AlignHCenter
                                        text: modelData.name
                                        color: theme.subText
                                        font.family: theme.fontFamily
                                        font.pixelSize: 9
                                        elide: Text.ElideMiddle
                                    }
                                }
                                Rectangle {
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 3
                                    width: 18; height: 18; radius: 9
                                    color: "#B31D1D1F"
                                    Icon { anchors.centerIn: parent; name: "close"; color: "#FFFFFF"; size: 10 }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: chatPanel.removeStaged(index)
                                    }
                                }
                            }
                        }
                    }

                    // input
                    Item {
                        width: parent.width
                        height: Math.min(112, Math.max(26, inputArea.contentHeight))

                        Text {
                            visible: inputArea.text.length === 0 && inputArea.preeditText.length === 0
                            x: 2; y: 2
                            text: chatPanel.replyTarget ? "输入回复内容…" : "输入消息…"
                            color: theme.muted
                            font.family: theme.fontFamily
                            font.pixelSize: 15
                        }
                        TextEdit {
                            id: inputArea
                            objectName: "chatInput"
                            anchors.fill: parent
                            color: theme.text
                            selectionColor: theme.accent
                            selectedTextColor: "#FFFFFF"
                            font.family: theme.fontFamily
                            font.pixelSize: 15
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

                    // toolbar
                    Item {
                        width: parent.width
                        height: 34

                        Row {
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2

                            IconButton { id: emojiBtn; icon: "emoji"; iconColor: theme.subText; size: 34; iconSize: 21; onClicked: { emojiPop.open(); inputArea.forceActiveFocus() } }
                            IconButton { icon: "image"; iconColor: theme.subText; size: 34; iconSize: 20; onClicked: imageDialog.open() }
                            IconButton { icon: "file"; iconColor: theme.subText; size: 34; iconSize: 20; onClicked: fileDialog.open() }
                            IconButton { icon: "scissors"; iconColor: theme.subText; size: 34; iconSize: 20; onClicked: { var p = bridge.startScreenshot(); if (p && p.length) chatPanel.addStagedPaths([p]) } }
                            IconButton { icon: "folder"; iconColor: theme.subText; size: 34; iconSize: 20; onClicked: host.openChatFiles(bridge.currentConvId); }
                        }

                        AppButton {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            width: 84
                            height: 34
                            kind: "send"
                            fontSize: 13
                            text: "发送"
                            ready: inputArea.text.trim().length > 0 || chatPanel.staged.length > 0
                            onClicked: chatPanel.sendNow()
                        }
                    }
                }
            }
        }
    }

    // emoji panel
    Popup {
        id: emojiPop
        width: 432
        height: 388
        x: Math.max(16, Math.min(chatPanel.width - width - 16, emojiBtn.mapToItem(chatPanel, 0, 0).x - 12))
        y: chatPanel.height - height - 156
        padding: 0
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: 18 }
        contentItem: Item {
            Column {
                anchors.fill: parent
                anchors.margins: 1
                spacing: 0

                Flickable {
                    width: parent.width
                    height: parent.height - 42
                    clip: true
                    contentWidth: width
                    contentHeight: emojiCol.height + 16
                    boundsBehavior: Flickable.StopAtBounds
                    WheelFix { stepPx: 84 }
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    Column {
                        id: emojiCol
                        width: emojiPop.width - 26
                        x: 14
                        spacing: 6

                        Text { y: 8; text: "最近使用"; color: theme.muted; font.family: theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold }
                        Flow {
                            width: parent.width
                            spacing: 2
                            Repeater {
                                model: chatPanel.recentEmojis
                                delegate: Rectangle {
                                    width: 38; height: 38; radius: 9
                                    color: emojiMouse.containsMouse ? theme.hoverBg : "transparent"
                                    Text { anchors.centerIn: parent; text: modelData; font.pixelSize: 26; font.family: "Segoe UI Emoji, Apple Color Emoji, Noto Color Emoji" }
                                    MouseArea { id: emojiMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { inputArea.insert(inputArea.cursorPosition, modelData); emojiPop.close(); inputArea.forceActiveFocus() } }
                                }
                            }
                        }
                        Text { text: "所有表情"; color: theme.muted; font.family: theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold }
                        Flow {
                            width: parent.width
                            spacing: 2
                            Repeater {
                                model: chatPanel.emojiGroups[chatPanel.emojiCategory].items
                                delegate: Rectangle {
                                    width: 38; height: 38; radius: 9
                                    color: emojiMouse2.containsMouse ? theme.hoverBg : "transparent"
                                    Text { anchors.centerIn: parent; text: modelData; font.pixelSize: 26; font.family: "Segoe UI Emoji, Apple Color Emoji, Noto Color Emoji" }
                                    MouseArea { id: emojiMouse2; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { inputArea.insert(inputArea.cursorPosition, modelData); emojiPop.close(); inputArea.forceActiveFocus() } }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 42
                    color: theme.cardBg
                    radius: 18
                    border.width: 0

                    Row {
                        anchors.centerIn: parent
                        spacing: 4
                        Repeater {
                            model: chatPanel.emojiGroups
                            delegate: Rectangle {
                                width: 42; height: 32; radius: 10
                                color: index === chatPanel.emojiCategory ? theme.accentSoft : (catMouse.containsMouse ? theme.hoverBg : "transparent")
                                Text { anchors.centerIn: parent; text: modelData.tab; font.pixelSize: 18; font.family: "Segoe UI Emoji, Apple Color Emoji, Noto Color Emoji" }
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
        padding: 6
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        property var model: []
        background: DialogSurface { radius: 12 }
        contentItem: Column {
            spacing: 2
            Repeater {
                model: msgMenu.model
                delegate: Rectangle {
                    width: 164; height: 34; radius: 8
                    color: itemMouse.containsMouse ? (modelData.danger ? (theme.dark ? "#3A1E1E" : "#FDECEC") : theme.accent) : "transparent"
                    Text {
                        anchors.left: parent.left; anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.label
                        color: modelData.danger ? theme.danger
                                                : (itemMouse.containsMouse ? "#FFFFFF" : theme.text)
                        font.family: theme.fontFamily
                        font.pixelSize: 14
                    }
                    MouseArea {
                        id: itemMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: chatPanel.handleMenuAction(modelData.action)
                    }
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
