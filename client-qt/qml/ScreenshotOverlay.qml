import QtQuick
import QtQuick.Window
import "components"

Window {
    id: shotRoot
    visible: false
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: theme.overlayBg
    property string shotPath: ""
    property string shotUrl: ""
    property string mosaicUrl: ""
    property bool hasSelection: false
    property real selX: 0
    property real selY: 0
    property real selW: 0
    property real selH: 0
    property string tool: "rect"
    property var marks: []
    property var liveMark: null
    property bool drawing: false
    property bool selecting: false
    readonly property bool activeRegion: (hasSelection || selecting) && selW > 0 && selH > 0
    property real pressX: 0
    property real pressY: 0
    signal captured(string path)
    signal ocrRequested(string path)

    function open(path, gx, gy, gw, gh) {
        shotPath = path
        shotUrl = bridge.fileUrl(path)
        var mp = bridge.prepareScreenshotMosaic(path, gw, gh, 12)
        mosaicUrl = mp && mp.length > 0 ? bridge.fileUrl(mp) : ""
        hasSelection = false
        selecting = false
        selX = 0; selY = 0; selW = 0; selH = 0
        marks = []
        liveMark = null
        tool = "rect"
        shotRoot.x = gx
        shotRoot.y = gy
        shotRoot.width = gw
        shotRoot.height = gh
        show()
        raise()
        requestActivate()
        shotContent.forceActiveFocus()
        if (mosaicUrl.length > 0) canvas.loadImage(mosaicUrl)
        canvas.requestPaint()
    }

    onClosing: function(close) {
        close.accepted = false
        shotRoot.closeShot()
    }

    function closeShot() {
        selecting = false
        drawing = false
        liveMark = null
        visible = false
        bridge.endScreenshot()
    }

    function insideSelection(px, py) {
        return px >= selX && px <= selX + selW && py >= selY && py <= selY + selH
    }

    function renderSelection() {
        if (selW < 4 || selH < 4) return ""
        var allMarks = marks.slice()
        if (liveMark) allMarks.push(liveMark)
        return bridge.renderScreenshot(shotPath, Math.round(selX), Math.round(selY),
                                       Math.round(selW), Math.round(selH),
                                       width, height, allMarks)
    }

    function finishCapture() {
        var out = renderSelection()
        if (!out) return
        closeShot()
        if (out.length > 0) captured(out)
    }

    function finishOcr() {
        var out = renderSelection()
        if (!out) return
        closeShot()
        if (out.length > 0) ocrRequested(out)
    }

    Item {
        id: shotContent
        anchors.fill: parent
        focus: true

        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Escape) {
                shotRoot.closeShot()
                event.accepted = true
            } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && shotRoot.hasSelection) {
                shotRoot.finishCapture()
                event.accepted = true
            }
        }

    Image {
        anchors.fill: parent
        source: shotRoot.shotUrl
        fillMode: Image.Stretch
        cache: false
    }

    // dim outside selection (also live during drag!)
    Rectangle { anchors.fill: parent; visible: !shotRoot.activeRegion; color: theme.scrim }
    Rectangle { x: 0; y: 0; width: parent.width; height: Math.max(0, shotRoot.selY); color: theme.scrim; visible: shotRoot.activeRegion }
    Rectangle { x: 0; y: shotRoot.selY + shotRoot.selH; width: parent.width; height: Math.max(0, parent.height - y); color: theme.scrim; visible: shotRoot.activeRegion }
    Rectangle { x: 0; y: shotRoot.selY; width: Math.max(0, shotRoot.selX); height: Math.max(0, shotRoot.selH); color: theme.scrim; visible: shotRoot.activeRegion }
    Rectangle { x: shotRoot.selX + shotRoot.selW; y: shotRoot.selY; width: Math.max(0, parent.width - x); height: Math.max(0, shotRoot.selH); color: theme.scrim; visible: shotRoot.activeRegion }

    Canvas {
        id: canvas
        anchors.fill: parent
        visible: shotRoot.hasSelection
        onImageLoaded: requestPaint()
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            if (!shotRoot.hasSelection) return
            ctx.save()
            ctx.beginPath()
            ctx.rect(shotRoot.selX, shotRoot.selY, shotRoot.selW, shotRoot.selH)
            ctx.clip()
            ctx.lineWidth = 3
            ctx.strokeStyle = theme.danger
            ctx.fillStyle = theme.danger
            ctx.lineCap = "round"
            ctx.lineJoin = "round"
            var list = shotRoot.marks.slice()
            if (shotRoot.liveMark) list.push(shotRoot.liveMark)
            for (var i = 0; i < list.length; ++i) {
                var m = list[i]
                if (!m) continue
                if (m.tool === "pen") {
                    ctx.beginPath()
                    for (var j = 0; j < m.points.length; ++j) {
                        var p = m.points[j]
                        if (j === 0) ctx.moveTo(p.x, p.y)
                        else ctx.lineTo(p.x, p.y)
                    }
                    ctx.stroke()
                } else if (m.tool === "rect") {
                    var rx = Math.min(m.x1, m.x2), ry = Math.min(m.y1, m.y2)
                    ctx.strokeRect(rx, ry, Math.abs(m.x2 - m.x1), Math.abs(m.y2 - m.y1))
                } else if (m.tool === "arrow") {
                    ctx.beginPath()
                    ctx.moveTo(m.x1, m.y1)
                    ctx.lineTo(m.x2, m.y2)
                    ctx.stroke()
                    var ang = Math.atan2(m.y2 - m.y1, m.x2 - m.x1)
                    var len = 14
                    ctx.beginPath()
                    ctx.moveTo(m.x2, m.y2)
                    ctx.lineTo(m.x2 - Math.cos(ang - 0.5) * len, m.y2 - Math.sin(ang - 0.5) * len)
                    ctx.lineTo(m.x2 - Math.cos(ang + 0.5) * len, m.y2 - Math.sin(ang + 0.5) * len)
                    ctx.closePath()
                    ctx.fill()
                } else if (m.tool === "mosaic") {
                    var mx = Math.min(m.x1, m.x2), my = Math.min(m.y1, m.y2)
                    var mw = Math.abs(m.x2 - m.x1), mh = Math.abs(m.y2 - m.y1)
                    if (mw >= 1 && mh >= 1) {
                        var sx = Math.max(0, Math.min(shotRoot.width - 1, mx))
                        var sy = Math.max(0, Math.min(shotRoot.height - 1, my))
                        var sw = Math.min(mw, shotRoot.width - sx)
                        var sh = Math.min(mh, shotRoot.height - sy)
                        if (sw >= 1 && sh >= 1 && shotRoot.mosaicUrl.length > 0 && canvas.isImageLoaded(shotRoot.mosaicUrl)) {
                            ctx.drawImage(shotRoot.mosaicUrl, sx, sy, sw, sh, sx, sy, sw, sh)
                        }
                        if (shotRoot.drawing && shotRoot.liveMark === m) {
                            ctx.save()
                            ctx.lineWidth = 1
                            ctx.strokeStyle = theme.info
                            ctx.strokeRect(sx + 0.5, sy + 0.5, Math.max(0, sw - 1), Math.max(0, sh - 1))
                            ctx.restore()
                        }
                    }
                }
            }
            ctx.restore()
        }
    }

    Rectangle {
        visible: shotRoot.activeRegion
        x: shotRoot.selX; y: shotRoot.selY
        width: shotRoot.selW; height: shotRoot.selH
        color: "transparent"
        border.width: 2
        border.color: theme.accent
    }

    // Live selection size badge
    Rectangle {
        visible: shotRoot.activeRegion
        x: Math.max(8, Math.min(shotRoot.width - width - 8, shotRoot.selX))
        y: shotRoot.selY >= 32 ? (shotRoot.selY - 28) : (shotRoot.selY + 8)
        width: sizeLabel.implicitWidth + 16
        height: 22
        radius: theme.radiusMedium
        color: theme.overlayBar
        z: 6
        Text {
            id: sizeLabel
            anchors.centerIn: parent
            text: Math.round(shotRoot.selW) + " × " + Math.round(shotRoot.selH)
            color: theme.overlayText
            font.family: theme.fontFamily
            font.pixelSize: Math.max(10, theme.fontCaption - 1)
            font.weight: Font.DemiBold
        }
    }

    MouseArea {
        id: shotMouse
        anchors.fill: parent
        z: 0
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
        cursorShape: Qt.CrossCursor
        onPressed: function(mouse) {
            if (mouse.button === Qt.RightButton) {
                shotRoot.closeShot()
                return
            }
            if (!shotRoot.hasSelection) {
                shotRoot.selecting = true
                shotRoot.pressX = mouse.x
                shotRoot.pressY = mouse.y
                shotRoot.selX = mouse.x
                shotRoot.selY = mouse.y
                shotRoot.selW = 0
                shotRoot.selH = 0
                return
            }
            if (!shotRoot.insideSelection(mouse.x, mouse.y)) return
            shotRoot.drawing = true
            if (shotRoot.tool === "pen") {
                shotRoot.liveMark = { tool: "pen", points: [{ x: mouse.x, y: mouse.y }] }
            } else {
                shotRoot.liveMark = { tool: shotRoot.tool, x1: mouse.x, y1: mouse.y, x2: mouse.x, y2: mouse.y }
            }
            canvas.requestPaint()
        }
        onPositionChanged: function(mouse) {
            if (!(mouse.buttons & Qt.LeftButton)) return
            if (shotRoot.selecting) {
                var x1 = Math.min(shotRoot.pressX, mouse.x)
                var y1 = Math.min(shotRoot.pressY, mouse.y)
                shotRoot.selX = x1
                shotRoot.selY = y1
                shotRoot.selW = Math.abs(mouse.x - shotRoot.pressX)
                shotRoot.selH = Math.abs(mouse.y - shotRoot.pressY)
            } else if (shotRoot.drawing && shotRoot.liveMark) {
                if (shotRoot.tool === "pen") {
                    var pts = shotRoot.liveMark.points
                    pts.push({ x: mouse.x, y: mouse.y })
                } else {
                    shotRoot.liveMark.x2 = mouse.x
                    shotRoot.liveMark.y2 = mouse.y
                }
                canvas.requestPaint()
            }
        }
        onReleased: function(mouse) {
            if (mouse.button === Qt.RightButton) return
            if (shotRoot.selecting) {
                shotRoot.selecting = false
                shotRoot.hasSelection = shotRoot.selW > 4 && shotRoot.selH > 4
                if (!shotRoot.hasSelection) { shotRoot.selW = 0; shotRoot.selH = 0 }
                canvas.requestPaint()
            } else if (shotRoot.drawing) {
                shotRoot.drawing = false
                if (shotRoot.liveMark) {
                    var list = shotRoot.marks.slice()
                    list.push(shotRoot.liveMark)
                    shotRoot.marks = list
                    shotRoot.liveMark = null
                }
                canvas.requestPaint()
            }
        }
    }

    // instructions
    Rectangle {
        visible: !shotRoot.hasSelection && !shotRoot.selecting
        anchors.horizontalCenter: parent.horizontalCenter
        y: 24
        width: hintText.implicitWidth + 28
        height: 36
        radius: theme.radiusMedium
        color: theme.overlayBar
        Text {
            id: hintText
            anchors.centerIn: parent
            text: "拖动选择截图区域 · 右键或 Esc 取消"
            color: theme.overlayText
            font.family: theme.fontFamily
            font.pixelSize: theme.fontSecondary
        }
    }

    // toolbar
    Rectangle {
        id: toolbar
        visible: shotRoot.hasSelection && !shotRoot.selecting
        width: toolRow.width + 16
        height: 44
        radius: theme.radiusXLarge
        color: theme.overlayBar
        border.width: 1
        border.color: theme.overlayBorder
        x: Math.max(8, Math.min(shotRoot.width - width - 8,
                     shotRoot.selX + (shotRoot.selW - width) / 2))
        y: (shotRoot.selY + shotRoot.selH + 12 + 44 <= shotRoot.height - 8)
           ? shotRoot.selY + shotRoot.selH + 12
           : Math.max(8, shotRoot.selY - 56)
        z: 5

        Row {
            id: toolRow
            x: 8
            y: 7
            spacing: 4

            DarkButton { text: "矩形"; active: shotRoot.tool === "rect"; onClicked: shotRoot.tool = "rect" }
            DarkButton { text: "画笔"; active: shotRoot.tool === "pen"; onClicked: shotRoot.tool = "pen" }
            DarkButton { text: "马赛克"; active: shotRoot.tool === "mosaic"; onClicked: shotRoot.tool = "mosaic" }
            DarkButton { text: "箭头"; active: shotRoot.tool === "arrow"; onClicked: shotRoot.tool = "arrow" }
            DarkButton { text: "识别文字"; active: false; onClicked: shotRoot.finishOcr() }
            DarkButton {
                text: "撤销"
                active: false
                onClicked: {
                    if (shotRoot.marks.length > 0) {
                        var list = shotRoot.marks.slice()
                        list.pop()
                        shotRoot.marks = list
                        canvas.requestPaint()
                    }
                }
            }
            DarkButton {
                text: "重选"
                active: false
                onClicked: {
                    shotRoot.hasSelection = false
                    shotRoot.marks = []
                    shotRoot.selW = 0
                    shotRoot.selH = 0
                    canvas.requestPaint()
                }
            }
            DarkButton {
                text: "取消"
                active: false
                onClicked: shotRoot.closeShot()
            }
            DarkButton {
                text: "完成"
                active: true
                onClicked: shotRoot.finishCapture()
            }
        }
    }

    }
}
