import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ScrollView {
    id: root
    property bool isPopup: false
    signal backRequested()
    signal openBookmarkRequested(var itemId, string mediaType, string formatExt, int pageIndex)
    clip: true
    contentWidth: availableWidth

    ColumnLayout {
        width: root.availableWidth
        spacing: Theme.spacingLg

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            SectionHeader {
                title: L10n.t("bookmarks.title")
                subtitle: L10n.t("bookmarks.subtitle")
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

        // Sheet card with calm canvas-inset list rows (like Shoin Lounge saved items sheet)
        WakaruCard {
            Layout.fillWidth: true
            implicitHeight: sheetCol.implicitHeight + Theme.cardPadding * 2

            ColumnLayout {
                id: sheetCol
                anchors.fill: parent
                anchors.margins: Theme.cardPadding
                spacing: Theme.spacingSm

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: L10n.t("bookmarks.title")
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeSubtitle
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }
                    Text {
                        text: LibraryBridge.bookmarks.length + " " + L10n.t("bookmarks.count_suffix")
                        font.family: Theme.monoFontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                    }
                }

                Text {
                    visible: LibraryBridge.bookmarks.length === 0
                    text: L10n.t("bookmarks.empty")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    color: Theme.textSecondary
                }

                Repeater {
                    model: LibraryBridge.bookmarks
                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: bmRow.implicitHeight + Theme.spacingSm * 2
                        radius: Theme.radiusSm
                        color: bmRowMa.containsMouse ? Theme.accentSoft : Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: bmRowMa.containsMouse ? Theme.accent : Theme.border

                        MouseArea {
                            id: bmRowMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openBookmarkRequested(
                                           modelData.itemId,
                                           modelData.mediaType || "",
                                           modelData.formatExt || "",
                                           modelData.pageIndex || 0)
                        }

                        RowLayout {
                            id: bmRow
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spacingMd
                            anchors.rightMargin: Theme.spacingSm
                            anchors.topMargin: Theme.spacingSm
                            anchors.bottomMargin: Theme.spacingSm
                            spacing: Theme.spacingSm

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spacingXs / 2

                                Text {
                                    text: modelData.itemTitle
                                    font.family: Theme.displayFontFamily
                                    font.pixelSize: Theme.fontSizeBody + (Theme.isCompact ? 0 : 1)
                                    font.weight: Font.DemiBold
                                    color: Theme.textPrimary
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Text {
                                    visible: modelData.label.length > 0 || modelData.note.length > 0
                                    text: modelData.label + (modelData.note.length > 0 ? (" · " + modelData.note) : "")
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    color: Theme.textSecondary
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            // Honey-gold page tag pill
                            Rectangle {
                                radius: Theme.radiusPill
                                color: Theme.accentSecondarySoft
                                implicitWidth: pgLbl.implicitWidth + Theme.spacingMd
                                implicitHeight: pgLbl.implicitHeight + Theme.spacingXs

                                Text {
                                    id: pgLbl
                                    anchors.centerIn: parent
                                    text: "p." + (modelData.pageIndex + 1)
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeMicro
                                    font.weight: Font.DemiBold
                                    color: Theme.accentSecondary
                                }
                            }

                            WakaruButton {
                                iconName: "trash"
                                subtle: true
                                compact: true
                                onClicked: LibraryBridge.removeBookmark(modelData.id)
                            }
                        }
                    }
                }
            }
        }
    }
}
