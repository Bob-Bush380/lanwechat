import QtQuick
import QtQuick.Controls
import "components"

Item {
    id: contactsPage
    anchors.fill: parent
    property var host: null
    property var ctxContact: null
    property var ctxItems: []

    Row {
        anchors.fill: parent
        spacing: 0

        // left panel: raised tone, no divider; rounded upper-left corner against chrome
        Rectangle {
            width: theme.listWidth
            height: parent.height
            color: theme.panel
            topLeftRadius: theme.radiusXLarge
            antialiasing: true

            Item {
                id: contactHeader
                width: parent.width
                height: 56

                SearchField {
                    id: contactSearch
                    x: 12
                    y: 12
                    width: parent.width - addBtn.width - folderBtn.width - 24 - 16
                    placeholder: "搜索"
                    onTextEdited: bridge.setContactSearch(text)
                }
                IconButton {
                    id: addBtn
                    anchors.right: folderBtn.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: contactSearch.verticalCenter
                    icon: "plus"
                    tip: "添加联系人"
                    iconColor: theme.textSecondary
                    iconSize: 16
                    size: 30
                    bordered: true
                    round: true
                    onClicked: host.openAddContact()
                }
                IconButton {
                    id: folderBtn
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: contactSearch.verticalCenter
                    icon: "folder"
                    tip: "分组管理"
                    iconColor: theme.textSecondary
                    iconSize: 16
                    size: 30
                    bordered: true
                    round: true
                    onClicked: groupMenu.open()
                }
            }

            ListView {
                id: contactList
                anchors.top: contactHeader.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                clip: true
                model: bridge.contactsModel
                boundsBehavior: Flickable.StopAtBounds
                WheelFix {}

                delegate: Item {
                    id: contactRow
                    width: contactList.width
                    height: isHeader ? 30 : theme.listItemHeight

                    Text {
                        visible: isHeader
                        x: 18
                        anchors.verticalCenter: parent.verticalCenter
                        text: isHeader ? model.title : ""
                        color: theme.textTertiary
                        font.family: theme.fontFamily
                        font.pixelSize: Math.max(10, theme.fontCaption - 1)
                        font.weight: Font.Medium
                    }

                    Rectangle {
                        visible: !isHeader
                        anchors.fill: parent
                        anchors.leftMargin: 6
                        anchors.rightMargin: 6
                        anchors.topMargin: 1
                        anchors.bottomMargin: 1
                        radius: theme.radiusLarge
                        color: !isHeader && bridge.selectedContact.userId === model.userId
                               ? theme.accent : (cMouse.containsMouse ? theme.surfaceHover : "transparent")

                        Avatar {
                            id: cAvatar
                            x: 6
                            anchors.verticalCenter: parent.verticalCenter
                            size: theme.avatarSize
                            source: !isHeader ? (bridge.avatarUrl(model.avatarKey, false) + "?v=" + bridge.avatarRevision) : ""
                        }
                        Column {
                            anchors.left: cAvatar.right
                            anchors.leftMargin: 12
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 3
                            Text {
                                width: parent.width
                                text: model.title || ""
                                color: bridge.selectedContact.userId === model.userId ? theme.accentText : theme.textPrimary
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontBody
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                            }
                            Text {
                                width: parent.width
                                text: model.subtitle || ""
                                color: bridge.selectedContact.userId === model.userId ? theme.accentText : theme.textTertiary
                                opacity: bridge.selectedContact.userId === model.userId ? 0.82 : 1.0
                                font.family: theme.fontFamily
                                font.pixelSize: theme.fontSecondary
                                elide: Text.ElideRight
                            }
                        }
                    }

                    MouseArea {
                        id: cMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !isHeader
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: function(mouse) {
                            if (mouse.button === Qt.RightButton) {
                                var info = bridge.conversationInfo("direct:" + model.userId)
                                var items = []
                                var c = { userId: model.userId, title: model.title, isSelf: model.isSelf }
                                if (model.isSelf) {
                                    items.push({ label: "编辑个人资料 / 头像", action: "profile", danger: false })
                                } else {
                                    items.push({ label: "发送消息", action: "chat", danger: false })
                                    if (info.convId) {
                                        c.pinned = info.pinned
                                        c.muted = info.muted
                                        c.convId = info.convId
                                        items.push({ label: info.pinned ? "取消置顶" : "置顶会话", action: "pin", danger: false })
                                        items.push({ label: info.muted ? "开启消息提醒" : "消息免打扰", action: "mute", danger: false })
                                    }
                                }
                                contactsPage.ctxContact = c
                                contactsPage.ctxItems = items
                                var p = mapToItem(contactsPage, mouse.x, mouse.y)
                                cMenu.x = Math.min(contactsPage.width - cMenu.width - 8, p.x + 8)
                                cMenu.y = Math.min(contactsPage.height - cMenu.height - 8, p.y + 8)
                                cMenu.open()
                            } else {
                                bridge.selectContact(model.userId)
                            }
                        }
                        onDoubleClicked: {
                            if (model.isSelf) host.goPage(3)
                            else bridge.openDirectChat(model.userId, model.title)
                        }
                    }
                }
            }
        }

        // detail on canvas tone
        Rectangle {
            width: contactsPage.width - theme.listWidth
            height: contactsPage.height
            color: theme.canvas

            EmptyState {
                anchors.centerIn: parent
                width: Math.min(parent.width - 64, 360)
                visible: !bridge.selectedContact.userId
                icon: "contacts"
                title: "选择一个联系人"
                description: "查看资料、分组并发起聊天"
            }

            Column {
                anchors.centerIn: parent
                width: Math.min(420, parent.width - 64)
                spacing: 10
                visible: !!bridge.selectedContact.userId

                Avatar {
                    anchors.horizontalCenter: parent.horizontalCenter
                    size: 84
                    source: bridge.avatarUrl(bridge.selectedContact.avatarKey || "", false) + "?v=" + bridge.avatarRevision
                }
                Item { width: 1; height: 4 }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: bridge.selectedContact.title || ""
                    color: theme.textPrimary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontPageTitle + 2
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: bridge.selectedContact.subtitle || ""
                    color: theme.textTertiary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontSecondary
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 6
                    Rectangle {
                        width: 7; height: 7; radius: 3.5
                        anchors.verticalCenter: parent.verticalCenter
                        color: bridge.selectedContact.online ? theme.success : theme.offline
                    }
                    Text {
                        text: bridge.selectedContact.isSelf ? "当前账号" : (bridge.selectedContact.online ? "在线" : "离线")
                        color: bridge.selectedContact.online ? theme.success : theme.textSecondary
                        font.family: theme.fontFamily
                        font.pixelSize: theme.fontSecondary
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: (bridge.selectedContact.groupName && bridge.selectedContact.groupName.length)
                          ? ("分组：" + bridge.selectedContact.groupName) : "未分组"
                    color: theme.textTertiary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontSecondary
                }
                Item { width: 1; height: 10 }
                AppButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    height: 36
                    padH: 22
                    kind: "primary"
                    text: bridge.selectedContact.isSelf ? "编辑个人资料 / 分组" : "发送消息"
                    onClicked: {
                        if (bridge.selectedContact.isSelf) host.goPage(3)
                        else bridge.openDirectChat(bridge.selectedContact.userId, bridge.selectedContact.title || "")
                    }
                }
            }
        }
    }

    // manage groups menu
    Popup {
        id: groupMenu
        x: theme.listWidth - 216
        y: 58
        width: 208
        padding: 4
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Column {
            width: parent.width
            spacing: 2
            MenuItem {
                text: "新建分组…"
                onTriggered: {
                    groupMenu.close()
                    host.askText("新建分组", "分组名称", "", false, function(t) {
                        if (t && t.trim().length) bridge.createContactGroup(t.trim())
                    })
                }
            }
            Item { width: parent.width; height: 2 }
            Text {
                x: 8
                height: 24
                width: parent.width - 16
                verticalAlignment: Text.AlignVCenter
                text: "设置我的分组"
                color: theme.textTertiary
                font.family: theme.fontFamily
                font.pixelSize: Math.max(10, theme.fontCaption - 1)
                font.weight: Font.Medium
            }
            Repeater {
                model: bridge.profileGroups
                delegate: MenuItem {
                    text: modelData.name
                    checked: String(modelData.id) === String(bridge.profileInfo.groupId || "")
                    onTriggered: {
                        groupMenu.close()
                        bridge.assignMyGroup(modelData.id)
                    }
                }
            }
        }
    }

    // contact context menu
    Popup {
        id: cMenu
        width: 184
        padding: 4
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: theme.radiusLarge }
        contentItem: Column {
            width: parent.width
            spacing: 2
            Repeater {
                model: contactsPage.ctxItems
                delegate: MenuItem {
                    text: modelData.label
                    danger: modelData.danger
                    onTriggered: {
                        cMenu.close()
                        var c = contactsPage.ctxContact
                        if (!c) return
                        var a = modelData.action
                        if (a === "profile") host.goPage(3)
                        else if (a === "chat") bridge.openDirectChat(c.userId, c.title)
                        else if (a === "pin") bridge.setConversationFlags(c.convId, !c.pinned, c.muted)
                        else if (a === "mute") bridge.setConversationFlags(c.convId, c.pinned, !c.muted)
                    }
                }
            }
        }
    }
}