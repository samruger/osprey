import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Osprey

// One chart on a desk: a header with its market, price, timeframe and tools,
// and the chart under it. `cfg` is this chart's entry in the desks file;
// every change goes into it and is saved.
Rectangle {
    id: cell

    property var cfg
    property bool focused: false
    property bool maximized: false
    property bool showFocus: false
    property alias chart: view
    signal activated()
    signal maximizeToggled()

    color: win.ui.bg
    clip: true

    readonly property bool wide: width >= 600
    readonly property real change: view.change
    readonly property color changeColor: isNaN(change) ? win.ui.dim : change >= 0 ? win.ui.up : win.ui.down

    function setSymbol(symbol) {
        cfg.symbol = symbol
        view.symbol = symbol
        win.persist()
    }
    function setInterval(minutes) {
        cfg.interval = minutes
        view.interval = minutes
        win.persist()
    }
    function setType(type) {
        cfg.type = type
        view.chartType = type
        win.persist()
    }
    function setIndicators(list) {
        cfg.indicators = JSON.parse(JSON.stringify(list))
        view.indicators = cfg.indicators
        win.persist()
    }
    function toggle(key) {
        cfg[key] = !cfg[key]
        if (key === "log") view.logScale = cfg.log
        else if (key === "volume") view.showVolume = cfg.volume
        win.persist()
    }
    function openDrawMenu() { drawMenu.popup(drawButton, 0, drawButton.height) }
    function cycleType(step) {
        const types = win.chartTypes.map(t => t.id)
        const i = (types.indexOf(cfg.type) + step + types.length) % types.length
        setType(types[i])
    }

    Rectangle {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        height: 30
        color: win.ui.panel

        TapHandler { onTapped: cell.activated() }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 4
            anchors.rightMargin: 4
            spacing: 2

            HeaderButton {
                text: view.symbol + "  ▾"
                bold: true
                tip: qsTr("Change market (M)")
                onClicked: { cell.activated(); win.pickMarket(cell) }
            }

            Text {
                text: view.formatPrice(view.lastPrice)
                visible: !isNaN(view.lastPrice)
                color: cell.changeColor
                font.pixelSize: 13
                font.bold: true
                font.features: { "tnum": 1 }
                Layout.leftMargin: 4
            }

            Text {
                text: isNaN(cell.change) ? "" : (cell.change >= 0 ? "+" : "") + cell.change.toLocaleString(Qt.locale(), 'f', 2) + "%"
                color: cell.changeColor
                font.pixelSize: 11
                font.features: { "tnum": 1 }
                Layout.leftMargin: 4
                visible: cell.width > 380
            }

            Item { Layout.fillWidth: true }

            // Every timeframe in a row when there is room, a menu when not.
            Repeater {
                model: cell.wide ? feed.intervals : []
                delegate: HeaderButton {
                    required property var modelData
                    text: modelData.label
                    pad: 5
                    pixelSize: 11
                    active: view.interval === modelData.minutes
                    textColor: win.ui.dim
                    onClicked: { cell.activated(); cell.setInterval(modelData.minutes) }
                }
            }
            HeaderButton {
                id: intervalButton
                visible: !cell.wide
                text: feed.intervalLabel(view.interval) + " ▾"
                tip: qsTr("Timeframe (1–9)")
                onClicked: { cell.activated(); intervalMenu.popup(intervalButton, 0, intervalButton.height) }
            }

            Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 16; color: win.ui.border; Layout.leftMargin: 2; Layout.rightMargin: 2 }

            HeaderButton {
                id: typeButton
                text: (win.chartTypes.find(t => t.id === view.chartType) || win.chartTypes[0]).short
                tip: qsTr("Chart type (C)")
                onClicked: { cell.activated(); typeMenu.popup(typeButton, 0, typeButton.height) }
            }
            HeaderButton {
                id: drawButton
                text: "✎"
                tip: qsTr("Drawing tools (D)")
                active: view.tool !== ""
                onClicked: { cell.activated(); cell.openDrawMenu() }
            }
            HeaderButton {
                text: "ƒx" + (view.indicators.length ? " " + view.indicators.length : "")
                tip: qsTr("Indicators (I)")
                active: view.indicators.length > 0
                onClicked: { cell.activated(); win.openIndicators(cell) }
            }
            HeaderButton {
                id: moreButton
                text: "⋯"
                tip: qsTr("Chart options")
                onClicked: { cell.activated(); optionsMenu.popup(moreButton, 0, moreButton.height) }
            }
            HeaderButton {
                text: cell.maximized ? "⤡" : "⤢"
                tip: cell.maximized ? qsTr("Back to the desk (F)") : qsTr("Fill the desk (F)")
                visible: win.cellCount > 1
                onClicked: { cell.activated(); cell.maximizeToggled() }
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: win.ui.border
        }
    }

    ChartView {
        id: view
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        symbol: cell.cfg.symbol
        interval: cell.cfg.interval
        chartType: cell.cfg.type || "candles"
        indicators: cell.cfg.indicators || []
        logScale: !!cell.cfg.log
        showVolume: cell.cfg.volume !== false
        showGrid: win.showGrid
        showCountdown: win.showCountdown
        fontSize: win.fontSize
        onActivated: cell.activated()

        Text {
            x: view.countdownPos.x
            y: view.countdownPos.y
            visible: view.countdownPos.x >= 0 && text.length > 0
            text: view.countdownText
            color: view.countdownColor
            font.pixelSize: view.fontSize
            font.features: { "tnum": 1 }
        }
    }

    // The focused chart, when the desk has more than one.
    Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.color: win.ui.accent
        border.width: 1
        visible: cell.focused && cell.showFocus
        opacity: 0.7
    }

    Menu {
        id: intervalMenu
        Repeater {
            model: feed.intervals
            delegate: MenuItem {
                required property var modelData
                text: modelData.label
                checkable: true
                checked: view.interval === modelData.minutes
                onTriggered: cell.setInterval(modelData.minutes)
            }
        }
    }

    Menu {
        id: typeMenu
        Repeater {
            model: win.chartTypes
            delegate: MenuItem {
                required property var modelData
                text: modelData.name
                checkable: true
                checked: view.chartType === modelData.id
                onTriggered: cell.setType(modelData.id)
            }
        }
    }

    Menu {
        id: drawMenu
        Repeater {
            model: win.drawTools
            delegate: MenuItem {
                required property var modelData
                text: modelData.name
                checkable: true
                checked: view.tool === modelData.id
                onTriggered: view.tool === modelData.id ? view.tool = "" : win.pickTool(cell, modelData.id)
            }
        }
        MenuSeparator {}
        MenuItem { text: qsTr("Remove the selected drawing"); enabled: view.hasSelection; onTriggered: view.deleteSelected() }
        MenuItem { text: qsTr("Clear drawings on %1").arg(view.symbol); onTriggered: view.clearDrawings() }
    }

    Menu {
        id: optionsMenu
        MenuItem { text: qsTr("Log scale"); checkable: true; checked: view.logScale; onTriggered: cell.toggle("log") }
        MenuItem { text: qsTr("Volume"); checkable: true; checked: view.showVolume; onTriggered: cell.toggle("volume") }
        MenuSeparator {}
        MenuItem { text: qsTr("Grid on every chart"); checkable: true; checked: win.showGrid; onTriggered: win.toggleGrid() }
        MenuItem { text: qsTr("Candle countdown"); checkable: true; checked: win.showCountdown; onTriggered: win.toggleCountdown() }
        MenuSeparator {}
        MenuItem { text: qsTr("Reset the view"); onTriggered: view.resetView() }
        MenuItem { text: qsTr("Use these indicators on the whole desk"); onTriggered: win.copyToDesk(cell) }
    }
}
