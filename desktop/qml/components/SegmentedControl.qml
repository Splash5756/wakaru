import QtQuick
import QtQuick.Layouts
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
    clip: true

    RowLayout {
        id: row
        anchors.fill: parent
        anchors.margins: Theme.spacingXs / 2
        spacing: Theme.spacingXs / 2

        Repeater {
            model: root.options
            delegate: Rectangle {
                required property var modelData
                readonly property bool isActive: root.currentId === modelData.id

                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: Theme.controlHeight
                implicitWidth: lbl.implicitWidth + (Theme.isCompact ? Theme.spacingSm : Theme.spacingMd * 1.3)
                radius: Theme.radiusPill
                color: isActive ? Theme.bgInput : "transparent"
                border.width: isActive ? Theme.borderWidth : 0
                border.color: Theme.border

                Behavior on color { ColorAnimation { duration: 130 } }

                Text {
                    id: lbl
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingXs
                    anchors.rightMargin: Theme.spacingXs
                    text: modelData.label
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.isCompact ? Theme.fontSizeMicro : Theme.fontSizeCaption
                    font.weight: isActive ? Font.DemiBold : Font.Medium
                    color: isActive ? Theme.textPrimary : Theme.textSecondary
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    maximumLineCount: 1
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
