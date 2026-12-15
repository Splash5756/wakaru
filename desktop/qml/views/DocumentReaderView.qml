import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

FocusScope {
    id: root
    focus: true

    property bool isFullscreen: false
    property real pdfZoom: 1.0

    signal backRequested()
    signal fullscreenToggleRequested(bool enterFullscreen)

    function escapeHtml(raw) {
        return (raw || "")
            .replace(/&/g, "&amp;")
            .replace(/</g, "&lt;")
            .replace(/>/g, "&gt;")
            .replace(/\n/g, "<br/>")
    }

    function formattedPageHtml() {
        const pct = Math.round(DocumentReader.lineHeight * 100)
        return "<div style=\"line-height: " + pct + "%;\">"
               + escapeHtml(DocumentReader.currentPageText)
               + "</div>"
    }

    readonly property color resolvedPaperBg: {
        if (DocumentReader.pageTheme === "warm") return Theme.readerPaperWarm
        if (DocumentReader.pageTheme === "sepia") return Theme.readerPaperSepia
        if (DocumentReader.pageTheme === "night") return Theme.readerPaperNight
        return Theme.bgCard
    }

    readonly property color resolvedPaperInk: {
        if (DocumentReader.pageTheme === "warm" || DocumentReader.pageTheme === "sepia") {
            return Theme.readerInkLight
        }
        if (DocumentReader.pageTheme === "night") {
            return Theme.readerInkNight
        }
        return Theme.textPrimary
    }

    Keys.onLeftPressed: DocumentReader.prevPage()
    Keys.onRightPressed: DocumentReader.nextPage()
    Keys.onPressed: function(ev) {
        if (ev.key === Qt.Key_PageDown) {
            DocumentReader.nextPage()
            ev.accepted = true
        } else if (ev.key === Qt.Key_PageUp) {
            DocumentReader.prevPage()
            ev.accepted = true
        } else if (ev.key === Qt.Key_Escape) {
            if (settingsPopover.opened) {
                settingsPopover.close()
            } else if (searchPopover.opened) {
                searchPopover.close()
            } else if (tocPopover.opened) {
                tocPopover.close()
            } else if (DocumentReader.focusMode) {
                DocumentReader.setFocusMode(false)
                root.fullscreenToggleRequested(false)
            } else {
                root.closeReader()
            }
            ev.accepted = true
        } else if ((ev.modifiers & Qt.ControlModifier) && ev.key === Qt.Key_F) {
            searchPopover.open()
            ev.accepted = true
        }
    }

    function closeReader() {
        settingsPopover.close()
        searchPopover.close()
        tocPopover.close()
        if (root.isFullscreen) {
            root.fullscreenToggleRequested(false)
        }
        TranslationBridge.closeTranslationCard()
        DocumentReader.close()
        root.backRequested()
    }

    // ==================== FLOATING READING SETTINGS POPOVER ====================
    Popup {
        id: settingsPopover
        modal: false
        focus: true
        x: Theme.isCompact ? Theme.spacingSm : Math.max(Theme.spacingMd, root.width - width - Theme.spacingLg * 2)
        y: Theme.readerBarHeight + Theme.spacingLg
        width: Math.min(root.width - Theme.spacingMd * 2, Theme.translationCardWidth)
        padding: Theme.cardPadding
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: Theme.bgCard
            radius: Theme.radiusMd
            border.width: Theme.borderWidth
            border.color: Theme.borderStrong
        }

        contentItem: ColumnLayout {
            spacing: Theme.spacingMd

            Text {
                text: L10n.t("reader.settings_title")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeSubtitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }

            // Font Family
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingXs

                Text {
                    text: L10n.t("reader.font_family")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.textSecondary
                }

                SegmentedControl {
                    Layout.fillWidth: true
                    currentId: DocumentReader.fontFamily
                    options: [
                        { id: "Serif", label: "Serif" },
                        { id: "Sans Serif", label: "Sans" },
                        { id: "Monospace", label: "Mono" }
                    ]
                    onSelected: function(f) { DocumentReader.fontFamily = f }
                }
            }

            // Font Size
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                Text {
                    text: L10n.t("reader.font_size")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.textSecondary
                    Layout.fillWidth: true
                }

                WakaruButton {
                    text: "-"
                    compact: true
                    onClicked: DocumentReader.fontSize = DocumentReader.fontSize - 1
                }

                Text {
                    text: DocumentReader.fontSize + "px"
                    font.family: Theme.monoFontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.textPrimary
                }

                WakaruButton {
                    text: "+"
                    compact: true
                    onClicked: DocumentReader.fontSize = DocumentReader.fontSize + 1
                }
            }

            // Line Spacing
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                Text {
                    text: L10n.t("reader.line_height")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.textSecondary
                    Layout.fillWidth: true
                }

                WakaruButton {
                    text: "-"
                    compact: true
                    onClicked: DocumentReader.lineHeight = Math.round((DocumentReader.lineHeight - 0.1) * 100) / 100
                }

                Text {
                    text: DocumentReader.lineHeight.toFixed(2)
                    font.family: Theme.monoFontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.textPrimary
                }

                WakaruButton {
                    text: "+"
                    compact: true
                    onClicked: DocumentReader.lineHeight = Math.round((DocumentReader.lineHeight + 0.1) * 100) / 100
                }
            }

            // Horizontal Margins
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                Text {
                    text: L10n.t("reader.margins")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.textSecondary
                    Layout.fillWidth: true
                }

                WakaruButton {
                    text: "-"
                    compact: true
                    onClicked: DocumentReader.horizontalMargin = DocumentReader.horizontalMargin - 12
                }

                Text {
                    text: DocumentReader.horizontalMargin + "px"
                    font.family: Theme.monoFontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.textPrimary
                }

                WakaruButton {
                    text: "+"
                    compact: true
                    onClicked: DocumentReader.horizontalMargin = DocumentReader.horizontalMargin + 12
                }
            }

            // Page Surface Background
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingXs

                Text {
                    text: L10n.t("reader.page_bg")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.textSecondary
                }

                SegmentedControl {
                    Layout.fillWidth: true
                    currentId: DocumentReader.pageTheme
                    options: [
                        { id: "theme", label: L10n.t("reader.bg_theme") },
                        { id: "warm", label: L10n.t("reader.bg_warm") },
                        { id: "sepia", label: L10n.t("reader.bg_sepia") },
                        { id: "night", label: L10n.t("reader.bg_night") }
                    ]
                    onSelected: function(bg) { DocumentReader.pageTheme = bg }
                }
            }
        }
    }

    // ==================== FLOATING IN-DOCUMENT SEARCH POPOVER ====================
    Popup {
        id: searchPopover
        modal: false
        focus: true
        x: Theme.isCompact ? Theme.spacingSm : Math.max(Theme.spacingMd, root.width - width - Theme.spacingLg * 2)
        y: Theme.readerBarHeight + Theme.spacingLg
        width: Math.min(root.width - Theme.spacingMd * 2, Theme.translationCardWidth + Theme.spacingLg)
        height: Math.min(root.height * 0.62, 420)
        padding: Theme.cardPadding
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: Theme.bgCard
            radius: Theme.radiusMd
            border.width: Theme.borderWidth
            border.color: Theme.borderStrong
        }

        contentItem: ColumnLayout {
            spacing: Theme.spacingSm

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingXs

                WakaruTextField {
                    id: docSearchField
                    Layout.fillWidth: true
                    placeholderText: L10n.t("reader.search_placeholder")
                    text: DocumentReader.searchQuery
                    onAccepted: DocumentReader.search(text)
                }

                WakaruButton {
                    iconName: "search"
                    primary: true
                    compact: true
                    onClicked: DocumentReader.search(docSearchField.text)
                }
            }

            Text {
                visible: DocumentReader.searchQuery.length > 0
                text: DocumentReader.searchMatches.length + " " + L10n.t("reader.search_matches")
                font.family: Theme.monoFontFamily
                font.pixelSize: Theme.fontSizeMicro
                color: Theme.textMuted
            }

            Text {
                visible: DocumentReader.searchQuery.length > 0 && DocumentReader.searchMatches.length === 0
                text: L10n.t("reader.search_empty")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textSecondary
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: Theme.spacingXs
                model: DocumentReader.searchMatches

                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    width: ListView.view.width
                    implicitHeight: matchCol.implicitHeight + Theme.spacingSm * 2
                    radius: Theme.radiusSm
                    color: matchMa.containsMouse ? Theme.accentSoft : Theme.bgCanvas
                    border.width: Theme.borderWidth
                    border.color: Theme.border

                    ColumnLayout {
                        id: matchCol
                        anchors.fill: parent
                        anchors.margins: Theme.spacingSm
                        spacing: Theme.spacingXs / 2

                        Text {
                            text: L10n.t("reader.page") + " " + (modelData.pageIndex + 1)
                            font.family: Theme.monoFontFamily
                            font.pixelSize: Theme.fontSizeMicro
                            font.weight: Font.DemiBold
                            color: Theme.accent
                        }

                        Text {
                            text: modelData.snippet
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.textPrimary
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }

                    MouseArea {
                        id: matchMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            DocumentReader.jumpToMatch(index)
                            searchPopover.close()
                        }
                    }
                }
            }
        }
    }

    // ==================== FLOATING TABLE OF CONTENTS POPOVER ====================
    Popup {
        id: tocPopover
        modal: false
        focus: true
        x: Theme.isCompact ? Theme.spacingSm : Theme.spacingLg
        y: Theme.readerBarHeight + Theme.spacingLg
        width: Math.min(root.width - Theme.spacingMd * 2, Theme.translationCardWidth)
        height: Math.min(root.height * 0.62, 420)
        padding: Theme.cardPadding
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: Theme.bgCard
            radius: Theme.radiusMd
            border.width: Theme.borderWidth
            border.color: Theme.borderStrong
        }

        contentItem: ColumnLayout {
            spacing: Theme.spacingSm

            Text {
                text: L10n.t("reader.toc")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeSubtitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }

            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: Theme.spacingXs / 2
                model: DocumentReader.tocItems

                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width
                    height: Theme.controlHeight
                    radius: Theme.radiusSm
                    color: tocMa.containsMouse ? Theme.accentSoft : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spacingSm + (modelData.level || 0) * Theme.spacingSm
                        anchors.rightMargin: Theme.spacingSm
                        spacing: Theme.spacingSm

                        Text {
                            text: modelData.title
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.textPrimary
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            text: "p." + (modelData.pageIndex + 1)
                            font.family: Theme.monoFontFamily
                            font.pixelSize: Theme.fontSizeMicro
                            color: Theme.textMuted
                        }
                    }

                    MouseArea {
                        id: tocMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            DocumentReader.goToPage(modelData.pageIndex)
                            tocPopover.close()
                        }
                    }
                }
            }
        }
    }

    // ==================== ADAPTIVE SPLIT: SIDE PANEL ON DESKTOP / BOTTOM SHEET ON MOBILE ====================
    GridLayout {
        anchors.fill: parent
        columns: Theme.isCompact ? 1 : 2
        columnSpacing: Theme.spacingMd
        rowSpacing: Theme.spacingSm

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Rectangle {
                anchors.fill: parent
                color: root.resolvedPaperBg
                radius: DocumentReader.focusMode ? 0 : Theme.radiusMd
                border.width: DocumentReader.focusMode ? 0 : Theme.borderWidth
                border.color: Theme.border
            }

            // -------- VISUAL PDF PAGE MODE --------
            Flickable {
                id: pdfFlick
                visible: DocumentReader.isVisualPdf && !DocumentReader.pdfTextMode
                anchors.fill: parent
                anchors.topMargin: DocumentReader.focusMode ? 0 : Theme.readerBarHeight + Theme.spacingLg
                anchors.bottomMargin: DocumentReader.focusMode ? 0 : Theme.readerBarHeight + Theme.spacingLg
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                maximumFlickVelocity: 6000
                flickDeceleration: 2400
                contentWidth: Math.max(width, pdfPageImg.width)
                contentHeight: Math.max(height, pdfPageImg.height)

                WheelHandler {
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function(ev) {
                        const maxY = Math.max(0, pdfFlick.contentHeight - pdfFlick.height)
                        if (maxY > 2) {
                            pdfFlick.contentY = Math.max(0, Math.min(maxY, pdfFlick.contentY - ev.angleDelta.y * 2.4))
                        }
                    }
                }

                Image {
                    id: pdfPageImg
                    x: Math.max(0, (pdfFlick.width - width) / 2)
                    y: Math.max(0, (pdfFlick.height - height) / 2)
                    source: DocumentReader.isOpen && DocumentReader.isVisualPdf
                            ? DocumentReader.pageImageUrl(DocumentReader.currentPage, 150)
                            : ""
                    asynchronous: true
                    cache: false
                    smooth: true
                    fillMode: Image.PreserveAspectFit
                    width: implicitWidth > 0
                           ? Math.min(pdfFlick.width - Theme.spacingLg,
                                      pdfFlick.height * (implicitWidth / implicitHeight)) * root.pdfZoom
                           : pdfFlick.width * 0.8
                    height: implicitWidth > 0 ? width * (implicitHeight / implicitWidth) : pdfFlick.height * 0.9

                    MouseArea {
                        anchors.fill: parent
                        onClicked: DocumentReader.toggleFocusMode()
                    }
                }
            }

            // -------- REFLOWABLE TEXT MODE (EPUB / DOCX / TXT / MD + PDF Selectable Text) --------
            ScrollView {
                id: textScroller
                visible: !DocumentReader.isVisualPdf || DocumentReader.pdfTextMode
                anchors.fill: parent
                anchors.topMargin: DocumentReader.focusMode ? Theme.spacingMd : Theme.readerBarHeight + Theme.spacingLg
                anchors.bottomMargin: DocumentReader.focusMode ? Theme.spacingMd : Theme.readerBarHeight + Theme.spacingLg
                clip: true
                contentWidth: availableWidth

                WheelHandler {
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function(ev) {
                        const fl = textScroller.contentItem
                        if (fl && fl.contentHeight > fl.height) {
                            const maxY = Math.max(0, fl.contentHeight - fl.height)
                            fl.contentY = Math.max(0, Math.min(maxY, fl.contentY - ev.angleDelta.y * 2.4))
                        }
                    }
                }

                TextArea {
                    id: docTextArea
                    width: textScroller.availableWidth
                    leftPadding: Theme.isCompact ? Math.min(DocumentReader.horizontalMargin, Theme.spacingLg) : DocumentReader.horizontalMargin
                    rightPadding: Theme.isCompact ? Math.min(DocumentReader.horizontalMargin, Theme.spacingLg) : DocumentReader.horizontalMargin
                    topPadding: Theme.spacingMd
                    bottomPadding: Theme.spacingLg
                    textFormat: TextEdit.RichText
                    text: root.formattedPageHtml()
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WordWrap
                    font.family: DocumentReader.fontFamily
                    font.pixelSize: DocumentReader.fontSize
                    color: root.resolvedPaperInk
                    selectionColor: Theme.accentSoft
                    selectedTextColor: root.resolvedPaperInk
                    background: null
                }
            }

            // ==================== FLOATING TOP BAR ====================
            WakaruCard {
                visible: !DocumentReader.focusMode
                z: 20
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.isCompact ? Theme.spacingSm : Theme.spacingMd
                implicitHeight: Theme.readerBarHeight

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingSm
                    anchors.rightMargin: Theme.spacingSm
                    spacing: Theme.spacingXs

                    WakaruButton {
                        text: Theme.isCompact ? "" : L10n.t("common.back")
                        iconName: "arrow_left"
                        subtle: true
                        compact: true
                        onClicked: root.closeReader()
                    }

                    WakaruButton {
                        visible: DocumentReader.tocItems.length > 0
                        iconName: "list"
                        subtle: true
                        compact: true
                        onClicked: tocPopover.opened ? tocPopover.close() : tocPopover.open()
                    }

                    Text {
                        text: DocumentReader.title
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeBody + 1
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    // PDF Page / Selectable Text switcher
                    SegmentedControl {
                        visible: DocumentReader.isVisualPdf
                        currentId: DocumentReader.pdfTextMode ? "text" : "page"
                        options: [
                            { id: "page", label: L10n.t("reader.pdf_view_page") },
                            { id: "text", label: L10n.t("reader.pdf_view_text") }
                        ]
                        onSelected: function(m) { DocumentReader.pdfTextMode = (m === "text") }
                    }

                    // One-click Translate Selection button (whenever user selects text!)
                    WakaruButton {
                        visible: docTextArea.selectedText.trim().length > 0
                        text: Theme.isCompact ? "" : L10n.t("reader.translate_selection")
                        iconName: "translate"
                        primary: true
                        compact: true
                        onClicked: TranslationBridge.translateTextForCard(
                                       docTextArea.selectedText.trim(),
                                       DocumentReader.seriesKey,
                                       DocumentReader.itemId)
                    }

                    WakaruButton {
                        iconName: "search"
                        subtle: true
                        compact: true
                        onClicked: searchPopover.opened ? searchPopover.close() : searchPopover.open()
                    }

                    WakaruButton {
                        iconName: "sliders"
                        subtle: true
                        compact: true
                        onClicked: settingsPopover.opened ? settingsPopover.close() : settingsPopover.open()
                    }

                    WakaruButton {
                        iconName: "bookmarks"
                        primary: DocumentReader.isBookmarkedCurrentPage
                        subtle: !DocumentReader.isBookmarkedCurrentPage
                        compact: true
                        onClicked: DocumentReader.toggleBookmark()
                    }

                    WakaruButton {
                        visible: Qt.platform.os !== "android"
                        iconName: root.isFullscreen ? "minimize" : "maximize"
                        subtle: true
                        compact: true
                        onClicked: root.fullscreenToggleRequested(!root.isFullscreen)
                    }
                }
            }

            // ==================== FLOATING BOTTOM NAVIGATION BAR ====================
            WakaruCard {
                visible: !DocumentReader.focusMode
                z: 20
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.isCompact ? Theme.spacingSm : Theme.spacingMd
                implicitHeight: Theme.readerBarHeight

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingSm
                    anchors.rightMargin: Theme.spacingSm
                    spacing: Theme.spacingSm

                    WakaruButton {
                        iconName: "arrow_left"
                        subtle: true
                        compact: true
                        enabled: DocumentReader.currentPage > 0
                        onClicked: DocumentReader.prevPage()
                    }

                    Slider {
                        id: docSlider
                        Layout.fillWidth: true
                        from: 0
                        to: Math.max(0, DocumentReader.pageCount - 1)
                        stepSize: 1
                        value: DocumentReader.currentPage
                        onMoved: DocumentReader.goToPage(Math.round(value))

                        background: Rectangle {
                            x: docSlider.leftPadding
                            y: docSlider.topPadding + docSlider.availableHeight / 2 - height / 2
                            width: docSlider.availableWidth
                            height: Theme.sliderTrackHeight
                            radius: Theme.radiusPill
                            color: Theme.bgSidebar

                            Rectangle {
                                width: docSlider.visualPosition * parent.width
                                height: parent.height
                                radius: Theme.radiusPill
                                color: Theme.accent
                            }
                        }

                        handle: Rectangle {
                            x: docSlider.leftPadding + docSlider.visualPosition * (docSlider.availableWidth - width)
                            y: docSlider.topPadding + docSlider.availableHeight / 2 - height / 2
                            implicitWidth: Theme.sliderHandleSize
                            implicitHeight: Theme.sliderHandleSize
                            radius: Theme.radiusPill
                            color: Theme.bgCard
                            border.width: Theme.borderWidth + 1
                            border.color: Theme.accent
                        }
                    }

                    WakaruButton {
                        iconName: "arrow_right"
                        subtle: true
                        compact: true
                        enabled: DocumentReader.currentPage + 1 < DocumentReader.pageCount
                        onClicked: DocumentReader.nextPage()
                    }

                    Text {
                        text: (DocumentReader.currentPage + 1) + " / " + DocumentReader.pageCount
                        font.family: Theme.monoFontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textSecondary
                    }

                    // Quick PDF Zoom when in visual PDF mode
                    WakaruButton {
                        visible: DocumentReader.isVisualPdf && !DocumentReader.pdfTextMode
                        iconName: "zoom_out"
                        subtle: true
                        compact: true
                        onClicked: root.pdfZoom = Math.max(0.6, root.pdfZoom - 0.15)
                    }
                    WakaruButton {
                        visible: DocumentReader.isVisualPdf && !DocumentReader.pdfTextMode
                        iconName: "zoom_in"
                        subtle: true
                        compact: true
                        onClicked: root.pdfZoom = Math.min(2.5, root.pdfZoom + 0.15)
                    }

                    // Translate Selected Text or Current Page Excerpt -> Side Card!
                    WakaruButton {
                        text: Theme.isCompact
                              ? ""
                              : (docTextArea.selectedText.trim().length > 0
                                 ? L10n.t("reader.translate_selection")
                                 : L10n.t("reader.translate_page"))
                        iconName: "translate"
                        primary: docTextArea.selectedText.trim().length > 0 || TranslationBridge.cardVisible
                        compact: true
                        onClicked: {
                            const txt = docTextArea.selectedText.trim().length > 0
                                        ? docTextArea.selectedText.trim()
                                        : DocumentReader.currentPageText.trim()
                            if (txt.length > 0) {
                                TranslationBridge.translateTextForCard(
                                    txt, DocumentReader.seriesKey, DocumentReader.itemId)
                            }
                        }
                    }
                }
            }
        }

        // ==================== SIDE TRANSLATION CARD (NEVER OVERLAYS BOOK TEXT) ====================
        TranslationSideCard {
            visible: TranslationBridge.cardVisible && !DocumentReader.focusMode
        }
    }
}
