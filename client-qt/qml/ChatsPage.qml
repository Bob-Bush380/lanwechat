import QtQuick
import QtQuick.Controls
import "components"

Item {
    id: chatsPage
    anchors.fill: parent
    property var host: null
    property string sessionQuery: ""
    property var ctxConv: null
    property var ctxItems: []
    property real listWidth: theme.listWidth
    property real dragStartX: 0
    property real dragStartW: 0

    function stageExternalFile(path) { chatView.addStagedPaths([path]) }

    Row {
        anchors.fill: parent
        spacing: 0

        // ---------------- conversation panel: raised panel tone, no divider ----------------
        Rectangle {
            id: sessionPanel
            width: chatsPage.listWidth
            height: parent.height
            color: theme.panel
            topLeftRadius: theme.radiusXLarge
            antialiasing: true

            // compact search row
            Item {
                id: sessionHeader
                width: parent.width
                height: 56

                SearchField {
                    id: sessionSearch
                    x: 12
                    y: 12
                    width: parent.width - plusBtn.width - 24 - 8
                    placeholder: "搜索"
                    onTextEdited: bridge.setSessionSearch(text)
                }

                IconButton {
                    id: plusBtn
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: sessionSearch.verticalCenter
                    icon: "plus"
                    tip: "新建会话"
                    iconColor: theme.textSecondary
                    iconSize: 16
                    size: 30
                    bordered: true
                    round: true
                    onClicked: plusMenu.open()

                    Popup {
                        id: plusMenu
                        y: plusBtn.height + 6
                        x: -(width - plusBtn.width)
                        width: 168
                        padding: 4
                        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
                        background: DialogSurface { radius: theme.radiusLarge }
                        contentItem: Column {
                            width: parent.width
                            spacing: 2
                            MenuItem { text: "发起群聊"; onTriggered: { plusMenu.close(); host.openGroupCreate() } }
                            MenuItem { text: "添加联系人"; onTriggered: { plusMenu.close(); host.openAddContact() } }
                            MenuItem { text: "搜索"; onTriggered: { plusMenu.close(); host.openSearch() } }
                        }
                    }
                }
            }

            ListView {
                id: sessionList
                anchors.top: sessionHeader.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                clip: true
                model: bridge.conversationsModel
                spacing: 0
                boundsBehavior: Flickable.StopAtBounds
                WheelFix {}

                delegate: Item {
                    id: sessRow
                    width: sessionList.width
                    height: theme.listItemHeight

                    readonly property bool selected: bridge.currentConvId === convId
                    readonly property bool isGroup: model.isGroup

                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: 6
                        anchors.rightMargin: 6
                        anchors.topMargin: 1
                        anchors.bottomMargin: 1
                        radius: theme.radiusLarge
                        color: sessRow.selected ? theme.accent
                                                : (sessMouse.containsMouse ? theme.surfaceHover : "transparent")

                        Avatar {
                            id: sessAvatar
                            x: 6
                            anchors.verticalCenter: parent.verticalCenter
                            size: theme.avatarSize
                            source: bridge.avatarUrl(model.avatarKey, sessRow.isGroup) + "?v=" + bridge.avatarRevision
                        }

                        Item {
                            id: unreadBadge
                            visible: model.unread
                            width: badgeText.implicitWidth + 10
                            height: 16
                            x: sessAvatar.x + sessAvatar.width - width / 2 - 1
                            y: sessAvatar.y - 4
                            z: 3
                            Rectangle {
                                anchors.fill: parent
                                radius: theme.radiusPill
                                color: model.muted ? theme.offline : theme.badge
                                border.width: 1.5
                                border.color: sessRow.selected ? theme.accent
                                                               : (sessMouse.containsMouse ? theme.surfaceHover : theme.panel)
                            }
                            Text {
                                id: badgeText
                                anchors.centerIn: parent
                                text: model.unreadText
                                color: theme.badgeText
                                font.family: theme.fontFamily
                                font.pixelSize: Math.max(10, theme.fontCaption - 2)
                                font.weight: Font.Medium
                            }
                        }

                        Column {
                            anchors.left: sessAvatar.right
                            anchors.leftMargin: 12
                            anchors.right: timeText.left
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 4

                            Text {
                                width: parent.width
                                text: model.title
                                color: sessRow.selected ? theme.accentText : theme.textPrimary
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontBody
                                font.weight: theme.fontWeight
                                elide: Text.ElideRight
                            }
                            Row {
                                width: parent.width
                                spacing: 4
                                Text {
                                    id: draftTag
                                    visible: model.draft.length > 0
                                    text: "[草稿]"
                                    color: sessRow.selected ? theme.accentText : theme.danger
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontSecondary
                                }
                                Text {
                                    width: Math.max(0, Math.min(implicitWidth, parent.width - (draftTag.visible ? draftTag.implicitWidth + 4 : 0) - (muteIcon.visible ? muteIcon.width + 4 : 0)))
                                    text: model.draft.length > 0 ? model.draft : model.preview
                                    color: sessRow.selected ? theme.accentText
                                                            : (model.draft.length > 0 ? theme.danger : theme.textTertiary)
                                    opacity: sessRow.selected ? 0.82 : 1.0
                                    font.family: theme.fontFamily
                                    font.pixelSize: theme.fontSecondary
                                    elide: Text.ElideRight
                                }
                                Icon {
                                    id: muteIcon
                                    visible: model.muted
                                    name: "bell-off"
                                    color: sessRow.selected ? theme.accentText : theme.textTertiary
                                    opacity: sessRow.selected ? 0.82 : 1.0
                                    size: 13
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                        }

                        Text {
                            id: timeText
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.top: parent.top
                            anchors.topMargin: 13
                            text: model.time
                            color: sessRow.selected ? theme.accentText : theme.textTertiary
                            opacity: sessRow.selected ? 0.78 : 1.0
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontCaption
                        }
                    }

                    MouseArea {
                        id: sessMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(mouse) {
                            if (mouse.button === Qt.RightButton) {
                                chatsPage.ctxConv = { convId: convId, title: title, isGroup: isGroup, unread: model.unread, pinned: model.pinned, muted: model.muted }
                                var info = bridge.conversationInfo(convId)
                                chatsPage.ctxConv.pinned = info.pinned === undefined ? model.pinned : info.pinned
                                chatsPage.ctxConv.muted = info.muted === undefined ? model.muted : info.muted
                                var items = []
                                if (model.unread) items.push({ label: "标为已读", action: "read", danger: false })
                                items.push({ label: chatsPage.ctxConv.pinned ? "取消置顶" : "置顶会话", action: "pin", danger: false })
                                items.push({ label: chatsPage.ctxConv.muted ? "开启消息提醒" : "消息免打扰", action: "mute", danger: false })
                                items.push({ label: "聊天信息", action: "info", danger: false })
                                items.push({ label: "删除会话", action: "delete", danger: true })
                                chatsPage.ctxItems = items
                                var p = mapToItem(chatsPage, mouse.x, mouse.y)
                                sessMenu.x = Math.min(chatsPage.width - sessMenu.width - 8, p.x + 8)
                                sessMenu.y = Math.min(chatsPage.height - sessMenu.height - 8, p.y + 8)
                                sessMenu.open()
                            } else {
                                bridge.selectConversation(convId)
                            }
                        }
                    }
                }
            }

            // invisible 5 px drag handle to resize the list (240–360 px)
            Item {
                id: splitHandle
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 6
                z: 4
                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.SizeHorCursor
                    onPressed: function(mouse) {
                        var p = mapToItem(chatsPage, mouse.x, 0)
                        chatsPage.dragStartX = p.x
                        chatsPage.dragStartW = chatsPage.listWidth
                    }
                    onPositionChanged: function(mouse) {
                        if (!pressed) return
                        var p = mapToItem(chatsPage, mouse.x, 0)
                        chatsPage.listWidth = Math.max(theme.listMinWidth,
                                                       Math.min(theme.listMaxWidth,
                                                                chatsPage.dragStartW + (p.x - chatsPage.dragStartX)))
                    }
                }
            }
        }

        // ---------------- chat panel ----------------
        ChatPanel {
            id: chatView
            width: chatsPage.width - chatsPage.listWidth
            height: chatsPage.height
            host: chatsPage.host
        }
    }

    // conversation context menu
    Popup {
        id: sessMenu
        width: 176
        padding: 4
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Column {
            width: parent.width
            spacing: 2
            Repeater {
                model: chatsPage.ctxItems
                delegate: MenuItem {
                    text: modelData.label
                    danger: modelData.danger
                    onTriggered: {
                        sessMenu.close()
                        var c = chatsPage.ctxConv
                        if (!c) return
                        var a = modelData.action
                        if (a === "read") bridge.markReadConversation(c.convId)
                        else if (a === "pin") bridge.setConversationFlags(c.convId, !c.pinned, c.muted)
                        else if (a === "mute") bridge.setConversationFlags(c.convId, c.pinned, !c.muted)
                        else if (a === "info") {
                            if (c.isGroup) host.openGroupInfo(c.convId)
                            else host.openChatInfo(c.convId, false)
                        } else if (a === "delete") bridge.deleteConversation(c.convId)
                    }
                }
            }
        }
    }
}