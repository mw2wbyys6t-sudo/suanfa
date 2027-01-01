import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// 多叉目录树遍历可视化（DFS / BFS）
Item {
    id: root
    readonly property var c: Theme.colors
    property string mode: "dfs"
    property var trace: ({})
    property var frames: trace.frames || []
    property var nodes: trace.nodes || []
    property int step: 0
    property bool playing: false
    property real speed: 1.0
    readonly property var frame: (step >= 0 && step < frames.length) ? frames[step] : ({ relPath: "", name: "", depth: 0, isDir: true })

    function rebuild() {
        playing = false
        trace = Viz.treeTrace(mode)
        step = 0
    }
    function visitIndex(path) {
        for (var i = 0; i < frames.length; ++i) {
            if (frames[i].relPath === path) return i
        }
        return -1
    }
    Component.onCompleted: rebuild()
    onModeChanged: rebuild()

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
                    text: "文件目录多叉树  ·  自研 FileTree"
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                NxBadge {
                    text: root.trace.source === "real" ? "数据来源：真实接收目录" : "数据来源：内置示例目录"
                    kind: root.trace.source === "real" ? "success" : "info"
                }
                Row {
                    spacing: 4
                    Repeater {
                        model: [{ label: "DFS 深度优先（显式栈）", value: "dfs" }, { label: "BFS 广度优先（队列）", value: "bfs" }]
                        Rectangle {
                            required property var modelData
                            width: 168; height: 34; radius: 10
                            color: root.mode === modelData.value ? root.c.accentSoft : "transparent"
                            border.width: 1
                            border.color: root.mode === modelData.value ? root.c.accent : root.c.border
                            Text {
                                anchors.centerIn: parent
                                text: modelData.label
                                color: root.mode === modelData.value ? root.c.accent : root.c.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                            }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.mode = modelData.value }
                        }
                    }
                }
                NxButton { text: "重建目录树"; icon: "⟳"; variant: "soft"; size: "sm"; onClicked: root.rebuild() }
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
            Layout.minimumHeight: 240
            radius: 18
            color: root.c.surface
            border.width: 1
            border.color: root.c.border
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 8
                RowLayout {
                    spacing: 10
                    Text {
                        text: "第 " + (root.step + 1) + " 个访问节点："
                        color: root.c.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                    }
                    NxBadge {
                        text: (root.frame.relPath === "/" ? "接收目录（根）" : root.frame.relPath) + (root.frame.isDir ? "  ·  目录" : "  ·  文件")
                        kind: root.mode === "dfs" ? "accent" : "purple"
                        dot: true
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        text: "节点 " + (root.trace.nodeCount || 0) + " 个 · 文件 " + (root.trace.fileCount || 0) + " 个"
                        color: root.c.textMuted
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                    }
                }
                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    Column {
                        width: parent.width
                        spacing: 3
                        Repeater {
                            model: root.nodes
                            Rectangle {
                                required property var modelData
                                readonly property int order: root.visitIndex(modelData.relPath)
                                width: parent.width
                                height: 36
                                radius: 9
                                color: order === root.step ? Qt.rgba(root.c.warning.r, root.c.warning.g, root.c.warning.b, 0.20)
                                                           : (order >= 0 && order <= root.step ? root.c.surfaceAlt : "transparent")
                                border.width: order === root.step ? 1 : 0
                                border.color: root.c.warning
                                Row {
                                    anchors.verticalCenter: parent.verticalCenter
                                    x: 10 + modelData.depth * 20
                                    spacing: 8
                                    Rectangle {
                                        width: 24; height: 20; radius: 6
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: (order >= 0 && order <= root.step) ? Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.18) : "transparent"
                                        Text {
                                            anchors.centerIn: parent
                                            text: order >= 0 && order <= root.step ? String(order + 1) : "·"
                                            color: order >= 0 && order <= root.step ? root.c.accent : root.c.textMuted
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 10
                                        }
                                    }
                                    Text {
                                        text: modelData.isDir ? "▣" : "▤"
                                        color: modelData.isDir ? root.c.accent : root.c.textSecondary
                                        font.pixelSize: 13
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Text {
                                        text: modelData.name
                                        color: (order >= 0 && order <= root.step) ? root.c.text : root.c.textMuted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 13
                                        font.weight: modelData.isDir ? Font.DemiBold : Font.Normal
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Text {
                                        text: modelData.isDir ? "" : ("· " + Math.max(1, Math.round(modelData.size / 102.4) / 10) + " KB")
                                        color: root.c.textMuted
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 11
                                        anchors.verticalCenter: parent.verticalCenter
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
            implicitHeight: 70
            radius: 15
            color: root.c.surfaceAlt
            border.width: 1
            border.color: root.c.border
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 16
                Text {
                    text: "复杂度：DFS / BFS 遍历 O(n) · 目录大小递归统计 O(n) · 序列化/反序列化 O(n) · 空间 O(n)"
                    color: root.c.textSecondary
                    font.family: Theme.monoFamily
                    font.pixelSize: 11
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                }
                Text {
                    text: "目录总大小 " + (Math.round(root.trace.totalSize / 1024 * 10) / 10) + " KB\n文件夹传输清单即本树序列化结果（含空目录）"
                    color: root.c.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    horizontalAlignment: Text.AlignRight
                }
            }
        }
    }
}
