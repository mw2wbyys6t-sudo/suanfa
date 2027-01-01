import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// 排序算法可视化：调用真实的插入 / 快速 / 归并排序，按 Tracer 事件逐帧回放
Item {
    id: root
    readonly property var c: Theme.colors
    property var trace: ({})
    property var frames: trace.frames || []
    property int step: 0
    property bool playing: false
    property real speed: 1.0
    property string algo: "quick"
    property string pattern: "random"
    property int size: 32
    property bool autoLoaded: false
    readonly property var frame: (step >= 0 && step < frames.length) ? frames[step] : ({ array: trace.result || [], op: "done", a: -1, b: -1 })
    readonly property int maxValue: {
        var arr = frame.array || []
        var m = 1
        for (var i = 0; i < arr.length; ++i) if (arr[i] > m) m = arr[i]
        return m
    }

    function generate(pat, n, seed) {
        var s = (seed || 20240601) >>> 0
        function next() { s = (Math.imul(s, 1664525) + 1013904223) >>> 0; return s }
        var v = []
        for (var i = 0; i < n; ++i) {
            if (pat === "random") v.push(5 + (next() % 95))
            else if (pat === "nearly") v.push(i * 3 + 4)
            else if (pat === "reverse") v.push((n - i) * 3)
            else if (pat === "duplicates") v.push([5, 15, 30, 45, 60][next() % 5])
            else v.push(40)
        }
        if (pat === "nearly") {
            for (var k = 0; k < Math.max(1, Math.floor(n / 12)); ++k) {
                var a = next() % n, b = next() % n
                var tmp = v[a]; v[a] = v[b]; v[b] = tmp
            }
            v = v.slice(0, n)
        }
        return v
    }

    function regenerate() {
        playing = false
        trace = Viz.sortTrace(algo, generate(pattern, size, 20240601 + size * 7 + algo.length))
        step = 0
    }
    Component.onCompleted: { autoLoaded = true; regenerate() }
    onAlgoChanged: if (autoLoaded) regenerate()
    onPatternChanged: if (autoLoaded) regenerate()
    onSizeChanged: if (autoLoaded) regenerate()

    Timer {
        interval: Math.max(16, 240 / root.speed)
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

        // 顶部控制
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
                    text: (root.trace.displayName || "排序算法")
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
                NxSelect {
                    implicitWidth: 116; controlHeight: 34
                    options: [
                        { label: "快速排序", value: "quick" },
                        { label: "归并排序", value: "merge" },
                        { label: "插入排序", value: "insertion" }
                    ]
                    value: root.algo
                    onPicked: (v) => root.algo = v
                }
                NxSelect {
                    implicitWidth: 112; controlHeight: 34
                    options: [
                        { label: "随机数据", value: "random" },
                        { label: "近乎有序", value: "nearly" },
                        { label: "逆序数据", value: "reverse" },
                        { label: "大量重复", value: "duplicates" },
                        { label: "完全相等", value: "equal" }
                    ]
                    value: root.pattern
                    onPicked: (v) => root.pattern = v
                }
                Row {
                    spacing: 4
                    NxButton { text: "−"; variant: "outline"; size: "sm"; enabled: root.size > 8; onClicked: root.size = Math.max(8, root.size - 8) }
                    Text {
                        text: root.size + " 个"
                        color: root.c.text
                        font.family: Theme.monoFamily
                        font.pixelSize: 12
                        width: 48
                        height: 32
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    NxButton { text: "＋"; variant: "outline"; size: "sm"; enabled: root.size < 64; onClicked: root.size = Math.min(64, root.size + 8) }
                }
                NxButton { text: "重新生成"; icon: "⟳"; variant: "soft"; size: "sm"; onClicked: root.regenerate() }
            }
        }

        // 回放控制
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

        // 柱状图画布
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
                property int maxV: root.maxValue
                property string op: root.frame.op || ""
                onFrameChanged: requestPaint()
                onMaxVChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()

                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    var arr = root.frame.array || []
                    var n = arr.length
                    if (n === 0) return
                    var top = 26
                    var usable = height - top - 4
                    var slot = width / n
                    var barW = Math.max(3, slot * 0.68)
                    var a = root.frame.a
                    var b = root.frame.b
                    var op = root.frame.op
                    var maxV = Math.max(1, root.maxValue)

                    // 当前操作提示
                    ctx.fillStyle = Qt.rgba(root.c.text.r, root.c.text.g, root.c.text.b, 0.75)
                    ctx.font = "12px " + Theme.fontFamily
                    var label = ""
                    if (op === "compare") label = "比较  a[" + a + "]=" + arr[a] + "  与  a[" + b + "]=" + arr[b] + "  →  " + (arr[a] < arr[b] ? "a 较小" : (arr[a] > arr[b] ? "b 较小" : "相等"))
                    else if (op === "swap") label = "交换  a[" + a + "] 与 a[" + b + "]"
                    else if (op === "set") label = "写入  a[" + a + "] = " + root.frame.x
                    else if (op === "pivot") label = "选择枢轴  a[" + a + "] = " + root.frame.x
                    else label = "排序完成  ·  共 " + root.frames.length + " 个事件帧"
                    ctx.fillText(label, 0, 16)

                    for (var i = 0; i < n; ++i) {
                        var h = Math.max(3, usable * arr[i] / maxV)
                        var x = i * slot + (slot - barW) / 2
                        var y = top + usable - h
                        var col = Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.55)
                        if (op === "compare" && (i === a || i === b)) col = i === b ? root.c.accentAlt : root.c.warning
                        else if (op === "swap" && (i === a || i === b)) col = root.c.accent
                        else if (op === "set" && i === a) col = root.c.accent
                        else if (op === "pivot" && i === a) col = root.c.purple
                        else if (op === "done") col = Qt.rgba(root.c.success.r, root.c.success.g, root.c.success.b, 0.75)
                        ctx.fillStyle = col
                        ctx.beginPath()
                        var r = Math.min(4, barW / 2)
                        ctx.moveTo(x, y + h)
                        ctx.lineTo(x, y + r)
                        ctx.quadraticCurveTo(x, y, x + r, y)
                        ctx.lineTo(x + barW - r, y)
                        ctx.quadraticCurveTo(x + barW, y, x + barW, y + r)
                        ctx.lineTo(x + barW, y + h)
                        ctx.closePath()
                        ctx.fill()
                    }
                }
            }
        }

        // 指标与代码
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            NxStat {
                Layout.preferredWidth: 150
                compact: true
                label: "比较次数"; value: String(root.trace.comparisons || 0); glyph: "⇄"; tint: root.c.info
            }
            NxStat {
                Layout.preferredWidth: 150
                compact: true
                label: "移动次数"; value: String(root.trace.moves || 0); glyph: "↔"; tint: root.c.purple
            }
            NxStat {
                Layout.preferredWidth: 170
                compact: true
                label: "运行耗时"; value: (Math.round((root.trace.elapsedMs || 0) * 1000) / 1000) + " ms"; glyph: "◷"; tint: root.c.accent
            }
            // 复杂度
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
                    Text {
                        text: "复杂度分析"
                        color: root.c.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                    }
                    Text {
                        text: "最好 " + ((root.trace.complexity || {}).best || "--")
                              + "  ·  平均 " + ((root.trace.complexity || {}).average || "--")
                              + "  ·  最坏 " + ((root.trace.complexity || {}).worst || "--")
                        color: root.c.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                    }
                    Text {
                        text: "空间 " + ((root.trace.complexity || {}).space || "--")
                              + "  ·  " + (((root.trace.complexity || {}).stable) === true ? "稳定排序" : "不稳定排序")
                        color: root.c.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                    }
                }
            }
        }

        // 伪代码
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: codeCol.implicitHeight + 22
            radius: 15
            color: root.c.surface
            border.width: 1
            border.color: root.c.border
            ColumnLayout {
                id: codeCol
                anchors.fill: parent
                anchors.margins: 11
                spacing: 2
                Text {
                    text: "算法伪代码"
                    color: root.c.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                }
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
        }
    }
}
