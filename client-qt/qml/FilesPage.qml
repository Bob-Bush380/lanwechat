import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import "components"

Item {
    id: filesPage
    anchors.fill: parent
    property var host: null
    property string filterKind: "all"
    property string query: ""
    property string saveAid: ""

    Rectangle { anchors.fill: parent; color: theme.canvas }

    Column {
        id: headRow
        x: 28
        y: 20
        width: parent.width - 56
        spacing: 4

        Row {
            width: parent.width

            Column {
                width: parent.width - countText.width - 12
                spacing: 3
                Text {
                    text: "聊天文件"
                    color: theme.textPrimary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontPageTitle
                    font.weight: Font.Medium
                }
                Text {
                    text: "查找并管理本机收发的图片与文件"
                    color: theme.textTertiary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                }
            }
            Text {
                id: countText
                anchors.verticalCenter: parent.verticalCenter
                text: filesList.count + " 项"
                color: theme.textTertiary
                font.family: theme.fontFamily
                font.pixelSize: theme.fontCaption
            }
        }
    }

    Row {
        id: toolbarRow
        anchors.top: headRow.bottom
        anchors.topMargin: 14
        x: 28
        width: parent.width - 56
        height: theme.searchHeight
        spacing: 6

        SearchField {
            id: fileSearch
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(180, Math.min(320, parent.width - 300))
            placeholder: "搜索"
            onTextEdited: {
                filesPage.query = text
                bridge.setFilesFilter(filesPage.filterKind, filesPage.query)
            }
        }

        Item { width: 4; height: 1 }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            height: 34
            width: filterRow.implicitWidth + 6
            radius: theme.radiusLarge
            color: theme.subtleBg
            border.width: 1
            border.color: theme.border

            Row {
                id: filterRow
                x: 3
                y: 3
                spacing: 2

                Repeater {
                    model: [{ id: "all", label: "全部" }, { id: "files", label: "文件" }, { id: "images", label: "图片" }]
                    delegate: Rectangle {
                        width: tabText.implicitWidth + 24
                        height: 28
                        radius: theme.radiusMedium
                        color: filesPage.filterKind === modelData.id
                               ? theme.accent
                               : (tabMouse.containsMouse ? theme.surfaceHover : "transparent")
                        Text {
                            id: tabText
                            anchors.centerIn: parent
                            text: modelData.label
                            color: filesPage.filterKind === modelData.id ? theme.accentText : theme.textSecondary
                            font.family: theme.fontFamily
                            font.pixelSize: theme.fontSecondary
                            font.weight: Font.Medium
                        }
                        MouseArea {
                            id: tabMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                filesPage.filterKind = modelData.id
                                bridge.setFilesFilter(filesPage.filterKind, filesPage.query)
                            }
                        }
                    }
                }
            }
        }

        Item { width: 1; height: 1 }

        AppButton {
            anchors.verticalCenter: parent.verticalCenter
            height: 30
            padH: 12
            fontSize: theme.fontSecondary
            kind: "ghost"
            text: "刷新"
            onClicked: bridge.reloadFiles()
        }
    }

    ListView {
        id: filesList
        anchors.top: toolbarRow.bottom
        anchors.topMargin: 12
        anchors.left: parent.left
        anchors.leftMargin: 28
        anchors.right: parent.right
        anchors.rightMargin: 28
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 20
        clip: true
        model: bridge.filesModel
        spacing: 6
        boundsBehavior: Flickable.StopAtBounds
        WheelFix {}

        delegate: Rectangle {
            id: fileRow
            width: filesList.width
            height: 74
            radius: theme.radiusXLarge
            color: rowMouse.containsMouse ? theme.surfaceHover : theme.surface
            border.width: 1
            border.color: rowMouse.containsMouse ? theme.controlBorder : theme.border

            Rectangle {
                id: thumbBox
                x: 12
                anchors.verticalCenter: parent.verticalCenter
                width: 50; height: 50
                radius: theme.radiusLarge
                color: theme.subtleBg
                clip: true

                Image {
                    visible: model.isImage && model.imageUrl.length > 0
                    anchors.fill: parent
                    source: model.imageUrl
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: true
                }
                Text {
                    visible: !(model.isImage && model.imageUrl.length > 0)
                    anchors.centerIn: parent
                    text: model.fileExt
                    color: theme.textSecondary
                    font.family: theme.fontFamily
                    font.pixelSize: model.fileExt.length >= 4 ? Math.max(10, theme.fontCaption - 2) : theme.fontCaption
                    font.weight: Font.Medium
                }
            }

            Column {
                anchors.left: thumbBox.right
                anchors.leftMargin: 12
                anchors.right: actions.left
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4

                Text {
                    width: parent.width
                    text: model.fileName
                    color: theme.textPrimary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontBody
                    font.weight: Font.Medium
                    elide: Text.ElideMiddle
                }
                Text {
                    width: parent.width
                    text: model.sizeText + " · " + model.stateText
                    color: (model.failed || model.unavailable) ? theme.danger : theme.textTertiary
                    font.family: theme.fontFamily
                    font.pixelSize: theme.fontCaption
                    elide: Text.ElideRight
                }
                Rectangle {
                    visible: model.showProgress
                    width: Math.min(280, parent.width)
                    height: theme.progressHeight
                    radius: height / 2
                    color: theme.border
                    Rectangle {
                        width: parent.width * Math.max(0, Math.min(1, model.progress))
                        height: parent.height
                        radius: height / 2
                        color: model.failed ? theme.danger : theme.accent
                    }
                }
            }

            Row {
                id: actions
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                opacity: rowMouse.containsMouse ? 1 : 0.85

                AppButton {
                    visible: model.actionKind !== "none"
                    height: 28; padH: 10; fontSize: theme.fontCaption; kind: "ghost"; text: model.actionText
                    onClicked: bridge.attachmentAction(model.attachmentId, model.actionKind)
                }
                AppButton {
                    height: 28; padH: 10; fontSize: theme.fontCaption; kind: "ghost"; text: "打开"
                    onClicked: bridge.openAttachmentById(model.attachmentId)
                }
                AppButton {
                    height: 28; padH: 10; fontSize: theme.fontCaption; kind: "ghost"; text: "另存为"
                    onClicked: {
                        filesPage.saveAid = model.attachmentId
                        saveDialog.currentFile = bridge.defaultSaveUrl(model.fileName)
                        saveDialog.open()
                    }
                }
            }

            MouseArea {
                id: rowMouse
                anchors.fill: parent
                z: -1
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton
                onDoubleClicked: bridge.openAttachmentById(model.attachmentId)
            }
        }
    }

    EmptyState {
        visible: filesList.count === 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: 56
        width: 360
        icon: "folder"
        title: "暂无匹配的文件"
        description: "调整筛选条件，或换个关键词搜索"
    }

    FileDialog {
        id: saveDialog
        title: "保存文件"
        fileMode: FileDialog.SaveFile
        onAccepted: {
            if (filesPage.saveAid.length > 0) bridge.saveAttachmentToUrl(filesPage.saveAid, selectedFile)
        }
    }
}