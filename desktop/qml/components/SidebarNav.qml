import QtQuick
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

Rectangle {
    id: root
    signal openImportRequested()

    width: Theme.sidebarWidth
    color: Theme.bgSidebar

    // Calm right hairline divider
    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: Theme.borderWidth
        color: Theme.border
    }

    function countForTab(tabId) {
        if (tabId === "library") return LibraryBridge.totalCount
        if (tabId === "manga") return LibraryBridge.mangaCount
        if (tabId === "books") return LibraryBridge.booksCount
        if (tabId === "bookmarks") return LibraryBridge.bookmarks.length
        return -1
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacingMd
        spacing: Theme.spacingMd

        // Clean Brand Header: copper-green lightbulb seal + editorial serif Wakaru
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            WakaruIcon {
                name: "wakaru_logo"
                size: Theme.iconLg
                preserveColors: true
            }

            Text {
                text: L10n.t("app.name")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeTitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Layout.fillWidth: true
            }
        }

        // Primary CTA button: + Manga / Dosya Ekle
        WakaruButton {
            Layout.fillWidth: true
            text: L10n.t("nav.add_media")
            iconName: "plus"
            primary: true
            onClicked: root.openImportRequested()
        }

        // Dynamic, hideable, reorderable navigation list (all 9 tabs preserved!)
        ListView {
            id: navList
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spacingXs / 2
            clip: true
            model: NavModel

            delegate: Item {
                id: delegateRoot
                required property string tabId
                required property string labelKey
                required property string iconName
                required property bool tabVisible
                readonly property bool isActive: NavModel.currentTabId === tabId
                readonly property int itemCount: root.countForTab(tabId)

                width: navList.width
                height: tabVisible ? Theme.controlHeight : 0
                visible: tabVisible
                clip: true

                Rectangle {
                    anchors.fill: parent
                    radius: Theme.radiusSm
                    color: delegateRoot.isActive
                           ? Theme.bgCard
                           : (rowMouse.containsMouse ? Theme.bgCard : "transparent")
                    border.width: delegateRoot.isActive ? Theme.borderWidth : 0
                    border.color: Theme.border

                    Behavior on color { ColorAnimation { duration: 130 } }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spacingSm + 2
                        anchors.rightMargin: Theme.spacingSm + 2
                        spacing: Theme.spacingSm

                        WakaruIcon {
                            name: delegateRoot.iconName
                            size: Theme.iconMd
                            tint: delegateRoot.isActive ? Theme.accent : Theme.textMuted
                        }

                        Text {
                            text: L10n.t(delegateRoot.labelKey)
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                            font.weight: delegateRoot.isActive ? Font.DemiBold : Font.Medium
                            color: delegateRoot.isActive ? Theme.textPrimary : Theme.textSecondary
                            elide: Text.ElideRight
                            verticalAlignment: Text.AlignVCenter
                            Layout.fillWidth: true
                        }

                        Text {
                            visible: delegateRoot.itemCount > 0
                            text: String(delegateRoot.itemCount)
                            font.family: Theme.monoFontFamily
                            font.pixelSize: Theme.fontSizeMicro
                            color: Theme.textMuted
                        }
                    }

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: NavModel.setCurrentTabId(delegateRoot.tabId)
                    }
                }
            }
        }

        // Hairline footer divider + calm status dot
        Rectangle {
            Layout.fillWidth: true
            height: Theme.borderWidth
            color: Theme.border
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingXs + 2

            Rectangle {
                width: Theme.spacingXs + 1
                height: Theme.spacingXs + 1
                radius: Theme.radiusPill
                color: Theme.accentAi
            }

            Text {
                text: TranslationBridge.selectedModel.length > 0
                      ? (TranslationBridge.provider.toUpperCase() + " · " + TranslationBridge.selectedModel)
                      : L10n.t("nav.ai_ready")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textMuted
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }
    }
}
