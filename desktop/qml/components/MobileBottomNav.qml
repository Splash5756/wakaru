import QtQuick
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

// Classic Android Material-3-inspired Bottom Navigation Bar in Bal Washi / Shoin Lounge styling.
Rectangle {
    id: root
    property string activeTabId: "home"
    signal tabSelected(string tabId)

    height: Theme.bottomNavHeight
    color: Theme.bgCard

    // Crisp top hairline divider
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.borderWidth
        color: Theme.border
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.spacingXs / 2
        anchors.rightMargin: Theme.spacingXs / 2
        spacing: 0

        Repeater {
            model: [
                { id: "home", icon: "home", labelKey: "nav.home" },
                { id: "library", icon: "library", labelKey: "nav.library" },
                { id: "bookmarks", icon: "bookmarks", labelKey: "nav.bookmarks" },
                { id: "statistics", icon: "statistics", labelKey: "nav.statistics" },
                { id: "settings", icon: "settings", labelKey: "nav.settings" }
            ]

            delegate: Item {
                id: tabItem
                required property var modelData
                readonly property bool isSelected: root.activeTabId === modelData.id

                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                ColumnLayout {
                    anchors.fill: parent
                    anchors.topMargin: Theme.spacingXs
                    anchors.bottomMargin: Theme.spacingXs
                    anchors.leftMargin: 2
                    anchors.rightMargin: 2
                    spacing: Theme.spacingXs / 2

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        width: Math.min(tabItem.width - Theme.spacingXs, Theme.controlHeight + Theme.spacingSm)
                        height: Theme.controlHeight - Theme.spacingXs
                        radius: Theme.radiusPill
                        color: isSelected ? Theme.accentSoft : "transparent"

                        Behavior on color { ColorAnimation { duration: 140 } }

                        WakaruIcon {
                            anchors.centerIn: parent
                            name: modelData.icon
                            size: Theme.iconMd
                            tint: isSelected ? Theme.accent : Theme.textSecondary
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: L10n.t(modelData.labelKey)
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeMicro
                        font.weight: isSelected ? Font.DemiBold : Font.Medium
                        color: isSelected ? Theme.accent : Theme.textMuted
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.tabSelected(modelData.id)
                }
            }
        }
    }
}
