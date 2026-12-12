import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Every market Kraken lists, busiest first, searched as you type.
Popup {
    id: picker
    objectName: "picker"

    property var target: null
    property string query: ""
    property string quote: "All"
    readonly property var quotes: ["All", "USD", "USDT", "USDC", "EUR", "GBP", "BTC", "ETH", "CAD", "AUD", "JPY", "CHF"]

    readonly property var filtered: {
        const q = query.trim().toUpperCase().replace(/[-_ ]/g, "/")
        const flat = q.replace("/", "")
        const all = feed.markets
        const exact = [], starts = [], rest = []
        for (let i = 0; i < all.length; ++i) {
            const m = all[i]
            if (quote !== "All" && m.quote !== quote)
                continue
            if (q.length) {
                if (m.base === q || m.symbol === q) exact.push(m)
                else if (m.symbol.startsWith(q) || (m.base + m.quote).startsWith(flat)) starts.push(m)
                else if (m.symbol.indexOf(q) >= 0) rest.push(m)
                continue
            }
            rest.push(m)
        }
        return exact.concat(starts, rest)
    }

    function choose(i) {
        if (i < 0 || i >= filtered.length)
            return
        if (target)
            target.setSymbol(filtered[i].symbol)
        close()
    }

    function formatVolume(v) {
        if (v === undefined || v === null) return ""
        if (v >= 1e9) return (v / 1e9).toLocaleString(Qt.locale(), 'f', 2) + "B"
        if (v >= 1e6) return (v / 1e6).toLocaleString(Qt.locale(), 'f', 2) + "M"
        if (v >= 1e3) return (v / 1e3).toLocaleString(Qt.locale(), 'f', 1) + "K"
        return v.toLocaleString(Qt.locale(), 'f', 0)
    }

    function formatPrice(m) {
        if (m.last === undefined || m.last === null) return "—"
        return m.last.toLocaleString(Qt.locale(), 'f', m.decimals)
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(640, win.width - 40)
    height: Math.min(660, win.height - 60)
    modal: true
    focus: true
    padding: 0
    onOpened: {
        feed.refreshTickers()
        search.text = ""
        search.forceActiveFocus()
        list.currentIndex = 0
    }

    background: Rectangle {
        color: win.ui.panel
        border.color: win.ui.border
        radius: theme.radius
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 14
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Label {
                text: qsTr("Markets")
                font.pixelSize: 16
                font.bold: true
                color: win.ui.text
            }
            Item { Layout.fillWidth: true }
            Label {
                text: feed.marketsError.length ? feed.marketsError
                    : feed.markets.length ? qsTr("%1 of %2").arg(picker.filtered.length).arg(feed.markets.length)
                    : qsTr("Loading the market list…")
                color: feed.marketsError.length ? win.ui.down : win.ui.dim
                font.pixelSize: 12
            }
        }

        TextField {
            id: search
            objectName: "marketSearch"
            Layout.fillWidth: true
            placeholderText: qsTr("Search, like btc or eth/eur")
            Material.roundedScale: theme.radius
            onTextChanged: { picker.query = text; list.currentIndex = 0 }
            Keys.onDownPressed: list.incrementCurrentIndex()
            Keys.onUpPressed: list.decrementCurrentIndex()
            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_PageDown) { list.currentIndex = Math.min(list.count - 1, list.currentIndex + 10); event.accepted = true }
                else if (event.key === Qt.Key_PageUp) { list.currentIndex = Math.max(0, list.currentIndex - 10); event.accepted = true }
            }
            Keys.onReturnPressed: picker.choose(list.currentIndex)
            Keys.onEnterPressed: picker.choose(list.currentIndex)
        }

        Flow {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: picker.quotes
                delegate: HeaderButton {
                    required property var modelData
                    text: modelData
                    pixelSize: 11
                    active: picker.quote === modelData
                    textColor: win.ui.dim
                    onClicked: { picker.quote = modelData; list.currentIndex = 0 }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 18
            Label { text: qsTr("Market"); color: win.ui.dim; font.pixelSize: 11; Layout.fillWidth: true }
            Label { text: qsTr("Price"); color: win.ui.dim; font.pixelSize: 11; Layout.preferredWidth: 130; horizontalAlignment: Text.AlignRight }
            Label { text: qsTr("Today"); color: win.ui.dim; font.pixelSize: 11; Layout.preferredWidth: 72; horizontalAlignment: Text.AlignRight }
            Label { text: qsTr("Volume"); color: win.ui.dim; font.pixelSize: 11; Layout.preferredWidth: 80; horizontalAlignment: Text.AlignRight }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: picker.filtered
            highlightMoveDuration: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property bool current: ListView.isCurrentItem
                readonly property bool isTarget: picker.target && picker.target.chart.symbol === modelData.symbol

                width: ListView.view.width
                height: 30
                radius: Math.min(4, theme.radius)
                color: current ? win.fade(win.ui.accent, 0.18) : rowMouse.containsMouse ? win.fade(win.ui.text, 0.06) : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 18
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.StyledText
                        text: "<b>" + row.modelData.base + "</b><font color='" + win.ui.dim + "'> / " + row.modelData.quote + "</font>"
                        color: row.isTarget ? win.ui.accent : win.ui.text
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.preferredWidth: 130
                        horizontalAlignment: Text.AlignRight
                        text: picker.formatPrice(row.modelData)
                        color: win.ui.text
                        font.pixelSize: 12
                        font.features: { "tnum": 1 }
                    }
                    Text {
                        Layout.preferredWidth: 72
                        horizontalAlignment: Text.AlignRight
                        readonly property var change: row.modelData.change
                        text: change === undefined || change === null ? "" : (change >= 0 ? "+" : "") + change.toLocaleString(Qt.locale(), 'f', 2) + "%"
                        color: change === undefined || change === null ? win.ui.dim : change >= 0 ? win.ui.up : win.ui.down
                        font.pixelSize: 12
                        font.features: { "tnum": 1 }
                    }
                    Text {
                        Layout.preferredWidth: 80
                        horizontalAlignment: Text.AlignRight
                        text: picker.formatVolume(row.modelData.volume)
                        color: win.ui.dim
                        font.pixelSize: 12
                        font.features: { "tnum": 1 }
                    }
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: picker.choose(row.index)
                }
            }
        }
    }
}
