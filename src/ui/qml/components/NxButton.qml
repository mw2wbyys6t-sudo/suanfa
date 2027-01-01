import QtQuick
import QtQuick.Controls.Basic

// NexusTransfer 设计系统 — 按钮
Rectangle {
    id: root
    property string text: ""
    property string icon: ""
    property string variant: "primary" // primary | ghost | outline | danger | soft
    property string size: "md"         // sm | md | lg
    property bool enabled: true
    property alias hovered: ma.containsMouse
    signal clicked()

    readonly property var c: Theme.colors
    readonly property bool isPrimary: variant === "primary"
    readonly property bool isDanger: variant === "danger"
    readonly property bool isGhost: variant === "ghost"
    readonly property bool isOutline: variant === "outline"
    readonly property bool isSoft: variant === "soft"

    implicitHeight: size === "sm" ? 32 : (size === "lg" ? 46 : 40)
    implicitWidth: row.implicitWidth + (size === "sm" ? 24 : 34)
    radius: size === "sm" ? 9 : 12
    opacity: enabled ? 1.0 : 0.42
    scale: ma.pressed ? 0.97 : 1.0
    Behavior on scale { NumberAnimation { duration: 90 } }

    color: {
        if (isPrimary) return hovered ? Qt.lighter(c.accent, 1.08) : c.accent
        if (isDanger) return hovered ? Qt.rgba(0.97, 0.44, 0.44, 0.26) : Qt.rgba(0.97, 0.44, 0.44, 0.14)
        if (isSoft) return hovered ? Qt.rgba(1, 1, 1, 0.10) : c.accentSoft
        if (isOutline) return hovered ? c.surfaceHover : "transparent"
        return hovered ? c.surfaceHover : "transparent"
    }
    border.width: isOutline ? 1 : 0
    border.color: c.borderStrong
    Behavior on color { ColorAnimation { duration: 120 } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        Text {
            visible: root.icon !== ""
            text: root.icon
            font.family: Theme.fontFamily
            font.pixelSize: root.size === "sm" ? 13 : 15
            anchors.verticalCenter: parent.verticalCenter
            color: isPrimary ? c.accentText : (isDanger ? c.danger : (isSoft ? c.accent : c.text))
        }
        Text {
            text: root.text
            font.family: Theme.fontFamily
            font.pixelSize: root.size === "sm" ? 13 : (root.size === "lg" ? 15 : 14)
            font.weight: Font.DemiBold
            anchors.verticalCenter: parent.verticalCenter
            color: {
                if (isPrimary) return c.accentText
                if (isDanger) return c.danger
                if (isSoft) return c.accent
                if (isGhost) return root.hovered ? c.text : c.textSecondary
                return c.text
            }
        }
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        enabled: root.enabled
        onClicked: root.clicked()
    }
}
