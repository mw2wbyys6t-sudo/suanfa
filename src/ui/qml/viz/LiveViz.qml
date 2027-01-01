import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// 实时算法事件流：订阅引擎 EventBus（按类别节流采样）
Item {
    id: root
    readonly property var c: Theme.colors
    readonly property var events: Viz.liveEvents
    readonly property var catColors: ({
        list: Theme.colors.info, queue: Theme.colors.purple, heap: Theme.colors.orange,
        stack: Theme.colors.accentAlt, hash: Theme.colors.pink, search: Theme.colors.warning,
        sort: Theme.colors.accent, tree: Theme.colors.success, merkle: Theme.colors.purple,
        bitmap: Theme.colors.accent, graph: Theme.colors.info, sched: Theme.colors.orange
    })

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
                spacing: 12
                Text {
                    text: "实时算法事件流  ·  EventBus"
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                NxBadge {
                    text: "最近 " + root.events.length + " 条"
                    kind: root.events.length > 0 ? "accent" : "muted"
                    dot: root.events.length > 0
                }
                Item { Layout.fillWidth: true }
                Text { text: "采样节流（40ms/类别）"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 12 }
                NxToggle { checked: Viz.sampling; onToggled: (v) => Viz.sampling = v }
                NxButton { text: "清空"; variant: "ghost"; size: "sm"; onClicked: Viz.clearLive() }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 18
                color: root.c.surface
                border.width: 1
                border.color: root.c.border
                clip: true

                Text {
                    anchors.centerIn: parent
                    visible: root.events.length === 0
                    text: "暂无实时事件\n\n在其它可视化面板执行一次算法，或进行一次真实文件传输，\n这里将实时显示调度 / 位图 / 哈希 / 堆等算法事件"
                    color: root.c.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignHCenter
                    lineHeight: 1.5
                }

                ListView {
                    id: list
                    anchors.fill: parent
                    anchors.margins: 12
                    visible: root.events.length > 0
                    clip: true
                    spacing: 4
                    model: root.events
                    verticalLayoutDirection: ListView.BottomToTop
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        width: list.width
                        height: 30
                        radius: 9
                        color: index % 2 === 0 ? "transparent" : Qt.rgba(root.c.surfaceAlt.r, root.c.surfaceAlt.g, root.c.surfaceAlt.b, 0.5)
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8
                            Rectangle {
                                width: 6; height: 6; radius: 3
                                color: root.catColors[modelData.cat] || root.c.accent
                            }
                            Text {
                                text: modelData.cat
                                color: root.catColors[modelData.cat] || root.c.accent
                                font.family: Theme.monoFamily
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                                Layout.preferredWidth: 56
                            }
                            Text {
                                text: modelData.text
                                color: root.c.textSecondary
                                font.family: Theme.monoFamily
                                font.pixelSize: 12
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.preferredWidth: 268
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
                        anchors.margins: 14
                        spacing: 6
                        Text { text: "事件类别"; color: root.c.text; font.family: Theme.fontFamily; font.pixelSize: 13; font.weight: Font.DemiBold }
                        Repeater {
                            model: [
                                { key: "sort", label: "排序比较 / 交换" },
                                { key: "search", label: "查找探测" },
                                { key: "heap", label: "二叉堆上浮 / 下沉 / 交换" },
                                { key: "list", label: "链表插入 / 删除 / 移动" },
                                { key: "stack", label: "栈入栈 / 出栈" },
                                { key: "queue", label: "队列入队 / 出队" },
                                { key: "hash", label: "哈希桶探测 / 冲突 / 扩容" },
                                { key: "tree", label: "目录树遍历访问" },
                                { key: "bitmap", label: "分块位图置位" },
                                { key: "sched", label: "调度入队 / 启动 / 重试" },
                                { key: "graph", label: "拓扑加边 / Dijkstra" }
                            ]
                            RowLayout {
                                required property var modelData
                                spacing: 8
                                Rectangle { width: 8; height: 8; radius: 4; color: root.catColors[modelData.key] || root.c.accent }
                                Text { text: modelData.label; color: root.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 12 }
                            }
                        }
                        Item { Layout.fillHeight: true }
                        Text {
                            text: "EventBus 对高频类别按最小间隔节流采样，可视化不会拖慢真实传输；单步回放使用独立的 Tracer 全量记录，不受节流影响。"
                            color: root.c.textMuted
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
