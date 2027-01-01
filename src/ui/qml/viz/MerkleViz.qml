import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "../components"

// Merkle 树构建与损坏分块定位可视化
Item {
    id: root
    readonly property var c: Theme.colors
    property int chunkCount: 8
    property var trace: ({})
    property var frames: trace.frames || []
    property var levels: trace.levels || []
    property int step: 0
    property bool playing: false
    property real speed: 1.0
    readonly property var frame: (step >= 0 && step < frames.length) ? frames[step] : ({ op: "done", level: -1, index: -1, hash: "" })

    function rebuild() {
        playing = false
        trace = Viz.merkleTrace(chunkCount)
        step = 0
    }
    // 计算当前 step 下某层已构建的节点个数 / 是否最新
    function builtCount(level) {
        var n = 0
        for (var i = 0; i <= step && i < frames.length; ++i) {
            var f = frames[i]
            if (f.op === "leaf" && level === 0) n = Math.max(n, f.index + 1)
            else if (f.op === "combine" && f.level === level) n = Math.max(n, f.index + 1)
        }
        return n
    }
    function isLatest(level, idx) {
        if (step < 0 || step >= frames.length) return false
        return frames[step].level === level && frames[step].index === idx
    }
    // 展示时自顶向下（levels 数组自底向上，反转显示）
    function levelAt(displayIdx) { return levels[levels.length - 1 - displayIdx] }
    Component.onCompleted: rebuild()
    onChunkCountChanged: rebuild()

    Timer {
        interval: Math.max(60, 520 / root.speed)
        running: root.playing
        repeat: true
        onTriggered: {
            if (root.step < root.frames.length - 1) root.step += 1
            else root.playing = false
        }
    }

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
                spacing: 10
                Text {
                    text: "Merkle 树  ·  SHA-256（OpenSSL EVP）"
                    color: root.c.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                Row {
                    spacing: 4
                    NxButton { text: "−"; variant: "outline"; size: "sm"; enabled: root.chunkCount > 4; onClicked: root.chunkCount = Math.max(4, root.chunkCount - 2) }
                    Text {
                        text: root.chunkCount + " 个分块"
                        color: root.c.text
                        font.family: Theme.monoFamily
                        font.pixelSize: 12
                        width: 76; height: 32
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    NxButton { text: "＋"; variant: "outline"; size: "sm"; enabled: root.chunkCount < 16; onClicked: root.chunkCount = Math.min(16, root.chunkCount + 2) }
                }
                NxButton { text: "重新构建"; icon: "⟳"; variant: "soft"; size: "sm"; onClicked: root.rebuild() }
            }
        }

        NxPlayerBar {
            Layout.fillWidth: true
            length: root.frames.length
            step: root.step
            playing: root.playing
            speed: root.speed
            onResetRequested: { root.playing = false; root.step = 0 }
            onPrevRequested: { root.playing = false; root.step = Math.max(0, root.step - 1) }
            onToggleRequested: {
                if (root.step >= root.frames.length - 1) root.step = 0
                root.playing = !root.playing
            }
            onNextRequested: { root.playing = false; root.step = Math.min(root.frames.length - 1, root.step + 1) }
            onEndRequested: { root.playing = false; root.step = root.frames.length - 1 }
            onSpeedPicked: (v) => root.speed = v
            onSeekRequested: (i) => { root.playing = false; root.step = i }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 210
            radius: 18
            color: root.c.surface
            border.width: 1
            border.color: root.c.border
            clip: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 8
                RowLayout {
                    spacing: 10
                    Text {
                        text: "当前事件："
                        color: root.c.textMuted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                    }
                    NxBadge {
                        text: root.frame.op === "leaf" ? ("叶子哈希 #" + root.frame.index + "  " + (root.frame.hash || ""))
                              : (root.frame.op === "combine" ? ("合并第 " + root.frame.level + " 层 [" + root.frame.left + " | " + root.frame.right + "]  → " + root.frame.hash)
                                                             : ("根哈希 " + (root.trace.root || "").substring(0, 16) + "…"))
                        kind: root.frame.op === "leaf" ? "info" : (root.frame.op === "combine" ? "accent" : "success")
                        dot: true
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        text: "叶子 " + (root.trace.n || 0) + " 个 · 总事件 " + root.frames.length + " 帧"
                        color: root.c.textMuted
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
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
                        spacing: 8
                        Repeater {
                            model: root.levels.length
                            RowLayout {
                                id: lvRow
                                required property int index
                                readonly property var lv: root.levelAt(index)
                                readonly property int built: root.builtCount(lv.level)
                                Layout.fillWidth: true
                                spacing: 10
                                Text {
                                    text: lvRow.lv.label
                                    color: lvRow.index === 0 ? root.c.accent : root.c.textSecondary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    font.weight: lvRow.index === 0 ? Font.DemiBold : Font.Normal
                                    Layout.preferredWidth: 112
                                }
                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Repeater {
                                        model: lvRow.lv.hashes
                                        Rectangle {
                                            required property int index
                                            required property var modelData
                                            readonly property bool done: index < lvRow.built
                                            readonly property bool latest: root.isLatest(lvRow.lv.level, index)
                                            implicitHeight: 26
                                            implicitWidth: chipText.implicitWidth + 16
                                            radius: 8
                                            color: latest ? Qt.rgba(root.c.warning.r, root.c.warning.g, root.c.warning.b, 0.28)
                                                          : (done ? Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.16)
                                                                  : (lvRow.index === 0 && done ? Qt.rgba(root.c.success.r, root.c.success.g, root.c.success.b, 0.28) : "transparent"))
                                            border.width: 1
                                            border.color: latest ? root.c.warning : (done ? (lvRow.index === 0 ? root.c.success : Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.5)) : root.c.border)
                                            Text {
                                                id: chipText
                                                anchors.centerIn: parent
                                                text: done ? modelData : "········"
                                                color: done ? root.c.text : root.c.textMuted
                                                font.family: Theme.monoFamily
                                                font.pixelSize: 11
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

        // 校验与损坏定位
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: verifyRow.implicitHeight + 24
            radius: 16
            color: root.c.surfaceAlt
            border.width: 1
            border.color: root.c.border
            RowLayout {
                id: verifyRow
                anchors.fill: parent
                anchors.margins: 12
                spacing: 14
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Text {
                        text: "完整性校验与损坏分块定位"
                        color: root.c.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Text {
                        text: "接收端逐块校验：分块哈希 == 邀约叶子哈希；全部完成后重建 Merkle 根并与邀约根比对。\n"
                              + "演示：篡改分块 #" + (root.trace.corruptIndex || 0) + " → verifyLeaves = " + (root.trace.badValid ? "true" : "false")
                              + "，locateCorrupted 定位损坏分块 [" + (root.trace.corruptFound || []).join(", ") + "]，仅重传这些分块。"
                        color: root.c.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                        lineHeight: 1.3
                    }
                }
                ColumnLayout {
                    spacing: 2
                    NxBadge { text: "原始叶子根校验 " + (root.trace.goodValid ? "通过 ✓" : "失败"); kind: root.trace.goodValid ? "success" : "danger" }
                    NxBadge { text: "篡改后根校验 " + (root.trace.badValid ? "通过" : "失败（预期）"); kind: root.trace.badValid ? "warning" : "success" }
                    NxBadge { text: "Merkle 证明 " + (root.trace.proofLength || 0) + " 个兄弟哈希 · " + (root.trace.proofOk ? "验证通过" : "失败"); kind: root.trace.proofOk ? "success" : "danger" }
                }
            }
        }
    }
}
