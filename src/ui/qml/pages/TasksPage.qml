import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"

Item {
    id: page
    readonly property var c: Theme.colors
    property string filter: "all"
    readonly property var allTasks: App.tasks
    readonly property var filtered: {
        var out = []
        for (var i = 0; i < allTasks.length; ++i) {
            var t = allTasks[i]
            var keep = true
            if (filter === "sending") keep = t.direction === 0
            else if (filter === "receiving") keep = t.direction === 1
            else if (filter === "waiting") keep = t.state === 0 || t.state === 1 || t.state === 2
            else if (filter === "paused") keep = t.state === 4
            else if (filter === "preparing") keep = t.state === 5
            if (keep) out.push(t)
        }
        return out
    }
    readonly property var chips: [
        { key: "all", label: "全部" },
        { key: "sending", label: "正在发送" },
        { key: "receiving", label: "正在接收" },
        { key: "waiting", label: "等待 / 准备" },
        { key: "paused", label: "已暂停" },
        { key: "preparing", label: "校验中" }
    ]
    readonly property int waitingCount: {
        var n = 0
        for (var i = 0; i < allTasks.length; ++i) {
            var s = allTasks[i].state
            if (s === 0 || s === 1 || s === 2) ++n
        }
        return n
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 14

        // 调度指标
        RowLayout {
            Layout.fillWidth: true
            spacing: 14
            NxStat {
                Layout.fillWidth: true
                label: "正在传输"; value: String(App.overview.activeTasks - page.waitingCount > 0 ? App.overview.activeTasks - page.waitingCount : 0)
                glyph: "⇅"; tint: page.c.accent; sub: "实时速度 " + App.overview.totalSpeedText
            }
            NxStat {
                Layout.fillWidth: true
                label: "并发槽位"; value: Math.min(App.overview.activeTasks, App.maxConcurrent) + " / " + App.maxConcurrent
                glyph: "▥"; tint: page.c.info; sub: "超出部分按优先级在堆中等待"
            }
            NxStat {
                Layout.fillWidth: true
                label: "等待队列"; value: String(page.waitingCount)
                glyph: "◷"; tint: page.c.orange; sub: "等待越久有效优先级越高"
            }
            NxStat {
                Layout.fillWidth: true
                label: "已暂停"; value: String(App.overview.pausedTasks)
                glyph: "⏸"; tint: page.c.warning; sub: "重连后自动续传"
            }
        }

        // 筛选栏
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Repeater {
                model: page.chips
                Rectangle {
                    required property var modelData
                    implicitHeight: 32
                    implicitWidth: chipText.implicitWidth + 24
                    radius: 16
                    color: page.filter === modelData.key ? page.c.accentSoft
                                                         : (chipMouse.containsMouse ? page.c.surfaceHover : page.c.surface)
                    border.width: 1
                    border.color: page.filter === modelData.key ? Qt.rgba(page.c.accent.r, page.c.accent.g, page.c.accent.b, 0.5) : page.c.border
                    Text {
                        id: chipText
                        anchors.centerIn: parent
                        text: modelData.label
                        color: page.filter === modelData.key ? page.c.accent : page.c.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        font.weight: page.filter === modelData.key ? Font.DemiBold : Font.Normal
                    }
                    MouseArea {
                        id: chipMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: page.filter = modelData.key
                    }
                }
            }
            Item { Layout.fillWidth: true }
            NxBadge {
                text: "调度：优先级 + 老化（每 10s +1 级，上限 +3）"
                kind: "purple"
            }
            NxButton {
                visible: page.allTasks.length > 0
                text: "取消全部"; variant: "danger"; size: "sm"
                onClicked: App.cancelAllTasks()
            }
        }

        // 任务列表
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            NxEmptyState {
                anchors.fill: parent
                visible: page.filtered.length === 0
                glyph: "☰"
                title: page.allTasks.length === 0 ? "当前没有传输任务" : "该分类下暂无任务"
                description: "在「文件传输」中添加文件或文件夹后，任务会出现在这里。你可以调整优先级、暂停、恢复或取消任意任务；应用重启或网络中断后，未完成的任务会保留断点，重新连接即可继续传输。"
            }

            ScrollView {
                anchors.fill: parent
                visible: page.filtered.length > 0
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ColumnLayout {
                    width: parent.width
                    spacing: 12
                    Repeater {
                        model: page.filtered
                        TaskRow {
                            required property var modelData
                            Layout.fillWidth: true
                            task: modelData
                            showPriority: true
                            onPauseClicked: App.pauseTask(modelData.taskId)
                            onResumeClicked: App.resumeTask(modelData.taskId)
                            onCancelClicked: App.cancelTask(modelData.taskId)
                            onPriorityPicked: (p) => App.setTaskPriority(modelData.taskId, p)
                        }
                    }
                }
            }
        }
    }
}
