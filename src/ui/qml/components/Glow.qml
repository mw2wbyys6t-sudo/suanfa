import QtQuick

// 背景辉光（径向渐变），用于营造科技感氛围
Canvas {
    id: root
    property color glowColor: Theme.colors.glowA
    property real intensity: 1.0
    onGlowColorChanged: requestPaint()
    onIntensityChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onPaint: {
        var ctx = getContext("2d")
        ctx.reset()
        var cx = width / 2, cy = height / 2, r = Math.min(width, height) / 2
        var g = ctx.createRadialGradient(cx, cy, 0, cx, cy, r)
        g.addColorStop(0, Qt.rgba(glowColor.r, glowColor.g, glowColor.b, glowColor.a * intensity))
        g.addColorStop(1, Qt.rgba(glowColor.r, glowColor.g, glowColor.b, 0))
        ctx.fillStyle = g
        ctx.fillRect(0, 0, width, height)
    }
}
