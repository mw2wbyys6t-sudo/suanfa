import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// 顺序栈可视化
Item {
    id: root
    readonly property var c: Theme.colors
    property var values: [14, 7, 23]
    property int pops: 0
    property var trace: ({})
    property var frames: trace.frames || []
    property int step: 0
    property bool playing: false
    property real speed: 1.0
    property int seed: 30
    readonly property var frame: (step >= 0 && step < frames.length) ? frames[step] : ({ array: [], op: "done", top: -1, capacity: 0, text: "操作完成" })
    readonly property var arr: frame.array || []

    function rebuild(keepEnd) {
        playing = false
        trace = Viz.stackTrace(values, pops)
        step = keepEnd ? Math.max(0, (trace.frames || []).length - 1) : 0
    }
    function pushValue() {
        if (pops > 0) pops = 0
        values = values.concat([seed])
        seed = seed + 5
        if (values.length > 10) values = values.slice(values.length - 10)
        rebuild(true)
    }
    function popValue() {
        if (values.length === 0) return
        values = values.slice(0, values.length - 1)
        pops = pops + 1
        rebuild(true)
    }
    function reset() { values = [14, 7, 23]; pops = 0; rebuild(false) }
    Component.onCompleted: rebuild(false)

    Timer {
        interval: Math.max(30, 380 / root.speed)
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
                    text: "顺序栈  ·  自研 Stack（动态数组 + 2 倍扩容）"
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                NxButton { text: "入栈 push"; icon: "↓"; variant: "primary"; size: "sm"; enabled: root.values.length < 10; onClicked: root.pushValue() }
                NxButton { text: "出栈 pop"; icon: "↑"; variant: "outline"; size: "sm"; enabled: root.values.length > 0; onClicked: root.popValue() }
                NxButton { text: "重置"; variant: "ghost"; size: "sm"; onClicked: root.reset() }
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
            Layout.minimumHeight: 230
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
                    ctx.fillStyle = Qt.rgba(root.c.text.r, root.c.text.g, root.c.text.b, 0.85)
                    ctx.font = "13px " + Theme.fontFamily
                    ctx.fillText(root.frame.text || "", 0, 16)

                    var cellW = 190, cellH = 38, gap = 6
                    var baseY = height - 26
                    var cx = width / 2 - 90

                    // 栈容器框
                    var boxTop = Math.max(44, baseY - 10 * (cellH + gap) - 12)
                    ctx.strokeStyle = Qt.rgba(root.c.borderStrong.r, root.c.borderStrong.g, root.c.borderStrong.b, 0.8)
                    ctx.lineWidth = 1.4
                    ctx.strokeRect(cx - 14, 44, cellW + 28, baseY - 44 + 8)

                    for (var k = 0; k < n; ++k) {
                        var y = baseY - (k + 1) * (cellH + gap)
                        var isTop = (k === n - 1)
                        ctx.fillStyle = isTop ? Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.28)
                                              : Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.10)
                        ctx.strokeStyle = isTop ? root.c.accent : root.c.borderStrong
                        ctx.lineWidth = isTop ? 2.2 : 1.1
                        ctx.beginPath()
                        ctx.moveTo(cx + 8, y)
                        ctx.lineTo(cx + cellW - 8, y)
                        ctx.quadraticCurveTo(cx + cellW, y, cx + cellW, y + 8)
                        ctx.lineTo(cx + cellW, y + cellH - 8)
                        ctx.quadraticCurveTo(cx + cellW, y + cellH, cx + cellW - 8, y + cellH)
                        ctx.lineTo(cx + 8, y + cellH)
                        ctx.quadraticCurveTo(cx, y + cellH, cx, y + cellH - 8)
                        ctx.lineTo(cx, y + 8)
                        ctx.quadraticCurveTo(cx, y, cx + 8, y)
                        ctx.closePath()
                        ctx.fill(); ctx.stroke()

                        ctx.fillStyle = root.c.text
                        ctx.font = "600 14px " + Theme.monoFamily
                        ctx.textAlign = "center"
                        ctx.textBaseline = "middle"
                        ctx.fillText(String(arr[k]), cx + cellW / 2, y + cellH / 2)
                        ctx.textBaseline = "alphabetic"

                        ctx.fillStyle = root.c.textMuted
                        ctx.font = "10px " + Theme.monoFamily
                        ctx.textAlign = "left"
                        ctx.fillText("top → [" + k + "]", cx + cellW + 20, y + cellH / 2 + 4)

                        if (isTop) {
                            ctx.fillStyle = root.c.accent
                            ctx.font = "600 11px " + Theme.monoFamily
                            ctx.fillText("栈顶 top", cx + cellW + 20, y - 2)
                        }
                    }
                    if (n === 0) {
                        ctx.fillStyle = root.c.textMuted
                        ctx.font = "13px " + Theme.fontFamily
                        ctx.textAlign = "center"
                        ctx.fillText("栈为空（empty）", cx + cellW / 2, baseY - 20)
                        ctx.textAlign = "left"
                    }
                    // 容量信息
                    ctx.fillStyle = root.c.textMuted
                    ctx.font = "11px " + Theme.monoFamily
                    ctx.fillText("size = " + n + "   capacity = " + (root.frame.capacity || 0), 0, height - 2)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            NxStat { Layout.preferredWidth: 130; compact: true; label: "元素个数"; value: String(root.arr.length); glyph: "▤"; tint: root.c.accent }
            NxStat { Layout.preferredWidth: 130; compact: true; label: "栈顶下标"; value: String(Math.max(-1, root.arr.length - 1)); glyph: "↑"; tint: root.c.info }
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
                    Text { text: "复杂度与业务应用"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 11 }
                    Text {
                        text: "push / pop / top 均摊 O(1) · 扩容 2 倍增长 · shrinkToFit 容量管理 · 空间 O(n)"
                        color: root.c.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                    }
                    Text {
                        text: "目录导航（后退/前进）、目录树 DFS 显式栈、可撤销操作记录（仅可逆操作）"
                        color: root.c.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                    }
                }
            }
        }
    }
}
