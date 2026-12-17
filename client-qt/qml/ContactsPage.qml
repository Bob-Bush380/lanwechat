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

        // left panel
        Rectangle {
            width: 280
            height: parent.height
            color: theme.panelBg

            Rectangle {
                anchors.right: parent.right
                width: 1
                height: parent.height
                color: theme.divider
                z: 2
            }

            Column {
                x: 16
                y: 24
                width: parent.width - 30
                spacing: 10

                Text {
                    text: "通讯录"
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
                        width: parent.width - 84
                        height: 34
                        radius: 17
                        color: theme.searchBg
                        border.width: 1
                        border.color: contactSearch.activeFocus ? theme.accent : theme.controlBorder

                        Icon {
                            x: 11
                            anchors.verticalCenter: parent.verticalCenter
                            name: "search"
                            color: theme.muted
                            size: 14
                        }
                        TextInput {
                            id: contactSearch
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
                            onTextChanged: bridge.setContactSearch(text)
                        }
                        Text {
                            visible: contactSearch.text.length === 0 && contactSearch.preeditText.length === 0
                            anchors.left: parent.left
                            anchors.leftMargin: 32
                            anchors.verticalCenter: parent.verticalCenter
                            text: "搜索联系人"
                            color: theme.muted
                            font.family: theme.fontFamily
                            font.pixelSize: 13
                        }
                    }

                    IconButton {
                        icon: "plus"
                        iconColor: theme.text
                        iconSize: 15
                        size: 34
                        bordered: true
                        onClicked: host.openAddContact()
                    }
                    IconButton {
                        id: groupBtn
                        icon: "folder"
                        iconColor: theme.text
                        iconSize: 15
                        size: 34
                        bordered: true
                        onClicked: groupMenu.open()
                    }
                }
            }

            ListView {
                id: contactList
                anchors.top: parent.top
                anchors.topMargin: 112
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
                    height: isHeader ? 30 : 64

                    Text {
                        visible: isHeader
                        x: 18
                        anchors.verticalCenter: parent.verticalCenter
                        text: isHeader ? model.title : ""
                        color: theme.muted
                        font.family: theme.fontFamily
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }

                    Rectangle {
                        visible: !isHeader
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        anchors.topMargin: 2
                        anchors.bottomMargin: 2
                        radius: 11
                        color: !isHeader && bridge.selectedContact.userId === model.userId
                               ? theme.accentSoft : (cMouse.containsMouse ? theme.hoverBg : "transparent")

                        Image {
                            id: cAvatar
                            x: 10
                            anchors.verticalCenter: parent.verticalCenter
                            width: 40; height: 40
                            sourceSize.width: 40; sourceSize.height: 40
                            source: !isHeader ? (bridge.avatarUrl(model.avatarKey, false) + "?v=" + bridge.avatarRevision) : ""
                        }
                        Column {
                            anchors.left: cAvatar.right
                            anchors.leftMargin: 12
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2
                            Text {
                                width: parent.width
                                text: model.title || ""
                                color: theme.text
                                font.family: theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Text {
                                width: parent.width
                                text: model.subtitle || ""
                                color: theme.subText
                                font.family: theme.fontFamily
                                font.pixelSize: 12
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

        // detail
        Rectangle {
            width: contactsPage.width - 280
            height: contactsPage.height
            color: theme.windowBg

            Column {
                anchors.centerIn: parent
                width: Math.min(520, parent.width - 80)
                spacing: 10
                visible: !bridge.selectedContact.userId

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 84; height: 84; radius: 24
                    color: theme.accentSoft
                    Icon { anchors.centerIn: parent; name: "contacts"; color: theme.accent; size: 40 }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "选择一个联系人"
                    color: theme.text
                    font.family: theme.fontFamily
                    font.pixelSize: 28
                    font.weight: Font.DemiBold
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "查看资料、分组并发起聊天"
                    color: theme.muted
                    font.family: theme.fontFamily
                    font.pixelSize: 14
                }
            }

            Column {
                anchors.centerIn: parent
                width: Math.min(520, parent.width - 80)
                spacing: 10
                visible: !!bridge.selectedContact.userId

                Image {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 104; height: 104
                    sourceSize.width: 104; sourceSize.height: 104
                    source: bridge.avatarUrl(bridge.selectedContact.avatarKey || "", false) + "?v=" + bridge.avatarRevision
                }
                Item { width: 1; height: 4 }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: bridge.selectedContact.title || ""
                    color: theme.text
                    font.family: theme.fontFamily
                    font.pixelSize: 34
                    font.weight: Font.DemiBold
                    font.letterSpacing: -0.4
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: bridge.selectedContact.subtitle || ""
                    color: theme.subText
                    font.family: theme.fontFamily
                    font.pixelSize: 14
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 6
                    Rectangle {
                        width: 8; height: 8; radius: 4
                        anchors.verticalCenter: parent.verticalCenter
                        color: bridge.selectedContact.online ? theme.accent : theme.muted
                    }
                    Text {
                        text: bridge.selectedContact.isSelf ? "当前账号" : (bridge.selectedContact.online ? "在线" : "离线")
                        color: bridge.selectedContact.online ? theme.accent : theme.muted
                        font.family: theme.fontFamily
                        font.pixelSize: 13
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: (bridge.selectedContact.groupName && bridge.selectedContact.groupName.length)
                          ? ("分组：" + bridge.selectedContact.groupName) : "未分组"
                    color: theme.subText
                    font.family: theme.fontFamily
                    font.pixelSize: 13
                }
                Item { width: 1; height: 10 }
                AppButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    height: 44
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
        x: 268
        y: 62
        width: 210
        padding: 6
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: 12 }
        contentItem: Column {
            spacing: 2
            Rectangle {
                width: 198; height: 34; radius: 8
                color: gm0.containsMouse ? theme.accent : "transparent"
                Text { anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; text: "新建分组…"; color: gm0.containsMouse ? "#FFFFFF" : theme.text; font.family: theme.fontFamily; font.pixelSize: 14 }
                MouseArea { id: gm0; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { groupMenu.close(); host.askText("新建分组", "分组名称", "", false, function(t) { if (t && t.trim().length) bridge.createContactGroup(t.trim()) }) } }
            }
            Rectangle { width: parent.width; height: 1; color: theme.divider }
            Text { x: 10; height: 22; text: "设置我的分组"; color: theme.muted; font.family: theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold; verticalAlignment: Text.AlignVCenter }
            Repeater {
                model: bridge.profileGroups
                delegate: Rectangle {
                    width: 198; height: 34; radius: 8
                    color: gmi.containsMouse ? theme.hoverBg : "transparent"
                    readonly property bool active: String(modelData.id) === String(bridge.profileInfo.groupId || "")
                    Text {
                        anchors.left: parent.left; anchors.leftMargin: 12
                        anchors.right: checkIcon.left; anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.name
                        color: parent.active ? theme.accent : theme.text
                        font.family: theme.fontFamily
                        font.pixelSize: 14
                        elide: Text.ElideRight
                    }
                    Icon {
                        id: checkIcon
                        visible: parent.active
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        name: "check"; color: theme.accent; size: 14
                    }
                    MouseArea {
                        id: gmi
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            groupMenu.close()
                            bridge.assignMyGroup(modelData.id)
                        }
                    }
                }
            }
        }
    }

    // contact context menu
    Popup {
        id: cMenu
        width: 176
        padding: 6
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        background: DialogSurface { radius: 12 }
        contentItem: Column {
            spacing: 2
            Repeater {
                model: contactsPage.ctxItems
                delegate: Rectangle {
                    width: 164; height: 34; radius: 8
                    color: cm2.containsMouse ? theme.accent : "transparent"
                    Text { anchors.left: parent.left; anchors.leftMargin: 12; anchors.verticalCenter: parent.verticalCenter; text: modelData.label; color: cm2.containsMouse ? "#FFFFFF" : theme.text; font.family: theme.fontFamily; font.pixelSize: 14 }
                    MouseArea {
                        id: cm2
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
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
}
