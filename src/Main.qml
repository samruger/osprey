import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1360
    height: 820
    minimumWidth: 720
    minimumHeight: 480
    visible: true
    // The window title is the app, the focused chart, its price and its
    // change: "Osprey — BTC/USD · 1h  47,396.9  −1.2%". The price and change are copied from
    // the chart once a minute, on the minute (and at once when the chart
    // changes or its first data arrives), so the title isn't redrawn on
    // every trade.
    property Item activeDesk: null
    readonly property Item activeChart: activeDesk ? activeDesk.focusedCell : null
    property real titlePrice: NaN
    property real titleChange: NaN
    function sampleTitle() {
        const c = activeChart ? activeChart.chart : null
        titlePrice = c ? c.lastPrice : NaN
        titleChange = c ? c.change : NaN
    }
    onActiveChartChanged: sampleTitle()
    Connections {
        target: win.activeChart ? win.activeChart.chart : null
        function onSymbolChanged() { win.sampleTitle() }
        function onIntervalChanged() { win.sampleTitle() }
        function onDataChanged() { if (isNaN(win.titlePrice)) win.sampleTitle() }
    }
    property int titleEvery: 60000
    Timer {
        id: titleTimer
        objectName: "titleTimer"
        running: true
        interval: win.titleEvery - Date.now() % win.titleEvery
        onTriggered: {
            win.sampleTitle()
            interval = win.titleEvery - Date.now() % win.titleEvery
            restart()
        }
    }
    title: {
        const c = activeChart ? activeChart.chart : null
        if (!c || !c.symbol) return "Osprey"
        let text = "Osprey — " + c.symbol + " · " + feed.intervalLabel(c.interval)
        if (!isNaN(titlePrice)) text += "  " + c.formatPrice(titlePrice)
        if (!isNaN(titleChange))
            text += "  " + (titleChange >= 0 ? "+" : "−") + Math.abs(titleChange).toLocaleString(Qt.locale(), 'f', 1) + "%"
        return text
    }

    readonly property var ui: schemes.ui
    color: ui.bg

    Material.theme: ui.light ? Material.Light : Material.Dark
    Material.accent: ui.accent
    Material.background: ui.panel
    Material.foreground: ui.text
    Material.primary: ui.accent

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    // Each layout is a list of [x, y, width, height] boxes, as fractions of the desk.
    readonly property var layouts: ({
        "1": [[0, 0, 1, 1]],
        "2h": [[0, 0, .5, 1], [.5, 0, .5, 1]],
        "2v": [[0, 0, 1, .5], [0, .5, 1, .5]],
        "3c": [[0, 0, 1/3, 1], [1/3, 0, 1/3, 1], [2/3, 0, 1/3, 1]],
        "3r": [[0, 0, 1, 1/3], [0, 1/3, 1, 1/3], [0, 2/3, 1, 1/3]],
        "1+2": [[0, 0, .6, 1], [.6, 0, .4, .5], [.6, .5, .4, .5]],
        "1/2": [[0, 0, 1, .6], [0, .6, .5, .4], [.5, .6, .5, .4]],
        "2x2": [[0, 0, .5, .5], [.5, 0, .5, .5], [0, .5, .5, .5], [.5, .5, .5, .5]],
        "1+3": [[0, 0, .6, 1], [.6, 0, .4, 1/3], [.6, 1/3, .4, 1/3], [.6, 2/3, .4, 1/3]],
        "1/3": [[0, 0, 1, .6], [0, .6, 1/3, .4], [1/3, .6, 1/3, .4], [2/3, .6, 1/3, .4]],
        "3x2": [[0, 0, 1/3, .5], [1/3, 0, 1/3, .5], [2/3, 0, 1/3, .5], [0, .5, 1/3, .5], [1/3, .5, 1/3, .5], [2/3, .5, 1/3, .5]],
        "2+4": [[0, 0, .5, .5], [.5, 0, .5, .5], [0, .5, .25, .5], [.25, .5, .25, .5], [.5, .5, .25, .5], [.75, .5, .25, .5]],
        "4x2": [[0, 0, .25, .5], [.25, 0, .25, .5], [.5, 0, .25, .5], [.75, 0, .25, .5], [0, .5, .25, .5], [.25, .5, .25, .5], [.5, .5, .25, .5], [.75, .5, .25, .5]],
        "3x3": [[0, 0, 1/3, 1/3], [1/3, 0, 1/3, 1/3], [2/3, 0, 1/3, 1/3], [0, 1/3, 1/3, 1/3], [1/3, 1/3, 1/3, 1/3], [2/3, 1/3, 1/3, 1/3], [0, 2/3, 1/3, 1/3], [1/3, 2/3, 1/3, 1/3], [2/3, 2/3, 1/3, 1/3]],
        "4x3": [[0, 0, .25, 1/3], [.25, 0, .25, 1/3], [.5, 0, .25, 1/3], [.75, 0, .25, 1/3], [0, 1/3, .25, 1/3], [.25, 1/3, .25, 1/3], [.5, 1/3, .25, 1/3], [.75, 1/3, .25, 1/3], [0, 2/3, .25, 1/3], [.25, 2/3, .25, 1/3], [.5, 2/3, .25, 1/3], [.75, 2/3, .25, 1/3]]
    })
    readonly property var layoutOrder: ["1", "2h", "2v", "3c", "3r", "1+2", "1/2", "2x2", "1+3", "1/3", "3x2", "2+4", "4x2", "3x3", "4x3"]

    readonly property var chartTypes: [
        { id: "candles", name: qsTr("Candles"), short: qsTr("Candles") },
        { id: "hollow", name: qsTr("Hollow candles"), short: qsTr("Hollow") },
        { id: "heikin", name: qsTr("Heikin Ashi"), short: qsTr("HA") },
        { id: "bars", name: qsTr("OHLC bars"), short: qsTr("Bars") },
        { id: "line", name: qsTr("Line"), short: qsTr("Line") },
        { id: "area", name: qsTr("Area"), short: qsTr("Area") }
    ]

    // Drawing tools: two clicks (or a drag) for the two-point ones, one
    // click for the straight lines.
    readonly property var drawTools: [
        { id: "trend", name: qsTr("Trend line") },
        { id: "ray", name: qsTr("Ray") },
        { id: "hline", name: qsTr("Horizontal line") },
        { id: "vline", name: qsTr("Vertical line") },
        { id: "rect", name: qsTr("Rectangle") },
        { id: "fib", name: qsTr("Fibonacci retracement") }
    ]
    function pickTool(cell, id) {
        cell.chart.tool = id
        const t = drawTools.find(x => x.id === id)
        toast.show(id === "hline" || id === "vline" ? qsTr("%1: click where it goes — Esc cancels").arg(t.name)
                                                     : qsTr("%1: click two points, or drag — Esc cancels").arg(t.name))
    }

    readonly property var catalogById: {
        const m = {}
        for (const d of backend.catalog)
            m[d.id] = d
        return m
    }

    property var desks: []
    readonly property var emptyDesk: ({ name: "", layout: "1", charts: [defaultChart()] })
    property int current: 0
    property int fontSize: 11
    property bool showGrid: true
    property bool showCountdown: true
    // Claude's window on the desk, and whether its question box has the keys.
    property bool claudeOpen: false
    property bool claudeTyping: false
    property int nextUid: 1
    property string savedDesks: ""
    property var undoStack: []
    property var redoStack: []
    readonly property int cellCount: desks.length && desks[current] ? (layouts[desks[current].layout] || [1]).length : 1
    readonly property bool keysFree: !(picker.opened || indicators.opened || renamePopup.opened
                                       || layoutPopup.opened || schemePopup.opened || claudeTyping)

    function fade(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }

    function settings() {
        return { scheme: schemes.current, fontSize: fontSize, current: current,
                 grid: showGrid, countdown: showCountdown, claude: claudeOpen }
    }

    // Saves the desks, and remembers how they were for undo.
    function persist() {
        const now = JSON.stringify(desks)
        if (now !== savedDesks) {
            undoStack.push(savedDesks)
            if (undoStack.length > 100)
                undoStack.shift()
            redoStack = []
            savedDesks = now
        }
        backend.save(desks, settings())
    }
    function saveSettings() { backend.save(desks, settings()) }

    function restore(json) {
        // The old desks go before the new list arrives, so none of them
        // looks itself up in a list that no longer has it.
        deskModel.clear()
        savedDesks = json
        desks = JSON.parse(json)
        desks.forEach(ensureCharts)
        for (let i = 0; i < desks.length; ++i)
            deskModel.append({ uid: nextUid++ })
        current = Math.max(0, Math.min(current, desks.length - 1))
        backend.save(desks, settings())
    }
    function undo() {
        if (!undoStack.length) return
        redoStack.push(savedDesks)
        restore(undoStack.pop())
        toast.show(qsTr("Undone"))
    }
    function redo() {
        if (!redoStack.length) return
        undoStack.push(savedDesks)
        restore(redoStack.pop())
        toast.show(qsTr("Redone"))
    }

    function defaultChart() {
        return { symbol: "BTC/USD", interval: 60, type: "candles", indicators: [], log: false, volume: true }
    }
    function ensureCharts(desk) {
        if (!desk.charts) desk.charts = []
        const want = (layouts[desk.layout] || layouts["1"]).length
        while (desk.charts.length < want) {
            const last = desk.charts.length ? desk.charts[desk.charts.length - 1] : defaultChart()
            desk.charts.push(JSON.parse(JSON.stringify(last)))
        }
    }

    function deskItem() { return deskRepeater.itemAt(current) }
    function focusedCell() {
        const d = deskItem()
        return d ? d.cellAt(d.focusIndex) : null
    }

    function addDesk() {
        const from = focusedCell()
        const chart = from ? JSON.parse(JSON.stringify(from.cfg)) : defaultChart()
        desks.push({ name: qsTr("Desk %1").arg(desks.length + 1), layout: "1", charts: [chart] })
        deskModel.append({ uid: nextUid++ })
        current = desks.length - 1
        persist()
    }
    function closeDesk(i) {
        if (desks.length <= 1) {
            toast.show(qsTr("The last desk stays"))
            return
        }
        const name = desks[i].name
        desks.splice(i, 1)
        deskModel.remove(i)
        if (current >= desks.length) current = desks.length - 1
        persist()
        toast.show(qsTr("Closed %1 — Ctrl+Z brings it back").arg(name))
    }
    function moveDesk(from, to) {
        if (to < 0 || to >= desks.length || from === to) return
        const d = desks.splice(from, 1)[0]
        desks.splice(to, 0, d)
        deskModel.move(from, to, 1)
        current = to
        persist()
    }
    function setLayout(id) {
        const desk = desks[current]
        if (!desk || desk.layout === id) return
        desk.layout = id
        ensureCharts(desk)
        deskItem().relayout()
        desks = desks.slice()
        persist()
    }
    function cycleLayout(step) {
        const i = layoutOrder.indexOf(desks[current].layout)
        setLayout(layoutOrder[(i + step + layoutOrder.length) % layoutOrder.length])
    }
    function setScheme(name) {
        schemes.current = name
        saveSettings()
    }
    function cycleScheme(step) {
        const names = schemes.names
        const i = names.indexOf(schemes.current)
        setScheme(names[(i + step + names.length) % names.length])
        toast.show(schemes.current)
    }
    function toggleGrid() { showGrid = !showGrid; saveSettings() }
    function toggleCountdown() { showCountdown = !showCountdown; saveSettings() }
    function setClaudeOpen(on) {
        claudeOpen = on
        if (!on) claudeTyping = false
        saveSettings()
    }

    // The conversation with Claude, shared by every desk: one entry per
    // question, its answer filled in as it streams.
    ListModel { id: claudeTurns; objectName: "claudeTurns" }
    property string claudeError: ""

    // The charts on the current desk as numbers, the selected one first and
    // in full, the others shorter.
    function claudeCharts() {
        const d = deskItem()
        if (!d) return ""
        let parts = []
        const sel = d.cellAt(d.focusIndex)
        if (sel) parts.push(sel.chart.describe(150, true))
        for (let i = 0; i < d.cells.length; ++i) {
            const c = d.cellAt(i)
            if (c && i !== d.focusIndex) parts.push(c.chart.describe(20, false))
        }
        return parts.join("\n")
    }
    function askClaude(question) {
        question = question.trim()
        if (!question.length || claude.busy) return
        claudeError = ""
        claudeTurns.append({ question: question, answer: "" })
        claude.ask(question, claudeCharts())
    }
    function stopClaude() {
        if (!claude.busy) return
        claude.cancel()
        if (claudeTurns.count) claudeTurns.remove(claudeTurns.count - 1)
    }
    function newClaudeChat() {
        claude.reset()
        claudeTurns.clear()
        claudeError = ""
    }
    Connections {
        target: claude
        function onDelta(text) {
            const last = claudeTurns.count - 1
            if (last >= 0) claudeTurns.setProperty(last, "answer", claudeTurns.get(last).answer + text)
        }
        function onFailed(why) {
            const last = claudeTurns.count - 1
            if (last >= 0 && !claudeTurns.get(last).answer.length) claudeTurns.remove(last)
            claudeError = why
        }
    }
    function setFontSize(size) { fontSize = Math.max(8, Math.min(18, size)); saveSettings() }

    function pickMarket(cell) {
        picker.target = cell
        picker.open()
    }
    function openIndicators(cell) {
        indicators.target = cell
        indicators.open()
    }
    function copyToDesk(cell) {
        const d = deskItem()
        for (let i = 0; i < cellCount; ++i) {
            const other = d.cellAt(i)
            if (other && other !== cell) {
                other.setType(cell.cfg.type)
                other.setIndicators(cell.cfg.indicators)
            }
        }
        toast.show(qsTr("Indicators copied to the whole desk"))
    }
    function focusNext(step) {
        const d = deskItem()
        if (!d) return
        d.maximized = -1
        d.focusIndex = (d.focusIndex + step + cellCount) % cellCount
    }
    function withChart(fn) {
        const c = focusedCell()
        if (c) fn(c)
    }

    Component.onCompleted: {
        const s = backend.settings
        if (s.fontSize) fontSize = s.fontSize
        if (s.grid !== undefined) showGrid = s.grid
        if (s.countdown !== undefined) showCountdown = s.countdown
        if (s.claude !== undefined) claudeOpen = s.claude
        const json = JSON.stringify(backend.desks)
        current = s.current || 0
        restore(json)
    }

    ListModel { id: deskModel }

    // Every key is a window shortcut; none fire while a dialog has the keyboard.
    Shortcut { sequence: "?"; enabled: !help.opened && win.keysFree; onActivated: help.open() }
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: win.keysFree; onActivated: Qt.quit() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }
    Shortcut { sequences: [StandardKey.Undo]; enabled: win.keysFree; onActivated: win.undo() }
    Shortcut { sequences: ["Ctrl+Shift+Z", "Ctrl+Y"]; enabled: win.keysFree; onActivated: win.redo() }
    Shortcut { sequence: "Ctrl+T"; enabled: win.keysFree; onActivated: win.addDesk() }
    Shortcut { sequence: "Ctrl+W"; enabled: win.keysFree; onActivated: win.closeDesk(win.current) }
    Shortcut { sequence: "F2"; enabled: win.keysFree; onActivated: renamePopup.open() }
    Shortcut { sequence: "Ctrl+Tab"; enabled: win.keysFree; onActivated: win.current = (win.current + 1) % win.desks.length }
    Shortcut { sequence: "Ctrl+Shift+Tab"; enabled: win.keysFree; onActivated: win.current = (win.current - 1 + win.desks.length) % win.desks.length }
    Shortcut { sequence: "Ctrl+PgDown"; enabled: win.keysFree; onActivated: win.current = (win.current + 1) % win.desks.length }
    Shortcut { sequence: "Ctrl+PgUp"; enabled: win.keysFree; onActivated: win.current = (win.current - 1 + win.desks.length) % win.desks.length }
    Shortcut { sequence: "Ctrl+Shift+PgDown"; enabled: win.keysFree; onActivated: win.moveDesk(win.current, win.current + 1) }
    Shortcut { sequence: "Ctrl+Shift+PgUp"; enabled: win.keysFree; onActivated: win.moveDesk(win.current, win.current - 1) }
    Repeater {
        model: 9
        delegate: Item {
            required property int index
            Shortcut {
                sequence: "Ctrl+" + (index + 1)
                enabled: win.keysFree && index < win.desks.length
                onActivated: win.current = index
            }
            Shortcut {
                sequence: String(index + 1)
                enabled: win.keysFree
                onActivated: win.withChart(c => c.setInterval(feed.intervals[index].minutes))
            }
        }
    }
    Shortcut { sequence: "Tab"; enabled: win.keysFree; onActivated: win.focusNext(1) }
    Shortcut { sequence: "Shift+Tab"; enabled: win.keysFree; onActivated: win.focusNext(-1) }
    Shortcut { sequence: "M"; enabled: win.keysFree; onActivated: win.withChart(c => win.pickMarket(c)) }
    Shortcut { sequence: "/"; enabled: win.keysFree; onActivated: win.withChart(c => win.pickMarket(c)) }
    Shortcut { sequence: "Ctrl+L"; enabled: win.keysFree; onActivated: layoutPopup.open() }
    Shortcut { sequence: "I"; enabled: win.keysFree; onActivated: win.withChart(c => win.openIndicators(c)) }
    Shortcut { sequence: "C"; enabled: win.keysFree; onActivated: win.withChart(c => c.cycleType(1)) }
    Shortcut { sequence: "Shift+C"; enabled: win.keysFree; onActivated: win.withChart(c => c.cycleType(-1)) }
    Shortcut { sequence: "L"; enabled: win.keysFree; onActivated: win.cycleLayout(1) }
    Shortcut { sequence: "Shift+L"; enabled: win.keysFree; onActivated: win.cycleLayout(-1) }
    Shortcut { sequence: "S"; enabled: win.keysFree; onActivated: win.cycleScheme(1) }
    Shortcut { sequence: "Shift+S"; enabled: win.keysFree; onActivated: win.cycleScheme(-1) }
    Shortcut { sequence: "F"; enabled: win.keysFree; onActivated: { const d = win.deskItem(); if (d && win.cellCount > 1) d.maximized = d.maximized === d.focusIndex ? -1 : d.focusIndex } }
    Shortcut {
        sequence: "Escape"
        enabled: win.keysFree
        onActivated: {
            const c = win.focusedCell()
            if (c && c.chart.cancelDrawing()) return
            const d = win.deskItem()
            if (d) d.maximized = -1
        }
    }
    Shortcut { sequence: "A"; enabled: win.keysFree; onActivated: { win.setClaudeOpen(true); win.claudeFocusRequested() } }
    signal claudeFocusRequested()
    Shortcut { sequence: "D"; enabled: win.keysFree; onActivated: win.withChart(c => c.openDrawMenu()) }
    Shortcut { sequences: ["Delete", "Backspace"]; enabled: win.keysFree; onActivated: win.withChart(c => c.chart.deleteSelected()) }
    Shortcut { sequence: "R"; enabled: win.keysFree; onActivated: win.withChart(c => c.chart.resetView()) }
    Shortcut { sequence: "G"; enabled: win.keysFree; onActivated: win.toggleGrid() }
    Shortcut { sequence: "V"; enabled: win.keysFree; onActivated: win.withChart(c => c.toggle("volume")) }
    Shortcut { sequence: "O"; enabled: win.keysFree; onActivated: win.withChart(c => c.toggle("log")) }
    Shortcut { sequences: ["Left", "H"]; enabled: win.keysFree; onActivated: win.withChart(c => c.chart.pan(8)) }
    Shortcut { sequences: ["Right"]; enabled: win.keysFree; onActivated: win.withChart(c => c.chart.pan(-8)) }
    Shortcut { sequences: ["Up", "+", "="]; enabled: win.keysFree; onActivated: win.withChart(c => c.chart.zoom(1.25)) }
    Shortcut { sequences: ["Down", "-"]; enabled: win.keysFree; onActivated: win.withChart(c => c.chart.zoom(0.8)) }
    Shortcut { sequences: ["Ctrl+=", "Ctrl++"]; onActivated: win.setFontSize(win.fontSize + 1) }
    Shortcut { sequence: "Ctrl+-"; onActivated: win.setFontSize(win.fontSize - 1) }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        // The top bar: desks as tabs, then the layout, the colors, and the
        // feed's state only when it isn't live.
        Rectangle {
            id: topBar
            anchors.left: parent.left
            anchors.right: parent.right
            height: 22
            color: win.ui.panel

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 0
                anchors.rightMargin: 8
                spacing: 2

                Flickable {
                    id: tabStrip
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: tabRow.width
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    interactive: contentWidth > width

                    Row {
                        id: tabRow
                        height: parent.height
                        spacing: 0

                        Repeater {
                            model: deskModel
                            delegate: Rectangle {
                                id: tab
                                required property int index
                                readonly property bool isCurrent: win.current === index
                                readonly property var desk: win.desks[index]

                                width: tabLabel.implicitWidth + 38
                                height: tabRow.height
                                color: isCurrent ? win.ui.bg : tabMouse.containsMouse ? win.fade(win.ui.text, 0.05) : "transparent"

                                Rectangle {
                                    visible: tab.isCurrent
                                    anchors.top: parent.top
                                    width: parent.width
                                    height: 2
                                    color: win.ui.accent
                                }
                                Text {
                                    id: tabLabel
                                    anchors.verticalCenter: parent.verticalCenter
                                    x: 12
                                    text: tab.desk ? tab.desk.name : ""
                                    color: tab.isCurrent ? win.ui.text : win.ui.dim
                                    font.pixelSize: 12
                                    font.bold: tab.isCurrent
                                }
                                MouseArea {
                                    id: tabMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                                    onClicked: (event) => {
                                        if (event.button === Qt.MiddleButton) win.closeDesk(tab.index)
                                        else win.current = tab.index
                                    }
                                    onDoubleClicked: { win.current = tab.index; renamePopup.open() }
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.right: parent.right
                                    anchors.rightMargin: 9
                                    text: "×"
                                    font.pixelSize: 14
                                    color: closeMouse.containsMouse ? win.ui.down : win.ui.dim
                                    visible: tabMouse.containsMouse || closeMouse.containsMouse || tab.isCurrent
                                    MouseArea {
                                        id: closeMouse
                                        anchors.fill: parent
                                        anchors.margins: -4
                                        hoverEnabled: true
                                        onClicked: win.closeDesk(tab.index)
                                    }
                                }
                                Rectangle {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 1
                                    height: 12
                                    color: win.ui.border
                                    visible: !tab.isCurrent
                                }
                            }
                        }

                        HeaderButton {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "+"
                            pixelSize: 15
                            implicitHeight: 20
                            tip: qsTr("New desk (Ctrl+T)")
                            textColor: win.ui.dim
                            onClicked: win.addDesk()
                        }
                    }
                }

                HeaderButton {
                    id: layoutButton
                    implicitWidth: 30
                    implicitHeight: 20
                    tip: qsTr("Layout (Ctrl+L)")
                    onClicked: layoutPopup.open()
                    LayoutIcon {
                        width: 18
                        height: 12
                        cells: win.desks.length && win.desks[win.current] ? (win.layouts[win.desks[win.current].layout] || []) : []
                        color: win.ui.text
                    }
                }

                // The colors in use as three swatches; the scheme's name is
                // in the tooltip and the list it opens.
                HeaderButton {
                    id: schemeButton
                    tip: qsTr("Colors: %1 (S)").arg(schemes.current)
                    implicitWidth: schemeRow.width + 14
                    implicitHeight: 20
                    onClicked: schemePopup.open()
                    Row {
                        id: schemeRow
                        spacing: 2
                        Rectangle { width: 5; height: 11; radius: 1; color: win.ui.up }
                        Rectangle { width: 5; height: 11; radius: 1; color: win.ui.down }
                        Rectangle { width: 5; height: 11; radius: 1; color: win.ui.accent }
                    }
                }

                Row {
                    visible: feed.state !== "live"
                    spacing: 6
                    Layout.leftMargin: 8
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 8
                        height: 8
                        radius: 4
                        color: feed.state === "connecting" ? win.ui.accent : win.ui.dim
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: feed.state === "connecting" ? qsTr("Connecting") : qsTr("Offline")
                        color: win.ui.dim
                        font.pixelSize: 12
                    }
                }

                // Claude's window on the desk, to ask about the charts.
                HeaderButton {
                    objectName: "claudeButton"
                    tip: win.claudeOpen ? qsTr("Close Claude (A to ask)") : qsTr("Ask Claude about the charts (A)")
                    active: win.claudeOpen
                    implicitWidth: 26
                    implicitHeight: 20
                    Layout.leftMargin: 6
                    onClicked: win.setClaudeOpen(!win.claudeOpen)
                    ClaudeMark { size: 13 }
                }

                HeaderButton {
                    text: "?"
                    implicitHeight: 20
                    tip: qsTr("Shortcuts (?)")
                    Layout.leftMargin: 2
                    onClicked: help.open()
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: win.ui.border
            }
        }

        StackLayout {
            id: stack
            anchors.top: topBar.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            currentIndex: win.current
            onCurrentIndexChanged: if (win.desks.length) win.saveSettings()

            Repeater {
                id: deskRepeater
                model: deskModel
                delegate: DeskView {}
            }
        }

        Rectangle {
            id: toast
            property string text
            function show(message) {
                text = message
                opacity = 1
                toastTimer.restart()
            }
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 28
            width: toastLabel.implicitWidth + 28
            height: 34
            radius: Math.min(8, theme.radius + 4)
            color: win.ui.panel
            border.color: win.ui.border
            opacity: 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: 180 } }
            Text {
                id: toastLabel
                anchors.centerIn: parent
                text: toast.text
                color: win.ui.text
                font.pixelSize: 13
            }
            Timer { id: toastTimer; interval: 2600; onTriggered: toast.opacity = 0 }
        }

        Text {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 8
            visible: backend.saveError.length > 0
            text: backend.saveError
            color: win.ui.down
            font.pixelSize: 12
        }
    }

    MarketPicker { id: picker }
    IndicatorDialog { id: indicators }

    Popup {
        id: layoutPopup
        objectName: "layoutPopup"
        x: win.width - width - 12
        y: topBar.height + 4
        padding: 12
        modal: true
        focus: true
        background: Rectangle { color: win.ui.panel; border.color: win.ui.border; radius: theme.radius }

        ColumnLayout {
            spacing: 10
            Label { text: qsTr("Layout"); font.bold: true; color: win.ui.text }
            Grid {
                columns: 5
                spacing: 6
                Repeater {
                    model: win.layoutOrder
                    delegate: Rectangle {
                        id: tile
                        required property var modelData
                        readonly property bool chosen: !!win.desks[win.current] && win.desks[win.current].layout === modelData
                        width: 58
                        height: 46
                        radius: Math.min(4, theme.radius)
                        color: chosen ? win.fade(win.ui.accent, 0.2) : tileMouse.containsMouse ? win.fade(win.ui.text, 0.07) : win.ui.bg
                        border.color: chosen ? win.ui.accent : win.ui.border
                        LayoutIcon {
                            anchors.centerIn: parent
                            width: 36
                            height: 24
                            cells: win.layouts[tile.modelData]
                            color: tile.chosen ? win.ui.accent : win.ui.text
                            filled: tile.chosen
                        }
                        MouseArea {
                            id: tileMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: { win.setLayout(tile.modelData); layoutPopup.close() }
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: schemePopup
        objectName: "schemePopup"
        x: win.width - width - 12
        y: topBar.height + 4
        width: 300
        height: Math.min(560, win.height - 80)
        padding: 8
        modal: true
        focus: true
        background: Rectangle { color: win.ui.panel; border.color: win.ui.border; radius: theme.radius }
        onOpened: schemeList.currentIndex = schemes.names.indexOf(schemes.current)

        ListView {
            id: schemeList
            anchors.fill: parent
            clip: true
            model: schemes.names
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            highlightMoveDuration: 0
            keyNavigationEnabled: true
            focus: true
            Keys.onReturnPressed: { win.setScheme(schemes.names[currentIndex]); schemePopup.close() }
            delegate: Rectangle {
                id: schemeRowItem
                required property var modelData
                required property int index
                readonly property var p: schemes.preview(modelData)
                width: ListView.view.width - 10
                height: 38
                radius: Math.min(4, theme.radius)
                color: schemes.current === modelData ? win.fade(win.ui.accent, 0.2)
                     : ListView.isCurrentItem || sm.containsMouse ? win.fade(win.ui.text, 0.07) : "transparent"
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 8
                    spacing: 10
                    // A little chart in the scheme's own colors.
                    Rectangle {
                        width: 52
                        height: 26
                        radius: Math.min(3, theme.radius)
                        color: schemeRowItem.p.bg
                        border.color: win.ui.border
                        Row {
                            anchors.centerIn: parent
                            spacing: 3
                            Repeater {
                                model: [[8, 2, 1], [12, 0, 1], [6, 6, 0], [14, 1, 1], [9, 4, 0], [11, 2, 1]]
                                delegate: Rectangle {
                                    required property var modelData
                                    width: 4
                                    height: modelData[0]
                                    y: modelData[1] + 4
                                    color: modelData[2] ? schemeRowItem.p.up : schemeRowItem.p.down
                                }
                            }
                        }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: schemeRowItem.modelData === "Omarchy" ? qsTr("Omarchy (desktop theme)") : schemeRowItem.modelData
                        color: win.ui.text
                        font.pixelSize: 13
                    }
                }
                MouseArea {
                    id: sm
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: win.setScheme(schemeRowItem.modelData)
                }
            }
        }
    }

    Popup {
        id: renamePopup
        anchors.centerIn: Overlay.overlay
        width: 340
        padding: 16
        modal: true
        focus: true
        background: Rectangle { color: win.ui.panel; border.color: win.ui.border; radius: theme.radius }
        onOpened: {
            nameField.text = win.desks[win.current].name
            nameField.selectAll()
            nameField.forceActiveFocus()
        }
        function accept() {
            const name = nameField.text.trim()
            if (name.length && name !== win.desks[win.current].name) {
                win.desks[win.current].name = name
                win.desks = win.desks.slice()
                win.persist()
            }
            close()
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 12
            Label { text: qsTr("Rename desk"); font.bold: true; font.pixelSize: 15; color: win.ui.text }
            TextField {
                id: nameField
                Layout.fillWidth: true
                Material.roundedScale: theme.radius
                Keys.onReturnPressed: renamePopup.accept()
                Keys.onEnterPressed: renamePopup.accept()
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 22
        background: Rectangle {
            color: win.ui.panel
            border.color: win.ui.border
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 14
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label { text: qsTr("Shortcuts"); font.bold: true; font.pixelSize: 16; color: win.ui.text }

            GridLayout {
                columns: 2
                columnSpacing: 36
                rowSpacing: 4

                Repeater {
                    model: [
                        [
                            { keys: "M  /", action: qsTr("Change the chart's market") },
                            { keys: "1 – 9", action: qsTr("Timeframe: 1m 5m 15m 30m 1h 4h 1D 1W 15D") },
                            { keys: "I", action: qsTr("Indicators") },
                            { keys: "C  Shift+C", action: qsTr("Next or previous chart type") },
                            { keys: "Tab  Shift+Tab", action: qsTr("Next or previous chart") },
                            { keys: "F", action: qsTr("Fill the desk with the chart, or go back") },
                            { keys: "← →  H", action: qsTr("Scroll back and forth in time") },
                            { keys: "↑ ↓  + −", action: qsTr("Zoom in and out") },
                            { keys: "R", action: qsTr("Reset the chart's view") },
                            { keys: "O", action: qsTr("Log scale") },
                            { keys: "V", action: qsTr("Volume") },
                            { keys: "D", action: qsTr("Drawing tools") },
                            { keys: "Delete", action: qsTr("Remove the selected drawing") },
                            { keys: "Esc", action: qsTr("Stop drawing, or unselect") },
                            { keys: "A", action: qsTr("Ask Claude about the charts") }
                        ],
                        [
                            { keys: "Ctrl+T", action: qsTr("New desk") },
                            { keys: "Ctrl+W", action: qsTr("Close desk") },
                            { keys: "F2", action: qsTr("Rename desk") },
                            { keys: "Ctrl+1 – 9", action: qsTr("Go to desk") },
                            { keys: "Ctrl+Tab", action: qsTr("Next desk") },
                            { keys: "Ctrl+Shift+PgUp/PgDn", action: qsTr("Move desk") },
                            { keys: "L  Shift+L", action: qsTr("Next or previous layout") },
                            { keys: "Ctrl+L", action: qsTr("Pick a layout") },
                            { keys: "S  Shift+S", action: qsTr("Next or previous colors") },
                            { keys: "G", action: qsTr("Grid") },
                            { keys: "Ctrl+  Ctrl−", action: qsTr("Bigger or smaller text") },
                            { keys: "Ctrl+Z  Ctrl+Shift+Z", action: qsTr("Undo, redo") },
                            { keys: "?  F1", action: qsTr("Show the shortcuts") },
                            { keys: "Q", action: qsTr("Quit") }
                        ]
                    ]
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.alignment: Qt.AlignTop
                        spacing: 5
                        Repeater {
                            model: parent.modelData
                            delegate: RowLayout {
                                required property var modelData
                                spacing: 14
                                Label {
                                    Layout.preferredWidth: 150
                                    text: modelData.keys
                                    color: win.ui.accent
                                    font.bold: true
                                    font.pixelSize: 12
                                }
                                Label { text: modelData.action; color: win.ui.text; font.pixelSize: 12 }
                            }
                        }
                    }
                }
            }

            Label {
                text: qsTr("Mouse: wheel zooms, drag scrolls, drag the price scale to stretch it, double-click to reset.")
                color: win.ui.dim
                font.pixelSize: 12
            }
        }
    }
}
