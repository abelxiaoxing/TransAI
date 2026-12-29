import QtQuick

// Only expose the desktop if the native compositor accepted a backdrop.
// The two static gradients also give unsupported platforms an opaque base.
Rectangle {
    id: canvas
    property real cornerRadius: 0
    property bool nativeGlass: false
    anchors.fill: parent
    radius: cornerRadius
    gradient: Gradient {
        GradientStop { position: 0; color: Qt.alpha(ThemeColors.gradientTop, canvas.nativeGlass ? 0.68 : 1) }
        GradientStop { position: 0.6; color: Qt.alpha(ThemeColors.background, canvas.nativeGlass ? 0.78 : 1) }
        GradientStop { position: 1; color: Qt.alpha(ThemeColors.gradientBottom, canvas.nativeGlass ? 0.75 : 1) }
    }
    // A soft pool of refracted light behind the toolbar. Its texture depends
    // only on width, never on streamed text or animated window height.
    Canvas {
        id: reflection
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 174
        onWidthChanged: requestPaint()
        onPaint: {
            if (width <= 0) return
            const ctx = getContext("2d")
            ctx.reset()
            const r = canvas.cornerRadius
            ctx.beginPath()
            ctx.moveTo(0, height)
            ctx.lineTo(0, r)
            ctx.quadraticCurveTo(0, 0, r, 0)
            ctx.lineTo(width - r, 0)
            ctx.quadraticCurveTo(width, 0, width, r)
            ctx.lineTo(width, height)
            ctx.clip()
            ctx.scale(width / 440, 0.78)
            function light(x, y, radius, tint) {
                const wash = ctx.createRadialGradient(x, y, 0, x, y, radius)
                wash.addColorStop(0, tint)
                wash.addColorStop(1, Qt.alpha(tint, 0))
                ctx.fillStyle = wash
                ctx.fillRect(0, 0, 440, 224)
            }
            light(65, -44, 196, ThemeColors.iceLight)
            light(370, -72, 218, ThemeColors.violetLight)
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: canvas.cornerRadius
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: ThemeColors.iceTint }
            GradientStop { position: 0.52; color: "transparent" }
            GradientStop { position: 1; color: ThemeColors.violetTint }
        }
    }
}
