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

    Rectangle { anchors.fill: parent; color: theme.windowBg }

    Column {
        x: 40
        y: 28
        width: parent.width - 80
        height: parent.height - 56
        spacing: 12

        Text {
            text: "聊天文件"
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: 34
            font.weight: Font.DemiBold
            font.letterSpacing: -0.4
        }
        Text {
            text: "查找并管理本机收发的图片与文件"
            color: theme.muted
            font.family: theme.fontFamily
            font.pixelSize: 12
        }

        Row {
            width: parent.width
            spacing: 8

            Rectangle {
                width: Math.max(160, Math.min(340, parent.width - 430))
                height: 34
                radius: 17
                color: theme.searchBg
                border.width: 1
                border.color: fileSearch.activeFocus ? theme.accent : theme.controlBorder

                Icon { x: 11; anchors.verticalCenter: parent.verticalCenter; name: "search"; color: theme.muted; size: 14 }
                TextInput {
                    id: fileSearch
                    anchors.left: parent.left; anchors.leftMargin: 32
                    anchors.right: parent.right; anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    color: theme.text
                    font.family: theme.fontFamily
                    font.pixelSize: 13
                    selectionColor: theme.accent
                    selectedTextColor: "#FFFFFF"
                    clip: true
                    onTextChanged: {
                        filesPage.query = text
                        bridge.setFilesFilter(filesPage.filterKind, filesPage.query)
                    }
                }
                Text {
                    visible: fileSearch.text.length === 0 && fileSearch.preeditText.length === 0
                    anchors.left: parent.left; anchors.leftMargin: 32
                    anchors.verticalCenter: parent.verticalCenter
                    text: "搜索文件名"
                    color: theme.muted
                    font.family: theme.fontFamily
                    font.pixelSize: 13
                }
            }

            Repeater {
                model: [{ id: "all", label: "全部" }, { id: "files", label: "文件" }, { id: "images", label: "图片" }]
                delegate: Rectangle {
                    width: tabText.implicitWidth + 28
                    height: 34
                    radius: 12
                    color: filesPage.filterKind === modelData.id ? theme.cardBg : theme.searchBg
                    border.width: 1
                    border.color: filesPage.filterKind === modelData.id ? theme.accent : "transparent"
                    Text {
                        id: tabText
                        anchors.centerIn: parent
                        text: modelData.label
                        color: filesPage.filterKind === modelData.id ? theme.accent : theme.muted
                        font.family: theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            filesPage.filterKind = modelData.id
                            bridge.setFilesFilter(filesPage.filterKind, filesPage.query)
                        }
                    }
                }
            }

            AppButton {
                height: 34
                padH: 14
                fontSize: 13
                kind: "ghost"
                text: "刷新"
                onClicked: bridge.reloadFiles()
            }

            Item { width: 1; height: 1 }
            Text {
                height: 34
                verticalAlignment: Text.AlignVCenter
                text: filesList.count + " 项"
                color: theme.muted
                font.family: theme.fontFamily
                font.pixelSize: 12
            }
        }

        ListView {
            id: filesList
            width: parent.width
            height: parent.height - 150
            clip: true
            model: bridge.filesModel
            spacing: 8
            boundsBehavior: Flickable.StopAtBounds
            WheelFix {}

            delegate: Rectangle {
                width: filesList.width
                height: 84
                radius: 14
                color: theme.cardBg
                border.width: 1
                border.color: theme.border

                Rectangle {
                    id: thumbBox
                    x: 14
                    anchors.verticalCenter: parent.verticalCenter
                    width: 56; height: 56
                    radius: 10
                    color: theme.accentSoft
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
                        color: theme.accent
                        font.family: theme.fontFamily
                        font.pixelSize: model.fileExt.length >= 4 ? 11 : 13
                        font.weight: Font.DemiBold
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
                        color: theme.text
                        font.family: theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        elide: Text.ElideMiddle
                    }
                    Text {
                        width: parent.width
                        text: model.sizeText + " · " + model.stateText
                        color: (model.failed || model.unavailable) ? theme.danger : theme.muted
                        font.family: theme.fontFamily
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    Rectangle {
                        visible: model.showProgress
                        width: Math.min(320, parent.width)
                        height: 4
                        radius: 2
                        color: theme.border
                        Rectangle {
                            width: parent.width * Math.max(0, Math.min(1, model.progress))
                            height: parent.height
                            radius: 2
                            color: model.failed ? theme.danger : theme.accent
                        }
                    }
                }

                Row {
                    id: actions
                    anchors.right: parent.right
                    anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    AppButton {
                        visible: model.actionKind !== "none"
                        height: 32; padH: 12; fontSize: 12; kind: "ghost"; text: model.actionText
                        onClicked: bridge.attachmentAction(model.attachmentId, model.actionKind)
                    }
                    AppButton {
                        height: 32; padH: 14; fontSize: 12; kind: "ghost"; text: "打开"
                        onClicked: bridge.openAttachmentById(model.attachmentId)
                    }
                    AppButton {
                        height: 32; padH: 14; fontSize: 12; kind: "ghost"; text: "另存为"
                        onClicked: {
                            filesPage.saveAid = model.attachmentId
                            saveDialog.currentFile = bridge.defaultSaveUrl(model.fileName)
                            saveDialog.open()
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    z: -1
                    acceptedButtons: Qt.LeftButton
                    onDoubleClicked: bridge.openAttachmentById(model.attachmentId)
                }
            }
        }

        Item { width: 1; height: 1 }
    }

    Text {
        visible: filesList.count === 0
        anchors.centerIn: parent
        text: "暂无匹配的文件"
        color: theme.muted
        font.family: theme.fontFamily
        font.pixelSize: 14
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
