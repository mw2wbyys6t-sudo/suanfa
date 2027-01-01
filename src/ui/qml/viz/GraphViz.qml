import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// 设备拓扑图（邻接表）与 Dijkstra 最短路径可视化
Item {
    id: root
    readonly property var c: Theme.colors
    property var snapshot: ({ nodes: [], edges: [], selfId: "" })
    property var trace: ({ ok: false })
    property var frames: trace.frames || []
    property int step: 0
    property bool playing: false
    property real speed: 1.0
    property string fromId: ""
    property string toId: ""
    property bool ready: false
    readonly property var nodes: snapshot.nodes || []
    readonly property var edges: snapshot.edges || []
    readonly property var frame: (step >= 0 && step < frames.length) ? frames[step] : ({ op: "done", a: -1, b: -1, dist: 0 })

    function reload() {
        snapshot = Viz.graphSnapshot()
        var ids = (snapshot.nodes || []).map(function (n) { return n.id })
        if (ids.indexOf(fromId) < 0) fromId = snapshot.selfId || (ids.length > 0 ? ids[0] : "")
        if (ids.indexOf(toId) < 0 || toId === fromId) {
            var pick = ""
            for (var i = 0; i < ids.length; ++i) if (ids[i] !== fromId) { pick = ids[i]; break }
            toId = pick
        }
        compute()
    }
    function compute() {
        playing = false
        step = 0
        if (fromId.length === 0 || toId.length === 0 || fromId === toId) {
            trace = ({ ok: false, error: "需要至少两个已连接设备" })
            return
        }
        trace = Viz.graphTrace(fromId, toId)
    }
    function nodeLabel(id) {
        for (var i = 0; i < nodes.length; ++i) if (nodes[i].id === id) return nodes[i].label
        return id.substring(0, 8)
    }
    // 截至当前 step 已确定的顶点 / 松弛过的边
    function settledSet() {
        var s = {}
        s[fromId] = true
        for (var i = 0; i <= step && i < frames.length; ++i) {
            var f = frames[i]
            if (f.op === "settle" && f.aLabel) s[f.aLabel] = true
        }
        return s
    }
    function distOf(label) {
        var d = null
        for (var i = 0; i <= step && i < frames.length; ++i) {
            var f = frames[i]
            if (f.op === "init") d = 0
            if (f.op === "relax" && f.bLabel === label) d = f.dist
        }
        return d
    }
    function onPath(idA, idB) {
        var p = trace.path || []
        for (var i = 0; i + 1 < p.length; ++i) {
            if ((p[i].id === idA && p[i + 1].id === idB) || (p[i].id === idB && p[i + 1].id === idA)) return true
        }
        return false
    }

    Component.onCompleted: { ready = true; reload() }
    Connections {
        target: App
        function onDevicesChanged() { if (root.ready) root.reload() }
    }

    Timer {
        interval: Math.max(50, 420 / root.speed)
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
                    text: "设备拓扑图  ·  邻接表 + Dijkstra"
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }
                Text { text: "起点"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 12 }
                NxSelect {
                    implicitWidth: 140; controlHeight: 34
                    options: (root.snapshot.nodes || []).map(function (n) { return { label: n.label + (n.isSelf ? "（本机）" : ""), value: n.id } })
                    value: root.fromId
                    onPicked: (v) => { root.fromId = v; root.compute() }
                }
                Text { text: "终点"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 12 }
                NxSelect {
                    implicitWidth: 140; controlHeight: 34
                    options: (root.snapshot.nodes || []).map(function (n) { return { label: n.label + (n.isSelf ? "（本机）" : ""), value: n.id } })
                    value: root.toId
                    onPicked: (v) => { root.toId = v; root.compute() }
                }
                NxButton { text: "计算最短路径"; icon: "⟳"; variant: "primary"; size: "sm"; onClicked: root.reload() }
            }
        }

        NxPlayerBar {
            Layout.fillWidth: true
            visible: root.frames.length > 0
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
                Layout.minimumWidth: 460
                Layout.minimumHeight: 260
                radius: 18
                color: root.c.surface
                border.width: 1
                border.color: root.c.border
                clip: true

                NxEmptyState {
                    anchors.fill: parent
                    visible: root.nodes.length < 2
                    glyph: "◈"
                    title: "拓扑图暂无足够顶点"
                    description: "顶点来自已发现的设备，边只在真实 TLS 握手成功并验证后建立。请在「设备中心」连接至少一台设备后回到这里，即可看到拓扑并计算最短路径。"
                }

                Canvas {
                    id: canvas
                    anchors.fill: parent
                    anchors.margins: 18
                    visible: root.nodes.length >= 2
                    property var snap: root.snapshot
                    property var trace: root.trace
                    property int step: root.step
                    onSnapChanged: requestPaint()
                    onTraceChanged: requestPaint()
                    onStepChanged: requestPaint()
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()

                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.reset()
                        var nodes = root.nodes
                        var edges = root.edges
                        var n = nodes.length
                        if (n < 2) return
                        var settled = root.settledSet()
                        var f = root.frame

                        // 布局：本机在中心，其余均匀分布在圆周上
                        var cx = width / 2, cy = height / 2 + 12
                        var R = Math.min(width, height) / 2 - 70
                        var pos = []
                        var others = 0
                        for (var i = 0; i < n; ++i) if (!nodes[i].isSelf) ++others
                        var oi = 0
                        for (var k = 0; k < n; ++k) {
                            if (nodes[k].isSelf) pos.push({ x: cx, y: cy })
                            else {
                                var ang = -Math.PI / 2 + (oi * 2 * Math.PI / Math.max(1, others))
                                pos.push({ x: cx + R * Math.cos(ang), y: cy + R * Math.sin(ang) })
                                ++oi
                            }
                        }
                        function indexOfId(id) {
                            for (var j = 0; j < n; ++j) if (nodes[j].id === id) return j
                            return -1
                        }
                        // 边
                        for (var e = 0; e < edges.length; ++e) {
                            var a = indexOfId(edges[e].from), b = indexOfId(edges[e].to)
                            if (a < 0 || b < 0) continue
                            var onP = root.onPath(edges[e].from, edges[e].to)
                            var isRelax = (f.op === "relax" && ((f.aLabel === nodes[a].label && f.bLabel === nodes[b].label) || (f.aLabel === nodes[b].label && f.bLabel === nodes[a].label)))
                            ctx.strokeStyle = isRelax ? root.c.warning : (onP ? root.c.accent : Qt.rgba(root.c.borderStrong.r, root.c.borderStrong.g, root.c.borderStrong.b, 0.85))
                            ctx.lineWidth = isRelax ? 3 : (onP ? 3 : 1.4)
                            ctx.beginPath(); ctx.moveTo(pos[a].x, pos[a].y); ctx.lineTo(pos[b].x, pos[b].y); ctx.stroke()
                            // 权重标签
                            var mx = (pos[a].x + pos[b].x) / 2, my = (pos[a].y + pos[b].y) / 2
                            ctx.fillStyle = isRelax ? root.c.warning : root.c.textMuted
                            ctx.font = "10px " + Theme.monoFamily
                            ctx.textAlign = "center"
                            ctx.fillText(edges[e].weight.toFixed(1), mx, my - 5)
                        }
                        // 顶点
                        for (var v = 0; v < n; ++v) {
                            var isSelf = nodes[v].isSelf
                            var isSettled = settled[nodes[v].label] === true
                            var isCurrent = (f.op === "settle" && f.aLabel === nodes[v].label)
                            var rad = isSelf ? 30 : 26
                            ctx.fillStyle = isCurrent ? Qt.rgba(root.c.warning.r, root.c.warning.g, root.c.warning.b, 0.32)
                                                     : (isSettled ? Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.26)
                                                                  : Qt.rgba(root.c.surfaceAlt.r, root.c.surfaceAlt.g, root.c.surfaceAlt.b, 0.95))
                            ctx.strokeStyle = isCurrent ? root.c.warning : (isSelf ? root.c.accentAlt : (isSettled ? root.c.accent : root.c.borderStrong))
                            ctx.lineWidth = isSelf || isCurrent || isSettled ? 2.4 : 1.3
                            ctx.beginPath(); ctx.arc(pos[v].x, pos[v].y, rad, 0, Math.PI * 2); ctx.fill(); ctx.stroke()
                            ctx.fillStyle = root.c.text
                            ctx.font = "600 11px " + Theme.fontFamily
                            ctx.textAlign = "center"
                            ctx.textBaseline = "middle"
                            var nm = nodes[v].label
                            ctx.fillText(nm.length > 6 ? nm.substring(0, 6) + "…" : nm, pos[v].x, pos[v].y - 4)
                            var dv = root.distOf(nodes[v].label)
                            ctx.fillStyle = dv !== null ? root.c.accent : root.c.textMuted
                            ctx.font = "10px " + Theme.monoFamily
                            ctx.fillText(dv !== null ? ("d=" + dv.toFixed(1)) : ("rtt " + (nodes[v].latencyMs > 0 ? nodes[v].latencyMs : "-")), pos[v].x, pos[v].y + 10)
                            ctx.textBaseline = "alphabetic"
                        }
                        ctx.textAlign = "left"
                        // 底部提示
                        ctx.fillStyle = Qt.rgba(root.c.text.r, root.c.text.g, root.c.text.b, 0.78)
                        ctx.font = "12px " + Theme.fontFamily
                        var tip = ""
                        if (f.op === "init") tip = "初始化：起点 " + f.aLabel + " 距离 0，其余为 ∞"
                        else if (f.op === "settle") tip = "确定最短距离：" + f.aLabel + "（d=" + f.dist.toFixed(2) + "，第 " + f.settled + " 个）"
                        else if (f.op === "relax") tip = "松弛边 " + f.aLabel + " → " + f.bLabel + "  →  新距离 " + f.dist.toFixed(2)
                        else if (f.op === "skip") tip = "边 " + f.aLabel + " → " + f.bLabel + " 未产生更短距离"
                        else if (f.op === "path") tip = "回溯最短路径：" + f.aLabel
                        else tip = root.trace.found ? ("最短路径代价 " + (root.trace.distance || 0).toFixed(2)) : "目标不可达"
                        ctx.fillText(tip, 0, 14)
                    }
                }
            }

            // 右侧结果
            ColumnLayout {
                Layout.preferredWidth: 258
                Layout.maximumWidth: 262
                Layout.minimumWidth: 258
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
                        Text { text: "最短路径结果"; color: root.c.text; font.family: Theme.fontFamily; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Text {
                            visible: root.trace.ok === true
                            text: root.trace.found ? ("总代价 " + (root.trace.distance || 0).toFixed(2)) : "目标不可达"
                            color: root.trace.found ? root.c.accent : root.c.warning
                            font.family: Theme.monoFamily
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                        // 路径（以文本芯片呈现）
                        Flow {
                            Layout.fillWidth: true
                            spacing: 4
                            Repeater {
                                model: root.trace.path || []
                                Rectangle {
                                    required property var modelData
                                    implicitHeight: 26
                                    implicitWidth: pText.implicitWidth + 16
                                    radius: 8
                                    color: Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.16)
                                    border.width: 1; border.color: Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.5)
                                    Text {
                                        id: pText
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: root.c.text
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                    }
                                }
                            }
                        }
                        Text {
                            visible: root.trace.ok === true && root.trace.found === true
                            text: "→ 箭头顺序即路径（自起点到终点）"
                            color: root.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                        }
                        Rectangle { Layout.fillWidth: true; height: 1; color: root.c.border }
                        Text {
                            text: "Dijkstra 统计"
                            color: root.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                        }
                        Text {
                            text: "已确定顶点 " + (root.trace.settled || 0) + " 个\n成功松弛 " + (root.trace.relaxations || 0) + " 次\n边比较 " + (root.trace.comparisons || 0) + " 次"
                            color: root.c.textSecondary
                            font.family: Theme.monoFamily
                            font.pixelSize: 11
                            lineHeight: 1.35
                        }
                        Rectangle { Layout.fillWidth: true; height: 1; color: root.c.border }
                        Text {
                            text: "顶点 " + root.nodes.length + " 个 · 已验证边 " + root.edges.length + " 条\n边权重 = RTT(ms) + 1000 / 带宽(Mbps)"
                            color: root.c.textSecondary
                            font.family: Theme.monoFamily
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 118
                    radius: 16
                    color: root.c.surfaceAlt
                    border.width: 1
                    border.color: root.c.border
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 3
                        Text { text: "客观说明"; color: root.c.text; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold }
                        Text {
                            text: root.trace.note || "边仅在真实 TLS 握手成功后建立，权重由实测 RTT 与估算带宽换算；Dijkstra 用于后续中继传输的路径规划，本版本未实现多跳数据转发。"
                            color: root.c.textSecondary
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                            lineHeight: 1.3
                        }
                    }
                }
            }
        }
    }
}
