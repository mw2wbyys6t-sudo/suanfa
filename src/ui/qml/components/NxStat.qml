import QtQuick
import QtQuick.Layouts

// 指标卡
Rectangle {
    id: root
    property string label: ""
    property string value: ""
    property string sub: ""
    property string glyph: ""
    property color tint: Theme.colors.accent
    property bool compact: false
    readonly property var c: Theme.colors

    implicitHeight: compact ? 74 : 96
    radius: 16
    color: c.surface
    border.width: 1
    border.color: c.border

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 12
        Rectangle {
            width: root.compact ? 34 : 42
            height: width
            radius: 12
            color: Qt.rgba(root.tint.r, root.tint.g, root.tint.b, 0.14)
            Text {
                anchors.centerIn: parent
                text: root.glyph
                font.pixelSize: root.compact ? 16 : 19
                color: root.tint
            }
        }
        ColumnLayout {
            spacing: 1
            Layout.fillWidth: true
            Text {
                text: root.label
                color: root.c.textMuted
                font.family: Theme.fontFamily
                font.pixelSize: 12
            }
            Text {
                text: root.value
                color: root.c.text
                font.family: Theme.monoFamily
                font.pixelSize: root.compact ? 17 : 21
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            Text {
                visible: root.sub.length > 0
                text: root.sub
                color: root.c.textSecondary
                font.family: Theme.fontFamily
                font.pixelSize: 11
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }
    }
}
