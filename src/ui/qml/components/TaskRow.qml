import QtQuick
import QtQuick.Layouts

// 传输任务卡片行（发送/接收中心与任务管理共用）
Rectangle {
    id: root
    property var task: ({})
    property bool showPriority: false
    signal pauseClicked()
    signal resumeClicked()
    signal cancelClicked()
    signal priorityPicked(int priority)

    readonly property var c: Theme.colors
    readonly property bool isSend: task.direction === 0
    readonly property bool active: task.state === 3 || task.state === 5 || task.state === 0 || task.state === 2
    readonly property bool paused: task.state === 4
    readonly property color kindColor: {
        switch (task.stateKind) {
        case "success": return c.success
        case "danger": return c.danger
        case "warning": return c.warning
        case "muted": return c.textMuted
        case "accent": return c.accent
        default: return c.info
        }
    }

    implicitHeight: content.implicitHeight + 28
    radius: 16
    color: c.surface
    border.width: 1
    border.color: c.border

    ColumnLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 14
        spacing: 10

        RowLayout {
            spacing: 12
            // 方向图标
            Rectangle {
                width: 38; height: 38; radius: 12
                color: Qt.rgba(root.kindColor.r, root.kindColor.g, root.kindColor.b, 0.14)
                Text {
                    anchors.centerIn: parent
                    text: root.isSend ? "↑" : "↓"
                    font.pixelSize: 18
                    font.weight: Font.Bold
                    color: root.kindColor
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3
                RowLayout {
                    spacing: 8
                    Text {
                        text: root.task.fileName || ""
                        color: root.c.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        elide: Text.ElideMiddle
                        Layout.maximumWidth: 420
                        Layout.fillWidth: true
                    }
                    NxBadge { text: root.task.stateName || ""; kind: root.task.stateKind || "info"; dot: root.active }
                }
                Text {
                    text: (root.isSend ? "发送至 " : "接收自 ") + (root.task.peerName || "未知设备")
                          + "  ·  " + (root.task.sizeText || "") + "  ·  分块 " + (root.task.chunksDone || 0)
                          + "/" + (root.task.totalChunks || 0)
                          + "  ·  优先级 " + (root.task.priorityName || "普通")
                    color: root.c.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
            // 操作按钮
            RowLayout {
                spacing: 6
                visible: root.task.state !== 6 && root.task.state !== 7 && root.task.state !== 8
                NxButton {
                    visible: root.active
                    text: "暂停"; variant: "outline"; size: "sm"
                    onClicked: root.pauseClicked()
                }
                NxButton {
                    visible: root.paused
                    text: root.task.resumable ? "恢复" : "恢复"; icon: "▶"; variant: "primary"; size: "sm"
                    onClicked: root.resumeClicked()
                }
                NxButton {
                    text: "取消"; variant: "danger"; size: "sm"
                    onClicked: root.cancelClicked()
                }
            }
        }

        // 进度
        ColumnLayout {
            spacing: 6
            Layout.fillWidth: true
            NxProgressBar {
                Layout.fillWidth: true
                value: root.task.progress || 0
                running: root.task.state === 3
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                Text {
                    text: Math.round((root.task.progress || 0) * 100) + "%"
                    color: root.c.text
                    font.family: Theme.monoFamily
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
                Text {
                    text: (root.task.bytesDoneText || "0 B") + " / " + (root.task.sizeText || "0 B")
                    color: root.c.textSecondary
                    font.family: Theme.monoFamily
                    font.pixelSize: 12
                }
                Text {
                    visible: root.task.state === 3
                    text: "⚡ " + (root.task.speedText || "0 B/s")
                    color: root.c.accent
                    font.family: Theme.monoFamily
                    font.pixelSize: 12
                }
                Text {
                    visible: root.task.state === 3
                    text: "剩余 " + (root.task.etaText || "--")
                    color: root.c.textSecondary
                    font.family: Theme.monoFamily
                    font.pixelSize: 12
                }
                Item { Layout.fillWidth: true }
                Text {
                    visible: (root.task.error || "").length > 0
                    text: root.task.error || ""
                    color: root.task.state === 7 ? root.c.danger : root.c.warning
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    Layout.maximumWidth: 340
                }
                Text {
                    visible: (root.task.note || "").length > 0
                    text: root.task.note || ""
                    color: root.c.success
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                }
            }
        }

        // 优先级调整
        RowLayout {
            visible: root.showPriority
            spacing: 6
            Text {
                text: "任务优先级"
                color: root.c.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 12
            }
            Repeater {
                model: [
                    { label: "低", value: 0, kind: "muted" },
                    { label: "普通", value: 1, kind: "info" },
                    { label: "高", value: 2, kind: "orange" },
                    { label: "紧急", value: 3, kind: "danger" }
                ]
                Rectangle {
                    required property var modelData
                    width: 46; height: 24; radius: 8
                    color: (root.task.priority === modelData.value)
                           ? Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.20)
                           : (pm.containsMouse ? root.c.surfaceHover : "transparent")
                    border.width: 1
                    border.color: (root.task.priority === modelData.value) ? root.c.accent : root.c.border
                    Text {
                        anchors.centerIn: parent
                        text: modelData.label
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        color: (root.task.priority === modelData.value) ? root.c.accent : root.c.textSecondary
                    }
                    MouseArea {
                        id: pm
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.priorityPicked(modelData.value)
                    }
                }
            }
            Item { Layout.fillWidth: true }
            Text {
                text: root.task.resumable ? "断点已保存，重连后可恢复" : ""
                color: root.c.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 12
            }
        }
    }
}
