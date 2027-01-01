import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"

Item {
    id: page
    readonly property var c: Theme.colors
    property string pendingDeletePath: ""
    property string pendingDeleteName: ""
    readonly property var searchModes: [
        { label: "顺序查找 O(n)", value: "linear" },
        { label: "二分查找 O(log n)", value: "binary" },
        { label: "哈希查找 O(1)", value: "hash" }
    ]
    readonly property var filters: [
        { key: "all", label: "全部" },
        { key: "completed", label: "已完成" },
        { key: "failed", label: "失败" },
        { key: "cancelled", label: "已取消" },
        { key: "send", label: "发送" },
        { key: "receive", label: "接收" }
    ]
    readonly property var sortFields: [
        { label: "传输时间", value: "time" },
        { label: "文件名称", value: "name" },
        { label: "文件大小", value: "size" },
        { label: "任务状态", value: "status" },
        { label: "平均速度", value: "speed" },
        { label: "传输方向", value: "direction" }
    ]
    readonly property var sortAlgos: [
        { label: "自适应", value: "adaptive" },
        { label: "插入排序", value: "insertion" },
        { label: "快速排序", value: "quick" },
        { label: "归并排序", value: "merge" }
    ]

    RowLayout {
        anchors.fill: parent
        spacing: 18

        // ================= 左：历史记录 =================
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 720
            Layout.minimumWidth: 480
            spacing: 12

            // 工具栏
            NxCard {
                Layout.fillWidth: true
                implicitHeight: toolbarCol.implicitHeight + 28
                ColumnLayout {
                    id: toolbarCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.topMargin: 14
                    spacing: 10

                    RowLayout {
                        spacing: 10
                        NxTextField {
                            Layout.fillWidth: true
                            height: 36
                            inputHeight: 36
                            placeholder: "搜索文件名（哈希模式支持完整 SHA-256）…"
                            text: App.historyQuery
                            onTextChanged: if (text !== App.historyQuery) App.historyQuery = text
                        }
                        NxSelect {
                            options: page.searchModes
                            value: App.historySearchMode
                            implicitWidth: 150
                            controlHeight: 36
                            onPicked: (v) => App.historySearchMode = v
                        }
                        NxButton {
                            text: App.historySortAsc ? "升序 ↑" : "降序 ↓"
                            variant: "outline"; size: "sm"
                            onClicked: App.historySortAsc = !App.historySortAsc
                        }
                        NxButton {
                            text: "清空"; variant: "ghost"; size: "sm"
                            onClicked: page.confirmClear = true
                        }
                    }
                    RowLayout {
                        spacing: 8
                        Repeater {
                            model: page.filters
                            Rectangle {
                                required property var modelData
                                implicitHeight: 28
                                implicitWidth: fText.implicitWidth + 20
                                radius: 14
                                color: App.historyFilter === modelData.key ? page.c.accentSoft
                                                                           : (fMouse.containsMouse ? page.c.surfaceHover : "transparent")
                                border.width: 1
                                border.color: App.historyFilter === modelData.key ? Qt.rgba(page.c.accent.r, page.c.accent.g, page.c.accent.b, 0.45) : page.c.border
                                Text {
                                    id: fText
                                    anchors.centerIn: parent
                                    text: modelData.label
                                    color: App.historyFilter === modelData.key ? page.c.accent : page.c.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                }
                                MouseArea {
                                    id: fMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: App.historyFilter = modelData.key
                                }
                            }
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: "排序字段"
                            color: page.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                        }
                        NxSelect {
                            options: page.sortFields
                            value: App.historySortField
                            implicitWidth: 118
                            controlHeight: 32
                            onPicked: (v) => App.historySortField = v
                        }
                        Text {
                            text: "算法"
                            color: page.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                        }
                        NxSelect {
                            options: page.sortAlgos
                            value: App.historySortAlgo
                            implicitWidth: 112
                            controlHeight: 32
                            onPicked: (v) => App.historySortAlgo = v
                        }
                    }
                }
            }

            // 算法执行信息条
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: algoRow.implicitHeight + 20
                radius: 14
                color: page.c.surfaceAlt
                border.width: 1
                border.color: page.c.border
                RowLayout {
                    id: algoRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 14
                    NxBadge { text: "排序算法"; kind: "accent" }
                    Text {
                        text: App.lastSortInfo.algorithmName + "  ·  字段「" + App.lastSortInfo.fieldLabel + "」  ·  比较 "
                              + App.lastSortInfo.comparisons + " 次  ·  移动 " + App.lastSortInfo.moves + " 次  ·  "
                              + (Math.round((App.lastSortInfo.elapsedMs || 0) * 1000) / 1000) + " ms"
                        color: page.c.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: 12
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    NxBadge { text: "查找算法"; kind: "purple" }
                    Text {
                        text: App.lastSearchInfo.algorithmName + "  ·  比较 " + App.lastSearchInfo.comparisons
                              + " 次  ·  命中 " + (App.lastSearchInfo.results || 0) + " 条"
                        color: page.c.textSecondary
                        font.family: Theme.monoFamily
                        font.pixelSize: 12
                    }
                }
            }

            // 历史列表
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                NxEmptyState {
                    anchors.fill: parent
                    visible: App.history.length === 0
                    glyph: "▤"
                    title: App.historyQuery.length > 0 || App.historyFilter !== "all" ? "没有符合条件的记录" : "暂无传输历史"
                    description: "完成一次文件或文件夹传输后，记录会出现在这里。你可以按名称、大小、时间、状态、速度排序，并在三种查找算法之间切换，直观对比顺序查找、二分查找与哈希查找的比较次数差异。"
                }

                ScrollView {
                    anchors.fill: parent
                    visible: App.history.length > 0
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ColumnLayout {
                        width: parent.width
                        spacing: 10
                        Repeater {
                            model: App.history
                            Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 76
                                radius: 15
                                color: page.c.surface
                                border.width: 1
                                border.color: page.c.border

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 14
                                    anchors.rightMargin: 12
                                    spacing: 12

                                    Rectangle {
                                        width: 36; height: 36; radius: 11
                                        color: Qt.rgba((modelData.direction === 0 ? page.c.accentAlt : page.c.accent).r,
                                                       (modelData.direction === 0 ? page.c.accentAlt : page.c.accent).g,
                                                       (modelData.direction === 0 ? page.c.accentAlt : page.c.accent).b, 0.14)
                                        Text {
                                            anchors.centerIn: parent
                                            text: modelData.direction === 0 ? "↑" : "↓"
                                            font.pixelSize: 16
                                            font.weight: Font.Bold
                                            color: modelData.direction === 0 ? page.c.accentAlt : page.c.accent
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        RowLayout {
                                            spacing: 8
                                            Text {
                                                text: modelData.fileName
                                                color: page.c.text
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideMiddle
                                                Layout.maximumWidth: 300
                                            }
                                            NxBadge { text: modelData.statusName; kind: modelData.statusKind }
                                            Text {
                                                visible: (modelData.error || "").length > 0
                                                text: modelData.error || ""
                                                color: page.c.danger
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 12
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }
                                        Text {
                                            text: (modelData.direction === 0 ? "发送至 " : "接收自 ") + modelData.peerName
                                                  + "  ·  " + modelData.timeText + "  ·  " + modelData.sizeText
                                                  + "  ·  " + modelData.speedText + "  ·  用时 " + modelData.durationText
                                            color: page.c.textMuted
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 11
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }
                                    NxButton {
                                        visible: modelData.direction === 1 && modelData.fileExists
                                        text: "打开"; variant: "soft"; size: "sm"
                                        onClicked: App.openLocalFile(modelData.localPath)
                                    }
                                    NxButton {
                                        visible: modelData.direction === 1 && (modelData.localPath || "").length > 0
                                        text: "目录"; variant: "outline"; size: "sm"
                                        onClicked: App.openLocalFolder(modelData.localPath)
                                    }
                                    NxButton {
                                        visible: (modelData.sha256 || "").length > 0
                                        text: "复制哈希"; variant: "ghost"; size: "sm"
                                        onClicked: App.copyToClipboard(modelData.sha256)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // ================= 右：文件浏览器 + 文本记录 =================
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 420
            Layout.maximumWidth: 480
            Layout.minimumWidth: 360
            spacing: 12

            // 文件目录浏览
            NxCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    RowLayout {
                        spacing: 6
                        Text {
                            text: "接收目录"
                            color: page.c.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        NxButton { text: "←"; variant: "ghost"; size: "sm"; enabled: App.browseCanBack; onClicked: App.browseBack() }
                        NxButton { text: "→"; variant: "ghost"; size: "sm"; enabled: App.browseCanForward; onClicked: App.browseForward() }
                        NxButton { text: "↑"; variant: "outline"; size: "sm"; onClicked: App.browseUp() }
                        NxButton { text: "⟳"; variant: "ghost"; size: "sm"; onClicked: App.browseHome() }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 30
                        radius: 9
                        color: page.c.inputBg
                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: App.browsePath
                            color: page.c.textSecondary
                            font.family: Theme.monoFamily
                            font.pixelSize: 12
                            elide: Text.ElideMiddle
                            width: parent.width - 20
                        }
                    }
                    Text {
                        text: "目录导航使用自研栈（后退 / 前进）；文件树来自文件夹传输的 FileTree 序列化清单"
                        color: page.c.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        NxEmptyState {
                            anchors.fill: parent
                            visible: App.browseEntries.length === 0
                            glyph: "▤"
                            title: "目录为空"
                            description: "接收到的文件会保存在这里，支持直接打开、定位目录与删除（删除不可撤销）。"
                        }
                        ScrollView {
                            anchors.fill: parent
                            visible: App.browseEntries.length > 0
                            clip: true
                            contentWidth: availableWidth
                            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                            ColumnLayout {
                                width: parent.width
                                spacing: 4
                                Repeater {
                                    model: App.browseEntries
                                    Rectangle {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        implicitHeight: 40
                                        radius: 10
                                        color: entryMouse.containsMouse ? page.c.surfaceHover : "transparent"
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 8
                                            anchors.rightMargin: 6
                                            spacing: 8
                                            Text {
                                                text: modelData.isDir ? "▣" : (modelData.ext === "txt" || modelData.ext === "md" ? "▤" : "◆")
                                                font.pixelSize: 14
                                                color: modelData.isDir ? page.c.accent : page.c.textSecondary
                                                Layout.preferredWidth: 18
                                                horizontalAlignment: Text.AlignHCenter
                                            }
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 0
                                                Text {
                                                    text: modelData.name
                                                    color: page.c.text
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 13
                                                    elide: Text.ElideMiddle
                                                    Layout.fillWidth: true
                                                }
                                                Text {
                                                    text: modelData.sizeText + "  ·  " + modelData.modifiedText
                                                    color: page.c.textMuted
                                                    font.family: Theme.monoFamily
                                                    font.pixelSize: 11
                                                }
                                            }
                                            NxButton {
                                                visible: !modelData.isDir
                                                text: "打开"; variant: "ghost"; size: "sm"
                                                onClicked: App.openLocalFile(modelData.absPath)
                                            }
                                            NxButton {
                                                visible: !modelData.isDir
                                                text: "✕"; variant: "ghost"; size: "sm"
                                                onClicked: {
                                                    page.pendingDeletePath = modelData.absPath
                                                    page.pendingDeleteName = modelData.name
                                                }
                                            }
                                        }
                                        MouseArea {
                                            id: entryMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            acceptedButtons: Qt.LeftButton
                                            z: -1
                                            cursorShape: modelData.isDir ? Qt.PointingHandCursor : Qt.ArrowCursor
                                            onClicked: {
                                                if (modelData.isDir) App.browseOpen(modelData.relPath)
                                                else App.openLocalFile(modelData.absPath)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // 文本记录
            NxCard {
                Layout.fillWidth: true
                implicitHeight: 196
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8
                    RowLayout {
                        Text {
                            text: "文本 / 剪贴板记录"
                            color: page.c.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        NxBadge { text: App.texts.length + " 条"; kind: "muted" }
                    }
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Text {
                            anchors.centerIn: parent
                            visible: App.texts.length === 0
                            text: "暂无文本记录"
                            color: page.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                        }
                        ScrollView {
                            anchors.fill: parent
                            visible: App.texts.length > 0
                            clip: true
                            contentWidth: availableWidth
                            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                            ColumnLayout {
                                width: parent.width
                                spacing: 6
                                Repeater {
                                    model: App.texts
                                    Rectangle {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        implicitHeight: 44
                                        radius: 10
                                        color: page.c.surfaceAlt
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 10
                                            anchors.rightMargin: 8
                                            spacing: 8
                                            Text {
                                                text: modelData.direction === 0 ? "↑" : "↓"
                                                color: modelData.direction === 0 ? page.c.accentAlt : page.c.accent
                                                font.pixelSize: 13
                                                font.weight: Font.Bold
                                            }
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 0
                                                Text {
                                                    text: modelData.preview
                                                    color: page.c.text
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 12
                                                    elide: Text.ElideRight
                                                    Layout.fillWidth: true
                                                }
                                                Text {
                                                    text: (modelData.direction === 0 ? "发送给 " : "来自 ") + modelData.peerName + "  ·  " + modelData.timeText
                                                    color: page.c.textMuted
                                                    font.family: Theme.monoFamily
                                                    font.pixelSize: 11
                                                }
                                            }
                                            NxButton {
                                                text: "复制"; variant: "ghost"; size: "sm"
                                                onClicked: App.copyToClipboard(modelData.text)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // 删除确认（不可撤销，明确告知）
    Rectangle {
        anchors.fill: parent
        visible: page.pendingDeletePath.length > 0
        color: page.c.overlay
        z: 40
        Rectangle {
            anchors.centerIn: parent
            width: 400
            height: 196
            radius: 20
            color: page.c.surface
            border.width: 1
            border.color: page.c.borderStrong
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 22
                spacing: 10
                Text {
                    text: "删除文件"
                    color: page.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 16
                    font.weight: Font.Bold
                }
                Text {
                    text: "确定删除「" + page.pendingDeleteName + "」吗？\n文件删除是不可逆操作，无法撤销。"
                    color: page.c.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Item { Layout.fillHeight: true }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Item { Layout.fillWidth: true }
                    NxButton {
                        text: "取消"; variant: "outline"
                        onClicked: { page.pendingDeletePath = ""; page.pendingDeleteName = "" }
                    }
                    NxButton {
                        text: "确认删除"; variant: "danger"
                        onClicked: {
                            App.deleteFile(page.pendingDeletePath)
                            page.pendingDeletePath = ""
                            page.pendingDeleteName = ""
                        }
                    }
                }
            }
        }
    }

    // 清空历史确认
    property bool confirmClear: false
    Rectangle {
        anchors.fill: parent
        visible: page.confirmClear
        color: page.c.overlay
        z: 41
        Rectangle {
            anchors.centerIn: parent
            width: 400
            height: 200
            radius: 20
            color: page.c.surface
            border.width: 1
            border.color: page.c.borderStrong
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 22
                spacing: 10
                Text {
                    text: "清空传输历史"
                    color: page.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 16
                    font.weight: Font.Bold
                }
                Text {
                    text: "将删除全部历史记录，但不会删除已经接收的文件。此操作不可撤销。"
                    color: page.c.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Item { Layout.fillHeight: true }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Item { Layout.fillWidth: true }
                    NxButton { text: "取消"; variant: "outline"; onClicked: page.confirmClear = false }
                    NxButton {
                        text: "确认清空"; variant: "danger"
                        onClicked: { App.clearHistory(); page.confirmClear = false }
                    }
                }
            }
        }
    }
}
