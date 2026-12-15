import QtQuick
import QtQuick.Layouts
import Wakaru.Desktop

Item {
    id: root
    property bool checked: false
    property string text: ""
    property string subtitle: ""
    signal toggled(bool checked)

    implicitHeight: Math.max(Theme.controlHeight, rowLayout.implicitHeight)
    implicitWidth: rowLayout.implicitWidth

    RowLayout {
        id: rowLayout
        anchors.fill: parent
        spacing: Theme.spacingMd

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingXs / 2
            visible: root.text.length > 0

            Text {
                text: root.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
                font.weight: Font.Medium
                color: Theme.textPrimary
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Text {
                visible: root.subtitle.length > 0
                text: root.subtitle
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }

        // Calm Shoin Lounge toggle switch
        Rectangle {
            id: track
            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
            width: Theme.switchWidth
            height: Theme.switchHeight
            radius: Theme.radiusPill
            color: root.checked ? Theme.accent : Theme.borderStrong

            Behavior on color { ColorAnimation { duration: 150 } }

            Rectangle {
                id: thumb
                width: Theme.switchHeight - Theme.spacingXs
                height: Theme.switchHeight - Theme.spacingXs
                radius: Theme.radiusPill
                anchors.verticalCenter: parent.verticalCenter
                x: root.checked
                   ? (parent.width - width - Theme.spacingXs / 2)
                   : (Theme.spacingXs / 2)
                color: Theme.bgInput

                Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    root.checked = !root.checked
                    root.toggled(root.checked)
                }
            }
        }
    }
}
