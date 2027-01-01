import QtQuick

// Zero-dependency vector line icons drawn on a 24x24 virtual grid via QtQuick
// Canvas. Scales cleanly on HiDPI displays and renders reliably under both
// hardware and software (QT_QUICK_BACKEND=software) backends without QtSvg.
Canvas {
    id: icon

    property string name: ""
    property color color: ThemeColors.mutedForeground
    property real strokeWidth: 1.85

    implicitWidth: 16
    implicitHeight: 16
    width: implicitWidth
    height: implicitHeight
    antialiasing: true

    onNameChanged: requestPaint()
    onColorChanged: requestPaint()
    onStrokeWidthChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onVisibleChanged: if (visible) requestPaint()

    function roundedRectPath(ctx, x, y, w, h, r) {
        var radius = Math.min(r, w / 2, h / 2)
        ctx.beginPath()
        ctx.moveTo(x + radius, y)
        ctx.lineTo(x + w - radius, y)
        ctx.quadraticCurveTo(x + w, y, x + w, y + radius)
        ctx.lineTo(x + w, y + h - radius)
        ctx.quadraticCurveTo(x + w, y + h, x + w - radius, y + h)
        ctx.lineTo(x + radius, y + h)
        ctx.quadraticCurveTo(x, y + h, x, y + h - radius)
        ctx.lineTo(x, y + radius)
        ctx.quadraticCurveTo(x, y, x + radius, y)
        ctx.closePath()
    }

    onPaint: {
        var ctx = getContext("2d")
        ctx.reset()
        ctx.clearRect(0, 0, width, height)
        if (width <= 0 || height <= 0 || name.length === 0) {
            return
        }

        var sx = width / 24.0
        var sy = height / 24.0
        ctx.save()
        ctx.scale(sx, sy)
        ctx.strokeStyle = icon.color
        ctx.fillStyle = icon.color
        ctx.lineWidth = icon.strokeWidth
        ctx.lineCap = "round"
        ctx.lineJoin = "round"

        if (name === "pin" || name === "pin-filled") {
            // Tilted 45° pushpin: clean silhouette, filled body when active.
            ctx.save()
            ctx.translate(12, 12)
            ctx.rotate(Math.PI / 4)
            ctx.translate(-12, -12)

            ctx.beginPath()
            ctx.moveTo(8.5, 4.5)
            ctx.lineTo(15.5, 4.5)
            ctx.lineTo(14.5, 10.5)
            ctx.lineTo(17.0, 13.5)
            ctx.lineTo(7.0, 13.5)
            ctx.lineTo(9.5, 10.5)
            ctx.closePath()
            if (name === "pin-filled") {
                ctx.fill()
            }
            ctx.stroke()

            ctx.beginPath()
            ctx.moveTo(12, 13.5)
            ctx.lineTo(12, 20.5)
            ctx.stroke()
            ctx.restore()
        } else if (name === "history") {
            // Counter-clockwise arc with arrowhead + clock hands.
            ctx.beginPath()
            ctx.arc(12.2, 12, 7.6, -Math.PI * 0.72, Math.PI * 0.88, false)
            ctx.stroke()

            ctx.beginPath()
            ctx.moveTo(4.2, 6.2)
            ctx.lineTo(4.6, 10.1)
            ctx.lineTo(8.5, 9.7)
            ctx.stroke()

            ctx.beginPath()
            ctx.moveTo(12.2, 8.2)
            ctx.lineTo(12.2, 12.2)
            ctx.lineTo(15.2, 14.0)
            ctx.stroke()
        } else if (name === "settings") {
            // Crisp 8-tooth precision gear + center bore.
            ctx.beginPath()
            ctx.arc(12, 12, 3.0, 0, Math.PI * 2)
            ctx.stroke()

            var innerR = 6.2
            var outerR = 8.8
            var teeth = 8
            ctx.beginPath()
            for (var i = 0; i < teeth; ++i) {
                var base = (i * 2 * Math.PI) / teeth
                var a1 = base - 0.16
                var a2 = base + 0.16
                var a3 = base + (Math.PI / teeth) - 0.18
                var a4 = base + (Math.PI / teeth) + 0.18
                var p1x = 12 + Math.cos(a1) * outerR
                var p1y = 12 + Math.sin(a1) * outerR
                var p2x = 12 + Math.cos(a2) * outerR
                var p2y = 12 + Math.sin(a2) * outerR
                var p3x = 12 + Math.cos(a3) * innerR
                var p3y = 12 + Math.sin(a3) * innerR
                var p4x = 12 + Math.cos(a4) * innerR
                var p4y = 12 + Math.sin(a4) * innerR
                if (i === 0) {
                    ctx.moveTo(p1x, p1y)
                } else {
                    ctx.lineTo(p1x, p1y)
                }
                ctx.lineTo(p2x, p2y)
                ctx.lineTo(p3x, p3y)
                ctx.lineTo(p4x, p4y)
            }
            ctx.closePath()
            ctx.stroke()
        } else if (name === "close") {
            ctx.beginPath()
            ctx.moveTo(6.5, 6.5)
            ctx.lineTo(17.5, 17.5)
            ctx.moveTo(17.5, 6.5)
            ctx.lineTo(6.5, 17.5)
            ctx.stroke()
        } else if (name === "back") {
            ctx.beginPath()
            ctx.moveTo(18.5, 12)
            ctx.lineTo(6.0, 12)
            ctx.moveTo(11.5, 6.5)
            ctx.lineTo(6.0, 12)
            ctx.lineTo(11.5, 17.5)
            ctx.stroke()
        } else if (name === "copy") {
            roundedRectPath(ctx, 9, 9, 10.5, 10.5, 2.2)
            ctx.stroke()

            ctx.beginPath()
            ctx.moveTo(6.5, 15.0)
            ctx.lineTo(6.0, 15.0)
            ctx.quadraticCurveTo(4.5, 15.0, 4.5, 13.5)
            ctx.lineTo(4.5, 6.0)
            ctx.quadraticCurveTo(4.5, 4.5, 6.0, 4.5)
            ctx.lineTo(13.5, 4.5)
            ctx.quadraticCurveTo(15.0, 4.5, 15.0, 6.0)
            ctx.lineTo(15.0, 6.5)
            ctx.stroke()
        } else if (name === "check") {
            ctx.beginPath()
            ctx.moveTo(5.0, 12.5)
            ctx.lineTo(9.8, 17.2)
            ctx.lineTo(19.0, 7.2)
            ctx.stroke()
        } else if (name === "send") {
            // Return-key arrow (matches Ctrl+Enter affordance cleanly).
            ctx.beginPath()
            ctx.moveTo(18.5, 6.5)
            ctx.lineTo(18.5, 12.5)
            ctx.quadraticCurveTo(18.5, 14.5, 16.5, 14.5)
            ctx.lineTo(6.0, 14.5)
            ctx.moveTo(10.2, 10.3)
            ctx.lineTo(6.0, 14.5)
            ctx.lineTo(10.2, 18.7)
            ctx.stroke()
        } else if (name === "stop") {
            roundedRectPath(ctx, 7.2, 7.2, 9.6, 9.6, 2.2)
            ctx.fill()
        } else if (name === "chevron-down") {
            ctx.beginPath()
            ctx.moveTo(6.5, 9.2)
            ctx.lineTo(12.0, 14.8)
            ctx.lineTo(17.5, 9.2)
            ctx.stroke()
        } else if (name === "chevron-up") {
            ctx.beginPath()
            ctx.moveTo(6.5, 14.8)
            ctx.lineTo(12.0, 9.2)
            ctx.lineTo(17.5, 14.8)
            ctx.stroke()
        } else if (name === "chevron-right") {
            ctx.beginPath()
            ctx.moveTo(9.2, 6.5)
            ctx.lineTo(14.8, 12.0)
            ctx.lineTo(9.2, 17.5)
            ctx.stroke()
        } else if (name === "refresh") {
            ctx.beginPath()
            ctx.arc(12, 12, 7.2, -Math.PI * 0.78, Math.PI * 0.12, false)
            ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(16.2, 5.2)
            ctx.lineTo(19.2, 8.2)
            ctx.lineTo(15.2, 9.2)
            ctx.stroke()

            ctx.beginPath()
            ctx.arc(12, 12, 7.2, Math.PI * 0.22, Math.PI * 1.12, false)
            ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(7.8, 18.8)
            ctx.lineTo(4.8, 15.8)
            ctx.lineTo(8.8, 14.8)
            ctx.stroke()
        } else if (name === "eye" || name === "eye-off") {
            ctx.beginPath()
            ctx.moveTo(3.2, 12)
            ctx.quadraticCurveTo(12, 4.8, 20.8, 12)
            ctx.quadraticCurveTo(12, 19.2, 3.2, 12)
            ctx.closePath()
            ctx.stroke()

            ctx.beginPath()
            ctx.arc(12, 12, 2.6, 0, Math.PI * 2)
            ctx.stroke()

            if (name === "eye-off") {
                ctx.beginPath()
                ctx.moveTo(4.5, 4.5)
                ctx.lineTo(19.5, 19.5)
                ctx.stroke()
            }
        } else if (name === "screenshot") {
            // Four viewfinder corners + inner frame (clean region-capture glyph).
            ctx.beginPath()
            // Top-left
            ctx.moveTo(4.2, 8.5); ctx.lineTo(4.2, 5.8)
            ctx.quadraticCurveTo(4.2, 4.2, 5.8, 4.2); ctx.lineTo(8.5, 4.2)
            // Top-right
            ctx.moveTo(15.5, 4.2); ctx.lineTo(18.2, 4.2)
            ctx.quadraticCurveTo(19.8, 4.2, 19.8, 5.8); ctx.lineTo(19.8, 8.5)
            // Bottom-right
            ctx.moveTo(19.8, 15.5); ctx.lineTo(19.8, 18.2)
            ctx.quadraticCurveTo(19.8, 19.8, 18.2, 19.8); ctx.lineTo(15.5, 19.8)
            // Bottom-left
            ctx.moveTo(8.5, 19.8); ctx.lineTo(5.8, 19.8)
            ctx.quadraticCurveTo(4.2, 19.8, 4.2, 18.2); ctx.lineTo(4.2, 15.5)
            ctx.stroke()

            roundedRectPath(ctx, 8.0, 8.0, 8.0, 8.0, 1.5)
            ctx.stroke()
        } else if (name === "image") {
            roundedRectPath(ctx, 4.0, 5.0, 16.0, 14.0, 2.5)
            ctx.stroke()
            ctx.beginPath()
            ctx.arc(9.0, 9.5, 1.3, 0, Math.PI * 2)
            ctx.fill()
            ctx.beginPath()
            ctx.moveTo(5.0, 16.8)
            ctx.lineTo(10.0, 12.2)
            ctx.lineTo(13.5, 15.2)
            ctx.lineTo(16.0, 13.0)
            ctx.lineTo(19.0, 16.2)
            ctx.stroke()
        } else if (name === "alert") {
            ctx.beginPath()
            ctx.arc(12, 12, 8.2, 0, Math.PI * 2)
            ctx.stroke()
            ctx.beginPath()
            ctx.moveTo(12, 8.2)
            ctx.lineTo(12, 12.8)
            ctx.stroke()
            ctx.beginPath()
            ctx.arc(12, 15.8, 0.9, 0, Math.PI * 2)
            ctx.fill()
        } else if (name === "download") {
            ctx.beginPath()
            ctx.moveTo(12, 4.5)
            ctx.lineTo(12, 14.5)
            ctx.moveTo(8.0, 10.8)
            ctx.lineTo(12, 14.8)
            ctx.lineTo(16.0, 10.8)
            ctx.stroke()

            ctx.beginPath()
            ctx.moveTo(5.2, 17.0)
            ctx.lineTo(5.2, 18.2)
            ctx.quadraticCurveTo(5.2, 19.5, 6.5, 19.5)
            ctx.lineTo(17.5, 19.5)
            ctx.quadraticCurveTo(18.8, 19.5, 18.8, 18.2)
            ctx.lineTo(18.8, 17.0)
            ctx.stroke()
        } else if (name === "swap") {
            // Two opposing vertical arrows (swap / reverse translate).
            ctx.beginPath()
            ctx.moveTo(8.0, 5.5)
            ctx.lineTo(8.0, 18.5)
            ctx.moveTo(4.8, 8.8)
            ctx.lineTo(8.0, 5.5)
            ctx.lineTo(11.2, 8.8)

            ctx.moveTo(16.0, 18.5)
            ctx.lineTo(16.0, 5.5)
            ctx.moveTo(12.8, 15.2)
            ctx.lineTo(16.0, 18.5)
            ctx.lineTo(19.2, 15.2)
            ctx.stroke()
        } else if (name === "trash") {
            ctx.beginPath()
            ctx.moveTo(4.8, 7.0)
            ctx.lineTo(19.2, 7.0)
            ctx.moveTo(9.2, 7.0)
            ctx.lineTo(9.6, 4.8)
            ctx.lineTo(14.4, 4.8)
            ctx.lineTo(14.8, 7.0)
            ctx.stroke()

            ctx.beginPath()
            ctx.moveTo(6.8, 7.0)
            ctx.lineTo(7.6, 18.4)
            ctx.quadraticCurveTo(7.7, 19.6, 8.9, 19.6)
            ctx.lineTo(15.1, 19.6)
            ctx.quadraticCurveTo(16.3, 19.6, 16.4, 18.4)
            ctx.lineTo(17.2, 7.0)
            ctx.stroke()

            ctx.beginPath()
            ctx.moveTo(10.3, 10.6)
            ctx.lineTo(10.5, 16.2)
            ctx.moveTo(13.7, 10.6)
            ctx.lineTo(13.5, 16.2)
            ctx.stroke()
        } else if (name === "text") {
            // Document text lines (OCR extract text).
            ctx.beginPath()
            ctx.moveTo(5.0, 6.5)
            ctx.lineTo(19.0, 6.5)
            ctx.moveTo(5.0, 12.0)
            ctx.lineTo(16.5, 12.0)
            ctx.moveTo(5.0, 17.5)
            ctx.lineTo(13.0, 17.5)
            ctx.stroke()
        }

        ctx.restore()
    }
}
