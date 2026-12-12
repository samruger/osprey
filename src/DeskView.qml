import QtQuick

// One desk: its charts placed by its layout, with a gap of the border color
// between them.
Rectangle {
    id: desk

    required property int index
    // A desk being torn down (an undo replaces them all) can outlive its entry.
    property var model: win.desks[index] || win.emptyDesk
    property int revision: 0
    property int focusIndex: 0
    property int maximized: -1
    // Claude's window filling the desk.
    property bool claudeMaximized: false
    // Claude's window takes the right of the desk; the charts share the rest.
    readonly property int claudeWidth: win.claudeOpen ? Math.round(Math.max(300, Math.min(520, width * 0.32))) : 0
    readonly property int chartsWidth: win.claudeOpen ? width - claudeWidth - 1 : width
    // The chart that has focus, for the window title. Cells set it themselves.
    property Item focusedCell: null
    readonly property bool shown: index === win.current
    onShownChanged: if (shown) win.activeDesk = desk
    Component.onCompleted: if (shown) win.activeDesk = desk
    Component.onDestruction: if (win.activeDesk === desk) win.activeDesk = null

    readonly property var cells: revision >= 0 ? (win.layouts[model.layout] || win.layouts["1"]) : []

    function cellAt(i) { return repeater.itemAt(i) }
    function relayout() {
        win.ensureCharts(model)
        maximized = -1
        focusIndex = Math.min(focusIndex, cells.length - 1)
        revision++
    }

    color: win.ui.border

    Repeater {
        id: repeater
        model: desk.cells.length
        delegate: ChartCell {
            required property int index
            readonly property var r: desk.cells[index] || [0, 0, 1, 1]
            readonly property bool solo: desk.maximized === index

            cfg: desk.model.charts[index] || win.emptyDesk.charts[0]
            focused: desk.focusIndex === index
            maximized: solo
            showFocus: desk.cells.length > 1 && desk.maximized < 0
            visible: (desk.maximized < 0 || solo) && !(win.claudeOpen && desk.claudeMaximized)
            x: solo ? 0 : Math.round(r[0] * desk.chartsWidth) + (r[0] > 0 ? 1 : 0)
            y: solo ? 0 : Math.round(r[1] * desk.height) + (r[1] > 0 ? 1 : 0)
            width: solo ? desk.chartsWidth : Math.round((r[0] + r[2]) * desk.chartsWidth) - x
            height: solo ? desk.height : Math.round((r[1] + r[3]) * desk.height) - y
            onActivated: desk.focusIndex = index
            onFocusedChanged: if (focused) desk.focusedCell = this
            Component.onCompleted: if (focused) desk.focusedCell = this
            Component.onDestruction: if (desk.focusedCell === this) desk.focusedCell = null
            onMaximizeToggled: desk.maximized = desk.maximized === index ? -1 : index
        }
    }

    // Made the first time it opens on this desk, then kept, so it opens fast.
    Loader {
        active: (win.claudeOpen && desk.shown) || item !== null
        visible: win.claudeOpen
        x: desk.claudeMaximized ? 0 : desk.chartsWidth + 1
        y: 0
        width: desk.claudeMaximized ? desk.width : desk.claudeWidth
        height: desk.height
        sourceComponent: ClaudeCell {
            maximized: desk.claudeMaximized
            selectedCell: desk.focusedCell
            onMaximizeToggled: desk.claudeMaximized = !desk.claudeMaximized
        }
    }
}
