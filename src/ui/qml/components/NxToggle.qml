import QtQuick

// 开关
Item {
    id: root
    property bool checked: false
    property bool enabled: true
    signal toggled(bool value)
    readonly property var c: Theme.colors
    implicitWidth: 44
    implicitHeight: 24
    opacity: enabled ? 1 : 0.45

    Rectangle {
        id: track
        anchors.fill: parent
        radius: height / 2
        color: root.checked ? root.c.accent : (Theme.isDark ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(0.05, 0.12, 0.2, 0.16))
        Behavior on color { ColorAnimation { duration: 150 } }

        Rectangle {
            id: knob
            width: 18; height: 18; radius: 9
            anchors.verticalCenter: parent.verticalCenter
            x: root.checked ? parent.width - width - 3 : 3
            color: root.checked ? root.c.accentText : (Theme.isDark ? "#E9F1FF" : "#FFFFFF")
            Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        enabled: root.enabled
        onClicked: {
            root.checked = !root.checked
            root.toggled(root.checked)
        }
    }
}
