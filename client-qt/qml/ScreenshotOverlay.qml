import QtQuick
import QtQuick.Window
import "components"

Window {
    id: shotRoot
    visible: false
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "black"
    property string shotPath: ""
    property string shotUrl: ""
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
    property real pressX: 0
    property real pressY: 0
    signal captured(string path)

    function open(path, gx, gy, gw, gh) {
        shotPath = path
        shotUrl = bridge.fileUrl(path)
        hasSelection = false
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
        canvas.requestPaint()
    }

    function closeShot() {
        visible = false
        bridge.endScreenshot()
    }

    function insideSelection(px, py) {
        return px >= selX && px <= selX + selW && py >= selY && py <= selY + selH
    }

    function finishCapture() {
        if (selW < 4 || selH < 4) return
        var allMarks = marks.slice()
        if (liveMark) allMarks.push(liveMark)
        var out = bridge.renderScreenshot(shotPath, Math.round(selX), Math.round(selY),
                                          Math.round(selW), Math.round(selH),
                                          width, height, allMarks)
        visible = false
        bridge.endScreenshot()
        if (out && out.length > 0) captured(out)
    }

    Image {
        anchors.fill: parent
        source: shotRoot.shotUrl
        fillMode: Image.Stretch
        cache: false
    }

    // dim outside selection
    Rectangle { anchors.fill: parent; visible: !shotRoot.hasSelection; color: "#66000000" }
    Rectangle { x: 0; y: 0; width: parent.width; height: shotRoot.hasSelection ? shotRoot.selY : 0; color: "#66000000"; visible: shotRoot.hasSelection }
    Rectangle { x: 0; y: shotRoot.selY + shotRoot.selH; width: parent.width; height: parent.height - y; color: "#66000000"; visible: shotRoot.hasSelection }
    Rectangle { x: 0; y: shotRoot.selY; width: shotRoot.selX; height: shotRoot.selH; color: "#66000000"; visible: shotRoot.hasSelection }
    Rectangle { x: shotRoot.selX + shotRoot.selW; y: shotRoot.selY; width: parent.width - x; height: shotRoot.selH; color: "#66000000"; visible: shotRoot.hasSelection }

    Canvas {
        id: canvas
        anchors.fill: parent
        visible: shotRoot.hasSelection
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            if (!shotRoot.hasSelection) return
            ctx.save()
            ctx.beginPath()
            ctx.rect(shotRoot.selX, shotRoot.selY, shotRoot.selW, shotRoot.selH)
            ctx.clip()
            ctx.lineWidth = 3
            ctx.strokeStyle = "#FF453A"
            ctx.fillStyle = "#FF453A"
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
                    ctx.fillStyle = "rgba(29,29,31,0.72)"
                    var bs = 10
                    for (var by = my; by < my + mh; by += bs) {
                        for (var bx = mx; bx < mx + mw; bx += bs) {
                            ctx.fillRect(bx, by, Math.min(bs, mx + mw - bx), Math.min(bs, my + mh - by))
                        }
                    }
                    ctx.fillStyle = "#FF453A"
                }
            }
            ctx.restore()
        }
    }

    Rectangle {
        visible: shotRoot.hasSelection
        x: shotRoot.selX; y: shotRoot.selY
        width: shotRoot.selW; height: shotRoot.selH
        color: "transparent"
        border.width: 2
        border.color: "#0A84FF"
    }

    MouseArea {
        id: shotMouse
        anchors.fill: parent
        z: 0
        hoverEnabled: true
        cursorShape: shotRoot.hasSelection && shotRoot.insideSelection(mouseX, mouseY)
                     ? Qt.CrossCursor : Qt.CrossCursor
        onPressed: function(mouse) {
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
        visible: !shotRoot.hasSelection
        anchors.horizontalCenter: parent.horizontalCenter
        y: 24
        width: hintText.implicitWidth + 28
        height: 36
        radius: 18
        color: "#CC1D1D1F"
        Text {
            id: hintText
            anchors.centerIn: parent
            text: "拖动选择截图区域 · Esc 取消"
            color: "#FFFFFF"
            font.family: theme.fontFamily
            font.pixelSize: 13
        }
    }

    // toolbar
    Rectangle {
        id: toolbar
        visible: shotRoot.hasSelection
        width: toolRow.width + 16
        height: 44
        radius: 14
        color: "#E61D1D1F"
        border.width: 1
        border.color: "#33FFFFFF"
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

    Keys.onPressed: function(event) {
        if (event.key === Qt.Key_Escape) {
            shotRoot.closeShot()
            event.accepted = true
        } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && shotRoot.hasSelection) {
            shotRoot.finishCapture()
            event.accepted = true
        }
    }
}
