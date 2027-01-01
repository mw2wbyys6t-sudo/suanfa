import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// 优先队列（二叉堆）调度可视化：优先级 + 等待老化
Item {
    id: root
    readonly property var c: Theme.colors
    property var trace: ({})
    property var frames: trace.frames || []
    property int step: 0
    property bool playing: false
    property real speed: 1.0
    property var priorities: [1, 0, 3, 1, 2]
    property var waits: [0, 45, 0, 12, 0]
    property bool ready: false
    readonly property var frame: (step >= 0 && step < frames.length) ? frames[step] : ({ array: [], op: "done", active: -1, text: "" })
    readonly property var heapArr: frame.array || []

    function reschedule() {
        playing = false
        trace = Viz.scheduleTrace(priorities, waits)
        // 默认停在所有任务入队完成之后，展示完整堆结构
        step = Math.min(priorities.length, Math.max(0, (trace.frames || []).length - 1))
    }
    function addTask(base) {
        if (priorities.length >= 8) return
        priorities = priorities.concat([base])
        waits = waits.concat([0])
        reschedule()
    }
    function ageAll() {
        var w = []
        for (var i = 0; i < waits.length; ++i) w.push(waits[i] + 20)
        waits = w
        reschedule()
    }
    function reset() {
        priorities = [1, 0, 3, 1, 2]
        waits = [0, 45, 0, 12, 0]
        reschedule()
    }
    Component.onCompleted: { ready = true; reschedule() }

    Timer {
        interval: Math.max(40, 420 / root.speed)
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
                spacing: 8
                Text {
                    text: "优先队列调度  ·  二叉堆"
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }
                NxButton { text: "＋低"; variant: "outline"; size: "sm"; enabled: root.priorities.length < 8; onClicked: root.addTask(0) }
                NxButton { text: "＋普通"; variant: "outline"; size: "sm"; enabled: root.priorities.length < 8; onClicked: root.addTask(1) }
                NxButton { text: "＋高"; variant: "outline"; size: "sm"; enabled: root.priorities.length < 8; onClicked: root.addTask(2) }
                NxButton { text: "＋紧急"; variant: "soft"; size: "sm"; enabled: root.priorities.length < 8; onClicked: root.addTask(3) }
                NxButton { text: "等待老化 +20s"; variant: "soft"; size: "sm"; enabled: root.priorities.length > 0; onClicked: root.ageAll() }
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
            onEndRequested: { root.playing = false; root.step = root.frames.length - 2 >= 0 ? root.frames.length - 1 : 0 }
            onSpeedPicked: (v) => root.speed = v
            onSeekRequested: (i) => { root.playing = false; root.step = i }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12

            // 堆数组 + 树形布局
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 380
                Layout.minimumHeight: 260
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
                        var active = root.frame.active
                        var op = root.frame.op

                        ctx.fillStyle = Qt.rgba(root.c.text.r, root.c.text.g, root.c.text.b, 0.85)
                        ctx.font = "13px " + Theme.fontFamily
                        ctx.fillText(root.frame.text || (op === "done" ? "调度完成" : ""), 0, 16)

                        if (n === 0) {
                            ctx.fillStyle = root.c.textMuted
                            ctx.font = "13px " + Theme.fontFamily
                            ctx.fillText("等待队列为空", 0, 52)
                            return
                        }
                        // 树形布局：每个节点位置由层与序号决定
                        var levels = Math.floor(Math.log(n) / Math.LN2) + 1
                        var cellW = Math.min(96, (width - 10) / Math.pow(2, levels - 1))
                        var cellH = 46
                        var vGap = 20
                        var top = 40 + Math.max(0, (height - 50 - levels * (cellH + vGap)) / 2)

                        function nodePos(i) {
                            var lv = Math.floor(Math.log(i + 1) / Math.LN2)
                            var idxInLevel = i - (Math.pow(2, lv) - 1)
                            var count = Math.pow(2, lv)
                            var layerW = width
                            var x = layerW * (idxInLevel + 0.5) / count
                            var y = top + lv * (cellH + vGap)
                            return { x: x, y: y }
                        }

                        // 连线
                        ctx.strokeStyle = Qt.rgba(root.c.borderStrong.r, root.c.borderStrong.g, root.c.borderStrong.b, 0.8)
                        ctx.lineWidth = 1.5
                        for (var i = 1; i < n; ++i) {
                            var p = nodePos(Math.floor((i - 1) / 2))
                            var q = nodePos(i)
                            ctx.beginPath()
                            ctx.moveTo(p.x, p.y + cellH)
                            ctx.lineTo(q.x, q.y)
                            ctx.stroke()
                        }
                        // 节点
                        for (var k = 0; k < n; ++k) {
                            var pos = nodePos(k)
                            var boxW = Math.min(cellW * 0.92, 104)
                            var x0 = pos.x - boxW / 2
                            var isActive = arr[k].id === active
                            var baseCol = arr[k].base
                            var tint = baseCol === 3 ? root.c.danger : (baseCol === 2 ? root.c.orange : (baseCol === 1 ? root.c.info : root.c.textMuted))
                            ctx.fillStyle = Qt.rgba(tint.r, tint.g, tint.b, isActive ? 0.34 : 0.14)
                            ctx.strokeStyle = isActive ? root.c.accent : tint
                            ctx.lineWidth = isActive ? 2.6 : 1.3
                            ctx.beginPath()
                            ctx.moveTo(x0 + 9, pos.y)
                            ctx.lineTo(x0 + boxW - 9, pos.y)
                            ctx.quadraticCurveTo(x0 + boxW, pos.y, x0 + boxW, pos.y + 9)
                            ctx.lineTo(x0 + boxW, pos.y + cellH - 9)
                            ctx.quadraticCurveTo(x0 + boxW, pos.y + cellH, x0 + boxW - 9, pos.y + cellH)
                            ctx.lineTo(x0 + 9, pos.y + cellH)
                            ctx.quadraticCurveTo(x0, pos.y + cellH, x0, pos.y + cellH - 9)
                            ctx.lineTo(x0, pos.y + 9)
                            ctx.quadraticCurveTo(x0, pos.y, x0 + 9, pos.y)
                            ctx.closePath()
                            ctx.fill()
                            ctx.stroke()

                            ctx.fillStyle = root.c.text
                            ctx.font = "600 12px " + Theme.fontFamily
                            ctx.textAlign = "center"
                            ctx.fillText(arr[k].label, pos.x, pos.y + 15)
                            ctx.fillStyle = root.c.textSecondary
                            ctx.font = "10px " + Theme.monoFamily
                            ctx.fillText(arr[k].baseName + " · 等" + arr[k].waitS + "s", pos.x, pos.y + 29)
                            ctx.fillStyle = isActive ? root.c.accent : root.c.textMuted
                            ctx.fillText("key " + arr[k].key, pos.x, pos.y + 41)
                            ctx.textAlign = "left"
                            // 堆数组下标
                            ctx.fillStyle = root.c.textMuted
                            ctx.font = "9.5px " + Theme.monoFamily
                            ctx.fillText("[" + k + "]", x0 - 4, pos.y - 3)
                        }
                    }
                }
            }

            // 右侧：出队顺序 + 规则 + 复杂度
            ColumnLayout {
                Layout.preferredWidth: 252
                Layout.maximumWidth: 260
                Layout.minimumWidth: 252
                Layout.fillHeight: true
                spacing: 10

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 16
                    color: root.c.surface
                    border.width: 1
                    border.color: root.c.border
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 6
                        Text {
                            text: "出队（执行）顺序"
                            color: root.c.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: "模拟时间每步推进 10 秒"
                            color: root.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                        }
                        ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            contentWidth: availableWidth
                            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                            ColumnLayout {
                                width: parent.width
                                spacing: 4
                                Repeater {
                                    model: (root.trace.order || []).slice(0, Math.max(1, Math.ceil((root.step + 1) / 2)))
                                    Rectangle {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        implicitHeight: 30
                                        radius: 9
                                        color: root.c.surfaceAlt
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 8
                                            anchors.rightMargin: 8
                                            spacing: 6
                                            Text {
                                                text: modelData.label
                                                color: root.c.text
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 12
                                                Layout.fillWidth: true
                                            }
                                            Text {
                                                text: ["低", "普通", "高", "紧急"][modelData.base] || ""
                                                color: root.c.textMuted
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 11
                                            }
                                            Text {
                                                text: "key " + modelData.key
                                                color: root.c.accent
                                                font.family: Theme.monoFamily
                                                font.pixelSize: 10
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: ruleCol.implicitHeight + 20
                    radius: 16
                    color: root.c.surfaceAlt
                    border.width: 1
                    border.color: root.c.border
                    ColumnLayout {
                        id: ruleCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 4
                        Text {
                            text: "调度规则（防饥饿）"
                            color: root.c.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: root.trace.rule || ""
                            color: root.c.textSecondary
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                            lineHeight: 1.3
                        }
                        Text {
                            text: "比较 " + (root.trace.comparisons || 0) + " 次 · 交换 " + (root.trace.swaps || 0) + " 次"
                            color: root.c.textMuted
                            font.family: Theme.monoFamily
                            font.pixelSize: 11
                        }
                        Text {
                            text: "push/pop O(log n) · build O(n) · top O(1) · 空间 O(n)"
                            color: root.c.textMuted
                            font.family: Theme.monoFamily
                            font.pixelSize: 10
                        }
                    }
                }
            }
        }
    }
}
