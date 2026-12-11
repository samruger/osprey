import QtQuick
import QtQuick.Controls

// A small flat button for the chart headers and the top bar.
Rectangle {
    id: button

    property string text
    property string tip
    property bool bold: false
    property bool active: false
    property color textColor: win.ui.text
    property int pad: 7
    property int pixelSize: 12
    default property alias content: inner.data
    signal clicked()
    signal rightClicked()

    implicitWidth: (label.text.length ? label.implicitWidth : inner.childrenRect.width) + pad * 2
    implicitHeight: 24
    radius: Math.min(4, theme.radius)
    color: active ? win.fade(win.ui.accent, 0.2)
                  : mouse.containsMouse ? win.fade(win.ui.text, 0.09) : "transparent"

    Text {
        id: label
        anchors.centerIn: parent
        text: button.text
        color: button.active ? win.ui.accent : button.textColor
        font.pixelSize: button.pixelSize
        font.bold: button.bold
    }

    Item {
        id: inner
        anchors.centerIn: parent
        width: childrenRect.width
        height: childrenRect.height
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: (event) => event.button === Qt.RightButton ? button.rightClicked() : button.clicked()
    }

    ToolTip.visible: tip.length > 0 && mouse.containsMouse
    ToolTip.text: tip
    ToolTip.delay: 600
}
