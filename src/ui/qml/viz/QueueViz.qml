import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// 循环队列（环形缓冲）可视化
Item {
    id: root
    readonly property var c: Theme.colors
    property var values: [11, 22, 33, 44, 55]
    property int pops: 5
    property var trace: ({})
    property var frames: trace.frames || []
    property int step: 0
    property bool playing: false
    property real speed: 1.0
    readonly property var frame: (step >= 0 && step < frames.length) ? frames[step] : ({ array: [], op: "done", head: 0, tail: 0, size: 0, capacity: 1, text: "操作完成" })
    readonly property int cap: frame.capacity || 1
    readonly property var logical: frame.array || []

    function rebuild(keepEnd) {
        playing = false
        trace = Viz.queueTrace(values, pops)
        step = keepEnd ? Math.max(0, (trace.frames || []).length - 1) : 0
    }
    Component.onCompleted: rebuild(false)

    Timer {
        interval: Math.max(30, 460 / root.speed)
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
                    text: "循环队列  ·  head / tail 取模复用，出队不搬移数据"
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                NxButton { text: "重新演示"; icon: "⟳"; variant: "primary"; size: "sm"; onClicked: { root.step = 0; root.rebuild(true) } }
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

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 380
                Layout.minimumHeight: 280
                radius: 18
                color: root.c.surface
                border.width: 1
                border.color: root.c.border
                clip: true

                Canvas {
                    id: canvas
                    anchors.fill: parent
                    anchors.margins: 16
                    property var frame: root.frame
                    onFrameChanged: requestPaint()
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()

                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.reset()
                        var cap = root.cap
                        var logical = root.logical
                        var size = root.frame.size || logical.length
                        var head = root.frame.head || 0
                        var tail = root.frame.tail || 0
                        var op = root.frame.op

                        ctx.fillStyle = Qt.rgba(root.c.text.r, root.c.text.g, root.c.text.b, 0.85)
                        ctx.font = "13px " + Theme.fontFamily
                        ctx.fillText(root.frame.text || "", 0, 16)

                        // 环形缓冲区：把逻辑元素按 (head + k) % cap 映射到槽位
                        var slots = []
                        for (var s = 0; s < cap; ++s) slots.push(null)
                        for (var k = 0; k < size && k < cap; ++k) {
                            var idx = (head + k) % cap
                            slots[idx] = logical[k]
                        }

                        var cx = width / 2
                        var cy = height / 2 + 16
                        var R = Math.min(width, height - 30) / 2 - 54
                        var slotR = Math.min(30, R * 0.34)

                        // 中心信息
                        ctx.fillStyle = root.c.text
                        ctx.font = "600 13px " + Theme.monoFamily
                        ctx.textAlign = "center"
                        ctx.fillText("size " + size + " / " + cap, cx, cy - 8)
                        ctx.fillStyle = root.c.textMuted
                        ctx.font = "11px " + Theme.monoFamily
                        ctx.fillText("head=" + head + "  tail=" + tail, cx, cy + 12)

                        for (var i = 0; i < cap; ++i) {
                            var ang = -Math.PI / 2 + (i * 2 * Math.PI / cap)
                            var x = cx + R * Math.cos(ang)
                            var y = cy + R * Math.sin(ang)
                            var filled = slots[i] !== null
                            var isHead = filled && i === head
                            var isTail = i === tail
                            ctx.fillStyle = isHead ? Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, filled ? 0.34 : 0.08)
                                                  : (filled ? Qt.rgba(root.c.accentAlt.r, root.c.accentAlt.g, root.c.accentAlt.b, 0.20)
                                                            : Qt.rgba(root.c.border.r, root.c.border.g, root.c.border.b, 0.6))
                            ctx.strokeStyle = isHead ? root.c.accent : (isTail ? root.c.accentAlt : root.c.borderStrong)
                            ctx.lineWidth = isHead || isTail ? 2.4 : 1.2
                            ctx.beginPath()
                            ctx.arc(x, y, slotR, 0, Math.PI * 2)
                            ctx.fill(); ctx.stroke()

                            ctx.fillStyle = filled ? root.c.text : root.c.textMuted
                            ctx.font = "600 " + (filled ? 13 : 11) + "px " + Theme.monoFamily
                            ctx.textAlign = "center"
                            ctx.textBaseline = "middle"
                            ctx.fillText(filled ? String(slots[i]) : "·", x, y)
                            ctx.textBaseline = "alphabetic"

                            ctx.fillStyle = root.c.textMuted
                            ctx.font = "10px " + Theme.monoFamily
                            ctx.fillText("[" + i + "]", x, y + slotR + 13)

                            if (isHead) {
                                ctx.fillStyle = root.c.accent
                                ctx.font = "600 11px " + Theme.monoFamily
                                ctx.fillText("head", x, y - slotR - 8)
                            }
                            if (i === tail) {
                                ctx.fillStyle = root.c.accentAlt
                                ctx.font = "600 11px " + Theme.monoFamily
                                ctx.fillText("tail", x + (isHead ? 0 : 0), y - slotR - (isHead ? 21 : 8))
                            }
                        }
                        ctx.textAlign = "left"
                    }
                }
            }

            // 右侧：逻辑顺序与说明
            ColumnLayout {
                Layout.preferredWidth: 240
                Layout.maximumWidth: 246
                Layout.minimumWidth: 240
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
                        Text { text: "逻辑出队顺序"; color: root.c.text; font.family: Theme.fontFamily; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Text { text: "队首在 head 槽位，按取模顺序排列"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
                            Repeater {
                                model: root.logical
                                Rectangle {
                                    required property var modelData
                                    width: 40; height: 30; radius: 9
                                    color: Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.16)
                                    border.width: 1; border.color: Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.5)
                                    Text { anchors.centerIn: parent; text: modelData; color: root.c.text; font.family: Theme.monoFamily; font.pixelSize: 12 }
                                }
                            }
                        }
                        Item { Layout.fillHeight: true }
                        Text {
                            text: "业务应用：数据分块环形缓冲；链式队列用于等待发送 / 等待接收任务排队与网络消息顺序处理"
                            color: root.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 86
                    radius: 16
                    color: root.c.surfaceAlt
                    border.width: 1
                    border.color: root.c.border
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 2
                        Text { text: "复杂度"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 11 }
                        Text { text: "enqueue / dequeue / front 均为 O(1)"; color: root.c.textSecondary; font.family: Theme.monoFamily; font.pixelSize: 11 }
                        Text { text: "空间 O(capacity) 预分配 · 环形复用不搬移"; color: root.c.textSecondary; font.family: Theme.monoFamily; font.pixelSize: 11 }
                        Text { text: "队列满时入队返回 false，由调用方决定策略"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 10 }
                    }
                }
            }
        }
    }
}
