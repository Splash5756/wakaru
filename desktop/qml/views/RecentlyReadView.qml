import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ScrollView {
    id: root
    clip: true
    contentWidth: availableWidth

    ColumnLayout {
        width: root.availableWidth
        spacing: Theme.spacingLg

        SectionHeader {
            title: L10n.t("recent.title")
            subtitle: L10n.t("recent.subtitle")
            Layout.fillWidth: true
        }

        WakaruCard {
            visible: LibraryBridge.recentItems.length === 0
            Layout.fillWidth: true
            implicitHeight: emptyText.implicitHeight + Theme.cardPadding * 2

            Text {
                id: emptyText
                anchors.fill: parent
                anchors.margins: Theme.cardPadding
                text: L10n.t("recent.empty")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
                color: Theme.textSecondary
            }
        }

        Flow {
            visible: LibraryBridge.recentItems.length > 0
            Layout.fillWidth: true
            spacing: Theme.spacingMd

            Repeater {
                model: LibraryBridge.recentItems
                delegate: MediaGridCard {
                    required property var modelData
                    title: modelData.title
                    subtitle: "p." + (modelData.pageIndex + 1) + " / " + modelData.totalPages
                    formatTag: Math.round(modelData.percent) + "%"
                    progressPercent: modelData.percent
                    coverUrl: modelData.coverUrl
                    fallbackIcon: modelData.mediaType === "manga" ? "manga" : "books"
                }
            }
        }
    }
}
