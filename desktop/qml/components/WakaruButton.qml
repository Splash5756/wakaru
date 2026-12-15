import QtQuick
import QtQuick.Controls
import Wakaru.Desktop

AbstractButton {
    id: root
    property string iconName: ""
    property bool primary: false
    property bool subtle: false
    property bool compact: false
    property bool pill: false

    leftPadding: compact ? Theme.spacingSm : Theme.spacingMd
    rightPadding: compact ? Theme.spacingSm : Theme.spacingMd
    topPadding: Theme.spacingXs
    bottomPadding: Theme.spacingXs

    implicitHeight: Theme.controlHeight
    implicitWidth: Math.max(contentRow.implicitWidth + leftPadding + rightPadding, Theme.controlHeight)
    hoverEnabled: true
    opacity: enabled ? 1.0 : 0.46

    background: Rectangle {
        radius: root.pill ? Theme.radiusPill : Theme.radiusSm
        color: {
            if (root.primary) {
                return root.hovered ? Theme.accentHover : Theme.accent
            }
            if (root.subtle) {
                return root.hovered ? Theme.bgCard : "transparent"
            }
            return root.hovered ? Theme.bgInput : Theme.bgCard
        }
        border.width: root.primary || root.subtle ? 0 : Theme.borderWidth
        border.color: root.hovered ? Theme.borderStrong : Theme.border

        Behavior on color { ColorAnimation { duration: 130 } }
        Behavior on border.color { ColorAnimation { duration: 130 } }
    }

    contentItem: Item {
        implicitWidth: contentRow.implicitWidth
        implicitHeight: contentRow.implicitHeight

        Row {
            id: contentRow
            anchors.centerIn: parent
            spacing: root.iconName.length > 0 && root.text.length > 0 ? Theme.spacingXs : 0

            WakaruIcon {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.iconName.length > 0
                name: root.iconName
                size: Theme.iconSm
                tint: root.primary ? Theme.textOnAccent : Theme.textPrimary
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.text.length > 0
                text: root.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
                font.weight: root.primary ? Font.DemiBold : Font.Medium
                color: root.primary ? Theme.textOnAccent : Theme.textPrimary
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
