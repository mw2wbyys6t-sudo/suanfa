import QtQuick

// NexusTransfer 设计系统 — 卡片容器
Rectangle {
    id: root
    property color fill: Theme.colors.surface
    property color line: Theme.colors.border
    property int pad: 18
    property bool interactive: false
    property alias hovered: ma.containsMouse
    default property alias childrenHolder: root.data

    color: fill
    radius: Theme.radiusLg
    border.width: 1
    border.color: interactive && ma.containsMouse ? Theme.colors.borderStrong : line
    Behavior on border.color { ColorAnimation { duration: 140 } }
    Behavior on scale { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
    scale: interactive && ma.containsMouse ? 1.008 : 1.0

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: root.interactive
        acceptedButtons: Qt.NoButton
        z: -1
    }
}
