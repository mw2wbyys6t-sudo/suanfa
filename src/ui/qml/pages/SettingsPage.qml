import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs
import "../components"

Item {
    id: page
    readonly property var c: Theme.colors
    property string nameDraft: App.deviceName

    FolderDialog {
        id: dirDialog
        title: "选择默认接收目录"
        onAccepted: App.acceptDir = selectedFolder.toString().replace("file://", "")
    }

    Connections {
        target: App
        function onInfoChanged() { page.nameDraft = App.deviceName }
    }

    ScrollView {
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        RowLayout {
            width: parent.width
            spacing: 18

            // ================= 左列 =================
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 14

                // 设备身份
                NxCard {
                    Layout.fillWidth: true
                    implicitHeight: idCol.implicitHeight + 36
                    ColumnLayout {
                        id: idCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 18
                        anchors.rightMargin: 18
                        anchors.topMargin: 18
                        spacing: 12

                        RowLayout {
                            spacing: 8
                            Text {
                                text: "设备身份"
                                color: page.c.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            NxBadge { text: "TLS 自签名证书 · 指纹信任"; kind: "accent" }
                        }
                        RowLayout {
                            spacing: 10
                            Text { text: "设备名称"; color: page.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            NxTextField {
                                Layout.preferredWidth: 240
                                placeholder: "其他设备看到的名字"
                                text: page.nameDraft
                                onTextChanged: page.nameDraft = text
                            }
                            NxButton {
                                text: "保存"; variant: "primary"; size: "sm"
                                enabled: page.nameDraft.trim().length > 0 && page.nameDraft !== App.deviceName
                                onClicked: App.deviceName = page.nameDraft
                            }
                        }
                        RowLayout {
                            spacing: 10
                            Text { text: "设备 ID"; color: page.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            Text {
                                text: App.deviceId
                                color: page.c.text
                                font.family: Theme.monoFamily
                                font.pixelSize: 12
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                            }
                            NxButton { text: "复制"; variant: "ghost"; size: "sm"; onClicked: App.copyToClipboard(App.deviceId) }
                        }
                        RowLayout {
                            spacing: 10
                            Text { text: "证书指纹"; color: page.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            Text {
                                text: App.fingerprint
                                color: page.c.textSecondary
                                font.family: Theme.monoFamily
                                font.pixelSize: 12
                                Layout.fillWidth: true
                                wrapMode: Text.WrapAnywhere
                            }
                            NxButton { text: "复制"; variant: "ghost"; size: "sm"; onClicked: App.copyToClipboard(App.fingerprint) }
                        }
                        Text {
                            text: "配对成功后，对端设备会记录本机指纹；若之后出现同 ID 但指纹不同的设备，连接会被直接拒绝（防冒充）。"
                            color: page.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }

                // 接收与存储
                NxCard {
                    Layout.fillWidth: true
                    implicitHeight: recvCol.implicitHeight + 36
                    ColumnLayout {
                        id: recvCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 18
                        anchors.rightMargin: 18
                        anchors.topMargin: 18
                        spacing: 12

                        Text {
                            text: "接收与存储"
                            color: page.c.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        RowLayout {
                            spacing: 10
                            Text { text: "接收目录"; color: page.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            Rectangle {
                                Layout.fillWidth: true
                                height: 36
                                radius: 10
                                color: page.c.inputBg
                                border.width: 1
                                border.color: page.c.border
                                Text {
                                    anchors.left: parent.left
                                    anchors.leftMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width - 24
                                    text: App.acceptDir
                                    color: page.c.text
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 12
                                    elide: Text.ElideMiddle
                                }
                            }
                            NxButton { text: "更改"; variant: "outline"; size: "sm"; onClicked: dirDialog.open() }
                            NxButton { text: "打开"; variant: "ghost"; size: "sm"; onClicked: App.openLocalFolder(App.acceptDir) }
                        }
                        RowLayout {
                            spacing: 10
                            Text { text: "自动接收"; color: page.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            NxToggle { checked: App.autoAccept; onToggled: (v) => App.autoAccept = v }
                            Text {
                                text: "开启后文件邀约将自动接受（默认关闭：所有接收都需要你确认）"
                                color: page.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }
                        RowLayout {
                            spacing: 10
                            Text { text: "自动收文本"; color: page.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            NxToggle { checked: App.acceptText; onToggled: (v) => App.acceptText = v }
                            Text {
                                text: "文本/剪贴板内容同样需要授权，默认关闭"
                                color: page.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                Layout.fillWidth: true
                            }
                        }
                        RowLayout {
                            spacing: 10
                            Text { text: "去重检测"; color: page.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 13; Layout.preferredWidth: 84 }
                            NxToggle { checked: App.skipDuplicates; onToggled: (v) => App.skipDuplicates = v }
                            Text {
                                text: "若本地已有相同 SHA-256 的文件，则跳过重复传输"
                                color: page.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                Layout.fillWidth: true
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            height: 1
                            color: page.c.border
                        }
                        RowLayout {
                            spacing: 14
                            Text {
                                text: "存储空间"
                                color: page.c.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                Layout.preferredWidth: 84
                            }
                            NxProgressBar {
                                Layout.fillWidth: true
                                value: App.storageInfo.usedPercent || 0
                                barHeight: 8
                            }
                            Text {
                                text: "可用 " + (App.storageInfo.freeText || "--") + " / " + (App.storageInfo.totalText || "--")
                                color: page.c.textSecondary
                                font.family: Theme.monoFamily
                                font.pixelSize: 12
                            }
                        }
                        RowLayout {
                            spacing: 20
                            Text {
                                text: "已接收文件 " + (App.storageInfo.receivedFiles || 0) + " 个 · " + (App.storageInfo.receivedBytesText || "0 B")
                                color: page.c.textSecondary
                                font.family: Theme.monoFamily
                                font.pixelSize: 12
                            }
                            Text {
                                text: "未完成临时文件 " + (App.storageInfo.tempFiles || 0) + " 个 · " + (App.storageInfo.tempBytesText || "0 B")
                                color: page.c.textSecondary
                                font.family: Theme.monoFamily
                                font.pixelSize: 12
                            }
                            Text {
                                text: "数据库 " + (App.storageInfo.dbBytesText || "--")
                                color: page.c.textMuted
                                font.family: Theme.monoFamily
                                font.pixelSize: 12
                            }
                        }
                    }
                }

                // 诊断日志
                NxCard {
                    Layout.fillWidth: true
                    implicitHeight: 226
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 8
                        RowLayout {
                            Text {
                                text: "运行日志与诊断"
                                color: page.c.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            Item { Layout.fillWidth: true }
                            NxButton {
                                text: "复制诊断信息"; variant: "ghost"; size: "sm"
                                onClicked: App.copyToClipboard("NexusTransfer 诊断\n设备: " + App.deviceName + " (" + App.deviceId + ")\n指纹: " + App.fingerprint
                                                              + "\n端口: " + App.transferPort + "\n接收目录: " + App.acceptDir
                                                              + "\n历史记录: " + App.overview.completedCount + " 完成 / " + App.overview.failedCount + " 失败")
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
                                    model: App.logs.slice(-8).reverse()
                                    Text {
                                        required property var modelData
                                        width: parent.width
                                        text: modelData.time + "  [" + modelData.level + "]  " + modelData.message
                                        color: modelData.level === "warn" ? page.c.warning
                                               : (modelData.level === "error" ? page.c.danger : page.c.textSecondary)
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // ================= 右列 =================
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 14

                // 传输性能
                NxCard {
                    Layout.fillWidth: true
                    implicitHeight: perfCol.implicitHeight + 36
                    ColumnLayout {
                        id: perfCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 18
                        anchors.rightMargin: 18
                        anchors.topMargin: 18
                        spacing: 12

                        Text {
                            text: "传输性能与调度"
                            color: page.c.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        // 并发
                        RowLayout {
                            spacing: 10
                            Text { text: "最大并发任务"; color: page.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 13; Layout.preferredWidth: 110 }
                            NxButton { text: "−"; variant: "outline"; size: "sm"; enabled: App.maxConcurrent > 1; onClicked: App.maxConcurrent = App.maxConcurrent - 1 }
                            Text {
                                text: String(App.maxConcurrent)
                                color: page.c.text
                                font.family: Theme.monoFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                horizontalAlignment: Text.AlignHCenter
                                Layout.preferredWidth: 28
                            }
                            NxButton { text: "＋"; variant: "outline"; size: "sm"; enabled: App.maxConcurrent < 8; onClicked: App.maxConcurrent = App.maxConcurrent + 1 }
                            Text {
                                text: "同时进行的任务数上限，其余任务按优先级 + 等待老化在堆中排队"
                                color: page.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                            }
                        }
                        // 分块大小
                        RowLayout {
                            spacing: 10
                            Text { text: "分块大小"; color: page.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 13; Layout.preferredWidth: 110 }
                            NxSelect {
                                implicitWidth: 140
                                options: [
                                    { label: "256 KB", value: "256" }, { label: "512 KB", value: "512" },
                                    { label: "1 MB", value: "1024" }, { label: "2 MB", value: "2048" },
                                    { label: "4 MB", value: "4096" }, { label: "8 MB", value: "8192" }
                                ]
                                value: String(App.chunkSizeKB)
                                onPicked: (v) => App.chunkSizeKB = parseInt(v)
                            }
                            Text {
                                text: "大文件被切分为独立编号分块（含偏移与 SHA-256）；修改在重启后对新建任务生效"
                                color: page.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                            }
                        }
                        // 滑动窗口
                        RowLayout {
                            spacing: 10
                            Text { text: "滑动窗口"; color: page.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 13; Layout.preferredWidth: 110 }
                            NxSelect {
                                implicitWidth: 140
                                options: [
                                    { label: "4 块", value: "4" }, { label: "8 块", value: "8" },
                                    { label: "16 块", value: "16" }, { label: "32 块", value: "32" },
                                    { label: "64 块", value: "64" }
                                ]
                                value: String(App.windowChunks)
                                onPicked: (v) => App.windowChunks = parseInt(v)
                            }
                            Text {
                                text: "每个任务在途（已发送未确认）分块上限，控制内存与磁盘写入压力"
                                color: page.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                            }
                        }
                        // 限速
                        RowLayout {
                            spacing: 10
                            Text { text: "发送限速"; color: page.c.textSecondary; font.family: Theme.fontFamily; font.pixelSize: 13; Layout.preferredWidth: 110 }
                            NxSelect {
                                implicitWidth: 140
                                options: [
                                    { label: "不限速", value: "0" }, { label: "256 KB/s", value: "256" },
                                    { label: "512 KB/s", value: "512" }, { label: "1 MB/s", value: "1024" },
                                    { label: "2 MB/s", value: "2048" }, { label: "5 MB/s", value: "5120" },
                                    { label: "10 MB/s", value: "10240" }
                                ]
                                value: String(App.rateLimitKBps)
                                onPicked: (v) => App.rateLimitKBps = parseInt(v)
                            }
                            Text {
                                text: "令牌桶动态限速，立即生效"
                                color: page.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                Layout.fillWidth: true
                            }
                        }
                    }
                }

                // 外观
                NxCard {
                    Layout.fillWidth: true
                    implicitHeight: 108
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 12
                        ColumnLayout {
                            spacing: 2
                            Text {
                                text: "外观主题"
                                color: page.c.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            Text {
                                text: "深色与浅色双主题，统一设计令牌（颜色 / 字体 / 圆角 / 间距）"
                                color: page.c.textMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                            }
                        }
                        Item { Layout.fillWidth: true }
                        Row {
                            spacing: 6
                            Repeater {
                                model: [{ label: "深色", value: "dark" }, { label: "浅色", value: "light" }]
                                Rectangle {
                                    required property var modelData
                                    width: 76; height: 34; radius: 10
                                    color: Theme.mode === modelData.value ? page.c.accentSoft : "transparent"
                                    border.width: 1
                                    border.color: Theme.mode === modelData.value ? page.c.accent : page.c.border
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: Theme.mode === modelData.value ? page.c.accent : page.c.textSecondary
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 13
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: Theme.mode = modelData.value
                                    }
                                }
                            }
                        }
                    }
                }

                // 可信设备管理
                NxCard {
                    Layout.fillWidth: true
                    implicitHeight: trustCol.implicitHeight + 36
                    ColumnLayout {
                        id: trustCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 18
                        anchors.rightMargin: 18
                        anchors.topMargin: 18
                        spacing: 10

                        RowLayout {
                            Text {
                                text: "可信设备管理"
                                color: page.c.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            Item { Layout.fillWidth: true }
                            NxBadge { text: App.devices.length + " 台已记录"; kind: "muted" }
                        }
                        Text {
                            visible: App.devices.length === 0
                            text: "尚未连接过任何设备。完成一次配对后，设备证书指纹会被记录并显示在这里。"
                            color: page.c.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                        Repeater {
                            model: App.devices
                            Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 52
                                radius: 12
                                color: page.c.surfaceAlt
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 8
                                    spacing: 10
                                    Text {
                                        text: modelData.trusted ? "✓" : "◌"
                                        color: modelData.trusted ? page.c.success : page.c.textMuted
                                        font.pixelSize: 14
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        Text {
                                            text: modelData.name + "  ·  " + modelData.shortId
                                            color: page.c.text
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 13
                                            font.weight: Font.DemiBold
                                        }
                                        Text {
                                            text: (modelData.trusted ? "指纹 " + modelData.fingerprintShort : "未信任") + "  ·  " + modelData.lastSeenText
                                            color: page.c.textMuted
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 11
                                        }
                                    }
                                    NxBadge { text: modelData.online ? "在线" : "离线"; kind: modelData.online ? "success" : "muted" }
                                    NxButton {
                                        text: "移除信任"; variant: "ghost"; size: "sm"
                                        onClicked: App.forgetDevice(modelData.id)
                                    }
                                }
                            }
                        }
                    }
                }

                // 网络设置说明
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: netCol.implicitHeight + 32
                    radius: 16
                    color: page.c.surfaceAlt
                    border.width: 1
                    border.color: page.c.border
                    ColumnLayout {
                        id: netCol
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        anchors.topMargin: 16
                        spacing: 6
                        Text {
                            text: "网络设置"
                            color: page.c.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: "· 设备发现：UDP 广播（发现端口 " + "45654" + "），每 2 秒宣告一次设备身份与已验证链路\n"
                                  + "· 数据传输：TLS 1.2+ over TCP（当前监听端口 " + App.transferPort + "）\n"
                                  + "· 当前平台仅支持局域网直连；跨互联网传输需额外的信令、NAT 穿透与中继，未在本版本实现"
                            color: page.c.textSecondary
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            lineHeight: 1.35
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }
                }
            }
        }
    }
}
