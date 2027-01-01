import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"

Item {
    id: page
    readonly property var c: Theme.colors
    property bool showManual: false
    property string manualHost: ""
    property string manualPort: String(App.transferPort)
    readonly property int trustedCount: {
        var n = 0
        for (var i = 0; i < App.devices.length; ++i) if (App.devices[i].trusted) ++n
        return n
    }
    readonly property real cardWidth: Math.max(360, (width - 16) / 2)

    ColumnLayout {
        anchors.fill: parent
        spacing: 14

        // 指标卡
        RowLayout {
            Layout.fillWidth: true
            spacing: 14
            NxStat {
                Layout.fillWidth: true
                label: "在线设备"; value: String(App.onlineCount); glyph: "◈"; tint: page.c.accent
                sub: App.onlineCount > 0 ? "已建立 TLS 加密连接" : "等待发现或连接设备"
            }
            NxStat {
                Layout.fillWidth: true
                label: "可信设备"; value: String(page.trustedCount); glyph: "✓"; tint: page.c.success
                sub: "通过配对确认并记录指纹"
            }
            NxStat {
                Layout.fillWidth: true
                label: "历史设备"; value: String(Math.max(0, App.devices.length - App.onlineCount)); glyph: "◌"; tint: page.c.info
                sub: "曾连接过，当前不在线"
            }
            NxStat {
                Layout.fillWidth: true
                label: "传输端口"; value: String(App.transferPort); glyph: "⇄"; tint: page.c.purple
                sub: App.discoveryEnabled ? "UDP 局域网发现已开启" : "发现已关闭 · 手动连接"
            }
        }

        // 工具栏
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Text {
                text: "附近设备"
                color: page.c.text
                font.family: Theme.fontFamily
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
            NxBadge {
                text: App.discoveryEnabled ? "自动发现中 · UDP 广播" : "发现已关闭"
                kind: App.discoveryEnabled ? "accent" : "muted"
                dot: App.discoveryEnabled
            }
            Item { Layout.fillWidth: true }
            NxButton { text: "手动连接"; icon: "＋"; variant: "outline"; onClicked: page.showManual = !page.showManual }
            NxButton { text: "刷新"; icon: "⟳"; variant: "soft"; onClicked: App.refreshAll() }
        }

        // 手动连接面板
        Rectangle {
            Layout.fillWidth: true
            visible: page.showManual
            implicitHeight: manualRow.implicitHeight + 28
            radius: 16
            color: page.c.surface
            border.width: 1
            border.color: page.c.border

            RowLayout {
                id: manualRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10
                Text {
                    text: "手动连接"
                    color: page.c.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                }
                NxTextField {
                    Layout.preferredWidth: 220
                    placeholder: "对方 IP 地址，例如 192.168.1.20"
                    text: page.manualHost
                    onTextChanged: page.manualHost = text
                }
                NxTextField {
                    Layout.preferredWidth: 120
                    placeholder: "端口"
                    mono: true
                    text: page.manualPort
                    onTextChanged: page.manualPort = text
                    onAccepted: App.connectManual(page.manualHost, page.manualPort)
                }
                NxButton {
                    text: "连接"; icon: "⇄"; variant: "primary"
                    enabled: page.manualHost.trim().length > 0
                    onClicked: App.connectManual(page.manualHost, page.manualPort)
                }
                Item { Layout.fillWidth: true }
                Text {
                    text: "连接后需双方确认 6 位配对码才会建立信任"
                    color: page.c.textMuted
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                }
            }
        }

        // 设备网格 / 空状态
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            NxEmptyState {
                anchors.fill: parent
                visible: App.devices.length === 0
                glyph: "◎"
                title: "正在搜索局域网设备…"
                description: "请确保其他设备已打开 NexusTransfer 并处于同一局域网；也可以点击上方「手动连接」输入对方 IP 与端口。设备发现使用 UDP 广播，数据传输使用 TLS 加密的 TCP 连接。"
                actionText: "手动连接设备"
                onActionClicked: page.showManual = true
            }

            ScrollView {
                anchors.fill: parent
                visible: App.devices.length > 0
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                Flow {
                    id: deviceFlow
                    width: parent.width
                    spacing: 16

                    Repeater {
                        model: App.devices
                        Rectangle {
                            id: devCard
                            required property var modelData
                            width: page.cardWidth
                            height: 172
                            radius: 18
                            color: page.c.surface
                            border.width: 1
                            border.color: modelData.online ? Qt.rgba(page.c.accent.r, page.c.accent.g, page.c.accent.b, 0.38)
                                                          : (modelData.discovered ? Qt.rgba(page.c.info.r, page.c.info.g, page.c.info.b, 0.35) : page.c.border)
                            Behavior on border.color { ColorAnimation { duration: 150 } }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 10

                                RowLayout {
                                    spacing: 12
                                    Rectangle {
                                        width: 46; height: 46; radius: 14
                                        gradient: Gradient {
                                            orientation: Gradient.Horizontal
                                            GradientStop { position: 0.0; color: modelData.online ? page.c.accent : page.c.borderStrong }
                                            GradientStop { position: 1.0; color: modelData.online ? page.c.accentAlt : page.c.border }
                                        }
                                        Text {
                                            anchors.centerIn: parent
                                            text: (modelData.name || "?").substring(0, 1).toUpperCase()
                                            color: modelData.online ? page.c.accentText : page.c.textSecondary
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 20
                                            font.weight: Font.Bold
                                        }
                                    }
                                    ColumnLayout {
                                        spacing: 2
                                        Layout.fillWidth: true
                                        RowLayout {
                                            spacing: 8
                                            Text {
                                                text: modelData.name
                                                color: page.c.text
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 15
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                            NxBadge {
                                                text: modelData.online ? "已连接" : (modelData.discovered ? "可连接" : "离线")
                                                kind: modelData.online ? "success" : (modelData.discovered ? "info" : "muted")
                                                dot: true
                                            }
                                        }
                                        Text {
                                            text: modelData.os + "  ·  ID " + modelData.shortId
                                            color: page.c.textMuted
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 12
                                        }
                                    }
                                }

                                RowLayout {
                                    spacing: 8
                                    Text {
                                        text: "⌁ " + modelData.addressText
                                        color: page.c.textSecondary
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 12
                                    }
                                    NxBadge {
                                        text: modelData.trusted ? "已信任" : "未配对"
                                        kind: modelData.trusted ? "success" : "warning"
                                    }
                                    Item { Layout.fillWidth: true }
                                    // 信号强度条
                                    Row {
                                        spacing: 2
                                        visible: modelData.online
                                        Repeater {
                                            model: 4
                                            Rectangle {
                                                required property int index
                                                width: 4
                                                height: 5 + index * 3
                                                radius: 1.5
                                                anchors.bottom: parent.bottom
                                                color: index < modelData.signalBars ? page.c.accent : page.c.border
                                            }
                                        }
                                    }
                                    Text {
                                        visible: modelData.online
                                        text: modelData.latencyMs > 0 ? (modelData.latencyMs + " ms") : "已加密"
                                        color: page.c.textMuted
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 11
                                    }
                                }

                                RowLayout {
                                    spacing: 8
                                    Text {
                                        text: modelData.trusted ? ("指纹 " + modelData.fingerprintShort) : "尚未建立信任"
                                        color: page.c.textMuted
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 11
                                        Layout.fillWidth: true
                                        elide: Text.ElideMiddle
                                    }
                                    NxButton {
                                        visible: modelData.online
                                        text: "发送文件"; icon: "⇄"; variant: "primary"; size: "sm"
                                        onClicked: root.selectPeer(modelData.id, modelData.name)
                                    }
                                    NxButton {
                                        visible: !modelData.online && (modelData.ip || "").length > 0
                                        text: "连接"; variant: modelData.discovered ? "primary" : "soft"; size: "sm"
                                        onClicked: App.connectToDevice(modelData.id)
                                    }
                                    NxButton {
                                        visible: modelData.online
                                        text: "断开"; variant: "outline"; size: "sm"
                                        onClicked: App.disconnectPeer(modelData.id)
                                    }
                                    NxButton {
                                        text: "移除"; variant: "ghost"; size: "sm"
                                        onClicked: App.forgetDevice(modelData.id)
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
