import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ColumnLayout {
    id: root
    property bool isPopup: false
    signal backRequested()
    property int currentSubTab: 0
    spacing: Theme.spacingLg

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingSm

        SectionHeader {
            title: L10n.t("settings.title")
            Layout.fillWidth: true
        }

        WakaruButton {
            iconName: root.isPopup ? "close" : "arrow_left"
            text: root.isPopup ? "" : L10n.t("common.back")
            subtle: root.isPopup
            compact: root.isPopup
            onClicked: root.backRequested()
        }
    }

    // Authentic 2-column Shoin Lounge settings layout
    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: Theme.spacingLg

        // Left vertical settings category rail (Shortcuts renamed, Sidebar Tabs removed!)
        ColumnLayout {
            Layout.preferredWidth: Theme.settingsNavWidth
            Layout.alignment: Qt.AlignTop
            spacing: Theme.spacingXs / 2

            Repeater {
                model: [
                    { idx: 0, labelKey: "settings.tab_appearance" },
                    { idx: 1, labelKey: "settings.tab_translation" },
                    { idx: 2, labelKey: "settings.tab_library" },
                    { idx: 3, labelKey: "settings.tab_shortcuts" },
                    { idx: 4, labelKey: "settings.tab_general" }
                ]

                delegate: Rectangle {
                    required property var modelData
                    readonly property bool isActive: root.currentSubTab === modelData.idx

                    Layout.fillWidth: true
                    height: Theme.controlHeight
                    radius: Theme.radiusSm
                    color: isActive ? Theme.accentSoft : (tabHover.containsMouse ? Theme.bgCard : "transparent")

                    Behavior on color { ColorAnimation { duration: 130 } }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: Theme.spacingSm + 2
                        anchors.rightMargin: Theme.spacingSm
                        text: L10n.t(modelData.labelKey)
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        font.weight: isActive ? Font.DemiBold : Font.Medium
                        color: isActive ? Theme.accent : Theme.textSecondary
                        elide: Text.ElideRight
                    }

                    MouseArea {
                        id: tabHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.currentSubTab = modelData.idx
                    }
                }
            }
        }

        // Right spacious sheet container
        ScrollView {
            id: scroller
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            Item {
                width: Math.min(scroller.availableWidth, 820)
                implicitHeight: subStack.implicitHeight

                StackLayout {
                    id: subStack
                    width: parent.width
                    currentIndex: root.currentSubTab

                    ThemeEditorPanel { Layout.fillWidth: true }
                    TranslationSettingsPanel { Layout.fillWidth: true }
                    LibraryBackupSettingsPanel { Layout.fillWidth: true }
                    NavShortcutsSettingsPanel { Layout.fillWidth: true }
                    GeneralSettingsPanel { Layout.fillWidth: true }
                }
            }
        }
    }
}
