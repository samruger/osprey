import QtQuick

// A layout drawn small: one outlined box per chart.
Item {
    id: icon

    property var cells: []
    property color color: win.ui.text
    property bool filled: false

    implicitWidth: 22
    implicitHeight: 15

    Repeater {
        model: icon.cells
        delegate: Rectangle {
            required property var modelData
            x: Math.round(modelData[0] * icon.width) + (modelData[0] > 0 ? 1 : 0)
            y: Math.round(modelData[1] * icon.height) + (modelData[1] > 0 ? 1 : 0)
            width: Math.round((modelData[0] + modelData[2]) * icon.width) - x
            height: Math.round((modelData[1] + modelData[3]) * icon.height) - y
            color: icon.filled ? win.fade(icon.color, 0.25) : "transparent"
            border.color: icon.color
            border.width: 1
        }
    }
}
