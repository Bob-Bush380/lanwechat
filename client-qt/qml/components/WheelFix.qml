import QtQuick

WheelHandler {
    id: root
    // Optional explicit target. When omitted, the handler walks up the parent
    // chain to find the enclosing Flickable/ListView (declarative `parent` can
    // point at the Flickable's contentItem instead of the Flickable itself).
    property Flickable targetFlick: null
    property real stepPx: 96
    acceptedDevices: PointerDevice.AllDevices
    orientation: Qt.Vertical

    function resolveFlick() {
        if (targetFlick) return targetFlick
        var p = parent
        while (p) {
            if (p.contentY !== undefined && p.contentX !== undefined &&
                p.originY !== undefined && p.flickableDirection !== undefined)
                return p
            p = p.parent
        }
        return null
    }

    onWheel: function(event) {
        var f = resolveFlick()
        if (!f) {
            event.accepted = false
            return
        }
        var minY = f.originY
        var maxY = Math.max(minY, minY + f.contentHeight - f.height)
        if (maxY <= minY + 0.5) {
            event.accepted = false
            return
        }
        var dy = 0
        if (event.pixelDelta && event.pixelDelta.y !== 0) {
            dy = -event.pixelDelta.y
        } else if (event.angleDelta && event.angleDelta.y !== 0) {
            dy = -(event.angleDelta.y / 120.0) * stepPx
        }
        if (dy === 0) {
            event.accepted = false
            return
        }
        if (f.cancelFlick) f.cancelFlick()
        var nextY = Math.max(minY, Math.min(maxY, f.contentY + dy))
        f.contentY = nextY
        event.accepted = true
    }
}
