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
    spacing: Theme.isCompact ? Theme.spacingMd : Theme.spacingLg

    onCurrentSubTabChanged: {
        if (scroller.contentItem) {
            scroller.contentItem.contentY = 0
        }
    }

    readonly property var settingsTabs: [
        { idx: 0, labelKey: "settings.tab_appearance" },
        { idx: 1, labelKey: "settings.tab_translation" },
        { idx: 2, labelKey: "settings.tab_library" },
        { idx: 3, labelKey: "settings.tab_shortcuts" },
        { idx: 4, labelKey: "settings.tab_general" }
    ]

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingSm

        SectionHeader {
            title: L10n.t("settings.title")
            Layout.fillWidth: true
        }

        WakaruButton {
            visible: root.isPopup || !Theme.isCompact
            iconName: root.isPopup ? "close" : "arrow_left"
            text: root.isPopup ? "" : L10n.t("common.back")
            subtle: root.isPopup
            compact: root.isPopup
            onClicked: root.backRequested()
        }
    }

    // Mobile Portrait: Classic Android horizontal scrollable pill category strip!
    Flickable {
        visible: Theme.isCompact
        Layout.fillWidth: true
        Layout.preferredHeight: Theme.controlHeight + Theme.spacingXs
        contentWidth: mobileTabRow.implicitWidth
        contentHeight: height
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Row {
            id: mobileTabRow
            spacing: Theme.spacingXs

            Repeater {
                model: root.settingsTabs
                delegate: WakaruButton {
                    required property var modelData
                    text: L10n.t(modelData.labelKey)
                    pill: true
                    compact: true
                    primary: root.currentSubTab === modelData.idx
                    onClicked: root.currentSubTab = modelData.idx
                }
            }
        }
    }

    // Desktop Wide: 2-column Shoin Lounge rail + sheet; Mobile Portrait: Full-width sheet!
    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: Theme.spacingLg

        // Left vertical settings category rail (Desktop/Tablet wide only)
        ColumnLayout {
            visible: !Theme.isCompact
            Layout.preferredWidth: Theme.settingsNavWidth
            Layout.alignment: Qt.AlignTop
            spacing: Theme.spacingXs / 2

            Repeater {
                model: root.settingsTabs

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

        // Spacious settings sheet container
        ScrollView {
            id: scroller
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            Item {
                width: Theme.isCompact ? scroller.availableWidth : Math.min(scroller.availableWidth, 820)
                implicitHeight: {
                    if (root.currentSubTab === 0) return appearancePanel.implicitHeight
                    if (root.currentSubTab === 1) return translationPanel.implicitHeight
                    if (root.currentSubTab === 2) return libraryBackupPanel.implicitHeight
                    if (root.currentSubTab === 3) return shortcutsPanel.implicitHeight
                    return generalPanel.implicitHeight
                }

                StackLayout {
                    id: subStack
                    width: parent.width
                    height: parent.implicitHeight
                    currentIndex: root.currentSubTab

                    ThemeEditorPanel { id: appearancePanel; Layout.fillWidth: true }
                    TranslationSettingsPanel { id: translationPanel; Layout.fillWidth: true }
                    LibraryBackupSettingsPanel { id: libraryBackupPanel; Layout.fillWidth: true }
                    NavShortcutsSettingsPanel { id: shortcutsPanel; Layout.fillWidth: true }
                    GeneralSettingsPanel { id: generalPanel; Layout.fillWidth: true }
                }
            }
        }
    }
}
