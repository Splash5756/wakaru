import QtQuick
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ColumnLayout {
    id: root
    spacing: Theme.spacingMd

    // Customizable Keyboard Shortcuts (Sidebar Tabs removed, Reset button pinned right!)
    WakaruCard {
        Layout.fillWidth: true
        implicitHeight: scCol.implicitHeight + Theme.cardPadding * 2

        ColumnLayout {
            id: scCol
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.spacingXs

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingMd
                rowSpacing: Theme.spacingXs

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingXs / 2

                    Text {
                        text: L10n.t("settings.shortcuts_section")
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeSubtitle
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }

                    Text {
                        text: L10n.t("settings.shortcuts_desc")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }

                WakaruButton {
                    Layout.alignment: Theme.isCompact ? Qt.AlignLeft : (Qt.AlignRight | Qt.AlignVCenter)
                    text: L10n.t("settings.reset_shortcuts")
                    iconName: "refresh"
                    compact: true
                    onClicked: ShortcutEngine.resetDefaults()
                }
            }

            Repeater {
                model: ShortcutEngine
                delegate: ColumnLayout {
                    required property string actionId
                    required property string labelKey
                    required property string sequence

                    Layout.fillWidth: true
                    spacing: Theme.spacingXs

                    Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm

                        Text {
                            text: L10n.t(labelKey)
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                            font.weight: Font.Medium
                            color: Theme.textPrimary
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        WakaruTextField {
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            canvasFill: true
                            Layout.preferredWidth: Theme.isCompact ? Theme.sidebarWidth * 0.5 : Theme.sidebarWidth * 0.65
                            text: sequence
                            placeholderText: L10n.t("settings.shortcut_placeholder")
                            onEditingFinished: ShortcutEngine.setShortcut(actionId, text)
                        }
                    }
                }
            }

            Text {
                visible: ShortcutEngine.lastError.length > 0
                text: ShortcutEngine.lastError
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.statusNotice
            }
        }
    }
}
