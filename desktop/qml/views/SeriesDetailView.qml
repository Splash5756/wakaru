import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ScrollView {
    id: root
    property string seriesKey: ""
    property var seriesInfo: ({})
    property var chapters: []
    property var contextInfo: ({})
    property string readerNotice: ""
    property var pendingExportItemId: 0

    FileDialog {
        id: exportChapterDialog
        title: L10n.t("reader.export_chapter")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "cbz"
        nameFilters: ["CBZ Manga Archive (*.cbz)"]
        onAccepted: {
            if (root.pendingExportItemId > 0) {
                TranslationBridge.exportTranslatedChapterCbz(root.pendingExportItemId, selectedFile)
            }
        }
    }

    signal backRequested()
    signal addChapterRequested(string seriesKey)
    signal editSeriesRequested(string seriesKey)
    signal editChapterRequested(var itemId, string seriesKey, string seriesTitle, string chapterTitle)
    signal openChapterRequested(var itemId, string mediaType, string formatExt)

    clip: true
    contentWidth: availableWidth

    function reload() {
        if (seriesKey.length === 0) return
        seriesInfo = LibraryBridge.getSeriesInfo(seriesKey)
        chapters = LibraryBridge.itemsForSeries(seriesKey)
        contextInfo = TranslationBridge.getSeriesContext(seriesKey)
        readerNotice = ""
    }

    onSeriesKeyChanged: reload()

    Connections {
        target: LibraryBridge
        function onDataChanged() { root.reload() }
    }

    Connections {
        target: TranslationBridge
        function onDataChanged() { root.reload() }
        function onChapterExportFinished(ok, status) {
            root.readerNotice = status
        }
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: Theme.spacingLg

        // Top Navigation Bar (compact icons on narrow phones so nothing clips!)
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            WakaruButton {
                text: Theme.isCompact ? "" : L10n.t("common.back")
                iconName: "arrow_left"
                compact: Theme.isCompact
                onClicked: root.backRequested()
            }

            Item { Layout.fillWidth: true }

            WakaruButton {
                text: Theme.isCompact ? L10n.t("series.add_chapter") : L10n.t("series.add_chapter")
                iconName: "plus"
                primary: true
                compact: Theme.isCompact
                onClicked: root.addChapterRequested(root.seriesKey)
            }

            WakaruButton {
                text: Theme.isCompact ? "" : L10n.t("edit.title")
                iconName: "pencil"
                compact: Theme.isCompact
                onClicked: root.editSeriesRequested(root.seriesKey)
            }
        }

        // Series Hero Overview Card (compact cover proportion on mobile portrait)
        WakaruCard {
            Layout.fillWidth: true
            implicitHeight: heroRow.implicitHeight + Theme.cardPadding * 2

            RowLayout {
                id: heroRow
                anchors.fill: parent
                anchors.margins: Theme.isCompact ? Theme.spacingMd : Theme.cardPadding
                spacing: Theme.isCompact ? Theme.spacingMd : Theme.spacingLg

                // Cover Art
                Rectangle {
                    width: Theme.isCompact ? Theme.compactCardWidth * 0.68 : Theme.cardWidth * 0.86
                    height: Theme.isCompact ? Theme.compactCardWidth * 0.98 : Theme.coverHeight * 0.92
                    radius: Theme.radiusMd
                    color: Theme.bgSidebar
                    border.width: Theme.borderWidth
                    border.color: Theme.border
                    clip: true

                    Image {
                        anchors.fill: parent
                        visible: Boolean(root.seriesInfo.coverUrl && root.seriesInfo.coverUrl.length > 0)
                        source: root.seriesInfo.coverUrl || ""
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                    }

                    WakaruIcon {
                        anchors.centerIn: parent
                        visible: !Boolean(root.seriesInfo.coverUrl && root.seriesInfo.coverUrl.length > 0)
                        name: root.seriesInfo.mediaType === "manga" ? "manga" : "books"
                        size: Theme.iconLg
                        tint: Theme.accent
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: Theme.spacingSm

                    Text {
                        text: root.seriesInfo.title || ""
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeHeading
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.spacingXs

                        Rectangle {
                            radius: Theme.radiusPill
                            color: Theme.accentSoft
                            width: mtLbl.implicitWidth + Theme.spacingMd
                            height: mtLbl.implicitHeight + Theme.spacingXs

                            Text {
                                id: mtLbl
                                anchors.centerIn: parent
                                text: (root.seriesInfo.mediaType || "manga").toUpperCase()
                                font.family: Theme.monoFontFamily
                                font.pixelSize: Theme.fontSizeMicro
                                font.weight: Font.DemiBold
                                color: Theme.accent
                            }
                        }

                        Text {
                            height: mtLbl.implicitHeight + Theme.spacingXs
                            verticalAlignment: Text.AlignVCenter
                            text: root.chapters.length + " " + L10n.t("edit.items_suffix")
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.textSecondary
                        }

                        Rectangle {
                            visible: Boolean(root.seriesInfo.trackerProvider && root.seriesInfo.trackerProvider.length > 0)
                            radius: Theme.radiusPill
                            color: Theme.accentAiSoft
                            width: trBadge.implicitWidth + Theme.spacingMd
                            height: trBadge.implicitHeight + Theme.spacingXs

                            Text {
                                id: trBadge
                                anchors.centerIn: parent
                                text: (root.seriesInfo.trackerProvider || "").toUpperCase() + " #" + (root.seriesInfo.trackerMediaId || "")
                                font.family: Theme.monoFontFamily
                                font.pixelSize: Theme.fontSizeMicro
                                font.weight: Font.DemiBold
                                color: Theme.accentAi
                            }
                        }
                    }

                    // Series Context Summary preview (if configured)
                    Text {
                        visible: Boolean(root.contextInfo.synopsis && root.contextInfo.synopsis.length > 0)
                        text: root.contextInfo.synopsis || ""
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        color: Theme.textSecondary
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Text {
                        visible: Boolean((root.contextInfo.characters && root.contextInfo.characters.length > 0)
                                         || (root.contextInfo.tone && root.contextInfo.tone.length > 0))
                        text: (root.contextInfo.characters ? (L10n.t("settings.ctx_characters") + ": " + root.contextInfo.characters) : "")
                              + (root.contextInfo.characters && root.contextInfo.tone ? " · " : "")
                              + (root.contextInfo.tone ? (L10n.t("settings.ctx_tone") + ": " + root.contextInfo.tone) : "")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }
            }
        }

        // Phase 5 Reader Notice banner (when clicking a chapter before Phase 5 Reader is built)
        Rectangle {
            visible: root.readerNotice.length > 0
            Layout.fillWidth: true
            implicitHeight: noticeLbl.implicitHeight + Theme.spacingSm * 2
            radius: Theme.radiusSm
            color: Theme.accentSecondarySoft
            border.width: Theme.borderWidth
            border.color: Theme.accentSecondary

            Text {
                id: noticeLbl
                anchors.fill: parent
                anchors.margins: Theme.spacingSm
                text: root.readerNotice
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textPrimary
                wrapMode: Text.WordWrap
            }
        }

        // Chapters List Card
        WakaruCard {
            Layout.fillWidth: true
            implicitHeight: chCol.implicitHeight + Theme.cardPadding * 2

            ColumnLayout {
                id: chCol
                anchors.fill: parent
                anchors.margins: Theme.cardPadding
                spacing: Theme.spacingSm

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: L10n.t("edit.tab_chapters")
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeSubtitle
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }
                    Text {
                        text: root.chapters.length + " " + L10n.t("edit.items_suffix")
                        font.family: Theme.monoFontFamily
                        font.pixelSize: Theme.fontSizeMicro
                        color: Theme.textMuted
                    }
                }

                Text {
                    visible: root.chapters.length === 0
                    text: L10n.t("edit.no_chapters")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    color: Theme.textMuted
                }

                Repeater {
                    model: root.chapters
                    delegate: Rectangle {
                        required property var modelData
                        required property int index

                        Layout.fillWidth: true
                        implicitHeight: chItemRow.implicitHeight + Theme.spacingSm * 2
                        radius: Theme.radiusSm
                        color: chHover.containsMouse ? Theme.accentSoft : Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: chHover.containsMouse ? Theme.accent : Theme.border

                        Behavior on color { ColorAnimation { duration: 120 } }

                        // Row click area sits BEHIND RowLayout so the pencil button on top always receives clicks!
                        MouseArea {
                            id: chHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openChapterRequested(
                                           modelData.itemId,
                                           modelData.mediaType || root.seriesInfo.mediaType || "manga",
                                           modelData.formatExt || "")
                        }

                        RowLayout {
                            id: chItemRow
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spacingMd
                            anchors.rightMargin: Theme.spacingSm
                            anchors.topMargin: Theme.spacingSm
                            anchors.bottomMargin: Theme.spacingSm
                            spacing: Theme.spacingSm

                            Text {
                                text: "#" + (index + 1)
                                font.family: Theme.monoFontFamily
                                font.pixelSize: Theme.fontSizeCaption
                                color: Theme.textMuted
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0

                                Text {
                                    text: modelData.title
                                    font.family: Theme.displayFontFamily
                                    font.pixelSize: Theme.fontSizeBody + (Theme.isCompact ? 0 : 1)
                                    font.weight: Font.Medium
                                    color: Theme.textPrimary
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Text {
                                    visible: Theme.isCompact
                                    text: (modelData.pageCount > 0 ? (modelData.pageCount + " " + L10n.t("library.pages") + " · ") : "")
                                          + (modelData.formatExt || "")
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeMicro
                                    color: Theme.textMuted
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                            }

                            Text {
                                visible: !Theme.isCompact && modelData.pageCount > 0
                                text: modelData.pageCount + " " + L10n.t("library.pages")
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeCaption
                                color: Theme.textMuted
                            }

                            Rectangle {
                                visible: !Theme.isCompact
                                radius: Theme.radiusPill
                                color: Theme.bgCard
                                border.width: Theme.borderWidth
                                border.color: Theme.border
                                implicitWidth: fmtLbl.implicitWidth + Theme.spacingSm + 2
                                implicitHeight: fmtLbl.implicitHeight + Theme.spacingXs / 2

                                Text {
                                    id: fmtLbl
                                    anchors.centerIn: parent
                                    text: modelData.formatExt
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeMicro
                                    color: Theme.textSecondary
                                }
                            }

                            // Full-chapter baked translation download (.cbz) on right side of chapter row!
                            WakaruButton {
                                visible: (modelData.mediaType || root.seriesInfo.mediaType || "manga") === "manga"
                                iconName: "download"
                                subtle: true
                                compact: true
                                enabled: !TranslationBridge.busy
                                onClicked: {
                                    root.pendingExportItemId = modelData.itemId
                                    exportChapterDialog.open()
                                }
                            }

                            // Pencil edit button at the right end of every chapter row!
                            WakaruButton {
                                iconName: "pencil"
                                subtle: true
                                compact: true
                                onClicked: root.editChapterRequested(
                                               modelData.itemId,
                                               root.seriesKey,
                                               root.seriesInfo.title || "",
                                               modelData.title)
                            }
                        }
                    }
                }
            }
        }
    }
}
