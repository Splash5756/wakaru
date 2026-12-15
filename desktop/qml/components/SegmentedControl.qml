import QtQuick
import Wakaru.Desktop

Rectangle {
    id: root
    // model: array of { id: "...", label: "..." }
    property var options: []
    property string currentId: ""
    signal selected(string id)

    implicitWidth: row.implicitWidth + Theme.spacingXs
    implicitHeight: Theme.controlHeight
    radius: Theme.radiusPill
    color: Theme.bgSidebar
    border.width: Theme.borderWidth
    border.color: Theme.border

    Row {
        id: row
        anchors.centerIn: parent
        spacing: Theme.spacingXs / 2

        Repeater {
            model: root.options
            delegate: Rectangle {
                required property var modelData
                readonly property bool isActive: root.currentId === modelData.id

                height: root.implicitHeight - Theme.spacingXs
                width: Math.max(lbl.implicitWidth + Theme.spacingMd * 1.4, Theme.controlHeight)
                radius: Theme.radiusPill
                color: isActive ? Theme.bgInput : "transparent"
                border.width: isActive ? Theme.borderWidth : 0
                border.color: Theme.border

                Behavior on color { ColorAnimation { duration: 130 } }

                Text {
                    id: lbl
                    anchors.centerIn: parent
                    text: modelData.label
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    font.weight: isActive ? Font.DemiBold : Font.Medium
                    color: isActive ? Theme.textPrimary : Theme.textSecondary
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.selected(modelData.id)
                }
            }
        }
    }
}
