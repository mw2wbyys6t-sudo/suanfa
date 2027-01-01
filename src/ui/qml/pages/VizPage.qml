import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

Item {
    id: page
    readonly property var c: Theme.colors
    property string tab: "sort"

    readonly property var tabs: [
        { key: "sort", label: "排序算法", sub: "插入 / 快速 / 归并", glyph: "≡" },
        { key: "search", label: "查找算法", sub: "顺序 / 二分 / 哈希", glyph: "⌕" },
        { key: "heap", label: "优先队列调度", sub: "二叉堆 + 等待老化", glyph: "▥" },
        { key: "list", label: "双向链表", sub: "插入 / 删除 / 移动", glyph: "⇄" },
        { key: "stack", label: "顺序栈", sub: "入栈 / 出栈 / 容量", glyph: "▤" },
        { key: "queue", label: "循环队列", sub: "环形缓冲回绕", glyph: "▭" },
        { key: "tree", label: "目录多叉树", sub: "DFS / BFS 遍历", glyph: "▣" },
        { key: "merkle", label: "Merkle 树", sub: "构建 / 证明 / 损坏定位", glyph: "❖" },
        { key: "graph", label: "设备拓扑图", sub: "邻接表 + Dijkstra", glyph: "◈" },
        { key: "bitmap", label: "分块位图", sub: "断点续传实时状态", glyph: "▦" },
        { key: "live", label: "实时算法事件", sub: "订阅 EventBus（节流采样）", glyph: "≈" },
        { key: "complexity", label: "复杂度速查表", sub: "时间复杂度与空间复杂度", glyph: "Σ" }
    ]

    function openTab(t) {
        for (var i = 0; i < tabs.length; ++i) {
            if (tabs[i].key === t) { tab = t; return }
        }
        tab = "sort"
    }
    function sourceFor(t) {
        switch (t) {
        case "sort": return "../viz/SortViz.qml"
        case "search": return "../viz/SearchViz.qml"
        case "heap": return "../viz/HeapViz.qml"
        case "list": return "../viz/ListViz.qml"
        case "stack": return "../viz/StackViz.qml"
        case "queue": return "../viz/QueueViz.qml"
        case "tree": return "../viz/TreeViz.qml"
        case "merkle": return "../viz/MerkleViz.qml"
        case "graph": return "../viz/GraphViz.qml"
        case "bitmap": return "../viz/BitmapViz.qml"
        case "live": return "../viz/LiveViz.qml"
        case "complexity": return "../viz/ComplexityViz.qml"
        }
        return "../viz/SortViz.qml"
    }

    RowLayout {
        anchors.fill: parent
        spacing: 16

        // 左侧目录
        Rectangle {
            Layout.preferredWidth: 204
            Layout.fillHeight: true
            radius: 18
            color: page.c.surface
            border.width: 1
            border.color: page.c.border

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 3

                Text {
                    text: "可视化模块"
                    color: page.c.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    Layout.leftMargin: 8
                    Layout.topMargin: 4
                    Layout.bottomMargin: 4
                }
                Repeater {
                    model: page.tabs
                    Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredHeight: 46
                        radius: 11
                        color: page.tab === modelData.key ? page.c.accentSoft
                                                          : (tabMouse.containsMouse ? page.c.surfaceHover : "transparent")
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 8
                            spacing: 9
                            Text {
                                text: modelData.glyph
                                font.pixelSize: 14
                                color: page.tab === modelData.key ? page.c.accent : page.c.textMuted
                                Layout.preferredWidth: 18
                                horizontalAlignment: Text.AlignHCenter
                            }
                            ColumnLayout {
                                spacing: 0
                                Layout.fillWidth: true
                                Text {
                                    text: modelData.label
                                    color: page.tab === modelData.key ? page.c.text : page.c.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    font.weight: page.tab === modelData.key ? Font.DemiBold : Font.Normal
                                }
                                Text {
                                    text: modelData.sub
                                    color: page.c.textMuted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 10
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }
                        }
                        MouseArea {
                            id: tabMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: page.tab = modelData.key
                        }
                    }
                }
                Item { Layout.fillHeight: true }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 58
                    radius: 11
                    color: page.c.surfaceAlt
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 9
                        spacing: 1
                        Text {
                            text: "真实事件驱动"
                            color: page.c.textSecondary
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: "所有帧均由自研算法真实执行产生，非预置动画"
                            color: page.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
            }
        }

        // 右侧内容
        Loader {
            id: vizLoader
            Layout.fillWidth: true
            Layout.fillHeight: true
            source: page.sourceFor(page.tab)
            onLoaded: {
                if (item && item.hasOwnProperty("active")) item.active = true
            }
        }
    }
}
