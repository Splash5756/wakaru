import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ApplicationWindow {
    id: window
    visible: true
    width: 1260
    height: 820
    minimumWidth: 920
    minimumHeight: 620
    color: Theme.bgCanvas
    title: L10n.t("app.name") + " — " + L10n.t("app.tagline")

    property string activeSeriesKey: ""
    property bool viewingSeriesDetail: false
    // "" | "manga" | "document" | "audio"
    property string activeReaderMode: ""
    property string readerErrorBanner: ""

    readonly property bool isFocusFullscreen:
        (activeReaderMode === "manga" && MangaReader.focusMode)
        || (activeReaderMode === "document" && DocumentReader.focusMode)

    // Clean, active-only keyboard shortcuts bound to ShortcutEngine
    Shortcut { sequence: L10n.shortcut("nav.home"); onActivated: window.navigatePage("home") }
    Shortcut { sequence: L10n.shortcut("nav.library"); onActivated: window.navigatePage("library") }
    Shortcut { sequence: L10n.shortcut("nav.bookmarks"); onActivated: window.openOverlay("bookmarks") }
    Shortcut { sequence: L10n.shortcut("nav.statistics"); onActivated: window.openOverlay("statistics") }
    Shortcut { sequence: L10n.shortcut("nav.settings"); onActivated: window.openOverlay("settings") }
    Shortcut { sequence: L10n.shortcut("library.rescan"); onActivated: LibraryBridge.rescanAll() }
    Shortcut { sequence: L10n.shortcut("app.cycle_theme"); onActivated: ThemeEngine.cyclePreset() }

    function setFullscreenMode(enter) {
        if (enter) {
            window.visibility = Window.FullScreen
        } else if (window.visibility === Window.FullScreen) {
            window.visibility = Window.Windowed
        }
    }

    function closeAllOverlays() {
        bookmarksPopup.close()
        statisticsPopup.close()
        settingsPopup.close()
    }

    function exitActiveReader() {
        setFullscreenMode(false)
        TranslationBridge.closeTranslationCard()
        if (activeReaderMode === "manga") {
            MangaReader.close()
        } else if (activeReaderMode === "document") {
            DocumentReader.close()
        } else if (activeReaderMode === "audio") {
            AudioPlayer.closeView(!TranslationBridge.experimentalConcurrentAudio)
        }
        activeReaderMode = ""
        readerErrorBanner = ""
    }

    function navigatePage(pageId) {
        closeAllOverlays()
        if (activeReaderMode.length > 0) {
            exitActiveReader()
        }
        viewingSeriesDetail = false
        NavModel.setCurrentTabId(pageId)
    }

    function openOverlay(overlayId) {
        closeAllOverlays()
        if (overlayId === "bookmarks") {
            bookmarksPopup.open()
        } else if (overlayId === "statistics") {
            StatsBridge.refresh()
            statisticsPopup.open()
        } else if (overlayId === "settings") {
            settingsPopup.open()
        }
    }

    function openSeriesPage(seriesKey) {
        closeAllOverlays()
        if (activeReaderMode.length > 0) {
            exitActiveReader()
        }
        activeSeriesKey = seriesKey
        viewingSeriesDetail = true
    }

    function resolveReaderKind(mediaType, formatExt) {
        const ext = (formatExt || "").toLowerCase()
        if (ext === "mp3" || ext === "m4b" || ext === "flac" || ext === "ogg"
                || ext === "opus" || ext === "m4a" || ext === "wav") {
            return "audio"
        }
        if (ext === "pdf" || ext === "epub" || ext === "docx" || ext === "txt" || ext === "md") {
            return "document"
        }
        const mt = (mediaType || "").toLowerCase()
        if (mt === "audiobook") return "audio"
        if (mt === "book" || mt === "document") return "document"
        return "manga"
    }

    function openMediaItem(itemId, mediaType, formatExt, startPage) {
        closeAllOverlays()
        readerErrorBanner = ""
        const kind = resolveReaderKind(mediaType, formatExt)
        const page = (typeof startPage === "number") ? startPage : -1

        if (kind === "audio") {
            if (!TranslationBridge.experimentalConcurrentAudio) {
                if (MangaReader.isOpen) MangaReader.close()
                if (DocumentReader.isOpen) DocumentReader.close()
            }
            if (AudioPlayer.openItem(itemId, true)) {
                activeReaderMode = "audio"
            } else {
                readerErrorBanner = AudioPlayer.lastError
            }
            return
        }

        // Default exclusive rule: pause background audiobook unless Experimental Concurrent Audio is enabled!
        if (!TranslationBridge.experimentalConcurrentAudio && AudioPlayer.isPlaying) {
            AudioPlayer.pause()
        }

        if (kind === "document") {
            if (MangaReader.isOpen) MangaReader.close()
            if (DocumentReader.openItem(itemId, page)) {
                activeReaderMode = "document"
                docReaderView.forceActiveFocus()
            } else {
                readerErrorBanner = DocumentReader.lastError
            }
        } else {
            if (DocumentReader.isOpen) DocumentReader.close()
            if (MangaReader.openItem(itemId, page)) {
                activeReaderMode = "manga"
                mangaReaderView.forceActiveFocus()
            } else {
                readerErrorBanner = MangaReader.lastError
            }
        }
    }

    // If user disables Experimental Concurrent Audio while reading, pause background audio cleanly
    Connections {
        target: TranslationBridge
        function onConfigChanged() {
            if (!TranslationBridge.experimentalConcurrentAudio
                    && (window.activeReaderMode === "manga" || window.activeReaderMode === "document")
                    && AudioPlayer.isPlaying) {
                AudioPlayer.pause()
            }
        }
    }

    Connections {
        target: NavModel
        function onCurrentTabChanged() {
            viewingSeriesDetail = false
            if (activeReaderMode.length > 0) {
                exitActiveReader()
            }
            if (NavModel.currentTabId === "bookmarks") {
                bookmarksPopup.open()
            } else if (NavModel.currentTabId === "statistics") {
                statisticsPopup.open()
            } else if (NavModel.currentTabId === "settings") {
                settingsPopup.open()
            }
        }
    }

    // Add Manga / Book / Series Wizard Modal
    AddMediaWizardModal {
        id: addWizard
    }

    // Series Edit Modal (hover pencil on any series card or series page)
    SeriesEditModal {
        id: seriesEditModal
    }

    // Chapter Edit Modal (pencil on any chapter row inside SeriesDetailView)
    ChapterEditModal {
        id: chapterEditModal
    }

    // ==================== POPUP OVERLAYS (Bookmarks, Statistics, Settings) ====================
    Popup {
        id: bookmarksPopup
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(window.width - Theme.spacingLg * 3, 760)
        height: Math.min(window.height - Theme.spacingLg * 3, 620)
        padding: Theme.cardPadding + 4
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        Overlay.modal: Rectangle { color: Theme.surfaceShadow }
        background: Rectangle {
            color: Theme.bgCanvas
            radius: Theme.radiusLg
            border.width: Theme.borderWidth
            border.color: Theme.borderStrong
        }

        BookmarksView {
            anchors.fill: parent
            isPopup: true
            onBackRequested: bookmarksPopup.close()
            onOpenBookmarkRequested: function(itemId, mediaType, formatExt, pageIndex) {
                bookmarksPopup.close()
                window.openMediaItem(itemId, mediaType, formatExt, pageIndex)
            }
        }
    }

    Popup {
        id: statisticsPopup
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(window.width - Theme.spacingLg * 3, 860)
        height: Math.min(window.height - Theme.spacingLg * 3, 640)
        padding: Theme.cardPadding + 4
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        Overlay.modal: Rectangle { color: Theme.surfaceShadow }
        background: Rectangle {
            color: Theme.bgCanvas
            radius: Theme.radiusLg
            border.width: Theme.borderWidth
            border.color: Theme.borderStrong
        }

        StatisticsView {
            anchors.fill: parent
            isPopup: true
            onBackRequested: statisticsPopup.close()
        }
    }

    Popup {
        id: settingsPopup
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(window.width - Theme.spacingLg * 2, 1020)
        height: Math.min(window.height - Theme.spacingLg * 2, 720)
        padding: Theme.cardPadding + 4
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        Overlay.modal: Rectangle { color: Theme.surfaceShadow }
        background: Rectangle {
            color: Theme.bgCanvas
            radius: Theme.radiusLg
            border.width: Theme.borderWidth
            border.color: Theme.borderStrong
        }

        SettingsView {
            anchors.fill: parent
            isPopup: true
            onBackRequested: settingsPopup.close()
        }
    }

    // ==================== MAIN FULL-PAGE WORKSPACE ====================
    // 0: Home | 1: Library | 2: Series Detail | 3: Manga Reader | 4: Document Reader | 5: Audiobook Player
    StackLayout {
        anchors.fill: parent
        anchors.topMargin: window.isFocusFullscreen ? 0 : Theme.spacingLg
        anchors.bottomMargin: window.isFocusFullscreen ? 0 : Theme.spacingLg
        anchors.leftMargin: window.isFocusFullscreen ? 0 : Theme.spacingLg + Theme.spacingSm
        anchors.rightMargin: window.isFocusFullscreen ? 0 : Theme.spacingLg + Theme.spacingSm
        currentIndex: {
            if (window.activeReaderMode === "manga") return 3
            if (window.activeReaderMode === "document") return 4
            if (window.activeReaderMode === "audio") return 5
            if (window.viewingSeriesDetail) return 2
            return NavModel.currentTabId === "home" ? 0 : 1
        }

        HomeView {
            onNavigatePageRequested: function(pageId) { window.navigatePage(pageId) }
            onOpenOverlayRequested: function(overlayId) { window.openOverlay(overlayId) }
            onOpenSeriesRequested: function(key) { window.openSeriesPage(key) }
        }

        LibraryView {
            onOpenAddWizardRequested: function(mode, key) { addWizard.openWizard(mode, key) }
            onOpenSeriesRequested: function(key) { window.openSeriesPage(key) }
            onEditSeriesRequested: function(key) { seriesEditModal.openForSeries(key) }
            onNavigatePageRequested: function(pageId) { window.navigatePage(pageId) }
            onOpenOverlayRequested: function(overlayId) { window.openOverlay(overlayId) }
        }

        SeriesDetailView {
            seriesKey: window.activeSeriesKey
            readerNotice: window.readerErrorBanner
            onBackRequested: window.navigatePage("library")
            onAddChapterRequested: function(key) { addWizard.openWizard("chapter_direct", key) }
            onEditSeriesRequested: function(key) { seriesEditModal.openForSeries(key) }
            onEditChapterRequested: function(itemId, sKey, sTitle, cTitle) {
                chapterEditModal.openForChapter(itemId, sKey, sTitle, cTitle)
            }
            onOpenChapterRequested: function(itemId, mediaType, formatExt) {
                window.openMediaItem(itemId, mediaType, formatExt, -1)
            }
        }

        MangaReaderView {
            id: mangaReaderView
            isFullscreen: window.visibility === Window.FullScreen
            onBackRequested: {
                window.setFullscreenMode(false)
                window.activeReaderMode = ""
            }
            onFullscreenToggleRequested: function(enter) {
                window.setFullscreenMode(enter)
            }
        }

        DocumentReaderView {
            id: docReaderView
            isFullscreen: window.visibility === Window.FullScreen
            onBackRequested: {
                window.setFullscreenMode(false)
                window.activeReaderMode = ""
            }
            onFullscreenToggleRequested: function(enter) {
                window.setFullscreenMode(enter)
            }
        }

        AudiobookPlayerView {
            onBackRequested: {
                window.activeReaderMode = ""
            }
        }
    }

    // Floating Mini Audiobook Bar (Experimental Concurrent Audio mode — sits cleanly in bottom-left!)
    MiniAudioBar {
        id: miniAudioBar
        z: 35
        visible: TranslationBridge.experimentalConcurrentAudio
                 && AudioPlayer.isLoaded
                 && !AudioPlayer.isOpen
                 && !window.isFocusFullscreen
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: Theme.spacingLg
        onOpenFullPlayerRequested: {
            AudioPlayer.openView()
            window.activeReaderMode = "audio"
        }
    }

    // Floating background download progress panel (bottom-left, automatically stacks above MiniAudioBar)
    DownloadProgressPanel {
        z: 30
        anchors.left: parent.left
        anchors.bottom: miniAudioBar.visible ? miniAudioBar.top : parent.bottom
        anchors.margins: Theme.spacingLg
    }
}
