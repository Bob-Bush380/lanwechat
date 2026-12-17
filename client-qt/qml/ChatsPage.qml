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

    function stageExternalFile(path) { chatView.addStagedPaths([path]) }

    Row {
        anchors.fill: parent
        spacing: 0

        // ---------------- session panel ----------------
        Rectangle {
            width: 280
            height: parent.height
            color: theme.panelBg
            border.width: 0

            Rectangle {
                anchors.right: parent.right
                width: 1
                height: parent.height
                color: theme.divider
                z: 2
            }

            Rectangle {
                id: sessionHeader
                width: parent.width
                height: 106
                color: "transparent"

                Column {
                    x: 16
                    y: 24
                    width: parent.width - 30
                    spacing: 10

                    Text {
                        text: "聊天"
                        color: theme.text
                        font.family: theme.fontFamily
                        font.pixelSize: 28
                        font.weight: Font.DemiBold
                        font.letterSpacing: -0.3
                    }

                    Row {
                        width: parent.width
                        spacing: 8

                        Rectangle {
                            width: parent.width - 42
                            height: 34
                            radius: 17
                            color: theme.searchBg
                            border.width: 1
                            border.color: sessionSearch.activeFocus ? theme.accent : theme.controlBorder

                            Icon {
                                x: 11
                                anchors.verticalCenter: parent.verticalCenter
                                name: "search"
                                color: theme.muted
                                size: 14
                            }
                            TextInput {
                                id: sessionSearch
                                anchors.left: parent.left
                                anchors.leftMargin: 32
                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                color: theme.text
                                font.family: theme.fontFamily
                                font.pixelSize: 13
                                selectionColor: theme.accent
                                selectedTextColor: "#FFFFFF"
                                clip: true
                                onTextChanged: bridge.setSessionSearch(text)
                            }
                            Text {
                                visible: sessionSearch.text.length === 0 && sessionSearch.preeditText.length === 0
                                anchors.left: parent.left
                                anchors.leftMargin: 32
                                anchors.verticalCenter: parent.verticalCenter
                                text: "搜索会话与消息"
                                color: theme.muted
                                font.family: theme.fontFamily
                                font.pixelSize: 13
                            }
                        }

                        IconButton {
                            id: plusBtn
                            icon: "plus"
                            iconColor: theme.text
                            iconSize: 15
                            size: 34
                            bordered: true
                            onClicked: plusMenu.open()

                            Popup {
                                id: plusMenu
                                y: plusBtn.height + 4
                                x: -150
                                width: 180
                                padding: 6
                                closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
                                background: DialogSurface { radius: 12 }
                                contentItem: Column {
                                    spacing: 2
                                    Repeater {
                                        model: ["发起群聊", "添加联系人", "搜索"]
                                        delegate: Rectangle {
                                            width: 168; height: 34; radius: 8
                                            color: pm.containsMouse ? theme.accent : "transparent"
                                            Text {
                                                anchors.left: parent.left; anchors.leftMargin: 12
                                                anchors.verticalCenter: parent.verticalCenter
                                                text: modelData
                                                color: pm.containsMouse ? "#FFFFFF" : theme.text
                                                font.family: theme.fontFamily
                                                font.pixelSize: 14
                                            }
                                            MouseArea {
                                                id: pm
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    plusMenu.close()
                                                    if (index === 0) host.openGroupCreate()
                                                    else if (index === 1) host.openAddContact()
                                                    else host.openSearch()
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Text {
                id: connLabel
                x: 16
                y: sessionHeader.height - 4
                width: parent.width - 28
                height: visible ? 18 : 0
                visible: bridge.connectionLabelText.length > 0
                text: bridge.connectionLabelText
                color: bridge.connectionOk ? theme.accent : theme.danger
                font.family: theme.fontFamily
                font.pixelSize: 11
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            ListView {
                id: sessionList
                anchors.top: connLabel.bottom
                anchors.topMargin: 4
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                clip: true
                model: bridge.conversationsModel
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                WheelFix {}

                delegate: Item {
                    id: sessRow
                    width: sessionList.width
                    height: 68

                    readonly property bool selected: bridge.currentConvId === convId
                    readonly property bool isGroup: model.isGroup

                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        anchors.topMargin: 3
                        anchors.bottomMargin: 3
                        radius: 11
                        color: sessRow.selected ? theme.accentSoft
                                                : (sessMouse.containsMouse ? theme.hoverBg : "transparent")

                        Image {
                            id: sessAvatar
                            x: 10
                            anchors.verticalCenter: parent.verticalCenter
                            width: 42; height: 42
                            sourceSize.width: 42; sourceSize.height: 42
                            source: bridge.avatarUrl(model.avatarKey, sessRow.isGroup) + "?v=" + bridge.avatarRevision
                        }

                        Item {
                            id: unreadBadge
                            visible: model.unread
                            width: badgeText.implicitWidth + 12
                            height: 17
                            x: sessAvatar.x + sessAvatar.width - width / 2
                            y: sessAvatar.y - 3
                            Rectangle {
                                anchors.fill: parent
                                radius: 8.5
                                color: model.muted ? theme.muted : theme.badge
                                border.width: 1.5
                                border.color: sessRow.selected ? theme.accentSoft : theme.panelBg
                            }
                            Text {
                                id: badgeText
                                anchors.centerIn: parent
                                text: model.unreadText
                                color: "#FFFFFF"
                                font.family: theme.fontFamily
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                            }
                        }

                        Column {
                            anchors.left: sessAvatar.right
                            anchors.leftMargin: 11
                            anchors.right: timeText.left
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 3

                            Text {
                                width: parent.width
                                text: model.title
                                color: theme.text
                                font.family: theme.fontFamily
                                font.pixelSize: 14
                                font.weight: sessRow.selected ? Font.DemiBold : Font.Normal
                                elide: Text.ElideRight
                            }
                            Row {
                                width: parent.width
                                spacing: 4
                                Text {
                                    id: draftTag
                                    visible: model.draft.length > 0
                                    text: "[草稿]"
                                    color: theme.danger
                                    font.family: theme.fontFamily
                                    font.pixelSize: 12
                                }
                                Text {
                                    width: Math.max(0, Math.min(implicitWidth, parent.width - (draftTag.visible ? draftTag.implicitWidth + 4 : 0) - (muteIcon.visible ? muteIcon.width + 4 : 0)))
                                    text: model.draft.length > 0 ? model.draft : model.preview
                                    color: model.draft.length > 0 ? theme.danger : theme.subText
                                    font.family: theme.fontFamily
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                                Icon {
                                    id: muteIcon
                                    visible: model.muted
                                    name: "bell-off"
                                    color: theme.muted
                                    size: 13
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                        }

                        Text {
                            id: timeText
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.top: parent.top
                            anchors.topMargin: 12
                            text: model.time
                            color: theme.muted
                            font.family: theme.fontFamily
                            font.pixelSize: 11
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
        }

        // ---------------- chat panel ----------------
        ChatPanel {
            id: chatView
            width: chatsPage.width - 280
            height: chatsPage.height
            host: chatsPage.host
        }
    }

    // session context menu
    Popup {
        id: sessMenu
        width: 176
        padding: 6
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: 12 }
        contentItem: Column {
            spacing: 2
            Repeater {
                model: chatsPage.ctxItems
                delegate: Rectangle {
                    width: 164; height: 34; radius: 8
                    color: cm.containsMouse ? (modelData.danger ? (theme.dark ? "#3A1E1E" : "#FDECEC") : theme.accent) : "transparent"
                    Text {
                        anchors.left: parent.left; anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.label
                        color: modelData.danger ? theme.danger : (cm.containsMouse ? "#FFFFFF" : theme.text)
                        font.family: theme.fontFamily
                        font.pixelSize: 14
                    }
                    MouseArea {
                        id: cm
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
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
}
