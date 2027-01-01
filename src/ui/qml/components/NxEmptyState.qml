import QtQuick
import QtQuick.Layouts

// 空状态
ColumnLayout {
    id: root
    property string glyph: "◌"
    property string title: ""
    property string description: ""
    property string actionText: ""
    signal actionClicked()
    spacing: 10
    readonly property var c: Theme.colors

    Item { Layout.fillHeight: true }
    Rectangle {
        Layout.alignment: Qt.AlignHCenter
        width: 76; height: 76; radius: 38
        color: Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.10)
        border.width: 1
        border.color: Qt.rgba(root.c.accent.r, root.c.accent.g, root.c.accent.b, 0.28)
        Text {
            anchors.centerIn: parent
            text: root.glyph
            font.pixelSize: 30
            color: root.c.accent
        }
    }
    Text {
        Layout.alignment: Qt.AlignHCenter
        text: root.title
        color: root.c.text
        font.family: Theme.fontFamily
        font.pixelSize: 16
        font.weight: Font.DemiBold
    }
    Text {
        Layout.alignment: Qt.AlignHCenter
        Layout.maximumWidth: 420
        text: root.description
        color: root.c.textMuted
        font.family: Theme.fontFamily
        font.pixelSize: 13
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        lineHeight: 1.35
    }
    NxButton {
        visible: root.actionText.length > 0
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: 6
        text: root.actionText
        variant: "primary"
        onClicked: root.actionClicked()
    }
    Item { Layout.fillHeight: true }
}
