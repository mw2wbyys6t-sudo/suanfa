import QtQuick

// 输入框
Rectangle {
    id: root
    property alias text: input.text
    property string placeholder: ""
    property bool mono: false
    property int inputHeight: 40
    property alias inputItem: input
    signal accepted()
    readonly property var c: Theme.colors

    implicitHeight: inputHeight
    radius: 11
    color: c.inputBg
    border.width: 1
    border.color: input.activeFocus ? c.accent : c.border
    Behavior on border.color { ColorAnimation { duration: 120 } }

    TextInput {
        id: input
        anchors.fill: parent
        anchors.leftMargin: 13
        anchors.rightMargin: 13
        verticalAlignment: TextInput.AlignVCenter
        font.family: root.mono ? Theme.monoFamily : Theme.fontFamily
        font.pixelSize: 14
        color: root.c.text
        selectionColor: root.c.accent
        selectedTextColor: root.c.accentText
        selectByMouse: true
        clip: true
        onAccepted: root.accepted()
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.placeholder
            visible: input.text.length === 0 && !input.activeFocus
            color: root.c.textMuted
            font.family: root.mono ? Theme.monoFamily : Theme.fontFamily
            font.pixelSize: 14
        }
    }
}
