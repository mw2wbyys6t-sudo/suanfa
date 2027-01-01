import QtQuick
import QtQuick.Controls.Basic

// 下拉选择器：options = [{label, value}]
ComboBox {
    id: root
    property var options: []
    property string value: ""
    property int controlHeight: 36
    signal picked(string value)
    readonly property var c: Theme.colors

    implicitHeight: controlHeight
    implicitWidth: 160
    font.family: Theme.fontFamily
    font.pixelSize: 13
    hoverEnabled: true

    function indexOfValue(v) {
        for (var i = 0; i < options.length; ++i) {
            if (options[i].value === v) return i
        }
        return 0
    }
    model: options
    textRole: "label"
    currentIndex: indexOfValue(value)
    onActivated: (index) => {
        if (index >= 0 && index < options.length) root.picked(options[index].value)
    }

    background: Rectangle {
        radius: 10
        color: root.hovered ? root.c.surfaceHover : root.c.inputBg
        border.width: 1
        border.color: root.popup.visible ? root.c.accent : root.c.border
        Behavior on color { ColorAnimation { duration: 120 } }
    }
    contentItem: Text {
        leftPadding: 12
        rightPadding: 24
        verticalAlignment: Text.AlignVCenter
        text: root.displayText
        color: root.c.text
        font: root.font
        elide: Text.ElideRight
    }
    indicator: Text {
        x: root.width - width - 10
        y: (root.height - height) / 2
        text: "▾"
        color: root.c.textSecondary
        font.pixelSize: 13
    }
    delegate: ItemDelegate {
        id: del
        width: root.width
        height: 34
        highlighted: root.highlightedIndex === index
        contentItem: Text {
            text: modelData.label
            color: root.c.text
            font.family: Theme.fontFamily
            font.pixelSize: 13
            verticalAlignment: Text.AlignVCenter
            leftPadding: 8
        }
        background: Rectangle {
            radius: 8
            color: del.highlighted ? root.c.surfaceHover : "transparent"
        }
    }
    popup: Popup {
        y: root.height + 6
        width: root.width
        implicitHeight: Math.min(contentItem.implicitHeight + 12, 320)
        padding: 6
        background: Rectangle {
            radius: 12
            color: root.c.surfaceAlt
            border.width: 1
            border.color: root.c.borderStrong
        }
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: root.popup.visible ? root.delegateModel : null
            currentIndex: root.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds
        }
    }
}
