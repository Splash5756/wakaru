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
    width: Math.min(parent ? parent.width - (Theme.isCompact ? Theme.spacingSm * 2 : Theme.spacingLg * 2) : 640, 640)
    height: Math.min(parent ? parent.height - (Theme.isCompact ? Theme.spacingMd * 2 : Theme.spacingLg * 2) : 650, 650)
    padding: Theme.isCompact ? Theme.spacingMd : (Theme.cardPadding + 4)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    // Strictly separated flows:
    //   "create_series": Step 0 (New Series Info & Context) -> Step 1 (MAL/AniList or Pass) -> Finish (NO chapter step!)
    //   "add_chapter":   Step 0 (Pick Existing Series ONLY) -> Step 1 (Import Local / MangaDex / Web) (NO new series, NO tracker!)
    property string wizardFlow: "create_series"
    property int step: 0
    property string activeSeriesKey: ""
    property string activeSeriesName: ""
    property string activeMediaType: "manga"
    property string selectedWatchFolder: ""
    property string trackerProvider: "anilist"
    property string linkedTrackerLabel: ""
    property string importSourceTab: "local" // "local" | "mangadex" | "web"
    property var selectedWebFlags: []
    property int selectedWebCount: 0

    function syncWebSelectionDefaults() {
        const n = WebSourceBridge.webImages.length
        const arr = []
        for (let i = 0; i < n; ++i) arr.push(true)
        selectedWebFlags = arr
        selectedWebCount = n
    }

    function toggleWebIndex(idx) {
        const arr = selectedWebFlags.slice()
        if (idx < 0 || idx >= arr.length) return
        arr[idx] = !arr[idx]
        selectedWebFlags = arr
        let c = 0
        for (let i = 0; i < arr.length; ++i) if (arr[i]) ++c
        selectedWebCount = c
    }

    function setAllWebSelection(val) {
        const n = WebSourceBridge.webImages.length
        const arr = []
        for (let i = 0; i < n; ++i) arr.push(val)
        selectedWebFlags = arr
        selectedWebCount = val ? n : 0
    }

    function invertWebSelection() {
        const n = WebSourceBridge.webImages.length
        const arr = []
        let c = 0
        for (let i = 0; i < n; ++i) {
            const next = !(i < selectedWebFlags.length ? selectedWebFlags[i] : true)
            arr.push(next)
            if (next) ++c
        }
        selectedWebFlags = arr
        selectedWebCount = c
    }

    function collectSelectedWebUrls() {
        const urls = []
        const imgs = WebSourceBridge.webImages
        for (let i = 0; i < imgs.length; ++i) {
            if (i < selectedWebFlags.length && selectedWebFlags[i]) {
                urls.push(imgs[i].url)
            }
        }
        return urls
    }

    Connections {
        target: WebSourceBridge
        function onWebImagesChanged() {
            root.syncWebSelectionDefaults()
        }
    }

    Connections {
        target: TranslationBridge
        function onAiSeriesSummaryReady(sKey, synopsis, characters, tone) {
            if (sKey === "__wizard_new__") {
                if (synopsis.length > 0) wizCtxSynopsis.text = synopsis
                if (characters.length > 0) wizCtxChars.text = characters
                if (tone.length > 0) wizCtxTone.text = tone
            }
        }
    }

    function openWizard(initialMode, preselectedKey) {
        activeSeriesKey = preselectedKey || ""
        activeSeriesName = ""
        activeMediaType = "manga"
        selectedWatchFolder = ""
        linkedTrackerLabel = ""
        importSourceTab = "local"
        newSeriesNameInput.text = ""
        wizCtxChars.text = ""
        wizCtxTone.text = ""
        wizCtxSynopsis.text = ""
        chapterTitleInput.text = ""

        if (initialMode === "existing" || initialMode === "chapter_direct") {
            wizardFlow = "add_chapter"
            if (activeSeriesKey.length > 0) {
                const info = LibraryBridge.getSeriesInfo(activeSeriesKey)
                activeSeriesName = info.title || ""
                activeMediaType = info.mediaType || "manga"
                step = 1
            } else {
                step = 0
            }
        } else {
            wizardFlow = "create_series"
            step = 0
        }
        open()
    }

    function proceedCreateSeriesStep0() {
        const name = newSeriesNameInput.text.trim()
        if (name.length === 0) return
        const created = LibraryBridge.createSeries(name, activeMediaType, selectedWatchFolder)
        if (created.length === 0) return
        activeSeriesKey = created
        activeSeriesName = name
        if (wizCtxSynopsis.text.trim().length > 0 || wizCtxChars.text.trim().length > 0 || wizCtxTone.text.trim().length > 0) {
            TranslationBridge.upsertSeriesContext(
                activeSeriesKey, activeSeriesName,
                wizCtxSynopsis.text, wizCtxChars.text, wizCtxTone.text)
        }
        step = 1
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

    FolderDialog {
        id: seriesWatchFolderDialog
        onAccepted: {
            const p = LibraryBridge.urlToLocalFile(selectedFolder)
            if (p.length > 0) {
                root.selectedWatchFolder = p
            }
        }
    }

    FolderDialog {
        id: watchFolderDialog
        onAccepted: {
            const p = LibraryBridge.urlToLocalFile(selectedFolder)
            if (p.length > 0) {
                if (root.activeSeriesKey.length > 0) {
                    LibraryBridge.setSeriesWatchFolder(root.activeSeriesKey, p)
                } else {
                    LibraryBridge.scanWatchedFolder(p, true)
                }
            }
        }
    }

    FileDialog {
        id: importFileDialog
        fileMode: FileDialog.OpenFiles
        nameFilters: [
            "Supported Media (*.cbz *.zip *.cbr *.rar *.cb7 *.7z *.cbt *.tar *.pdf *.epub *.docx *.txt *.md *.mp3 *.m4b *.flac *.ogg *.opus)",
            "All files (*)"
        ]
        onAccepted: {
            if (selectedFiles.length > 0) {
                LibraryBridge.importFilesToSeries(selectedFiles, root.activeSeriesKey, chapterTitleInput.text, root.activeMediaType)
                chapterTitleInput.text = ""
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacingMd

        // Modal Header
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingXs / 2

                Text {
                    text: root.wizardFlow === "create_series"
                          ? L10n.t("library.menu_create_series")
                          : L10n.t("library.menu_add_chapter")
                    font.family: Theme.displayFontFamily
                    font.pixelSize: Theme.fontSizeTitle
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                }

                Text {
                    visible: root.activeSeriesName.length > 0 && root.step > 0
                    text: root.activeSeriesName + (root.linkedTrackerLabel.length > 0 ? (" · " + root.linkedTrackerLabel) : "")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.accent
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            WakaruButton {
                iconName: "close"
                subtle: true
                compact: true
                onClicked: root.close()
            }
        }

        // Clean 2-Step Indicator tailored to the active flow
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            Repeater {
                model: root.wizardFlow === "create_series"
                       ? [
                             { idx: 0, num: "1", labelKey: "wizard.step1" },
                             { idx: 1, num: "2", labelKey: "wizard.step2" }
                         ]
                       : [
                             { idx: 0, num: "1", labelKey: "wizard.mode_existing" },
                             { idx: 1, num: "2", labelKey: "wizard.step3" }
                         ]

                delegate: Rectangle {
                    required property var modelData
                    readonly property bool isCurrent: root.step === modelData.idx
                    readonly property bool isDone: root.step > modelData.idx

                    Layout.fillWidth: true
                    height: Theme.controlHeight
                    radius: Theme.radiusPill
                    color: isCurrent ? Theme.accentSoft : (isDone ? Theme.bgCanvas : "transparent")
                    border.width: Theme.borderWidth
                    border.color: isCurrent ? Theme.accent : Theme.border

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spacingXs
                        anchors.rightMargin: Theme.spacingXs
                        spacing: Theme.spacingXs

                        Rectangle {
                            width: Theme.swatchSize
                            height: Theme.swatchSize
                            radius: Theme.radiusPill
                            color: isCurrent || isDone ? Theme.accent : Theme.border

                            Text {
                                anchors.centerIn: parent
                                text: modelData.num
                                font.family: Theme.monoFontFamily
                                font.pixelSize: Theme.fontSizeMicro
                                font.weight: Font.Bold
                                color: isCurrent || isDone ? Theme.textOnAccent : Theme.textSecondary
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: L10n.t(modelData.labelKey)
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            font.weight: isCurrent ? Font.DemiBold : Font.Medium
                            color: isCurrent ? Theme.accent : Theme.textSecondary
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

        // Body Stack:
        //   0 = Create Series Form (create_series, step 0)
        //   1 = Link MAL / AniList (create_series, step 1)
        //   2 = Select Existing Series (add_chapter, step 0)
        //   3 = Import Local / MangaDex / Web (add_chapter, step 1)
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.wizardFlow === "create_series"
                          ? (root.step === 0 ? 0 : 1)
                          : (root.step === 0 ? 2 : 3)

            // ==================== 0: CREATE NEW SERIES FORM ====================
            ScrollView {
                id: createSeriesScroll
                clip: true
                contentWidth: availableWidth

                ColumnLayout {
                    width: createSeriesScroll.availableWidth
                    spacing: Theme.spacingSm

                    Text {
                        text: L10n.t("wizard.series_name")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }

                    WakaruTextField {
                        id: newSeriesNameInput
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        canvasFill: true
                        placeholderText: L10n.t("wizard.series_name_placeholder")
                        onAccepted: root.proceedCreateSeriesStep0()
                    }

                    Text {
                        Layout.topMargin: Theme.spacingXs
                        text: L10n.t("wizard.media_type")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }

                    SegmentedControl {
                        Layout.fillWidth: true
                        currentId: root.activeMediaType
                        options: [
                            { id: "manga", label: L10n.t("library.filter_manga") },
                            { id: "book", label: L10n.t("library.filter_books") },
                            { id: "document", label: L10n.t("wizard.type_doc") },
                            { id: "audiobook", label: L10n.t("library.filter_audio") }
                        ]
                        onSelected: function(id) { root.activeMediaType = id }
                    }

                    // Optional Series Watch Folder (auto-creates an empty folder if left blank!)
                    Text {
                        Layout.topMargin: Theme.spacingXs
                        text: L10n.t("wizard.watch_folder")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: wfPickRow.implicitHeight + Theme.spacingSm * 2
                        radius: Theme.radiusSm
                        color: Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: Theme.border

                        RowLayout {
                            id: wfPickRow
                            anchors.fill: parent
                            anchors.margins: Theme.spacingSm
                            spacing: Theme.spacingXs

                            WakaruIcon {
                                name: "folder"
                                size: Theme.iconSm
                                tint: root.selectedWatchFolder.length > 0 ? Theme.accent : Theme.textMuted
                            }

                            Text {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: root.selectedWatchFolder.length > 0
                                      ? root.selectedWatchFolder
                                      : L10n.t("wizard.watch_folder_auto")
                                font.family: root.selectedWatchFolder.length > 0 ? Theme.monoFontFamily : Theme.fontFamily
                                font.pixelSize: Theme.fontSizeCaption
                                color: root.selectedWatchFolder.length > 0 ? Theme.textPrimary : Theme.textMuted
                                elide: Text.ElideMiddle
                            }

                            WakaruButton {
                                visible: root.selectedWatchFolder.length > 0
                                iconName: "close"
                                subtle: true
                                compact: true
                                onClicked: root.selectedWatchFolder = ""
                            }

                            WakaruButton {
                                text: L10n.t("common.browse")
                                iconName: "folder"
                                compact: true
                                onClicked: seriesWatchFolderDialog.open()
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: Theme.spacingSm
                        spacing: Theme.spacingSm

                        Text {
                            text: L10n.t("settings.series_context")
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                            font.weight: Font.Medium
                            color: Theme.textPrimary
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        WakaruButton {
                            visible: TranslationBridge.hasApiConfigured
                            text: L10n.t("ai.summary_btn")
                            iconName: "sparkles"
                            compact: true
                            enabled: !TranslationBridge.busy && newSeriesNameInput.text.trim().length > 0
                            onClicked: TranslationBridge.summarizeSeriesWithAi("__wizard_new__", newSeriesNameInput.text)
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: Theme.isCompact ? 1 : 2
                        columnSpacing: Theme.spacingSm
                        rowSpacing: Theme.spacingXs
                        WakaruTextField {
                            id: wizCtxChars
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            canvasFill: true
                            placeholderText: L10n.t("settings.ctx_characters")
                        }
                        WakaruTextField {
                            id: wizCtxTone
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            canvasFill: true
                            placeholderText: L10n.t("settings.ctx_tone")
                        }
                    }

                    WakaruTextField {
                        id: wizCtxSynopsis
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        canvasFill: true
                        placeholderText: L10n.t("settings.ctx_synopsis")
                    }
                }
            }

            // ==================== 1: LINK MAL / ANILIST (CREATE SERIES ONLY!) ====================
            ColumnLayout {
                spacing: Theme.spacingSm

                Text {
                    text: L10n.t("wizard.tracker_desc")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.textSecondary
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingSm

                    SegmentedControl {
                        currentId: root.trackerProvider
                        options: [
                            { id: "anilist", label: "AniList" },
                            { id: "mal", label: "MyAnimeList" }
                        ]
                        onSelected: function(id) { root.trackerProvider = id }
                    }

                    Item { Layout.fillWidth: true }

                    WakaruSpinner {
                        running: WebSourceBridge.busy
                        size: Theme.iconMd
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingSm

                    WakaruTextField {
                        id: wizTrackerSearch
                        Layout.fillWidth: true
                        canvasFill: true
                        placeholderText: L10n.t("web.tracker_placeholder")
                        text: root.activeSeriesName
                        onAccepted: WebSourceBridge.searchTracker(root.trackerProvider, wizTrackerSearch.text)
                    }

                    WakaruButton {
                        text: L10n.t("web.search")
                        iconName: "search"
                        primary: true
                        enabled: !WebSourceBridge.busy
                        onClicked: WebSourceBridge.searchTracker(root.trackerProvider, wizTrackerSearch.text)
                    }
                }

                Rectangle {
                    visible: root.linkedTrackerLabel.length > 0
                    Layout.fillWidth: true
                    height: Theme.controlHeight
                    radius: Theme.radiusSm
                    color: Theme.accentAiSoft
                    border.width: Theme.borderWidth
                    border.color: Theme.accentAi

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spacingSm
                        anchors.rightMargin: Theme.spacingSm
                        spacing: Theme.spacingXs

                        WakaruIcon { name: "link"; size: Theme.iconSm; tint: Theme.accentAi }
                        Text {
                            text: root.linkedTrackerLabel
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            font.weight: Font.DemiBold
                            color: Theme.accentAi
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: Theme.spacingXs
                    clip: true
                    model: WebSourceBridge.trackerResults

                    delegate: Rectangle {
                        required property var modelData
                        width: ListView.view.width
                        height: Theme.controlHeight + Theme.spacingSm
                        radius: Theme.radiusSm
                        color: Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: Theme.border

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spacingSm + 2
                            anchors.rightMargin: Theme.spacingSm
                            spacing: Theme.spacingSm

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    text: modelData.title
                                    font.family: Theme.displayFontFamily
                                    font.pixelSize: Theme.fontSizeBody
                                    font.weight: Font.DemiBold
                                    color: Theme.textPrimary
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: modelData.status + " · Ch: " + modelData.chapters + " · Score: " + modelData.score
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeMicro
                                    color: Theme.textMuted
                                }
                            }

                            WakaruButton {
                                text: L10n.t("wizard.link_btn")
                                iconName: "link"
                                compact: true
                                onClicked: {
                                    LibraryBridge.linkSeriesTracker(
                                        root.activeSeriesKey,
                                        modelData.trackerId,
                                        modelData.mediaId,
                                        modelData.title)
                                    root.linkedTrackerLabel = modelData.trackerId.toUpperCase() + " #" + modelData.mediaId + " · " + modelData.title
                                }
                            }
                        }
                    }
                }
            }

            // ==================== 2: SELECT EXISTING SERIES (ADD CHAPTER ONLY!) ====================
            ColumnLayout {
                spacing: Theme.spacingSm

                Text {
                    visible: LibraryBridge.seriesList.length === 0
                    text: L10n.t("wizard.no_existing_series_for_chapter")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: LibraryBridge.seriesList.length > 0
                    spacing: Theme.spacingXs
                    clip: true
                    model: LibraryBridge.seriesList

                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool selected: root.activeSeriesKey === modelData.seriesKey

                        width: ListView.view.width
                        height: Theme.controlHeight + Theme.spacingSm
                        radius: Theme.radiusSm
                        color: selected ? Theme.accentSoft : Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: selected ? Theme.accent : Theme.border

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spacingSm + 2
                            anchors.rightMargin: Theme.spacingSm + 2
                            spacing: Theme.spacingSm

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    text: modelData.title
                                    font.family: Theme.displayFontFamily
                                    font.pixelSize: Theme.fontSizeBody
                                    font.weight: Font.DemiBold
                                    color: Theme.textPrimary
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: modelData.mediaType.toUpperCase() + " · " + modelData.itemCount + " " + L10n.t("edit.items_suffix")
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeMicro
                                    color: Theme.textMuted
                                }
                            }

                            WakaruIcon {
                                visible: selected
                                name: "check"
                                size: Theme.iconSm
                                tint: Theme.accent
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.activeSeriesKey = modelData.seriesKey
                                root.activeSeriesName = modelData.title
                                root.activeMediaType = modelData.mediaType
                            }
                        }
                    }
                }
            }

            // ==================== 3: IMPORT CHAPTER (LOCAL / MANGADEX / WEB) ====================
            ColumnLayout {
                spacing: Theme.spacingSm

                GridLayout {
                    Layout.fillWidth: true
                    columns: Theme.isCompact ? 1 : 2
                    columnSpacing: Theme.spacingSm
                    rowSpacing: Theme.spacingXs

                    Text {
                        text: L10n.t("wizard.chapter_name")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        font.weight: Font.Medium
                        color: Theme.textSecondary
                    }

                    WakaruTextField {
                        id: chapterTitleInput
                        Layout.fillWidth: true
                        canvasFill: true
                        placeholderText: L10n.t("wizard.chapter_name_placeholder")
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingSm

                    SegmentedControl {
                        Layout.fillWidth: Theme.isCompact
                        currentId: root.importSourceTab
                        options: [
                            { id: "local", label: L10n.t("wizard.src_local") },
                            { id: "mangadex", label: "MangaDex" },
                            { id: "web", label: L10n.t("wizard.src_web") }
                        ]
                        onSelected: function(id) { root.importSourceTab = id }
                    }

                    Item {
                        visible: !Theme.isCompact
                        Layout.fillWidth: true
                    }

                    WakaruSpinner {
                        running: WebSourceBridge.busy
                        size: Theme.iconMd
                    }
                }

                // 3A: Local File / Folder
                Rectangle {
                    visible: root.importSourceTab === "local"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Theme.radiusMd
                    color: Theme.bgCanvas
                    border.width: Theme.borderWidth
                    border.color: Theme.borderStrong

                    ColumnLayout {
                        anchors.centerIn: parent
                        width: parent.width - (Theme.isCompact ? Theme.spacingMd * 2 : Theme.spacingLg * 2)
                        spacing: Theme.spacingMd

                        Text {
                            text: L10n.t("import.formats_hint")
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.textMuted
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }

                        GridLayout {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: Theme.isCompact
                            columns: Theme.isCompact ? 1 : 2
                            columnSpacing: Theme.spacingSm
                            rowSpacing: Theme.spacingSm

                            WakaruButton {
                                Layout.fillWidth: Theme.isCompact
                                text: L10n.t("import.pick_file")
                                iconName: "plus"
                                primary: true
                                onClicked: importFileDialog.open()
                            }

                            WakaruButton {
                                Layout.fillWidth: Theme.isCompact
                                text: L10n.t("import.pick_folder")
                                iconName: "folder"
                                onClicked: watchFolderDialog.open()
                            }
                        }

                        Text {
                            visible: LibraryBridge.lastStatus.length > 0
                            text: LibraryBridge.lastStatus
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.statusNotice
                            horizontalAlignment: Text.AlignHCenter
                            Layout.fillWidth: true
                        }
                    }
                }

                // 3B: MangaDex (downloads run asynchronously on background threads WITHOUT locking search/chapters!)
                ColumnLayout {
                    visible: root.importSourceTab === "mangadex"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: Theme.spacingXs

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm

                        WakaruTextField {
                            id: wizMdInput
                            Layout.fillWidth: true
                            canvasFill: true
                            placeholderText: L10n.t("web.mangadex_placeholder")
                            text: root.activeSeriesName
                            onAccepted: WebSourceBridge.searchMangaDex(wizMdInput.text)
                        }
                        WakaruButton {
                            text: L10n.t("web.search")
                            iconName: "search"
                            primary: true
                            enabled: !WebSourceBridge.busy
                            onClicked: WebSourceBridge.searchMangaDex(wizMdInput.text)
                        }
                    }

                    ListView {
                        visible: WebSourceBridge.mangaDexChapters.length === 0
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: Theme.spacingXs
                        clip: true
                        model: WebSourceBridge.mangaDexResults

                        delegate: Rectangle {
                            required property var modelData
                            width: ListView.view.width
                            height: Theme.controlHeight + Theme.spacingXs
                            radius: Theme.radiusSm
                            color: Theme.bgCanvas
                            border.width: Theme.borderWidth
                            border.color: Theme.border

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.spacingSm
                                anchors.rightMargin: Theme.spacingXs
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
                                WakaruButton {
                                    text: L10n.t("web.load_chapters")
                                    compact: true
                                    enabled: !WebSourceBridge.busy
                                    onClicked: WebSourceBridge.loadMangaDexChapters(modelData.id, modelData.title, "en")
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        visible: WebSourceBridge.mangaDexChapters.length > 0
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: Theme.spacingXs

                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: WebSourceBridge.selectedMangaTitle
                                font.family: Theme.displayFontFamily
                                font.pixelSize: Theme.fontSizeBody
                                font.weight: Font.DemiBold
                                color: Theme.textPrimary
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            WakaruButton {
                                text: L10n.t("web.search")
                                subtle: true
                                compact: true
                                onClicked: WebSourceBridge.searchMangaDex(wizMdInput.text)
                            }
                        }

                        ListView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: Theme.spacingXs
                            clip: true
                            model: WebSourceBridge.mangaDexChapters

                            delegate: Rectangle {
                                required property var modelData
                                width: ListView.view.width
                                height: Theme.controlHeight + Theme.spacingXs
                                radius: Theme.radiusSm
                                color: Theme.bgCanvas
                                border.width: Theme.borderWidth
                                border.color: Theme.border

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: Theme.spacingSm
                                    anchors.rightMargin: Theme.spacingXs
                                    spacing: Theme.spacingSm

                                    Text {
                                        text: "Ch. " + modelData.chapter + (modelData.title.length > 0 ? (" — " + modelData.title) : "")
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSizeCaption
                                        color: Theme.textPrimary
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    // Always clickable — queues concurrent background download without blocking MangaDex!
                                    WakaruButton {
                                        text: L10n.t("web.download_chapter")
                                        iconName: "download"
                                        primary: true
                                        compact: true
                                        onClicked: WebSourceBridge.downloadMangaDexChapter(
                                                       WebSourceBridge.selectedMangaTitle,
                                                       modelData.id,
                                                       modelData.chapter,
                                                       root.activeSeriesKey,
                                                       chapterTitleInput.text)
                                    }
                                }
                            }
                        }
                    }
                }

                // 3C: Web URL Image Fetcher with selection controls
                ColumnLayout {
                    visible: root.importSourceTab === "web"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: Theme.spacingSm

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm

                        WakaruTextField {
                            id: wizWebUrl
                            Layout.fillWidth: true
                            canvasFill: true
                            placeholderText: L10n.t("web.url_placeholder")
                            onAccepted: WebSourceBridge.fetchWebImages(wizWebUrl.text)
                        }
                        WakaruButton {
                            text: L10n.t("web.fetch_images")
                            iconName: "web"
                            primary: true
                            enabled: !WebSourceBridge.busy
                            onClicked: WebSourceBridge.fetchWebImages(wizWebUrl.text)
                        }
                    }

                    Flow {
                        visible: WebSourceBridge.webImages.length > 0
                        Layout.fillWidth: true
                        spacing: Theme.spacingXs

                        Text {
                            height: Theme.controlHeight
                            verticalAlignment: Text.AlignVCenter
                            text: root.selectedWebCount + " / " + WebSourceBridge.webImages.length + " " + L10n.t("web.selected_suffix")
                            font.family: Theme.monoFontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            font.weight: Font.DemiBold
                            color: Theme.accent
                        }

                        WakaruButton {
                            text: L10n.t("web.select_all")
                            compact: true
                            onClicked: root.setAllWebSelection(true)
                        }

                        WakaruButton {
                            text: L10n.t("web.deselect_all")
                            compact: true
                            onClicked: root.setAllWebSelection(false)
                        }

                        WakaruButton {
                            text: L10n.t("web.invert_selection")
                            compact: true
                            onClicked: root.invertWebSelection()
                        }

                        WakaruButton {
                            text: L10n.t("web.download_to_library")
                            iconName: "download"
                            primary: true
                            compact: true
                            enabled: root.selectedWebCount > 0
                            onClicked: WebSourceBridge.downloadSelectedWebImagesToLibrary(
                                           root.collectSelectedWebUrls(),
                                           chapterTitleInput.text.trim().length > 0 ? chapterTitleInput.text : WebSourceBridge.webPageTitle,
                                           root.activeSeriesKey)
                        }
                    }

                    GridView {
                        visible: WebSourceBridge.webImages.length > 0
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        cellWidth: Math.max(96, Math.floor(width / (Theme.isCompact ? 2 : 4)))
                        cellHeight: Math.round(cellWidth * 1.28)
                        model: WebSourceBridge.webImages

                        delegate: Item {
                            required property var modelData
                            required property int index
                            readonly property bool isSelected: index < root.selectedWebFlags.length ? root.selectedWebFlags[index] : true

                            width: GridView.view.cellWidth
                            height: GridView.view.cellHeight

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: Theme.spacingXs / 2
                                radius: Theme.radiusSm
                                color: Theme.bgCanvas
                                border.width: isSelected ? 2 : Theme.borderWidth
                                border.color: isSelected ? Theme.accent : Theme.border
                                opacity: isSelected ? 1.0 : 0.45
                                clip: true

                                Image {
                                    anchors.fill: parent
                                    source: WebSourceBridge.previewImageUrl(modelData.url)
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                }

                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    anchors.margins: Theme.spacingXs
                                    radius: Theme.radiusPill
                                    color: Theme.bgCard
                                    implicitWidth: idxLbl.implicitWidth + Theme.spacingSm
                                    implicitHeight: idxLbl.implicitHeight + Theme.spacingXs / 2
                                    Text {
                                        id: idxLbl
                                        anchors.centerIn: parent
                                        text: "#" + (index + 1)
                                        font.family: Theme.monoFontFamily
                                        font.pixelSize: Theme.fontSizeMicro
                                        color: Theme.textPrimary
                                    }
                                }

                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.right: parent.right
                                    anchors.margins: Theme.spacingXs
                                    width: Theme.swatchSize
                                    height: Theme.swatchSize
                                    radius: Theme.radiusPill
                                    color: isSelected ? Theme.accent : Theme.bgCard
                                    border.width: Theme.borderWidth
                                    border.color: isSelected ? Theme.accent : Theme.borderStrong

                                    WakaruIcon {
                                        visible: isSelected
                                        anchors.centerIn: parent
                                        name: "check"
                                        size: Theme.iconSm - 2
                                        tint: Theme.textOnAccent
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.toggleWebIndex(index)
                                }
                            }
                        }
                    }

                    Item {
                        visible: WebSourceBridge.webImages.length === 0
                        Layout.fillHeight: true
                    }
                }

                // Inline live download progress summary strip inside the modal when downloads are running
                Rectangle {
                    visible: WebSourceBridge.activeDownloads.length > 0 && root.importSourceTab !== "local"
                    Layout.fillWidth: true
                    implicitHeight: miniDlRow.implicitHeight + Theme.spacingXs * 2
                    radius: Theme.radiusSm
                    color: Theme.accentSoft
                    border.width: Theme.borderWidth
                    border.color: Theme.accent

                    RowLayout {
                        id: miniDlRow
                        anchors.fill: parent
                        anchors.margins: Theme.spacingXs
                        spacing: Theme.spacingSm

                        WakaruSpinner {
                            running: WebSourceBridge.activeDownloadCount > 0
                            size: Theme.iconSm
                        }

                        Text {
                            text: WebSourceBridge.activeDownloads.length > 0
                                  ? (WebSourceBridge.activeDownloads[0].title + " — "
                                     + (WebSourceBridge.activeDownloads[0].totalPages > 0
                                        ? (WebSourceBridge.activeDownloads[0].completedPages + "/" + WebSourceBridge.activeDownloads[0].totalPages + " (" + WebSourceBridge.activeDownloads[0].percent + "%)")
                                        : WebSourceBridge.activeDownloads[0].message))
                                  : ""
                            font.family: Theme.monoFontFamily
                            font.pixelSize: Theme.fontSizeMicro
                            color: Theme.accent
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }
                }

                Text {
                    visible: root.importSourceTab !== "local" && WebSourceBridge.lastStatus.length > 0
                    text: WebSourceBridge.lastStatus
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.statusNotice
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
        }

        Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

        // Wizard Footer
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            WakaruButton {
                visible: root.step > 0
                text: L10n.t("wizard.back")
                iconName: "arrow_left"
                onClicked: root.step = 0
            }

            Item { Layout.fillWidth: true }

            WakaruButton {
                visible: root.wizardFlow === "create_series" && root.step === 0
                text: L10n.t("wizard.next")
                iconName: "arrow_right"
                primary: true
                enabled: newSeriesNameInput.text.trim().length > 0
                onClicked: root.proceedCreateSeriesStep0()
            }

            WakaruButton {
                visible: root.wizardFlow === "create_series" && root.step === 1
                text: root.linkedTrackerLabel.length > 0 ? L10n.t("wizard.finish") : L10n.t("wizard.pass")
                iconName: "check"
                primary: true
                onClicked: root.close()
            }

            WakaruButton {
                visible: root.wizardFlow === "add_chapter" && root.step === 0
                text: L10n.t("wizard.next")
                iconName: "arrow_right"
                primary: true
                enabled: root.activeSeriesKey.length > 0
                onClicked: root.step = 1
            }

            WakaruButton {
                visible: root.wizardFlow === "add_chapter" && root.step === 1
                text: L10n.t("wizard.finish")
                iconName: "check"
                primary: true
                onClicked: root.close()
            }
        }
    }
}
