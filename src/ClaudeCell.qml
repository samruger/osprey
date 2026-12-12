import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Claude's window on a desk, beside the charts. Clicking in it leaves the
// selected chart selected: that chart is the one a question is about, and the
// header says which. Each question sends Claude the desk's charts as numbers.
Rectangle {
    id: cell
    objectName: "claudeCell"

    property bool maximized: false
    // The chart a question is about: the desk's selected one.
    property Item selectedCell: null
    signal maximizeToggled()

    color: win.ui.bg
    clip: true

    readonly property string about: selectedCell && selectedCell.chart.symbol
                                    ? selectedCell.chart.symbol + " · " + feed.intervalLabel(selectedCell.chart.interval)
                                    : ""

    function focusInput() { input.forceActiveFocus() }

    Connections {
        target: win
        function onClaudeFocusRequested() { if (cell.visible) cell.focusInput() }
    }

    Rectangle {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        height: 30
        color: win.ui.panel

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 4
            spacing: 6

            ClaudeMark { size: 13 }
            Text {
                text: qsTr("Claude")
                color: win.ui.text
                font.bold: true
                font.pixelSize: 13
            }
            Text {
                text: cell.about.length ? qsTr("on %1").arg(cell.about) : ""
                color: win.ui.dim
                font.pixelSize: 11
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
            HeaderButton {
                text: qsTr("New")
                pixelSize: 11
                textColor: win.ui.dim
                tip: qsTr("Start a new conversation")
                visible: claudeTurns.count > 0 || win.claudeError.length > 0
                onClicked: win.newClaudeChat()
            }
            HeaderButton {
                text: cell.maximized ? "⤡" : "⤢"
                tip: cell.maximized ? qsTr("Back to the desk") : qsTr("Fill the desk")
                onClicked: cell.maximizeToggled()
            }
            HeaderButton {
                text: "✕"
                tip: qsTr("Close Claude")
                onClicked: win.setClaudeOpen(false)
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: win.ui.border
        }
    }

    ListView {
        id: list
        objectName: "claudeList"
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: footer.top
        anchors.margins: 10
        clip: true
        spacing: 14
        model: claudeTurns
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        // Follows the answer as it streams in.
        onCountChanged: Qt.callLater(positionViewAtEnd)
        onContentHeightChanged: if (claude.busy) Qt.callLater(positionViewAtEnd)

        header: Item {
            width: list.width
            height: claudeTurns.count === 0 ? hint.implicitHeight + 10 : 0
            Text {
                id: hint
                width: parent.width
                visible: claudeTurns.count === 0
                wrapMode: Text.WordWrap
                color: win.ui.dim
                font.pixelSize: 12
                text: cell.about.length
                      ? qsTr("Ask about the charts on this desk. Claude gets their candles, indicators and drawings as numbers with each question; \"this chart\" means the selected one, %1.").arg(cell.about)
                      : qsTr("Ask about the charts on this desk.")
            }
        }

        delegate: Column {
            required property string question
            required property string answer
            required property int index
            width: list.width - 8
            spacing: 6

            Rectangle {
                width: Math.min(parent.width, q.implicitWidth + 16)
                height: q.implicitHeight + 10
                anchors.right: parent.right
                radius: Math.min(6, theme.radius + 2)
                color: win.fade(win.ui.accent, 0.14)
                TextEdit {
                    id: q
                    x: 8
                    y: 5
                    width: Math.min(implicitWidth, parent.parent.width - 16)
                    text: question
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.Wrap
                    color: win.ui.text
                    font.pixelSize: 12
                }
            }
            TextEdit {
                width: parent.width
                text: answer.length ? answer : (claude.busy && index === claudeTurns.count - 1 ? "…" : "")
                textFormat: TextEdit.MarkdownText
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                color: win.ui.text
                selectionColor: win.fade(win.ui.accent, 0.4)
                font.pixelSize: 12
                onLinkActivated: (link) => Qt.openUrlExternally(link)
            }
        }

        footer: Item {
            width: list.width
            height: win.claudeError.length ? err.implicitHeight + 8 : 0
            Text {
                id: err
                y: 8
                width: parent.width
                visible: win.claudeError.length > 0
                wrapMode: Text.WordWrap
                color: win.ui.down
                font.pixelSize: 12
                text: win.claudeError
            }
        }
    }

    Rectangle {
        id: footer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Math.min(140, input.implicitHeight + 16)
        color: win.ui.panel

        Rectangle {
            width: parent.width
            height: 1
            color: win.ui.border
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 6
            anchors.topMargin: 5
            anchors.bottomMargin: 5
            spacing: 6

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                TextArea {
                    id: input
                    objectName: "claudeInput"
                    placeholderText: cell.about.length ? qsTr("Ask about %1…").arg(cell.about) : qsTr("Ask Claude…")
                    placeholderTextColor: win.ui.dim
                    color: win.ui.text
                    font.pixelSize: 12
                    wrapMode: TextArea.Wrap
                    background: null
                    topPadding: 4
                    bottomPadding: 4
                    leftPadding: 0
                    onActiveFocusChanged: win.claudeTyping = activeFocus
                    Component.onDestruction: if (activeFocus) win.claudeTyping = false
                    // Enter asks, Shift+Enter starts a new line, Esc gives the
                    // keys back to the charts.
                    Keys.onReturnPressed: (event) => {
                        if (event.modifiers & Qt.ShiftModifier) { event.accepted = false; return }
                        cell.send()
                    }
                    Keys.onEnterPressed: cell.send()
                    Keys.onEscapePressed: {
                        if (claude.busy) win.stopClaude()
                        else input.focus = false
                    }
                }
            }
            HeaderButton {
                text: claude.busy ? qsTr("Stop") : qsTr("Ask")
                textColor: claude.busy ? win.ui.dim : win.ui.accent
                bold: !claude.busy
                Layout.alignment: Qt.AlignBottom
                Layout.bottomMargin: 2
                onClicked: claude.busy ? win.stopClaude() : cell.send()
            }
        }
    }

    function send() {
        if (claude.busy || !input.text.trim().length) return
        win.askClaude(input.text)
        input.text = ""
    }
}
