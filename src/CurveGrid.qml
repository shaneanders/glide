import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// The curve: Input Speed across, Gain up. The Points and the straight lines
// between them are drawn solid; the Libinput Curve that Apply will write is
// dotted over it, so any difference shows.
Item {
    id: grid

    property real maxSpeed: 40
    property real maxGain: 4
    // While a Point is dragged the axes hold still, or the Point would run
    // away from the pointer; they grow to fit when it's let go.
    property bool dragging: false
    property int dragIndex: -1

    // The live speed marker, in in/s; negative when the pointer is resting.
    property real markerSpeed: -1
    property real lastX: 0
    property real lastY: 0
    property real lastTime: 0
    property real smoothedSpeed: 0

    readonly property real padLeft: 52
    readonly property real padRight: 18
    readonly property real padTop: 14
    readonly property real padBottom: 34
    readonly property real plotWidth: Math.max(1, width - padLeft - padRight)
    readonly property real plotHeight: Math.max(1, height - padTop - padBottom)

    function xFor(speed) { return padLeft + speed / maxSpeed * plotWidth }
    function yFor(gain) { return padTop + plotHeight - gain / maxGain * plotHeight }
    // Placed by mouse, Points land on round numbers: 0.1 in/s and 0.01×.
    function speedAt(x) { return Math.max(0, Math.round((x - padLeft) / plotWidth * maxSpeed * 10) / 10) }
    function gainAt(y) { return Math.max(0, Math.round((padTop + plotHeight - y) / plotHeight * maxGain * 100) / 100) }

    function niceCeiling(value) {
        const magnitude = Math.pow(10, Math.floor(Math.log10(value)))
        for (const m of [1, 2, 2.5, 4, 5, 8, 10])
            if (m * magnitude >= value)
                return m * magnitude
        return 10 * magnitude
    }

    function niceStep(range) {
        const rough = range / 8
        const magnitude = Math.pow(10, Math.floor(Math.log10(rough)))
        for (const m of [1, 2, 2.5, 5, 10])
            if (m * magnitude >= rough)
                return m * magnitude
        return 10 * magnitude
    }

    function fitAxes() {
        let speed = 40, gain = 4
        for (const p of backend.curve) {
            speed = Math.max(speed, p.inputSpeed * 1.15)
            gain = Math.max(gain, p.gain * 1.2)
        }
        maxSpeed = niceCeiling(speed)
        maxGain = niceCeiling(gain)
    }

    function pointNear(x, y) {
        const curve = backend.curve
        let best = -1, bestDistance = 12
        for (let i = 0; i < curve.length; ++i) {
            const d = Math.hypot(xFor(curve[i].inputSpeed) - x, yFor(curve[i].gain) - y)
            if (d < bestDistance) {
                best = i
                bestDistance = d
            }
        }
        return best
    }

    Component.onCompleted: fitAxes()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()
    onMaxSpeedChanged: canvas.requestPaint()
    onMaxGainChanged: canvas.requestPaint()
    onMarkerSpeedChanged: canvas.requestPaint()

    Connections {
        target: backend
        function onCurveChanged() {
            if (!grid.dragging)
                grid.fitAxes()
            canvas.requestPaint()
        }
        function onEntriesChanged() { canvas.requestPaint() }
    }
    Connections {
        target: translator
        function onChanged() { canvas.requestPaint() }
    }
    Connections {
        target: theme
        function onChanged() { canvas.requestPaint() }
    }

    Canvas {
        id: canvas
        anchors.fill: parent

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const locale = Qt.locale()
            const accent = theme.accent

            // Grid and axis labels.
            ctx.font = "11px sans-serif"
            ctx.lineWidth = 1
            const speedStep = grid.niceStep(grid.maxSpeed)
            const gainStep = grid.niceStep(grid.maxGain)
            ctx.textAlign = "center"
            ctx.textBaseline = "top"
            for (let s = 0; s <= grid.maxSpeed + 1e-9; s += speedStep) {
                const x = Math.round(grid.xFor(s)) + 0.5
                ctx.strokeStyle = s === 0 ? "#4a4a50" : "#26262b"
                ctx.beginPath(); ctx.moveTo(x, grid.padTop); ctx.lineTo(x, grid.padTop + grid.plotHeight); ctx.stroke()
                ctx.fillStyle = "#8a8a92"
                ctx.fillText(s.toLocaleString(locale, 'f', speedStep < 1 ? 1 : 0), x, grid.padTop + grid.plotHeight + 6)
            }
            ctx.textAlign = "right"
            ctx.textBaseline = "middle"
            for (let g = 0; g <= grid.maxGain + 1e-9; g += gainStep) {
                const y = Math.round(grid.yFor(g)) + 0.5
                ctx.strokeStyle = g === 0 ? "#4a4a50" : (Math.abs(g - 1) < 1e-9 ? "#38383f" : "#26262b")
                ctx.beginPath(); ctx.moveTo(grid.padLeft, y); ctx.lineTo(grid.padLeft + grid.plotWidth, y); ctx.stroke()
                ctx.fillStyle = "#8a8a92"
                ctx.fillText(g.toLocaleString(locale, 'f', gainStep < 1 ? 2 : 0) + "×", grid.padLeft - 8, y)
            }
            ctx.textAlign = "right"
            ctx.textBaseline = "bottom"
            ctx.fillText(qsTr("in/s"), grid.padLeft + grid.plotWidth, grid.padTop + grid.plotHeight + 30)

            const curve = backend.curve
            if (curve.length === 0)
                return

            ctx.save()
            ctx.beginPath()
            ctx.rect(grid.padLeft, grid.padTop - 8, grid.plotWidth, grid.plotHeight + 8)
            ctx.clip()

            // The Profile as drawn: flat before the first Point and after the last.
            ctx.strokeStyle = accent
            ctx.lineWidth = 2
            ctx.beginPath()
            ctx.moveTo(grid.xFor(0), grid.yFor(curve[0].gain))
            for (const p of curve)
                ctx.lineTo(grid.xFor(p.inputSpeed), grid.yFor(p.gain))
            ctx.lineTo(grid.xFor(grid.maxSpeed), grid.yFor(curve[curve.length - 1].gain))
            ctx.stroke()

            // The Libinput Curve that Apply writes.
            const samples = backend.samples
            if (samples.length > 1) {
                ctx.strokeStyle = "#e6e6ea"
                ctx.globalAlpha = 0.55
                ctx.lineWidth = 1
                ctx.setLineDash([2, 3])
                ctx.beginPath()
                ctx.moveTo(grid.xFor(0), grid.yFor(samples[0].gain))
                for (const s of samples)
                    ctx.lineTo(grid.xFor(s.inputSpeed), grid.yFor(s.gain))
                ctx.lineTo(grid.xFor(grid.maxSpeed), grid.yFor(samples[samples.length - 1].gain))
                ctx.stroke()
                ctx.setLineDash([])
                ctx.globalAlpha = 1
            }
            ctx.restore()

            // The Points.
            for (let i = 0; i < curve.length; ++i) {
                const x = grid.xFor(curve[i].inputSpeed), y = grid.yFor(curve[i].gain)
                const selected = i === backend.selectedPoint
                ctx.beginPath()
                ctx.arc(x, y, selected ? 7 : 5, 0, 2 * Math.PI)
                ctx.fillStyle = selected ? accent : "#0e0e10"
                ctx.fill()
                ctx.lineWidth = 2
                ctx.strokeStyle = accent
                ctx.stroke()
            }

            // Where the mouse is on the curve right now.
            if (grid.markerSpeed >= 0) {
                const x = Math.round(grid.xFor(Math.min(grid.markerSpeed, grid.maxSpeed))) + 0.5
                ctx.strokeStyle = "#e6e6ea"
                ctx.globalAlpha = 0.35
                ctx.lineWidth = 1
                ctx.beginPath(); ctx.moveTo(x, grid.padTop); ctx.lineTo(x, grid.padTop + grid.plotHeight); ctx.stroke()
                ctx.globalAlpha = 1
            }
        }
    }

    Label {
        visible: backend.pointCount === 0
        anchors.centerIn: parent
        width: Math.min(parent.width - 80, 420)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        color: "#8a8a92"
        text: qsTr("Click the grid to place a point.")
    }

    Label {
        visible: grid.markerSpeed >= 0
        x: Math.min(grid.xFor(Math.min(grid.markerSpeed, grid.maxSpeed)) + 6, grid.padLeft + grid.plotWidth - width)
        y: grid.padTop + 2
        color: "#b0b0b8"
        font.pixelSize: 11
        text: qsTr("≈ %1 in/s").arg(grid.markerSpeed.toLocaleString(Qt.locale(), 'f', 1))
    }

    // The pointer rests when no motion has come in for a moment.
    Timer {
        id: rest
        interval: 180
        onTriggered: {
            grid.markerSpeed = -1
            grid.smoothedSpeed = 0
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        acceptedButtons: Qt.LeftButton
        cursorShape: grid.dragIndex >= 0 ? Qt.ClosedHandCursor
                   : grid.pointNear(mouseX, mouseY) >= 0 ? Qt.OpenHandCursor : Qt.CrossCursor

        function track(mouse) {
            const now = Date.now()
            const dt = now - grid.lastTime
            if (grid.lastTime > 0 && dt > 0 && dt < 100) {
                const speed = Math.hypot(mouse.x - grid.lastX, mouse.y - grid.lastY) / dt
                grid.smoothedSpeed = grid.smoothedSpeed * 0.7 + speed * 0.3
                grid.markerSpeed = backend.inputSpeedForPointerSpeed(grid.smoothedSpeed)
            }
            grid.lastX = mouse.x
            grid.lastY = mouse.y
            grid.lastTime = now
            rest.restart()
        }

        onPressed: mouse => {
            grid.forceActiveFocus()
            const near = grid.pointNear(mouse.x, mouse.y)
            backend.beginGesture()
            if (near >= 0) {
                backend.selectedPoint = near
                grid.dragIndex = near
            } else if (mouse.x >= grid.padLeft && mouse.y <= grid.padTop + grid.plotHeight) {
                grid.dragIndex = backend.addPoint(grid.speedAt(mouse.x), grid.gainAt(mouse.y))
            }
            grid.dragging = grid.dragIndex >= 0
            if (!grid.dragging)
                backend.endGesture()
        }
        onPositionChanged: mouse => {
            track(mouse)
            if (pressed && grid.dragIndex >= 0)
                backend.movePoint(grid.dragIndex, grid.speedAt(mouse.x), grid.gainAt(mouse.y))
        }
        onReleased: {
            if (grid.dragging)
                backend.endGesture()
            grid.dragIndex = -1
            grid.dragging = false
            grid.fitAxes()
        }
        onExited: {
            grid.markerSpeed = -1
            grid.lastTime = 0
        }
    }
}
