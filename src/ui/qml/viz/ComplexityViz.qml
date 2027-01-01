import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// 复杂度速查表
Item {
    id: root
    readonly property var c: Theme.colors
    readonly property var rows: Viz.complexityTable()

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
                anchors.leftMargin: 16
                anchors.rightMargin: 14
                spacing: 10
                Text {
                    text: "数据结构与算法复杂度速查表"
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                NxBadge { text: "全部为自研实现（SHA-256 由 OpenSSL 提供）"; kind: "accent" }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 18
            color: root.c.surface
            border.width: 1
            border.color: root.c.border
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 0

                // 表头
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 38
                    radius: 10
                    color: root.c.surfaceAlt
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 8
                        Text { text: "数据结构 / 算法"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold; Layout.preferredWidth: 176 }
                        Text { text: "操作"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold; Layout.preferredWidth: 236 }
                        Text { text: "时间复杂度"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold; Layout.preferredWidth: 250 }
                        Text { text: "空间复杂度"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold; Layout.preferredWidth: 118 }
                        Text { text: "业务应用"; color: root.c.textMuted; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold; Layout.fillWidth: true }
                    }
                }
                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ColumnLayout {
                        width: parent.width
                        spacing: 3
                        Repeater {
                            model: root.rows
                            Rectangle {
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                implicitHeight: 40
                                radius: 9
                                color: index % 2 === 0 ? "transparent" : Qt.rgba(root.c.surfaceAlt.r, root.c.surfaceAlt.g, root.c.surfaceAlt.b, 0.45)
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 8
                                    Text {
                                        text: modelData.name
                                        color: root.c.text
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                        Layout.preferredWidth: 176
                                    }
                                    Text {
                                        text: modelData.op
                                        color: root.c.textSecondary
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                        Layout.preferredWidth: 236
                                    }
                                    Text {
                                        text: modelData.time
                                        color: root.c.accent
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                        Layout.preferredWidth: 250
                                    }
                                    Text {
                                        text: modelData.space
                                        color: root.c.purple
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                        Layout.preferredWidth: 118
                                    }
                                    Text {
                                        text: modelData.note
                                        color: root.c.textMuted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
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
