import QtQuick
import QtQuick.Controls
import Wakaru.Desktop

TextField {
    id: root
    property bool pill: false
    property bool canvasFill: false

    implicitWidth: 110
    implicitHeight: Theme.controlHeight
    clip: true
    color: Theme.textPrimary
    placeholderTextColor: Theme.textMuted
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontSizeBody
    leftPadding: pill ? Theme.spacingMd : Theme.spacingSm + 2
    rightPadding: pill ? Theme.spacingMd : Theme.spacingSm + 2
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true

    background: Rectangle {
        radius: root.pill ? Theme.radiusPill : Theme.radiusSm
        color: root.canvasFill ? Theme.bgCanvas : Theme.bgInput
        border.width: Theme.borderWidth
        border.color: root.activeFocus ? Theme.accent : Theme.border

        Behavior on border.color { ColorAnimation { duration: 130 } }
    }
}
