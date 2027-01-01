import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs
import "../components"

Item {
    id: page
    readonly property var c: Theme.colors
    property string peerId: ""
    property bool dragging: false
    readonly property var onlineDevices: {
        var out = []
        for (var i = 0; i < App.devices.length; ++i) {
            if (App.devices[i].online) out.push({ label: App.devices[i].name + " · " + App.devices[i].os, value: App.devices[i].id })
        }
        return out
    }
    readonly property string peerName: {
        for (var i = 0; i < App.devices.length; ++i) {
            if (App.devices[i].id === page.peerId) return App.devices[i].name
        }
        return ""
    }
    property var activeTasks: []

    function syncPeer() {
        if (root.selectedPeerId.length > 0) {
            for (var i = 0; i < onlineDevices.length; ++i) {
                if (onlineDevices[i].value === root.selectedPeerId) {
                    page.peerId = root.selectedPeerId
                    page.syncTasks()
                    return
                }
            }
        }
        if (page.peerId.length === 0 || !onlineDevices.some(function (d) { return d.value === page.peerId })) {
            page.peerId = onlineDevices.length > 0 ? onlineDevices[0].value : ""
        }
        page.syncTasks()
    }
    function syncTasks() {
        var out = []
        for (var i = 0; i < App.tasks.length; ++i) {
            var t = App.tasks[i]
            if (page.peerId.length === 0 || t.peerId === page.peerId) out.push(t)
        }
        page.activeTasks = out
    }

    Component.onCompleted: syncPeer()
    Connections {
        target: App
        function onDevicesChanged() { page.syncPeer() }
        function onTasksChanged() { page.syncTasks() }
    }
    Connections {
        target: root
        function onSelectedPeerIdChanged() { page.syncPeer() }
    }

    FileDialog {
        id: fileDialog
        title: "选择要发送的文件（可多选）"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["所有文件 (*)"]
        onAccepted: {
            if (page.peerId.length > 0) App.sendFiles(page.peerId, selectedFiles)
        }
    }
    FolderDialog {
        id: folderDialog
        title: "选择要发送的文件夹"
        onAccepted: {
            if (page.peerId.length > 0) App.sendFolder(page.peerId, selectedFolder.toString())
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 18

        // ================= 左侧：发送操作 =================
        ColumnLayout {
            Layout.preferredWidth: 430
            Layout.maximumWidth: 436
            Layout.minimumWidth: 430
            Layout.fillHeight: true
            spacing: 14

            // 目标设备
            NxCard {
                Layout.fillWidth: true
                implicitHeight: 118
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 10
                    RowLayout {
                        spacing: 8
                        Text {
                            text: "目标设备"
                            color: page.c.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        NxBadge {
                            text: page.onlineDevices.length > 0 ? (page.onlineDevices.length + " 台在线") : "无在线设备"
                            kind: page.onlineDevices.length > 0 ? "success" : "warning"
                            dot: true
                        }
                    }
                    NxSelect {
                        Layout.fillWidth: true
                        options: page.onlineDevices
                        value: page.peerId
                        implicitWidth: 300
                        onPicked: (v) => {
                            page.peerId = v
                            root.selectedPeerId = v
                        }
                    }
                    Text {
                        text: page.peerId.length > 0
                              ? "已选择 " + page.peerName + " · 连接已使用 TLS 加密"
                              : "请先在「设备中心」发现并连接设备，或点击手动连接"
                        color: page.peerId.length > 0 ? page.c.textSecondary : page.c.warning
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                    }
                }
            }

            // 拖拽区
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 214
                radius: 20
                color: page.dragging ? Qt.rgba(page.c.accent.r, page.c.accent.g, page.c.accent.b, 0.14) : page.c.surface
                border.width: 1.5
                border.color: page.dragging ? page.c.accent : page.c.borderStrong
                Behavior on color { ColorAnimation { duration: 120 } }

                // 虚线感：内部描边
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 7
                    radius: 15
                    color: "transparent"
                    border.width: 1
                    border.color: page.dragging ? Qt.rgba(page.c.accent.r, page.c.accent.g, page.c.accent.b, 0.55) : page.c.border
                }

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 10
                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        width: 58; height: 58; radius: 18
                        color: Qt.rgba(page.c.accent.r, page.c.accent.g, page.c.accent.b, 0.14)
                        Text { anchors.centerIn: parent; text: "⇪"; font.pixelSize: 26; color: page.c.accent }
                    }
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: page.dragging ? "松开鼠标即可发送" : "拖拽文件或文件夹到此处"
                        color: page.c.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "支持单文件、多文件与完整文件夹（自动保持目录结构）"
                        color: page.c.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: 4
                        spacing: 10
                        NxButton {
                            text: "选择文件"; icon: "▤"; variant: "primary"
                            enabled: page.peerId.length > 0
                            onClicked: fileDialog.open()
                        }
                        NxButton {
                            text: "选择文件夹"; icon: "▣"; variant: "outline"
                            enabled: page.peerId.length > 0
                            onClicked: folderDialog.open()
                        }
                    }
                }

                DropArea {
                    anchors.fill: parent
                    onEntered: page.dragging = true
                    onExited: page.dragging = false
                    onDropped: (drop) => {
                        page.dragging = false
                        if (page.peerId.length === 0 || !drop.hasUrls) return
                        var files = []
                        var dirs = []
                        for (var i = 0; i < drop.urls.length; ++i) files.push(drop.urls[i].toString())
                        if (files.length > 0) App.sendFiles(page.peerId, files)
                    }
                }
            }

            // 文本发送
            NxCard {
                Layout.fillWidth: true
                implicitHeight: 150
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 8
                    RowLayout {
                        spacing: 8
                        Text {
                            text: "发送文本 / 剪贴板"
                            color: page.c.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        NxButton {
                            text: "粘贴"; variant: "ghost"; size: "sm"
                            onClicked: {
                                var t = App.clipboardText()
                                if (t.length > 0) textInput.text = t
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 12
                        color: page.c.inputBg
                        border.width: 1
                        border.color: textInput.activeFocus ? page.c.accent : page.c.border
                        ScrollView {
                            anchors.fill: parent
                            anchors.margins: 4
                            TextArea {
                                id: textInput
                                placeholderText: "输入要发送的文本内容…"
                                color: page.c.text
                                placeholderTextColor: page.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                wrapMode: TextEdit.Wrap
                                background: Item {}
                                selectByMouse: true
                            }
                        }
                    }
                    RowLayout {
                        spacing: 8
                        Text {
                            text: textInput.length + " 字符 · 发送前需对方确认"
                            color: page.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            Layout.fillWidth: true
                        }
                        NxButton {
                            text: "发送文本"; icon: "➤"; variant: "primary"; size: "sm"
                            enabled: page.peerId.length > 0 && textInput.length > 0
                            onClicked: {
                                if (App.sendText(page.peerId, textInput.text)) textInput.text = ""
                            }
                        }
                    }
                }
            }

            // 当前传输参数
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: paramRow.implicitHeight + 24
                radius: 16
                color: page.c.surfaceAlt
                border.width: 1
                border.color: page.c.border
                RowLayout {
                    id: paramRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 14
                    Text { text: "分块 " + App.chunkSizeKB + " KB"; color: page.c.textSecondary; font.family: Theme.monoFamily; font.pixelSize: 12 }
                    Text { text: "窗口 " + App.windowChunks + " 块"; color: page.c.textSecondary; font.family: Theme.monoFamily; font.pixelSize: 12 }
                    Text { text: "并发 " + App.maxConcurrent; color: page.c.textSecondary; font.family: Theme.monoFamily; font.pixelSize: 12 }
                    Text {
                        text: App.rateLimitKBps > 0 ? ("限速 " + App.rateLimitKBps + " KB/s") : "不限速"
                        color: page.c.textSecondary; font.family: Theme.monoFamily; font.pixelSize: 12
                    }
                    Item { Layout.fillWidth: true }
                    Text { text: "可在设置中调整"; color: page.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 11 }
                }
            }
        }

        // ================= 右侧：活跃传输 =================
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 420
            Layout.fillHeight: true
            spacing: 12

            RowLayout {
                spacing: 10
                Text {
                    text: "活跃传输"
                    color: page.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }
                NxBadge {
                    text: page.activeTasks.length + " 个任务"
                    kind: page.activeTasks.length > 0 ? "accent" : "muted"
                }
                Item { Layout.fillWidth: true }
                NxButton {
                    visible: page.activeTasks.length > 1
                    text: "取消全部"; variant: "ghost"; size: "sm"
                    onClicked: App.cancelAllTasks()
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                NxEmptyState {
                    anchors.fill: parent
                    visible: page.activeTasks.length === 0
                    glyph: "⇅"
                    title: page.peerId.length > 0 ? "准备就绪，等待发送" : "暂无进行中的传输"
                    description: page.peerId.length > 0
                                 ? "拖拽文件到左侧区域，或点击「选择文件 / 选择文件夹」。大文件会被切分为独立编号的分块，支持断点续传、Merkle 校验与损坏分块定位重传。"
                                 : "连接一台设备后，即可在此实时查看传输速度、剩余时间与分块进度，并支持暂停、恢复与取消。"
                }

                ScrollView {
                    anchors.fill: parent
                    visible: page.activeTasks.length > 0
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    ColumnLayout {
                        width: parent.width
                        spacing: 12
                        Repeater {
                            model: page.activeTasks
                            TaskRow {
                                required property var modelData
                                Layout.fillWidth: true
                                task: modelData
                                onPauseClicked: App.pauseTask(modelData.taskId)
                                onResumeClicked: App.resumeTask(modelData.taskId)
                                onCancelClicked: App.cancelTask(modelData.taskId)
                            }
                        }
                    }
                }
            }
        }
    }
}
