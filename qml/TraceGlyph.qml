import QtQuick

Canvas {
    id: glyph
    property string symbol: ""
    property color ink: "white"

    implicitWidth: 16
    implicitHeight: 16
    onSymbolChanged: requestPaint()
    onInkChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onPaint: {
        const ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)
        ctx.save()
        ctx.scale(width / 24, height / 24)
        ctx.strokeStyle = ink
        ctx.lineWidth = 1.65
        ctx.lineCap = "round"
        ctx.lineJoin = "round"
        ctx.beginPath()
        function line(points) {
            ctx.moveTo(points[0], points[1])
            for (let i = 2; i < points.length; i += 2)
                ctx.lineTo(points[i], points[i + 1])
        }
        switch (symbol) {
        case "trace":
            line([2, 13, 7, 13, 10, 6, 14, 18, 17, 10, 22, 10])
            break
        case "close":
            line([7, 7, 17, 17]); line([17, 7, 7, 17])
            break
        case "add":
            line([5, 12, 19, 12]); line([12, 5, 12, 19])
            break
        case "search":
            ctx.arc(10.5, 10.5, 5.8, 0, 2 * Math.PI)
            line([14.7, 14.7, 19.5, 19.5])
            break
        case "left":
            line([14, 7, 9, 12, 14, 17])
            break
        case "right":
            line([9, 7, 14, 12, 9, 17])
            break
        case "down":
            line([7, 10, 12, 15, 17, 10])
            break
        case "send":
            line([3, 11, 21, 4, 16, 21, 11, 14, 3, 11])
            line([11, 14, 21, 4])
            break
        case "stop":
            ctx.rect(7, 7, 10, 10)
            break
        case "folder":
            line([3, 8, 3, 19, 21, 19, 21, 7, 12, 7, 10, 5, 3, 5, 3, 8])
            break
        case "terminal":
            line([5, 8, 9, 12, 5, 16]); line([12, 16, 19, 16])
            break
        case "save":
            line([6, 3, 16, 3, 21, 8, 21, 21, 3, 21, 3, 3, 6, 3])
            line([8, 3, 8, 9, 16, 9, 16, 3]); line([8, 21, 8, 14, 16, 14, 16, 21])
            break
        case "download":
            line([12, 3, 12, 15]); line([8, 11, 12, 15, 16, 11])
            line([5, 16, 5, 21, 19, 21, 19, 16])
            break
        case "response":
            line([3, 7, 19, 7]); line([15, 3, 19, 7, 15, 11])
            line([21, 17, 5, 17]); line([9, 13, 5, 17, 9, 21])
            break
        case "socket":
            line([6, 4, 6, 8]); line([12, 4, 12, 8])
            line([4, 8, 14, 8, 14, 12, 11, 15, 7, 15, 4, 12, 4, 8])
            line([9, 15, 9, 19, 11, 21, 18, 21])
            break
        case "sun":
            ctx.arc(12, 12, 4.25, 0, 2 * Math.PI)
            for (let i = 0; i < 8; ++i) {
                const angle = i * Math.PI / 4
                line([12 + Math.cos(angle) * 7.4, 12 + Math.sin(angle) * 7.4,
                      12 + Math.cos(angle) * 10, 12 + Math.sin(angle) * 10])
            }
            break
        case "moon":
            ctx.moveTo(18.5, 16.5)
            ctx.bezierCurveTo(13, 19, 6.5, 14, 8, 6)
            ctx.bezierCurveTo(3, 9, 4, 17, 9.5, 20)
            ctx.bezierCurveTo(13, 22, 16.5, 20, 18.5, 16.5)
            break
        }
        ctx.stroke()
        ctx.restore()
    }
}
