import QtQuick

// A small eight-ray spark in Claude's orange, for the top bar's Claude button
// and the Claude window's header.
Canvas {
    id: mark

    property real size: 14
    property color color: "#d97757"

    width: size
    height: size
    onColorChanged: requestPaint()
    onSizeChanged: requestPaint()

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const c = width / 2
        ctx.translate(c, c)
        ctx.fillStyle = mark.color
        // Rays of two lengths, alternating, each a thin tapered blade.
        for (let i = 0; i < 8; ++i) {
            const len = (i % 2 ? 0.78 : 1.0) * c
            const w = c * 0.2
            ctx.beginPath()
            ctx.moveTo(-w / 2, 0)
            ctx.lineTo(0, -len)
            ctx.lineTo(w / 2, 0)
            ctx.closePath()
            ctx.fill()
            ctx.rotate(Math.PI / 4)
        }
        ctx.beginPath()
        ctx.arc(0, 0, c * 0.2, 0, 2 * Math.PI)
        ctx.fill()
    }
}
