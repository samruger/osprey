import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The indicator library on the left, what the chart shows on the right.
Popup {
    id: dialog

    property var target: null
    property var items: []
    property string query: ""

    readonly property var rows: {
        const q = query.trim().toLowerCase()
        const out = []
        let group = ""
        for (const d of backend.catalog) {
            if (q.length && d.name.toLowerCase().indexOf(q) < 0 && d.shortName.toLowerCase().indexOf(q) < 0)
                continue
            if (d.group !== group) {
                group = d.group
                out.push({ header: true, group: group })
            }
            out.push(d)
        }
        return out
    }

    function load() { items = target ? JSON.parse(JSON.stringify(target.cfg.indicators || [])) : [] }
    function apply() {
        if (target)
            target.setIndicators(items)
        items = items.slice()
    }
    function add(def) {
        items.push({ id: def.id, params: def.params.map(p => p.value), colors: [], hidden: false })
        apply()
    }
    function firstMatch() {
        for (const r of rows)
            if (!r.header)
                return r
        return null
    }
    // The color the chart gives an output nobody picked one for; a second
    // copy of an indicator is moved along the palette, as on the chart.
    function defaultColor(def, k, index) {
        const slot = def.outputs[k].slot
        const sw = schemes.swatches
        if (slot === -1) return sw[8]
        if (slot === -2) return sw[9]
        if (slot === -3) return win.ui.dim
        let repeat = 0
        for (let i = 0; i < index; ++i)
            if (items[i].id === def.id)
                repeat++
        return sw[(slot + repeat * 3) % 8]
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(900, win.width - 40)
    height: Math.min(640, win.height - 60)
    modal: true
    focus: true
    padding: 0
    onOpened: {
        load()
        search.text = ""
        search.forceActiveFocus()
    }

    background: Rectangle {
        color: win.ui.panel
        border.color: win.ui.border
        radius: theme.radius
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // The library.
        ColumnLayout {
            Layout.preferredWidth: 300
            Layout.fillHeight: true
            Layout.margins: 14
            spacing: 8

            Label {
                text: qsTr("Indicators")
                font.pixelSize: 16
                font.bold: true
                color: win.ui.text
            }
            TextField {
                id: search
                Layout.fillWidth: true
                placeholderText: qsTr("Search %1 indicators").arg(backend.catalog.length)
                Material.roundedScale: theme.radius
                onTextChanged: dialog.query = text
                Keys.onReturnPressed: { const d = dialog.firstMatch(); if (d) dialog.add(d) }
                Keys.onEnterPressed: { const d = dialog.firstMatch(); if (d) dialog.add(d) }
            }
            ListView {
                id: library
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: dialog.rows
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                delegate: Item {
                    id: entry
                    required property var modelData
                    width: ListView.view.width
                    height: modelData.header ? 30 : 28

                    Text {
                        visible: entry.modelData.header === true
                        anchors.left: parent.left
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 4
                        text: entry.modelData.group || ""
                        color: win.ui.accent
                        font.pixelSize: 11
                        font.bold: true
                        font.capitalization: Font.AllUppercase
                        font.letterSpacing: 0.8
                    }

                    Rectangle {
                        visible: !entry.modelData.header
                        anchors.fill: parent
                        anchors.rightMargin: 10
                        radius: Math.min(4, theme.radius)
                        color: entryMouse.containsMouse ? win.fade(win.ui.text, 0.07) : "transparent"
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            Text {
                                Layout.fillWidth: true
                                text: entry.modelData.name || ""
                                color: win.ui.text
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                            Text {
                                text: entry.modelData.overlay ? qsTr("price") : qsTr("pane")
                                color: win.ui.dim
                                font.pixelSize: 10
                            }
                            Text {
                                text: "+"
                                color: win.ui.accent
                                font.pixelSize: 15
                                font.bold: true
                            }
                        }
                        MouseArea {
                            id: entryMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: dialog.add(entry.modelData)
                        }
                    }
                }
            }
        }

        Rectangle { Layout.fillHeight: true; Layout.preferredWidth: 1; color: win.ui.border }

        // What the chart shows.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 14
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: dialog.target ? qsTr("On %1 · %2").arg(dialog.target.cfg.symbol).arg(feed.intervalLabel(dialog.target.cfg.interval)) : ""
                    font.pixelSize: 16
                    font.bold: true
                    color: win.ui.text
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                }
                HeaderButton {
                    text: qsTr("Remove all")
                    visible: dialog.items.length > 0
                    textColor: win.ui.dim
                    onClicked: { dialog.items = []; dialog.apply() }
                }
                HeaderButton {
                    text: "✕"
                    tip: qsTr("Close (Esc)")
                    onClicked: dialog.close()
                }
            }

            Text {
                visible: dialog.items.length === 0
                Layout.fillWidth: true
                Layout.topMargin: 20
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: qsTr("No indicators yet. Pick one on the left, or type its name and press Enter.")
                color: win.ui.dim
                font.pixelSize: 13
            }

            Flickable {
                id: activeList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentHeight: cards.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                Column {
                    id: cards
                    width: activeList.width - 12
                    spacing: 8

                    Repeater {
                        model: dialog.items
                        delegate: Rectangle {
                            id: card
                            required property var modelData
                            required property int index
                            readonly property var def: win.catalogById[modelData.id]

                            width: cards.width
                            height: body.implicitHeight + 20
                            radius: Math.min(6, theme.radius)
                            color: win.ui.bg
                            border.color: win.ui.border
                            opacity: modelData.hidden ? 0.6 : 1

                            ColumnLayout {
                                id: body
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Text {
                                        text: card.def ? card.def.name : card.modelData.id
                                        color: win.ui.text
                                        font.pixelSize: 13
                                        font.bold: true
                                        Layout.fillWidth: true
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        text: card.def && card.def.overlay ? qsTr("on the price") : qsTr("own pane")
                                        color: win.ui.dim
                                        font.pixelSize: 11
                                    }
                                    HeaderButton {
                                        text: "↑"
                                        tip: qsTr("Move up")
                                        enabled: card.index > 0
                                        opacity: enabled ? 1 : 0.3
                                        onClicked: {
                                            const it = dialog.items.splice(card.index, 1)[0]
                                            dialog.items.splice(card.index - 1, 0, it)
                                            dialog.apply()
                                        }
                                    }
                                    HeaderButton {
                                        text: card.modelData.hidden ? qsTr("Show") : qsTr("Hide")
                                        textColor: win.ui.dim
                                        onClicked: {
                                            dialog.items[card.index].hidden = !card.modelData.hidden
                                            dialog.apply()
                                        }
                                    }
                                    HeaderButton {
                                        text: "✕"
                                        tip: qsTr("Remove")
                                        textColor: win.ui.down
                                        onClicked: {
                                            dialog.items.splice(card.index, 1)
                                            dialog.apply()
                                        }
                                    }
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 12
                                    visible: card.def && card.def.params.length > 0
                                    Repeater {
                                        model: card.def ? card.def.params : []
                                        delegate: Row {
                                            required property var modelData
                                            required property int index
                                            spacing: 6
                                            Text {
                                                anchors.verticalCenter: parent.verticalCenter
                                                text: parent.modelData.label
                                                color: win.ui.dim
                                                font.pixelSize: 12
                                            }
                                            NumberBox {
                                                value: card.modelData.params[parent.index] !== undefined ? card.modelData.params[parent.index] : parent.modelData.value
                                                min: parent.modelData.min
                                                max: parent.modelData.max
                                                step: parent.modelData.step
                                                onEdited: (v) => {
                                                    const params = dialog.items[card.index].params
                                                    while (params.length < card.def.params.length)
                                                        params.push(card.def.params[params.length].value)
                                                    params[parent.index] = v
                                                    dialog.apply()
                                                }
                                            }
                                        }
                                    }
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 12
                                    Repeater {
                                        model: card.def ? card.def.outputs : []
                                        delegate: Row {
                                            id: output
                                            required property var modelData
                                            required property int index
                                            readonly property string picked: (card.modelData.colors || [])[index] || ""
                                            spacing: 6
                                            Rectangle {
                                                width: 16
                                                height: 16
                                                radius: 8
                                                anchors.verticalCenter: parent.verticalCenter
                                                color: output.picked.length ? output.picked : dialog.defaultColor(card.def, output.index, card.index)
                                                border.color: win.ui.border
                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                                    onClicked: (event) => {
                                                        const colors = dialog.items[card.index].colors || []
                                                        while (colors.length <= output.index)
                                                            colors.push("")
                                                        if (event.button === Qt.RightButton) {
                                                            colors[output.index] = ""
                                                        } else {
                                                            // Each click takes the scheme's next color.
                                                            const sw = schemes.swatches.map(c => c.toString())
                                                            const now = output.picked.length ? output.picked : dialog.defaultColor(card.def, output.index, card.index).toString()
                                                            colors[output.index] = sw[(sw.indexOf(now) + 1) % sw.length]
                                                        }
                                                        dialog.items[card.index].colors = colors
                                                        dialog.apply()
                                                    }
                                                }
                                            }
                                            Text {
                                                anchors.verticalCenter: parent.verticalCenter
                                                text: output.modelData.name
                                                color: win.ui.dim
                                                font.pixelSize: 11
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                text: qsTr("Click a color dot for the next color, right-click it for the scheme's own.")
                color: win.ui.dim
                font.pixelSize: 11
                wrapMode: Text.Wrap
                visible: dialog.items.length > 0
            }
        }
    }
}
