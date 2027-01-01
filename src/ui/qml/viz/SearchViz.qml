import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// 查找算法可视化：顺序查找 / 二分查找 / 二分下界
Item {
    id: root
    readonly property var c: Theme.colors
    property var trace: ({})
    property var frames: trace.frames || []
    property int step: 0
    property bool playing: false
    property real speed: 1.0
    property string algo: "binary"
    property string dataMode: "sorted"
    property int size: 20
    property int targetValue: 0
    property bool ready: false
    readonly property var frame: (step >= 0 && step < frames.length) ? frames[step] : ({ array: trace.array || [], op: "done", probe: -1, lo: 0, hi: -1 })
    readonly property var frameArray: frame.array || []

    function makeValues() {
        var s = (77 + size * 13) >>> 0
        function next() { s = (Math.imul(s, 1664525) + 1013904223) >>> 0; return s }
        var v = []
        if (dataMode === "sorted" || algo !== "linear") {
            var cur = 2
            for (var i = 0; i < size; ++i) { cur += 2 + (next() % 5); v.push(cur) }
        } else {
            for (var j = 0; j < size; ++j) v.push(1 + (next() % 90))
        }
        return v
    }
    function regenerate() {
        playing = false
        var vals = makeValues()
        if (targetValue <= 0 || targetValue > (vals[vals.length - 1] || 0) * 2) {
            targetValue = vals[Math.floor(vals.length * 0.62)]
        }
        trace = Viz.searchTrace(algo, vals, targetValue)
        step = 0
    }
    function pickValue(i) {
        var vals = frameArray
        if (i >= 0 && i < vals.length) targetValue = vals[i]
        regenerate()
    }
    Component.onCompleted: { ready = true; regenerate() }
    onAlgoChanged: if (ready) { targetValue = 0; regenerate() }
    onDataModeChanged: if (ready) { targetValue = 0; regenerate() }
    onSizeChanged: if (ready) { targetValue = 0; regenerate() }

    Timer {
        interval: Math.max(30, 320 / root.speed)
        running: root.playing
        repeat: true
        onTriggered: {
            if (root.step < root.frames.length - 1) root.step += 1
            else root.playing = false
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 54
            radius: 15
            color: root.c.surface
            border.width: 1
            border.color: root.c.border
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 12
                spacing: 10
                Text {
                    text: root.trace.displayName || "查找算法"
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                NxSelect {
                    implicitWidth: 128; controlHeight: 34
                    options: [
                        { label: "二分查找", value: "binary" },
                        { label: "顺序查找", value: "linear" },
                        { label: "二分下界", value: "lowerBound" }
                    ]
                    value: root.algo
                    onPicked: (v) => root.algo = v
                }
                NxSelect {
                    visible: root.algo === "linear"
                    implicitWidth: 112; controlHeight: 34
                    options: [
                        { label: "无序数据", value: "unsorted" },
                        { label: "有序数据", value: "sorted" }
                    ]
                    value: root.dataMode
                    onPicked: (v) => { root.dataMode = v; root.regenerate() }
                }
                Row {
                    spacing: 4
                    NxButton { text: "−"; variant: "outline"; size: "sm"; enabled: root.size > 8; onClicked: root.size = Math.max(8, root.size - 4) }
                    Text {
                        text: root.size + " 个"
                        color: root.c.text
                        font.family: Theme.monoFamily
                        font.pixelSize: 12
                        width: 48; height: 32
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    NxButton { text: "＋"; variant: "outline"; size: "sm"; enabled: root.size < 40; onClicked: root.size = Math.min(40, root.size + 4) }
                }
                Text { text: "目标"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 12 }
                NxTextField {
                    implicitWidth: 84
                    inputHeight: 34
                    mono: true
                    text: String(root.targetValue)
                    onTextChanged: {
                        var v = parseInt(text)
                        if (!isNaN(v) && v !== root.targetValue) { root.targetValue = v; root.regenerate() }
                    }
                }
                NxButton { text: "重新生成"; icon: "⟳"; variant: "soft"; size: "sm"; onClicked: root.regenerate() }
            }
        }

        NxPlayerBar {
            Layout.fillWidth: true
            length: root.frames.length
            step: root.step
            playing: root.playing
            speed: root.speed
            onResetRequested: { root.playing = false; root.step = 0 }
            onPrevRequested: { root.playing = false; root.step = Math.max(0, root.step - 1) }
            onToggleRequested: {
                if (root.step >= root.frames.length - 1) root.step = 0
                root.playing = !root.playing
            }
            onNextRequested: { root.playing = false; root.step = Math.min(root.frames.length - 1, root.step + 1) }
            onEndRequested: { root.playing = false; root.step = root.frames.length - 1 }
            onSpeedPicked: (v) => root.speed = v
            onSeekRequested: (i) => { root.playing = false; root.step = i }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 220
            radius: 18
            color: root.c.surface
            border.width: 1
            border.color: root.c.border
            clip: true

            Canvas {
                id: canvas
                anchors.fill: parent
                anchors.margins: 18
                property var frame: root.frame
                onFrameChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()

                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    var arr = root.frame.array || []
                    var n = arr.length
                    if (n === 0) return
                    var op = root.frame.op
                    var probe = root.frame.probe
                    var lo = root.frame.lo
                    var hi = root.frame.hi
                    var a = root.frame.a
                    var found = (op === "found")

                    ctx.fillStyle = Qt.rgba(root.c.text.r, root.c.text.g, root.c.text.b, 0.8)
                    ctx.font = "13px " + Theme.fontFamily
                    var text = ""
                    if (op === "probe") text = "探测下标 " + probe + "（值 " + arr[probe] + "）· 目标 " + root.targetValue
                    else if (op === "range") text = "确定搜索区间 [" + lo + ", " + hi + "]"
                    else if (op === "found") text = "命中！下标 " + a + "，值 " + arr[a] + "，比较 " + root.trace.comparisons + " 次"
                    else if (op === "notfound") text = "未找到目标值，比较 " + root.trace.comparisons + " 次"
                    else text = "查找完成，结果下标 " + root.trace.resultIndex + "，比较 " + root.trace.comparisons + " 次"
                    ctx.fillText(text, 0, 16)

                    var cols = Math.min(n, Math.ceil(n / 2))
                    var cellW = Math.min(64, (width - (cols - 1) * 6) / cols)
                    var gap = 6
                    var totalW = cols * cellW + (cols - 1) * gap
                    var startX = (width - totalW) / 2
                    var rows = Math.ceil(n / cols)
                    var cellH = 44
                    var top = 40 + (height - 60 - rows * (cellH + 28)) / 2

                    for (var i = 0; i < n; ++i) {
                        var row = Math.floor(i / cols)
                        var col = i % cols
                        var x = startX + col * (cellW + gap)
                        var y = top + row * (cellH + 28)
                        var inRange = (lo >= 0 && hi >= lo && i >= lo && i <= hi)
                        var isProbe = (i === probe)
                        var fill = Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.10)
                        var stroke = Qt.rgba(root.c.borderStrong.r, root.c.borderStrong.g, root.c.borderStrong.b, 0.8)
                        if (inRange && root.algo !== "linear") { fill = Qt.rgba(root.c.info.r, root.c.info.g, root.c.info.b, 0.14); stroke = root.c.info }
                        if (isProbe) { fill = Qt.rgba(root.c.warning.r, root.c.warning.g, root.c.warning.b, 0.28); stroke = root.c.warning }
                        if (found && i === a) { fill = Qt.rgba(root.c.success.r, root.c.success.g, root.c.success.b, 0.34); stroke = root.c.success }
                        ctx.fillStyle = fill
                        ctx.strokeStyle = stroke
                        ctx.lineWidth = isProbe || (found && i === a) ? 2.4 : 1.2
                        ctx.beginPath()
                        roundRect(ctx, x, y, cellW, cellH, 9)
                        ctx.fill()
                        ctx.stroke()

                        ctx.fillStyle = root.c.text
                        ctx.font = "600 13px " + Theme.monoFamily
                        ctx.textAlign = "center"
                        ctx.textBaseline = "middle"
                        ctx.fillText(String(arr[i]), x + cellW / 2, y + cellH / 2)
                        ctx.fillStyle = root.c.textMuted
                        ctx.font = "10px " + Theme.monoFamily
                        ctx.fillText(String(i), x + cellW / 2, y + cellH + 12)
                        ctx.textAlign = "left"
                        ctx.textBaseline = "alphabetic"
                    }

                    // 区间括号（二分）
                    if (root.algo !== "linear" && lo >= 0 && hi >= lo && hi < n) {
                        function posX(idx) {
                            var r = Math.floor(idx / cols), c2 = idx % cols
                            return { x: startX + c2 * (cellW + gap), y: top + r * (cellH + 28) }
                        }
                        var pLo = posX(lo)
                        var pHi = posX(hi)
                        ctx.strokeStyle = root.c.info
                        ctx.lineWidth = 2
                        ctx.beginPath()
                        ctx.moveTo(pLo.x + 4, pLo.y - 6)
                        ctx.lineTo(pHi.x + cellW - 4, pHi.y - 6)
                        ctx.stroke()
                        ctx.fillStyle = root.c.info
                        ctx.font = "11px " + Theme.monoFamily
                        ctx.fillText("lo=" + lo + "  hi=" + hi, pLo.x + 4, pLo.y - 12)
                    }
                }
                function roundRect(ctx, x, y, w, h, r) {
                    ctx.moveTo(x + r, y)
                    ctx.lineTo(x + w - r, y)
                    ctx.quadraticCurveTo(x + w, y, x + w, y + r)
                    ctx.lineTo(x + w, y + h - r)
                    ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h)
                    ctx.lineTo(x + r, y + h)
                    ctx.quadraticCurveTo(x, y + h, x, y + h - r)
                    ctx.lineTo(x, y + r)
                    ctx.quadraticCurveTo(x, y, x + r, y)
                    ctx.closePath()
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            NxStat {
                Layout.preferredWidth: 160
                compact: true
                label: "比较次数"; value: String(root.trace.comparisons || 0); glyph: "⇄"; tint: root.c.info
            }
            NxStat {
                Layout.preferredWidth: 170
                compact: true
                label: root.algo === "lowerBound" ? "下界下标" : "查找结果"
                value: root.algo === "lowerBound" ? String(root.trace.resultIndex) : (root.trace.found ? ("命中 #" + root.trace.resultIndex) : "未找到")
                glyph: "◎"; tint: root.trace.found || root.algo === "lowerBound" ? root.c.success : root.c.warning
                sub: root.trace.sortedByViz ? "输入无序：已先用快速排序使其有序" : ((root.trace.complexity || {}).requirement || "")
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 74
                radius: 15
                color: root.c.surfaceAlt
                border.width: 1
                border.color: root.c.border
                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    anchors.topMargin: 8
                    spacing: 2
                    Text { text: "适用场景"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 11 }
                    Text {
                        text: root.algo === "linear"
                              ? "顺序查找：O(n)，无需有序，适合小规模或未排序列表"
                              : "二分查找：O(log n)，要求序列有序；哈希查找由 HashMap 提供平均 O(1)"
                        color: root.c.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Text {
                        text: "点击下方任意数值可把它设为查找目标"
                        color: root.c.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                    }
                }
            }
        }

        // 伪代码 + 快速选目标
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: codeRow.implicitHeight + 20
            radius: 15
            color: root.c.surface
            border.width: 1
            border.color: root.c.border
            RowLayout {
                id: codeRow
                anchors.fill: parent
                anchors.margins: 10
                spacing: 14
                ColumnLayout {
                    spacing: 2
                    Layout.fillWidth: true
                    Repeater {
                        model: root.trace.pseudocode || []
                        Text {
                            required property var modelData
                            text: modelData
                            color: root.c.textSecondary
                            font.family: Theme.monoFamily
                            font.pixelSize: 11
                        }
                    }
                }
                Row {
                    spacing: 6
                    Repeater {
                        model: root.trace.array || []
                        Rectangle {
                            required property var modelData
                            required property int index
                            visible: index < 12
                            width: 44; height: 26; radius: 8
                            color: root.targetValue == modelData ? Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.22) : root.c.surfaceAlt
                            border.width: 1
                            border.color: root.targetValue == modelData ? root.c.accent : root.c.border
                            Text {
                                anchors.centerIn: parent
                                text: modelData
                                color: root.c.textSecondary
                                font.family: Theme.monoFamily
                                font.pixelSize: 11
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.pickValue(index)
                            }
                        }
                    }
                }
            }
        }
    }
}
