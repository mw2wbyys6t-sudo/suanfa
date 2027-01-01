import QtQuick
import QtQuick.Layouts

// 算法可视化回放控制条：重置 / 上一步 / 播放暂停 / 下一步 / 跳到末尾 / 进度 / 速度
Rectangle {
    id: root
    property int length: 0
    property int step: 0
    property bool playing: false
    property real speed: 1.0
    property string unit: "步"
    signal resetRequested()
    signal prevRequested()
    signal toggleRequested()
    signal nextRequested()
    signal endRequested()
    signal speedPicked(real value)
    signal seekRequested(int index)

    readonly property var c: Theme.colors
    implicitHeight: 52
    radius: 14
    color: c.surfaceAlt
    border.width: 1
    border.color: c.border

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 8

        NxButton { text: "⏮"; variant: "ghost"; size: "sm"; enabled: root.step > 0; onClicked: root.resetRequested() }
        NxButton { text: "◀"; variant: "ghost"; size: "sm"; enabled: root.step > 0; onClicked: root.prevRequested() }
        NxButton {
            text: root.playing ? "⏸ 暂停" : "▶ 播放"
            variant: "primary"; size: "sm"
            implicitWidth: 92
            onClicked: root.toggleRequested()
        }
        NxButton { text: "▶"; variant: "ghost"; size: "sm"; enabled: root.step < root.length - 1; onClicked: root.nextRequested() }
        NxButton { text: "⏭"; variant: "ghost"; size: "sm"; enabled: root.step < root.length - 1; onClicked: root.endRequested() }

        // 进度滑条
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 24
            Rectangle {
                id: track
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: 6; radius: 3
                color: Theme.isDark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0.05, 0.12, 0.2, 0.10)
                Rectangle {
                    height: parent.height; radius: 3
                    width: parent.width * (root.length > 1 ? root.step / (root.length - 1) : 0)
                    color: root.c.accent
                }
                Rectangle {
                    width: 14; height: 14; radius: 7
                    color: root.c.accent
                    border.width: 3; border.color: root.c.surface
                    anchors.verticalCenter: parent.verticalCenter
                    x: Math.max(0, Math.min(track.width - width, track.width * (root.length > 1 ? root.step / (root.length - 1) : 0) - width / 2))
                }
                MouseArea {
                    anchors.fill: parent
                    anchors.topMargin: -8
                    anchors.bottomMargin: -8
                    onClicked: (mouse) => {
                        if (root.length > 1) {
                            var ratio = Math.max(0, Math.min(1, mouse.x / track.width))
                            root.seekRequested(Math.round(ratio * (root.length - 1)))
                        }
                    }
                }
            }
        }

        Text {
            text: (root.step + 1) + " / " + Math.max(1, root.length) + " " + root.unit
            color: root.c.textSecondary
            font.family: Theme.monoFamily
            font.pixelSize: 12
            Layout.preferredWidth: 96
            horizontalAlignment: Text.AlignRight
        }

        // 速度
        Row {
            spacing: 2
            Repeater {
                model: [1, 2, 4, 8]
                Rectangle {
                    required property var modelData
                    width: 30; height: 24; radius: 7
                    color: root.speed === modelData ? Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.2) : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: modelData + "x"
                        font.family: Theme.monoFamily
                        font.pixelSize: 11
                        color: root.speed === modelData ? root.c.accent : root.c.textMuted
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.speedPicked(modelData)
                    }
                }
            }
        }
    }
}
