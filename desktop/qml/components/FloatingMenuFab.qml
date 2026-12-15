import QtQuick
import QtQuick.Layouts
import Wakaru.Desktop

Item {
    id: root
    // primaryNavId: "library" on Home, "home" on Library
    property string primaryNavId: "home"
    property string primaryNavIcon: "home"
    property string primaryNavLabelKey: "menu.turn_back_home"
    property bool menuOpen: false

    signal navigatePage(string pageId)
    signal openOverlay(string overlayId)

    anchors.fill: parent
    z: 25

    // Click-outside dismiss backdrop
    MouseArea {
        visible: root.menuOpen
        anchors.fill: parent
        onClicked: root.menuOpen = false
    }

    // Floating Menu Card above the 3-line Circle FAB
    WakaruCard {
        visible: root.menuOpen
        anchors.right: parent.right
        anchors.bottom: menuFab.top
        anchors.bottomMargin: Theme.spacingSm
        width: Theme.sidebarWidth
        implicitHeight: menuCol.implicitHeight + Theme.spacingSm * 2

        ColumnLayout {
            id: menuCol
            anchors.fill: parent
            anchors.margins: Theme.spacingSm
            spacing: Theme.spacingXs / 2

            Repeater {
                model: [
                    { id: root.primaryNavId, icon: root.primaryNavIcon, labelKey: root.primaryNavLabelKey, isOverlay: false },
                    { id: "bookmarks", icon: "bookmarks", labelKey: "nav.bookmarks", isOverlay: true },
                    { id: "statistics", icon: "statistics", labelKey: "nav.statistics", isOverlay: true },
                    { id: "settings", icon: "settings", labelKey: "nav.settings", isOverlay: true }
                ]

                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    height: Theme.controlHeight
                    radius: Theme.radiusSm
                    color: optMouse.containsMouse ? Theme.accentSoft : "transparent"

                    Behavior on color { ColorAnimation { duration: 120 } }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spacingSm
                        anchors.rightMargin: Theme.spacingSm
                        spacing: Theme.spacingSm

                        WakaruIcon {
                            name: modelData.icon
                            size: Theme.iconMd
                            tint: optMouse.containsMouse ? Theme.accent : Theme.textSecondary
                        }

                        Text {
                            text: L10n.t(modelData.labelKey)
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                            font.weight: Font.Medium
                            color: optMouse.containsMouse ? Theme.accent : Theme.textPrimary
                            Layout.fillWidth: true
                        }
                    }

                    MouseArea {
                        id: optMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.menuOpen = false
                            if (modelData.isOverlay) {
                                root.openOverlay(modelData.id)
                            } else {
                                root.navigatePage(modelData.id)
                            }
                        }
                    }
                }
            }
        }
    }

    // Bottom-Right 3-Line Circular Floating Menu Button
    Rectangle {
        id: menuFab
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: Theme.fabSize
        height: Theme.fabSize
        radius: Theme.radiusPill
        color: menuFabMouse.containsMouse || root.menuOpen ? Theme.accentHover : Theme.accent

        Behavior on color { ColorAnimation { duration: 140 } }

        Rectangle {
            z: -1
            anchors.fill: parent
            anchors.topMargin: Theme.borderWidth + 2
            anchors.bottomMargin: -(Theme.borderWidth + 2)
            radius: parent.radius
            color: Theme.surfaceShadow
        }

        WakaruIcon {
            anchors.centerIn: parent
            name: root.menuOpen ? "close" : "menu"
            size: Theme.iconLg
            tint: Theme.textOnAccent
        }

        MouseArea {
            id: menuFabMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.menuOpen = !root.menuOpen
        }
    }
}
