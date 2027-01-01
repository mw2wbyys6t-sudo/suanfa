import QtQuick

// 状态徽章：根据 kind 自动取色
Rectangle {
    id: root
    property string text: ""
    property string kind: "accent" // accent | success | warning | danger | info | muted | purple | orange
    property bool dot: false
    readonly property var c: Theme.colors
    readonly property color fg: {
        switch (kind) {
        case "success": return c.success
        case "warning": return c.warning
        case "danger": return c.danger
        case "info": return c.info
        case "purple": return c.purple
        case "orange": return c.orange
        case "muted": return c.textMuted
        default: return c.accent
        }
    }
    implicitHeight: 24
    implicitWidth: badgeRow.implicitWidth + 18
    radius: height / 2
    color: Qt.rgba(fg.r, fg.g, fg.b, Theme.isDark ? 0.16 : 0.12)

    Row {
        id: badgeRow
        anchors.centerIn: parent
        spacing: 5
        Rectangle {
            visible: root.dot
            width: 6; height: 6; radius: 3
            color: root.fg
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            text: root.text
            color: root.fg
            font.family: Theme.fontFamily
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }
    }
}
