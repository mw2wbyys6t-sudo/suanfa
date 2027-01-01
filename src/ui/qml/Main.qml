import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import "components"

ApplicationWindow {
    id: root
    width: 1460
    height: 920
    minimumWidth: 1200
    minimumHeight: 760
    visible: true
    title: "NexusTransfer · 万物互传"
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"

    property string page: "devices"
    property string vizTab: "sort"
    property string selectedPeerId: ""
    property string selectedPeerName: ""
    readonly property var c: Theme.colors
    readonly property bool hasDialog: App.pendingOffer.fileCount !== undefined && App.pendingOffer.fileCount > 0
                                      || (App.pairingPrompt.code || "").length > 0
                                      || (App.pendingText.requestId || "").length > 0

    function navigate(p) { page = p }
    function openVizTab(t) { vizTab = t; page = "viz"; if (pageLoader.item && pageLoader.item.openTab) pageLoader.item.openTab(t) }
    onVizTabChanged: {
        if (pageLoader.item && pageLoader.item.openTab) pageLoader.item.openTab(vizTab)
    }
    function setThemeMode(mode) { Theme.mode = mode }
    function selectPeer(id, name) { selectedPeerId = id; selectedPeerName = name; page = "transfer" }
    function addToast(title, message, level) {
        toastModel.append({ title: title, message: message, level: level || "info", born: Date.now() })
        if (toastModel.count > 5) toastModel.remove(0)
    }
    function pageTitle(p) {
        switch (p) {
        case "devices": return "设备中心"
        case "transfer": return "文件传输"
        case "tasks": return "任务管理"
        case "history": return "文件与历史"
        case "viz": return "算法可视化"
        case "settings": return "系统设置"
        }
        return ""
    }
    function pageSubtitle(p) {
        switch (p) {
        case "devices": return "自动发现局域网设备，TLS 加密连接与数字配对确认"
        case "transfer": return "拖拽或选择文件、文件夹与文本，实时查看速度与断点续传"
        case "tasks": return "多任务并发调度 · 优先级与等待老化 · 暂停 / 恢复 / 取消"
        case "history": return "查找、排序、目录浏览与去重索引，算法全部真实参与业务"
        case "viz": return "订阅真实算法运行事件，逐步回放数据结构与算法执行过程"
        case "settings": return "设备身份、接收目录、并发与限速、可信设备与诊断"
        }
        return ""
    }

    Connections {
        target: App
        function onToast(title, message, level) { root.addToast(title, message, level) }
    }

    // ---------- 背景 ----------
    Rectangle {
        anchors.fill: parent
        radius: 16
        clip: true
        color: root.c.bg
        gradient: Gradient {
            GradientStop { position: 0.0; color: root.c.bg }
            GradientStop { position: 1.0; color: root.c.bgAlt }
        }

        Glow { width: 760; height: 760; x: -260; y: -320; glowColor: root.c.glowA; intensity: 0.9 }
        Glow { width: 820; height: 820; x: parent.width - 560; y: parent.height - 620; glowColor: root.c.glowB; intensity: 0.8 }

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // ================= 侧边栏 =================
            Rectangle {
                Layout.preferredWidth: 236
                Layout.fillHeight: true
                color: root.c.sidebar
                border.width: 0

                Rectangle { // 右侧分隔线
                    anchors.right: parent.right
                    width: 1
                    height: parent.height
                    color: root.c.border
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.topMargin: 22
                    anchors.bottomMargin: 18
                    spacing: 0

                    // Logo
                    RowLayout {
                        spacing: 11
                        Rectangle {
                            width: 42; height: 42; radius: 13
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: root.c.accent }
                                GradientStop { position: 1.0; color: root.c.accentAlt }
                            }
                            Text {
                                anchors.centerIn: parent
                                text: "N"
                                color: root.c.accentText
                                font.family: Theme.fontFamily
                                font.pixelSize: 22
                                font.weight: Font.Black
                            }
                        }
                        ColumnLayout {
                            spacing: 0
                            Text {
                                text: "NexusTransfer"
                                color: root.c.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 16
                                font.weight: Font.Bold
                            }
                            Text {
                                text: "万物互传 · 跨平台智能传输"
                                color: root.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 11
                            }
                        }
                    }

                    Item { height: 26 }

                    Repeater {
                        model: [
                            { key: "devices", title: "设备中心", glyph: "◈", sub: "发现 · 连接 · 配对" },
                            { key: "transfer", title: "文件传输", glyph: "⇄", sub: "文件 / 文件夹 / 文本" },
                            { key: "tasks", title: "任务管理", glyph: "☰", sub: "并发 · 优先级 · 控制" },
                            { key: "history", title: "文件与历史", glyph: "▤", sub: "查找 · 排序 · 目录树" },
                            { key: "viz", title: "算法可视化", glyph: "◎", sub: "真实事件 · 单步回放" },
                            { key: "settings", title: "系统设置", glyph: "⚙", sub: "身份 · 网络 · 存储" }
                        ]
                        Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredHeight: 56
                            Layout.topMargin: 4
                            radius: 13
                            color: root.page === modelData.key ? root.c.accentSoft
                                                              : (navMouse.containsMouse ? root.c.surfaceHover : "transparent")
                            Behavior on color { ColorAnimation { duration: 130 } }

                            Rectangle {
                                visible: root.page === modelData.key
                                width: 3; height: 26; radius: 2
                                color: root.c.accent
                                x: -16
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 10
                                spacing: 11
                                Text {
                                    text: modelData.glyph
                                    font.pixelSize: 17
                                    color: root.page === modelData.key ? root.c.accent : root.c.textSecondary
                                    Layout.preferredWidth: 22
                                    horizontalAlignment: Text.AlignHCenter
                                }
                                ColumnLayout {
                                    spacing: 0
                                    Layout.fillWidth: true
                                    Text {
                                        text: modelData.title
                                        color: root.page === modelData.key ? root.c.text : root.c.textSecondary
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 14
                                        font.weight: root.page === modelData.key ? Font.DemiBold : Font.Medium
                                    }
                                    Text {
                                        text: modelData.sub
                                        color: root.c.textMuted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                    }
                                }
                            }
                            MouseArea {
                                id: navMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.navigate(modelData.key)
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    // 本机状态卡
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 96
                        radius: 14
                        color: root.c.surfaceAlt
                        border.width: 1
                        border.color: root.c.border
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 4
                            RowLayout {
                                spacing: 7
                                Rectangle {
                                    width: 7; height: 7; radius: 4
                                    color: App.onlineCount > 0 ? root.c.success : root.c.textMuted
                                }
                                Text {
                                    text: App.deviceName
                                    color: root.c.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }
                            Text {
                                text: "在线设备 " + App.onlineCount + " 台  ·  端口 " + App.transferPort
                                color: root.c.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: 11
                            }
                            Text {
                                text: "指纹 " + (App.fingerprint.substring(0, 16)) + "…"
                                color: root.c.textMuted
                                font.family: Theme.monoFamily
                                font.pixelSize: 11
                            }
                            Text {
                                text: App.discoveryEnabled ? "局域网发现已开启" : "局域网发现已关闭"
                                color: App.discoveryEnabled ? root.c.accent : root.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 11
                            }
                        }
                    }

                    Item { height: 10 }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        NxButton {
                            text: Theme.isDark ? "☀ 浅色主题" : "☾ 深色主题"
                            variant: "outline"; size: "sm"
                            Layout.fillWidth: true
                            onClicked: Theme.toggle()
                        }
                    }
                    Item { height: 8 }
                    Text {
                        text: "NexusTransfer v1.0.0"
                        color: root.c.textMuted
                        font.family: Theme.monoFamily
                        font.pixelSize: 10
                        Layout.alignment: Qt.AlignHCenter
                    }
                }
            }

            // ================= 主区域 =================
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // 顶栏
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 76
                    MouseArea {
                        anchors.fill: parent
                        onPressed: root.startSystemMove()
                        onDoubleClicked: {
                            if (root.visibility === Window.Maximized) root.showNormal()
                            else root.showMaximized()
                        }
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 26
                        anchors.rightMargin: 14
                        spacing: 12
                        ColumnLayout {
                            spacing: 2
                            Text {
                                text: root.pageTitle(root.page)
                                color: root.c.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 23
                                font.weight: Font.Bold
                            }
                            Text {
                                text: root.pageSubtitle(root.page)
                                color: root.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                            }
                        }
                        Item { Layout.fillWidth: true }
                        // 顶栏快捷指标
                        Rectangle {
                            implicitHeight: 32; radius: 16
                            implicitWidth: topOnline.implicitWidth + 22
                            color: root.c.badgeBg
                            Row {
                                id: topOnline
                                anchors.centerIn: parent
                                spacing: 6
                                Rectangle { width: 7; height: 7; radius: 4; color: App.onlineCount > 0 ? root.c.success : root.c.textMuted; anchors.verticalCenter: parent.verticalCenter }
                                Text {
                                    text: App.onlineCount + " 台在线"
                                    color: root.c.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                }
                            }
                        }
                        Rectangle {
                            implicitHeight: 32; radius: 16
                            implicitWidth: topSpeed.implicitWidth + 22
                            color: root.c.badgeBg
                            visible: App.overview.activeTasks > 0
                            Row {
                                id: topSpeed
                                anchors.centerIn: parent
                                spacing: 6
                                Text { text: "⚡"; color: root.c.accent; font.pixelSize: 12; anchors.verticalCenter: parent.verticalCenter }
                                Text {
                                    text: App.overview.totalSpeedText + "  ·  " + App.overview.activeTasks + " 个任务"
                                    color: root.c.textSecondary
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 12
                                }
                            }
                        }
                        // 窗口按钮
                        Row {
                            spacing: 2
                            Repeater {
                                model: [
                                    { glyph: "—", action: "min" },
                                    { glyph: "▢", action: "max" },
                                    { glyph: "✕", action: "close" }
                                ]
                                Rectangle {
                                    required property var modelData
                                    width: 34; height: 30; radius: 9
                                    color: winMouse.containsMouse
                                           ? (modelData.action === "close" ? Qt.rgba(0.97, 0.44, 0.44, 0.85) : root.c.surfaceHover)
                                           : "transparent"
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.glyph
                                        font.pixelSize: 12
                                        color: (winMouse.containsMouse && modelData.action === "close") ? "white" : root.c.textSecondary
                                    }
                                    MouseArea {
                                        id: winMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (modelData.action === "min") root.showMinimized()
                                            else if (modelData.action === "max") {
                                                if (root.visibility === Window.Maximized) root.showNormal()
                                                else root.showMaximized()
                                            } else root.close()
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // 页面内容
                Loader {
                    id: pageLoader
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    Layout.bottomMargin: 22
                    source: {
                        switch (root.page) {
                        case "devices": return "pages/DevicesPage.qml"
                        case "transfer": return "pages/TransferPage.qml"
                        case "tasks": return "pages/TasksPage.qml"
                        case "history": return "pages/HistoryPage.qml"
                        case "viz": return "pages/VizPage.qml"
                        case "settings": return "pages/SettingsPage.qml"
                        }
                        return "pages/DevicesPage.qml"
                    }
                    onLoaded: {
                        if (root.page === "viz" && item) item.openTab(root.vizTab)
                    }
                }
            }
        }

        // ================= 弹窗：接收邀约 =================
        Rectangle {
            anchors.fill: parent
            visible: root.hasDialog
            color: root.c.overlay
            z: 50
            MouseArea { anchors.fill: parent; hoverEnabled: true }

            // 邀约确认
            Rectangle {
                visible: (App.pendingOffer.fileCount || 0) > 0
                anchors.centerIn: parent
                width: 560
                implicitHeight: offerCol.implicitHeight + 44
                radius: 22
                color: root.c.surface
                border.width: 1
                border.color: root.c.borderStrong

                ColumnLayout {
                    id: offerCol
                    anchors.fill: parent
                    anchors.margins: 22
                    spacing: 12
                    RowLayout {
                        spacing: 10
                        Rectangle {
                            width: 42; height: 42; radius: 13
                            color: Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.16)
                            Text { anchors.centerIn: parent; text: App.pendingOffer.isDir ? "▣" : "⇩"; font.pixelSize: 19; color: root.c.accent }
                        }
                        ColumnLayout {
                            spacing: 1
                            Text {
                                text: App.pendingOffer.peerName + " 请求传输"
                                      + (App.pendingOffer.isDir ? "文件夹「" + App.pendingOffer.rootName + "」" : "文件")
                                color: root.c.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 16
                                font.weight: Font.DemiBold
                            }
                            Text {
                                text: App.pendingOffer.fileCount + " 个文件  ·  共 " + App.pendingOffer.totalSizeText
                                      + "  ·  来源已验证 TLS 指纹"
                                color: root.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: Math.min(220, offerList.contentHeight + 16)
                        radius: 12
                        color: root.c.surfaceAlt
                        border.width: 1
                        border.color: root.c.border
                        ListView {
                            id: offerList
                            anchors.fill: parent
                            anchors.margins: 8
                            clip: true
                            model: App.pendingOffer.items || []
                            spacing: 4
                            delegate: RowLayout {
                                required property var modelData
                                width: offerList.width
                                spacing: 8
                                Text {
                                    text: "▸ " + modelData.relPath
                                    color: root.c.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: modelData.sizeText + "  ·  " + modelData.totalChunks + " 块"
                                    color: root.c.textMuted
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 12
                                }
                            }
                        }
                    }
                    Text {
                        text: "所有接收均需你确认；文件将先写入临时区并在 SHA-256 与 Merkle 校验通过后才合并，不会覆盖同名文件。"
                        color: root.c.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Item { Layout.fillWidth: true }
                        NxButton { text: "拒绝"; variant: "outline"; onClicked: App.rejectOffer(App.pendingOffer.transferId) }
                        NxButton { text: "接受传输"; icon: "✓"; variant: "primary"; onClicked: App.acceptOffer(App.pendingOffer.transferId) }
                    }
                }
            }

            // 配对确认
            Rectangle {
                visible: (App.pairingPrompt.code || "").length > 0
                anchors.centerIn: parent
                width: 440
                implicitHeight: pairCol.implicitHeight + 44
                radius: 22
                color: root.c.surface
                border.width: 1
                border.color: root.c.borderStrong
                ColumnLayout {
                    id: pairCol
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 12
                    Text {
                        text: "配对确认请求"
                        color: root.c.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 17
                        font.weight: Font.Bold
                        Layout.alignment: Qt.AlignHCenter
                    }
                    Text {
                        text: (App.pairingPrompt.peerName || "") + " 请求建立信任连接，请确认下方 6 位数字与对方设备显示一致："
                        color: root.c.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                        Layout.fillWidth: true
                    }
                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        width: 250; height: 68; radius: 16
                        color: root.c.surfaceAlt
                        border.width: 1
                        border.color: Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.5)
                        Text {
                            anchors.centerIn: parent
                            text: (App.pairingPrompt.code || "").split("").join("  ")
                            color: root.c.accent
                            font.family: Theme.monoFamily
                            font.pixelSize: 30
                            font.weight: Font.Bold
                        }
                    }
                    Text {
                        text: "配对成功后双方证书指纹将被记录为可信设备；指纹不一致的设备会被拒绝连接。"
                        color: root.c.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                        Layout.fillWidth: true
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Item { Layout.fillWidth: true }
                        NxButton { text: "拒绝"; variant: "outline"; onClicked: App.rejectPairing(App.pairingPrompt.peerId) }
                        NxButton { text: "确认配对"; icon: "✓"; variant: "primary"; onClicked: App.acceptPairing(App.pairingPrompt.peerId) }
                    }
                }
            }

            // 文本接收确认
            Rectangle {
                visible: (App.pendingText.requestId || "").length > 0
                anchors.centerIn: parent
                width: 460
                implicitHeight: textCol.implicitHeight + 44
                radius: 22
                color: root.c.surface
                border.width: 1
                border.color: root.c.borderStrong
                ColumnLayout {
                    id: textCol
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 12
                    Text {
                        text: (App.pendingText.peerName || "") + " 发送了一段文本"
                        color: root.c.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: Math.min(180, textPreview.implicitHeight + 24)
                        radius: 12
                        color: root.c.surfaceAlt
                        border.width: 1
                        border.color: root.c.border
                        Text {
                            id: textPreview
                            anchors.fill: parent
                            anchors.margins: 12
                            text: App.pendingText.text || ""
                            color: root.c.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            wrapMode: Text.WrapAnywhere
                            elide: Text.ElideRight
                            maximumLineCount: 8
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
                        Item { Layout.fillWidth: true }
                        NxButton { text: "忽略"; variant: "outline"; onClicked: App.rejectText(App.pendingText.requestId) }
                        NxButton { text: "接收文本"; icon: "✓"; variant: "primary"; onClicked: App.acceptText(App.pendingText.requestId) }
                    }
                }
            }
        }

        // ================= Toast =================
        ListModel { id: toastModel }
        Timer {
            interval: 1200
            running: true
            repeat: true
            onTriggered: {
                const now = Date.now()
                for (let i = toastModel.count - 1; i >= 0; --i) {
                    if (now - toastModel.get(i).born > 4200) toastModel.remove(i)
                }
            }
        }
        Column {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 22
            spacing: 8
            z: 80
            Repeater {
                model: toastModel
                Rectangle {
                    required property var modelData
                    required property int index
                    width: 336
                    height: toastRow.implicitHeight + 22
                    radius: 14
                    color: root.c.surfaceAlt
                    border.width: 1
                    border.color: {
                        if (modelData.level === "success") return Qt.rgba(root.c.success.r, root.c.success.g, root.c.success.b, 0.55)
                        if (modelData.level === "danger") return Qt.rgba(root.c.danger.r, root.c.danger.g, root.c.danger.b, 0.6)
                        if (modelData.level === "warning") return Qt.rgba(root.c.warning.r, root.c.warning.g, root.c.warning.b, 0.55)
                        return root.c.borderStrong
                    }
                    RowLayout {
                        id: toastRow
                        anchors.fill: parent
                        anchors.margins: 11
                        spacing: 10
                        Rectangle {
                            width: 3; height: 30; radius: 2
                            color: {
                                if (modelData.level === "success") return root.c.success
                                if (modelData.level === "danger") return root.c.danger
                                if (modelData.level === "warning") return root.c.warning
                                return root.c.accent
                            }
                        }
                        ColumnLayout {
                            spacing: 2
                            Layout.fillWidth: true
                            Text {
                                text: modelData.title
                                color: root.c.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            Text {
                                text: modelData.message
                                color: root.c.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }
        }
    }
}
