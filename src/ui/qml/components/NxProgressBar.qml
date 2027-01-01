import QtQuick

// 进度条：渐变填充 + 动画过渡
Item {
    id: root
    property real value: 0.0 // 0..1
    property real barHeight: 6
    property bool running: false
    readonly property var c: Theme.colors
    implicitHeight: barHeight + 6

    Rectangle {
        id: track
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        height: root.barHeight
        radius: height / 2
        color: Theme.isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0.05, 0.12, 0.2, 0.08)

        Rectangle {
            id: fill
            height: parent.height
            radius: parent.radius
            width: parent.width * Math.max(0, Math.min(1, root.value))
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: root.c.accentAlt }
                GradientStop { position: 1.0; color: root.c.accent }
            }
            Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

            // 运行中的流光
            Rectangle {
                visible: root.running && fill.width > 16
                width: 46
                height: parent.height
                radius: parent.radius
                color: "white"
                opacity: 0.22
                x: -width
                NumberAnimation on x {
                    running: root.running
                    loops: Animation.Infinite
                    from: -50
                    to: fill.width
                    duration: 1300
                }
            }
        }
    }
}
