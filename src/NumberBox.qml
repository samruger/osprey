import QtQuick

// A compact number field: type a value, or use the arrow keys or the wheel.
Rectangle {
    id: box

    property real value: 0
    property real min: 0
    property real max: 100
    property real step: 1
    signal edited(real value)

    function format(v) { return Number(v.toFixed(6)).toString() }
    function commit(v) {
        if (isNaN(v)) {
            input.text = format(value)
            return
        }
        v = Math.max(min, Math.min(max, v))
        input.text = format(v)
        if (v !== value)
            edited(v)
    }
    function bump(direction) { commit(Number(input.text) + direction * step) }

    implicitWidth: 62
    implicitHeight: 26
    radius: Math.min(4, theme.radius)
    color: win.ui.bg
    border.color: input.activeFocus ? win.ui.accent : win.ui.border

    TextInput {
        id: input
        anchors.fill: parent
        anchors.leftMargin: 7
        anchors.rightMargin: 7
        verticalAlignment: TextInput.AlignVCenter
        color: win.ui.text
        selectionColor: win.ui.accent
        selectedTextColor: win.ui.accentText
        selectByMouse: true
        font.pixelSize: 12
        text: box.format(box.value)
        validator: RegularExpressionValidator { regularExpression: /-?[0-9]*[.]?[0-9]*/ }
        onEditingFinished: box.commit(Number(text))
        Keys.onUpPressed: box.bump(1)
        Keys.onDownPressed: box.bump(-1)
    }

    WheelHandler {
        onWheel: (event) => box.bump(event.angleDelta.y > 0 ? 1 : -1)
    }
}
