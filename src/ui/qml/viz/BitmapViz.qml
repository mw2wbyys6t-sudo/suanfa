import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// 分块位图（断点续传核心）实时可视化
Item {
    id: root
    readonly property var c: Theme.colors
    property string taskId: ""
    property var snap: ({ ok: false })
    property var tasks: App.tasks
    readonly property var options: {
        var out = []
        for (var i = 0; i < App.tasks.length; ++i) {
            var t = App.tasks[i]
            out.push({ label: (t.direction === 0 ? "↑ " : "↓ ") + t.fileName + " · " + t.chunksDone + "/" + t.totalChunks, value: t.taskId })
        }
        return out
    }
    readonly property var bits: snap.ok ? (snap.bits || []) : []

    function refresh() {
        if (taskId.length === 0 || !options.some(function (o) { return o.value === taskId })) {
            taskId = options.length > 0 ? options[0].value : ""
        }
        if (taskId.length > 0) snap = Viz.bitmapSnapshot(taskId)
        else snap = ({ ok: false })
    }
    Component.onCompleted: refresh()
    Connections {
        target: App
        function onTasksChanged() { root.refresh() }
    }
    Timer {
        interval: 300
        running: true
        repeat: true
        onTriggered: if (root.taskId.length > 0) root.refresh()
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
                    text: "分块位图  ·  断点续传状态（每 bit 对应一个分块）"
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }
                NxSelect {
                    Layout.preferredWidth: 300
                    controlHeight: 34
                    options: root.options
                    value: root.taskId
                    visible: root.options.length > 0
                    onPicked: (v) => { root.taskId = v; root.refresh() }
                }
                NxButton { text: "刷新"; icon: "⟳"; variant: "soft"; size: "sm"; onClicked: root.refresh() }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            NxEmptyState {
                anchors.fill: parent
                visible: !root.snap.ok
                glyph: "▦"
                title: "当前没有进行中的传输任务"
                description: "发送或接收文件时，此面板会实时展示每个分块的接收状态：绿色位表示已成功落盘并通过 SHA-256 校验，灰色位表示缺失。断点续传时双方交换位图，只传输缺失分块。"
            }

            Rectangle {
                anchors.fill: parent
                visible: root.snap.ok
                radius: 18
                color: root.c.surface
                border.width: 1
                border.color: root.c.border
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 10

                    RowLayout {
                        spacing: 10
                        Text {
                            text: root.snap.fileName || ""
                            color: root.c.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            Layout.fillWidth: true
                            elide: Text.ElideMiddle
                        }
                        NxBadge { text: root.snap.stateName || ""; kind: "accent"; dot: true }
                        NxBadge { text: root.snap.direction === 0 ? "发送位图（已确认分块）" : "接收位图（已校验落盘分块）"; kind: "info" }
                    }

                    RowLayout {
                        spacing: 18
                        Text {
                            text: "已用分块 " + (root.snap.chunksDone || 0) + " / " + (root.snap.totalChunks || 0)
                            color: root.c.text
                            font.family: Theme.monoFamily
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: "已传 " + Math.round((root.snap.bytesDone || 0) / 1024) + " KB / " + Math.round((root.snap.size || 0) / 1024) + " KB"
                            color: root.c.textSecondary
                            font.family: Theme.monoFamily
                            font.pixelSize: 12
                        }
                        Text {
                            text: "分块大小 " + Math.round((root.snap.chunkSize || 0) / 1024) + " KB"
                            color: root.c.textSecondary
                            font.family: Theme.monoFamily
                            font.pixelSize: 12
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            visible: (root.snap.stride || 1) > 1
                            text: "位图较大：每格代表 " + (root.snap.stride || 1) + " 个分块（按任一已收即点亮）"
                            color: root.c.warning
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                        }
                    }

                    NxProgressBar {
                        Layout.fillWidth: true
                        value: (root.snap.totalChunks || 0) > 0 ? (root.snap.chunksDone || 0) / root.snap.totalChunks : 0
                        running: root.snap.state === 3
                        barHeight: 8
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 14
                        color: root.c.surfaceAlt
                        border.width: 1
                        border.color: root.c.border
                        clip: true

                        Canvas {
                            id: grid
                            anchors.fill: parent
                            anchors.margins: 12
                            property var bits: root.bits
                            onBitsChanged: requestPaint()
                            onWidthChanged: requestPaint()
                            onHeightChanged: requestPaint()

                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.reset()
                                var bits = root.bits
                                var n = bits.length
                                if (n === 0) {
                                    ctx.fillStyle = root.c.textMuted
                                    ctx.font = "13px " + Theme.fontFamily
                                    ctx.fillText("该文件为 0 字节（无分块）或位图尚未生成", 0, 24)
                                    return
                                }
                                var gap = 3
                                var cols = Math.max(1, Math.floor((width + gap) / 15))
                                var cell = Math.min(14, (width - (cols - 1) * gap) / cols)
                                var rows = Math.ceil(n / cols)
                                var gridH = rows * (cell + gap)
                                var startY = Math.max(0, (height - gridH) / 2)
                                for (var i = 0; i < n; ++i) {
                                    var r = Math.floor(i / cols), c2 = i % cols
                                    var x = c2 * (cell + gap) + (width - (cols * (cell + gap) - gap)) / 2
                                    var y = startY + r * (cell + gap)
                                    var on = bits[i] === 1
                                    ctx.fillStyle = on ? root.c.accent : Qt.rgba(root.c.borderStrong.r, root.c.borderStrong.g, root.c.borderStrong.b, 0.42)
                                    ctx.beginPath()
                                    ctx.moveTo(x + 3, y)
                                    ctx.lineTo(x + cell - 3, y)
                                    ctx.quadraticCurveTo(x + cell, y, x + cell, y + 3)
                                    ctx.lineTo(x + cell, y + cell - 3)
                                    ctx.quadraticCurveTo(x + cell, y + cell, x + cell - 3, y + cell)
                                    ctx.lineTo(x + 3, y + cell)
                                    ctx.quadraticCurveTo(x, y + cell, x, y + cell - 3)
                                    ctx.lineTo(x, y + 3)
                                    ctx.quadraticCurveTo(x, y, x + 3, y)
                                    ctx.closePath()
                                    ctx.fill()
                                }
                            }
                        }
                    }

                    RowLayout {
                        spacing: 16
                        Rectangle { width: 12; height: 12; radius: 3; color: root.c.accent }
                        Text { text: "已接收并通过校验"; color: root.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 12 }
                        Rectangle { width: 12; height: 12; radius: 3; color: root.c.borderStrong }
                        Text { text: "缺失（续传时重传）"; color: root.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 12 }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: "位图持久化到 SQLite；重启或重连后仅传输缺失位"
                            color: root.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                        }
                    }
                }
            }
        }
    }
}
