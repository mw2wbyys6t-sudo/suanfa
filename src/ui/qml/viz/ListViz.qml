import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// 双向链表操作可视化
Item {
    id: root
    readonly property var c: Theme.colors
    property var ops: ["pushBack:12", "pushBack:27", "pushBack:5", "pushFront:8", "insertAt:2:19", "move:0:4"]
    property var trace: ({})
    property var frames: trace.frames || []
    property int step: 0
    property bool playing: false
    property real speed: 1.0
    property int valueCounter: 30
    readonly property var frame: (step >= 0 && step < frames.length) ? frames[step] : ({ array: [], op: "done", a: -1, b: -1, text: "操作完成" })
    readonly property var arr: frame.array || []

    function rebuild(keepEnd) {
        playing = false
        trace = Viz.listTrace(ops)
        step = keepEnd ? Math.max(0, (trace.frames || []).length - 1) : 0
    }
    function pushOp(op) {
        var next = ops.concat([op])
        if (next.length > 14) next = next.slice(next.length - 14)
        ops = next
        rebuild(false)
    }
    function appendOp(op) {
        ops = ops.concat([op])
        trace = Viz.listTrace(ops)
        step = Math.max(0, (trace.frames || []).length - 1)
    }
    function currentSize() { return root.arr.length }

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
                spacing: 6
                Text {
                    text: "双向链表  ·  自研 DoublyLinkedList"
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }
                NxButton { text: "头插"; variant: "outline"; size: "sm"; onClicked: root.pushOp("pushFront:" + (root.valueCounter++)) }
                NxButton { text: "尾插"; variant: "outline"; size: "sm"; onClicked: root.pushOp("pushBack:" + (root.valueCounter++)) }
                NxButton {
                    text: "下标插入"; variant: "outline"; size: "sm"
                    onClicked: root.pushOp("insertAt:" + Math.floor(root.currentSize() / 2) + ":" + (root.valueCounter++))
                }
                NxButton {
                    text: "删除"; variant: "outline"; size: "sm"; enabled: root.currentSize() > 0
                    onClicked: root.pushOp("removeAt:" + Math.max(0, Math.min(root.currentSize() - 1, Math.floor(root.currentSize() / 3))))
                }
                NxButton {
                    text: "移动节点"; variant: "outline"; size: "sm"; enabled: root.currentSize() > 2
                    onClicked: root.pushOp("move:0:" + Math.max(0, root.currentSize() - 1))
                }
                NxButton { text: "反转"; variant: "outline"; size: "sm"; enabled: root.currentSize() > 1; onClicked: root.pushOp("reverse") }
                NxButton {
                    text: "查找"; variant: "outline"; size: "sm"; enabled: root.currentSize() > 0
                    onClicked: root.pushOp("find:" + root.arr[Math.floor(root.currentSize() / 2)])
                }
                NxButton {
                    text: "重置"; variant: "ghost"; size: "sm"
                    onClicked: { root.ops = ["pushBack:12", "pushBack:27", "pushBack:5", "pushFront:8", "insertAt:2:19", "move:0:4"]; root.rebuild(false) }
                }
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
                    var a = root.frame.a
                    var b = root.frame.b

                    ctx.fillStyle = Qt.rgba(root.c.text.r, root.c.text.g, root.c.text.b, 0.85)
                    ctx.font = "13px " + Theme.fontFamily
                    ctx.fillText(root.frame.text || "", 0, 16)

                    if (n === 0) {
                        ctx.fillStyle = root.c.textMuted
                        ctx.font = "13px " + Theme.fontFamily
                        ctx.fillText("链表为空（head = tail = null）", 0, 54)
                        return
                    }

                    var nodeW = 82, nodeH = 50, gap = 34
                    var perRow = Math.max(1, Math.floor((width + gap) / (nodeW + gap)))
                    var rows = Math.ceil(n / perRow)
                    var rowH = nodeH + 58
                    var startY = 46 + Math.max(0, (height - 60 - rows * rowH) / 2)

                    function pos(i) {
                        var r = Math.floor(i / perRow)
                        var c2 = i % perRow
                        return { x: c2 * (nodeW + gap), y: startY + r * rowH }
                    }

                    // 连接箭头
                    for (var i = 0; i + 1 < n; ++i) {
                        var p1 = pos(i), p2 = pos(i + 1)
                        var x1 = p1.x + nodeW, y1 = p1.y + nodeH / 2
                        var x2 = p2.x, y2 = p2.y + nodeH / 2
                        if (Math.floor(i / perRow) !== Math.floor((i + 1) / perRow)) {
                            y1 = p1.y + nodeH
                            x1 = p1.x + nodeW / 2
                            x2 = p2.x + nodeW / 2
                            y2 = p2.y
                        }
                        ctx.strokeStyle = Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.75)
                        ctx.lineWidth = 1.8
                        ctx.beginPath()
                        ctx.moveTo(x1, y1); ctx.lineTo(x2, y2)
                        ctx.stroke()
                        // 箭头
                        ctx.fillStyle = root.c.accent
                        var ang = Math.atan2(y2 - y1, x2 - x1)
                        ctx.beginPath()
                        ctx.moveTo(x2, y2)
                        ctx.lineTo(x2 - 9 * Math.cos(ang - 0.4), y2 - 9 * Math.sin(ang - 0.4))
                        ctx.lineTo(x2 - 9 * Math.cos(ang + 0.4), y2 - 9 * Math.sin(ang + 0.4))
                        ctx.closePath()
                        ctx.fill()
                        // prev 反向箭头（细虚线）
                        ctx.strokeStyle = Qt.rgba(root.c.purple.r, root.c.purple.g, root.c.purple.b, 0.5)
                        ctx.beginPath()
                        ctx.moveTo(x2 - (x2 - x1) * 0.16, y2 - (y2 - y1) * 0.16 + 5)
                        ctx.lineTo(x1 + (x2 - x1) * 0.16, y1 + (y2 - y1) * 0.16 + 5)
                        ctx.stroke()
                    }

                    for (var k = 0; k < n; ++k) {
                        var p = pos(k)
                        var isA = (k === a), isB = (k === b)
                        var fill = Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.10)
                        var stroke = root.c.borderStrong
                        if (isA) { fill = Qt.rgba(root.c.warning.r, root.c.warning.g, root.c.warning.b, 0.24); stroke = root.c.warning }
                        if (isB) { fill = Qt.rgba(root.c.accentAlt.r, root.c.accentAlt.g, root.c.accentAlt.b, 0.24); stroke = root.c.accentAlt }
                        // 节点框（三段：prev | value | next）
                        ctx.fillStyle = fill
                        ctx.strokeStyle = stroke
                        ctx.lineWidth = (isA || isB) ? 2.2 : 1.2
                        ctx.beginPath()
                        ctx.moveTo(p.x + 9, p.y)
                        ctx.lineTo(p.x + nodeW - 9, p.y)
                        ctx.quadraticCurveTo(p.x + nodeW, p.y, p.x + nodeW, p.y + 9)
                        ctx.lineTo(p.x + nodeW, p.y + nodeH - 9)
                        ctx.quadraticCurveTo(p.x + nodeW, p.y + nodeH, p.x + nodeW - 9, p.y + nodeH)
                        ctx.lineTo(p.x + 9, p.y + nodeH)
                        ctx.quadraticCurveTo(p.x, p.y + nodeH, p.x, p.y + nodeH - 9)
                        ctx.lineTo(p.x, p.y + 9)
                        ctx.quadraticCurveTo(p.x, p.y, p.x + 9, p.y)
                        ctx.closePath()
                        ctx.fill(); ctx.stroke()
                        // 分隔线
                        ctx.strokeStyle = Qt.rgba(root.c.borderStrong.r, root.c.borderStrong.g, root.c.borderStrong.b, 0.6)
                        ctx.lineWidth = 1
                        ctx.beginPath()
                        ctx.moveTo(p.x + 20, p.y); ctx.lineTo(p.x + 20, p.y + nodeH)
                        ctx.moveTo(p.x + nodeW - 20, p.y); ctx.lineTo(p.x + nodeW - 20, p.y + nodeH)
                        ctx.stroke()
                        // 指针点
                        ctx.fillStyle = root.c.purple
                        ctx.beginPath(); ctx.arc(p.x + 10, p.y + nodeH / 2, 3.2, 0, Math.PI * 2); ctx.fill()
                        ctx.fillStyle = root.c.accent
                        ctx.beginPath(); ctx.arc(p.x + nodeW - 10, p.y + nodeH / 2, 3.2, 0, Math.PI * 2); ctx.fill()
                        // 值
                        ctx.fillStyle = root.c.text
                        ctx.font = "600 14px " + Theme.monoFamily
                        ctx.textAlign = "center"
                        ctx.textBaseline = "middle"
                        ctx.fillText(String(arr[k]), p.x + nodeW / 2, p.y + nodeH / 2)
                        ctx.textBaseline = "alphabetic"
                        // 下标
                        ctx.fillStyle = root.c.textMuted
                        ctx.font = "10px " + Theme.monoFamily
                        ctx.fillText("[" + k + "]", p.x + nodeW / 2, p.y + nodeH + 14)
                        if (k === 0) {
                            ctx.fillStyle = root.c.accent
                            ctx.fillText("head", p.x + 4, p.y - 6)
                        }
                        if (k === n - 1) {
                            ctx.fillStyle = root.c.accentAlt
                            ctx.fillText("tail", p.x + nodeW - 26, p.y - 6)
                        }
                        ctx.textAlign = "left"
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            NxStat { Layout.preferredWidth: 140; compact: true; label: "链表长度"; value: String(root.arr.length); glyph: "⇄"; tint: root.c.accent }
            NxStat {
                Layout.preferredWidth: 170; compact: true
                label: "本次查找比较"; value: String(root.frame.comparisons || 0); glyph: "⌕"; tint: root.c.info
                sub: "顺序查找从 head 起遍历"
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
                    Text { text: "复杂度（节点由 new/delete 单独管理）"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 11 }
                    Text {
                        text: "头/尾插删 O(1) · 按下标插删/移动 O(min(i, n−i)) · 查找/遍历/反转 O(n) · 空间 O(n)"
                        color: root.c.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    Text {
                        text: "业务应用：传输任务动态管理、最近连接设备（链表头最新）、传输历史记录"
                        color: root.c.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                    }
                }
            }
        }
    }
}
