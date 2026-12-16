import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

Popup {
    id: root
    modal: true
    focus: true
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - (Theme.isCompact ? Theme.spacingSm * 2 : Theme.spacingLg * 2) : 620, 620)
    height: Math.min(parent ? parent.height - (Theme.isCompact ? Theme.spacingMd * 2 : Theme.spacingLg * 2) : 620, 620)
    padding: Theme.isCompact ? Theme.spacingMd : (Theme.cardPadding + 4)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    property string seriesKey: ""
    property string activeTab: "general" // "general" | "chapters" | "manage"
    property var seriesInfo: ({})
    property var chapters: []
    property string trackerProvider: "anilist"
    property string mergeTargetKey: ""
    property bool confirmDeleteArmed: false

    function openForSeries(key) {
        seriesKey = key
        activeTab = "general"
        mergeTargetKey = ""
        confirmDeleteArmed = false
        reloadSeriesData()
        open()
    }

    function reloadSeriesData() {
        if (seriesKey.length === 0) return
        seriesInfo = LibraryBridge.getSeriesInfo(seriesKey)
        chapters = LibraryBridge.itemsForSeries(seriesKey)
        renameInput.text = seriesInfo.title || ""
        const ctx = TranslationBridge.getSeriesContext(seriesKey)
        editCtxChars.text = ctx.characters || ""
        editCtxTone.text = ctx.tone || ""
        editCtxSynopsis.text = ctx.synopsis || ""
    }

    Connections {
        target: LibraryBridge
        function onDataChanged() {
            if (root.visible && root.seriesKey.length > 0) {
                root.reloadSeriesData()
            }
        }
    }

    Connections {
        target: TranslationBridge
        function onAiSeriesSummaryReady(sKey, synopsis, characters, tone) {
            if (sKey === root.seriesKey) {
                if (synopsis.length > 0) editCtxSynopsis.text = synopsis
                if (characters.length > 0) editCtxChars.text = characters
                if (tone.length > 0) editCtxTone.text = tone
            }
        }
    }

    Overlay.modal: Rectangle {
        color: Theme.surfaceShadow
    }

    background: Rectangle {
        color: Theme.bgCard
        radius: Theme.radiusLg
        border.width: Theme.borderWidth
        border.color: Theme.borderStrong
    }

    FileDialog {
        id: coverFileDialog
        fileMode: FileDialog.OpenFile
        nameFilters: ["Images (*.png *.jpg *.jpeg *.webp *.avif)", "All files (*)"]
        onAccepted: {
            const p = LibraryBridge.urlToLocalFile(selectedFile)
            if (p.length > 0) {
                LibraryBridge.setSeriesCover(root.seriesKey, p)
            }
        }
    }

    FolderDialog {
        id: seriesFolderDialog
        onAccepted: {
            const p = LibraryBridge.urlToLocalFile(selectedFolder)
            if (p.length > 0) {
                LibraryBridge.setSeriesWatchFolder(root.seriesKey, p)
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacingMd

        // Header
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            Text {
                text: L10n.t("edit.title") + (root.seriesInfo.title ? (" — " + root.seriesInfo.title) : "")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeTitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            WakaruButton {
                iconName: "close"
                subtle: true
                compact: true
                onClicked: root.close()
            }
        }

        // Non-stepped Top Options Bar (3 clear tabs!)
        SegmentedControl {
            Layout.fillWidth: true
            currentId: root.activeTab
            options: [
                { id: "general", label: L10n.t("edit.tab_general") },
                { id: "chapters", label: L10n.t("edit.tab_chapters") },
                { id: "manage", label: L10n.t("edit.tab_manage") }
            ]
            onSelected: function(id) {
                root.activeTab = id
                root.confirmDeleteArmed = false
            }
        }

        Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.activeTab === "general" ? 0 : (root.activeTab === "chapters" ? 1 : 2)

            // ==================== TAB 1: Rename, Cover & MAL/AniList Link ====================
            ScrollView {
                id: genScroll
                clip: true
                contentWidth: availableWidth

                ColumnLayout {
                    width: genScroll.availableWidth
                    spacing: Theme.spacingMd

                    // Cover + Rename row
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.isCompact ? Theme.spacingSm : Theme.spacingMd

                        Rectangle {
                            width: Theme.isCompact ? Theme.compactCardWidth * 0.52 : Theme.cardWidth * 0.56
                            height: Theme.isCompact ? Theme.compactCardWidth * 0.72 : Theme.cardWidth * 0.78
                            radius: Theme.radiusSm
                            color: Theme.bgCanvas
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
                                name: "image"
                                size: Theme.iconLg
                                tint: Theme.accent
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: Theme.spacingXs

                            Text {
                                text: L10n.t("edit.rename_label")
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeCaption
                                color: Theme.textMuted
                                Layout.fillWidth: true
                            }

                            WakaruTextField {
                                id: renameInput
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                canvasFill: true
                                onAccepted: LibraryBridge.renameSeries(root.seriesKey, renameInput.text)
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: Theme.spacingXs

                                WakaruButton {
                                    text: L10n.t("common.save")
                                    primary: true
                                    compact: Theme.isCompact
                                    onClicked: LibraryBridge.renameSeries(root.seriesKey, renameInput.text)
                                }

                                WakaruButton {
                                    text: Theme.isCompact ? L10n.t("edit.change_cover_short") : L10n.t("edit.change_cover")
                                    iconName: "image"
                                    compact: Theme.isCompact
                                    onClicked: coverFileDialog.open()
                                }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

                    // Linked Series Watch Folder (auto-created or custom!)
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingXs

                        Text {
                            text: L10n.t("edit.watch_folder")
                            font.family: Theme.displayFontFamily
                            font.pixelSize: Theme.fontSizeSubtitle
                            font.weight: Font.DemiBold
                            color: Theme.textPrimary
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: sfCol.implicitHeight + Theme.spacingSm * 2
                            radius: Theme.radiusSm
                            color: Theme.bgCanvas
                            border.width: Theme.borderWidth
                            border.color: Theme.border

                            ColumnLayout {
                                id: sfCol
                                anchors.fill: parent
                                anchors.margins: Theme.spacingSm
                                spacing: Theme.spacingXs

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingXs

                                    WakaruIcon {
                                        name: "folder"
                                        size: Theme.iconSm
                                        tint: Theme.accent
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        text: (root.seriesInfo.watchFolder && root.seriesInfo.watchFolder.length > 0)
                                              ? root.seriesInfo.watchFolder
                                              : L10n.t("wizard.watch_folder_auto")
                                        font.family: Theme.monoFontFamily
                                        font.pixelSize: Theme.fontSizeCaption
                                        color: Theme.textSecondary
                                        elide: Text.ElideMiddle
                                    }
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingXs

                                    WakaruButton {
                                        text: L10n.t("edit.change_folder")
                                        iconName: "folder"
                                        compact: true
                                        onClicked: seriesFolderDialog.open()
                                    }

                                    WakaruButton {
                                        text: L10n.t("edit.scan_folder")
                                        iconName: "refresh"
                                        compact: true
                                        primary: true
                                        onClicked: LibraryBridge.scanSeriesFolder(root.seriesKey)
                                    }
                                }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

                    // Series Translation Context Summary (moved here from Settings!)
                    GridLayout {
                        Layout.fillWidth: true
                        columns: Theme.isCompact ? 1 : 2
                        columnSpacing: Theme.spacingSm
                        rowSpacing: Theme.spacingXs

                        Text {
                            text: L10n.t("settings.series_context")
                            font.family: Theme.displayFontFamily
                            font.pixelSize: Theme.fontSizeSubtitle
                            font.weight: Font.DemiBold
                            color: Theme.textPrimary
                            Layout.fillWidth: true
                        }

                        RowLayout {
                            Layout.alignment: Theme.isCompact ? Qt.AlignLeft : (Qt.AlignRight | Qt.AlignVCenter)
                            spacing: Theme.spacingXs

                            WakaruSpinner {
                                running: TranslationBridge.busy
                                size: Theme.iconSm
                            }

                            // Summary with AI for Series Context (NO lightning toggle — cannot send entire series!)
                            WakaruButton {
                                visible: TranslationBridge.hasApiConfigured
                                text: L10n.t("ai.summary_btn")
                                iconName: "sparkles"
                                compact: true
                                enabled: !TranslationBridge.busy
                                onClicked: TranslationBridge.summarizeSeriesWithAi(
                                               root.seriesKey,
                                               renameInput.text.trim().length > 0 ? renameInput.text : (root.seriesInfo.title || root.seriesKey))
                            }

                            WakaruButton {
                                text: L10n.t("settings.save_context")
                                iconName: "check"
                                compact: true
                                primary: true
                                onClicked: TranslationBridge.upsertSeriesContext(
                                               root.seriesKey,
                                               root.seriesInfo.title || root.seriesKey,
                                               editCtxSynopsis.text,
                                               editCtxChars.text,
                                               editCtxTone.text)
                            }
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: Theme.isCompact ? 1 : 2
                        columnSpacing: Theme.spacingSm
                        rowSpacing: Theme.spacingXs

                        WakaruTextField {
                            id: editCtxChars
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            canvasFill: true
                            placeholderText: L10n.t("settings.ctx_characters")
                        }
                        WakaruTextField {
                            id: editCtxTone
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            canvasFill: true
                            placeholderText: L10n.t("settings.ctx_tone")
                        }
                    }

                    WakaruTextField {
                        id: editCtxSynopsis
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        canvasFill: true
                        placeholderText: L10n.t("settings.ctx_synopsis")
                    }

                    Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

                    // MAL / AniList Tracker Management
                    Text {
                        text: L10n.t("edit.tracker_section")
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeSubtitle
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                    }

                    // Active link card
                    Rectangle {
                        visible: Boolean(root.seriesInfo.trackerProvider && root.seriesInfo.trackerProvider.length > 0)
                        Layout.fillWidth: true
                        implicitHeight: activeTrRow.implicitHeight + Theme.spacingSm * 2
                        radius: Theme.radiusSm
                        color: Theme.accentAiSoft
                        border.width: Theme.borderWidth
                        border.color: Theme.accentAi

                        RowLayout {
                            id: activeTrRow
                            anchors.fill: parent
                            anchors.margins: Theme.spacingSm
                            spacing: Theme.spacingSm

                            WakaruIcon { name: "link"; size: Theme.iconSm; tint: Theme.accentAi }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    text: (root.seriesInfo.trackerTitle || "")
                                    font.family: Theme.displayFontFamily
                                    font.pixelSize: Theme.fontSizeBody
                                    font.weight: Font.DemiBold
                                    color: Theme.textPrimary
                                }
                                Text {
                                    text: (root.seriesInfo.trackerProvider || "").toUpperCase() + " #" + (root.seriesInfo.trackerMediaId || "")
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeMicro
                                    color: Theme.accentAi
                                }
                            }

                            WakaruButton {
                                text: L10n.t("web.check_updates")
                                compact: true
                                enabled: !WebSourceBridge.busy
                                onClicked: WebSourceBridge.checkTrackerUpdates(
                                               root.seriesInfo.trackerProvider,
                                               root.seriesInfo.trackerMediaId,
                                               root.chapters.length)
                            }

                            WakaruButton {
                                iconName: "trash"
                                subtle: true
                                compact: true
                                onClicked: LibraryBridge.linkSeriesTracker(root.seriesKey, "", "", "")
                            }
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: Theme.isCompact ? 1 : 2
                        columnSpacing: Theme.spacingSm
                        rowSpacing: Theme.spacingXs

                        SegmentedControl {
                            Layout.fillWidth: Theme.isCompact
                            currentId: root.trackerProvider
                            options: [
                                { id: "anilist", label: "AniList" },
                                { id: "mal", label: "MyAnimeList" }
                            ]
                            onSelected: function(id) { root.trackerProvider = id }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingSm

                            WakaruTextField {
                                id: editTrackerQuery
                                Layout.fillWidth: true
                                canvasFill: true
                                placeholderText: L10n.t("web.tracker_placeholder")
                                text: root.seriesInfo.title || ""
                                onAccepted: WebSourceBridge.searchTracker(root.trackerProvider, editTrackerQuery.text)
                            }

                            WakaruButton {
                                text: Theme.isCompact ? "" : L10n.t("web.search")
                                iconName: "search"
                                compact: Theme.isCompact
                                enabled: !WebSourceBridge.busy
                                onClicked: WebSourceBridge.searchTracker(root.trackerProvider, editTrackerQuery.text)
                            }
                        }
                    }

                    Text {
                        visible: WebSourceBridge.lastStatus.length > 0
                        text: WebSourceBridge.lastStatus
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.statusNotice
                    }

                    Repeater {
                        model: WebSourceBridge.trackerResults
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: trItemRow.implicitHeight + Theme.spacingXs * 2
                            radius: Theme.radiusSm
                            color: Theme.bgCanvas
                            border.width: Theme.borderWidth
                            border.color: Theme.border

                            RowLayout {
                                id: trItemRow
                                anchors.fill: parent
                                anchors.margins: Theme.spacingXs + 2
                                spacing: Theme.spacingSm

                                Text {
                                    text: modelData.title + " (Ch: " + modelData.chapters + ")"
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    color: Theme.textPrimary
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                WakaruButton {
                                    text: L10n.t("wizard.link_btn")
                                    iconName: "link"
                                    compact: true
                                    onClicked: LibraryBridge.linkSeriesTracker(
                                                   root.seriesKey,
                                                   modelData.trackerId,
                                                   modelData.mediaId,
                                                   modelData.title)
                                }
                            }
                        }
                    }
                }
            }

            // ==================== TAB 2: Reorder, Rename & Delete Chapters ====================
            ColumnLayout {
                spacing: Theme.spacingSm

                Text {
                    visible: root.chapters.length === 0
                    text: L10n.t("edit.no_chapters")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    color: Theme.textMuted
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: Theme.spacingXs
                    clip: true
                    model: root.chapters

                    delegate: Rectangle {
                        required property var modelData
                        required property int index

                        width: ListView.view.width
                        height: Theme.controlHeight + Theme.spacingSm
                        radius: Theme.radiusSm
                        color: Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: Theme.border

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spacingSm
                            anchors.rightMargin: Theme.spacingXs
                            spacing: Theme.spacingXs

                            Text {
                                text: "#" + (index + 1)
                                font.family: Theme.monoFontFamily
                                font.pixelSize: Theme.fontSizeMicro
                                color: Theme.textMuted
                            }

                            WakaruTextField {
                                id: chNameField
                                Layout.fillWidth: true
                                text: modelData.title
                                onEditingFinished: {
                                    if (text.trim().length > 0 && text.trim() !== modelData.title) {
                                        LibraryBridge.renameLibraryItem(modelData.itemId, text)
                                    }
                                }
                            }

                            Text {
                                visible: !Theme.isCompact
                                text: modelData.formatExt
                                font.family: Theme.monoFontFamily
                                font.pixelSize: Theme.fontSizeMicro
                                color: Theme.textMuted
                            }

                            WakaruButton {
                                iconName: "arrow_up"
                                subtle: true
                                compact: true
                                enabled: index > 0
                                onClicked: LibraryBridge.moveSeriesItem(root.seriesKey, modelData.itemId, -1)
                            }

                            WakaruButton {
                                iconName: "arrow_down"
                                subtle: true
                                compact: true
                                enabled: index < root.chapters.length - 1
                                onClicked: LibraryBridge.moveSeriesItem(root.seriesKey, modelData.itemId, 1)
                            }

                            WakaruButton {
                                iconName: "trash"
                                subtle: true
                                compact: true
                                onClicked: LibraryBridge.removeLibraryItem(modelData.itemId)
                            }
                        }
                    }
                }
            }

            // ==================== TAB 3: Merge with Another Series & Delete Series ====================
            ColumnLayout {
                spacing: Theme.spacingMd

                // Merge Section
                Text {
                    text: L10n.t("edit.merge_section")
                    font.family: Theme.displayFontFamily
                    font.pixelSize: Theme.fontSizeSubtitle
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                }

                Text {
                    text: L10n.t("edit.merge_desc")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: Theme.spacingXs
                    clip: true
                    model: LibraryBridge.seriesList

                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool isSelf: modelData.seriesKey === root.seriesKey
                        readonly property bool isSelected: root.mergeTargetKey === modelData.seriesKey

                        visible: !isSelf
                        width: ListView.view.width
                        height: isSelf ? 0 : Theme.controlHeight
                        radius: Theme.radiusSm
                        color: isSelected ? Theme.accentSoft : Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: isSelected ? Theme.accent : Theme.border

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spacingSm
                            anchors.rightMargin: Theme.spacingSm
                            spacing: Theme.spacingSm

                            Text {
                                text: modelData.title
                                font.family: Theme.displayFontFamily
                                font.pixelSize: Theme.fontSizeBody
                                font.weight: Font.Medium
                                color: Theme.textPrimary
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                text: modelData.itemCount + " " + L10n.t("edit.items_suffix")
                                font.family: Theme.monoFontFamily
                                font.pixelSize: Theme.fontSizeMicro
                                color: Theme.textMuted
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.mergeTargetKey = modelData.seriesKey
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Item { Layout.fillWidth: true }
                    WakaruButton {
                        text: L10n.t("edit.merge_btn")
                        iconName: "merge"
                        primary: true
                        enabled: root.mergeTargetKey.length > 0 && root.mergeTargetKey !== root.seriesKey
                        onClicked: {
                            if (LibraryBridge.mergeSeries(root.seriesKey, root.mergeTargetKey)) {
                                root.close()
                            }
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

                // Delete Series Section (warm honey-amber caution, ZERO red!)
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: delRow.implicitHeight + Theme.spacingMd * 2
                    radius: Theme.radiusMd
                    color: Theme.accentSecondarySoft
                    border.width: Theme.borderWidth
                    border.color: Theme.accentSecondary

                    GridLayout {
                        id: delRow
                        anchors.fill: parent
                        anchors.margins: Theme.spacingMd
                        columns: Theme.isCompact ? 1 : 2
                        columnSpacing: Theme.spacingMd
                        rowSpacing: Theme.spacingSm

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingXs / 2

                            Text {
                                text: L10n.t("edit.delete_section")
                                font.family: Theme.displayFontFamily
                                font.pixelSize: Theme.fontSizeBody + 1
                                font.weight: Font.DemiBold
                                color: Theme.textPrimary
                                Layout.fillWidth: true
                            }

                            Text {
                                text: L10n.t("edit.delete_desc")
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeCaption
                                color: Theme.textSecondary
                                wrapMode: Text.WordWrap
                                Layout.fillWidth: true
                            }
                        }

                        WakaruButton {
                            Layout.alignment: Theme.isCompact ? Qt.AlignLeft : (Qt.AlignRight | Qt.AlignVCenter)
                            text: root.confirmDeleteArmed ? L10n.t("edit.delete_confirm") : L10n.t("edit.delete_btn")
                            iconName: "trash"
                            primary: root.confirmDeleteArmed
                            onClicked: {
                                if (!root.confirmDeleteArmed) {
                                    root.confirmDeleteArmed = true
                                } else {
                                    LibraryBridge.deleteSeries(root.seriesKey)
                                    root.close()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
