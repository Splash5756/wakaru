import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

FocusScope {
    id: root
    focus: true

    property bool isFullscreen: false
    property bool regionSelectActive: false
    property real dragStartX: 0
    property real dragStartY: 0
    property real dragEndX: 0
    property real dragEndY: 0
    property bool draggingRegion: false
    property bool syncingWebtoonFromScroll: false
    property int pendingWebtoonPage: -1
    property real swipeOffsetX: 0
    property bool swipingHorizontal: false

    signal backRequested()
    signal fullscreenToggleRequested(bool enterFullscreen)

    // Keyboard navigation: Left = Prev, Right = Next (consistent with slider & arrows!)
    Keys.onLeftPressed: MangaReader.prevPage()
    Keys.onRightPressed: MangaReader.nextPage()
    Keys.onSpacePressed: MangaReader.nextPage()
    Keys.onUpPressed: root.scrollActiveViewBy(-260)
    Keys.onDownPressed: root.scrollActiveViewBy(260)
    Keys.onPressed: function(ev) {
        if (ev.key === Qt.Key_PageDown) {
            MangaReader.nextPage()
            ev.accepted = true
        } else if (ev.key === Qt.Key_PageUp) {
            MangaReader.prevPage()
            ev.accepted = true
        } else if (ev.key === Qt.Key_Escape) {
            if (root.regionSelectActive) {
                root.regionSelectActive = false
            } else if (MangaReader.focusMode) {
                MangaReader.setFocusMode(false)
            } else {
                root.closeReader()
            }
            ev.accepted = true
        } else if (ev.key === Qt.Key_F) {
            root.fullscreenToggleRequested(!root.isFullscreen)
            ev.accepted = true
        } else if (ev.key === Qt.Key_Plus || ev.key === Qt.Key_Equal) {
            MangaReader.zoomIn()
            ev.accepted = true
        } else if (ev.key === Qt.Key_Minus) {
            MangaReader.zoomOut()
            ev.accepted = true
        } else if (ev.key === Qt.Key_0) {
            MangaReader.resetZoom()
            ev.accepted = true
        }
    }

    // Debounce Webtoon scroll -> SQLite progress save so rapid touch flicking stays 120fps smooth!
    Timer {
        id: webtoonPageSyncTimer
        interval: 280
        repeat: false
        onTriggered: {
            if (root.pendingWebtoonPage >= 0 && root.pendingWebtoonPage !== MangaReader.currentPage
                    && MangaReader.readingMode === "webtoon") {
                root.syncingWebtoonFromScroll = true
                MangaReader.goToPage(root.pendingWebtoonPage)
                root.syncingWebtoonFromScroll = false
            }
        }
    }

    // Keep Webtoon scroll position synced whenever currentPage changes via arrows, slider, or keyboard!
    Connections {
        target: MangaReader
        function onPageChanged() {
            if (MangaReader.readingMode === "webtoon" && !root.syncingWebtoonFromScroll) {
                webtoonList.positionViewAtIndex(MangaReader.currentPage, ListView.Beginning)
            }
        }
    }

    function scrollActiveViewBy(deltaY) {
        if (MangaReader.readingMode === "webtoon") {
            const maxY = Math.max(0, webtoonList.contentHeight - webtoonList.height)
            webtoonList.contentY = Math.max(0, Math.min(maxY, webtoonList.contentY + deltaY))
        } else {
            const maxY = Math.max(0, pageFlick.contentHeight - pageFlick.height)
            pageFlick.contentY = Math.max(0, Math.min(maxY, pageFlick.contentY + deltaY))
        }
    }

    function closeReader() {
        root.regionSelectActive = false
        translateMenuPopup.close()
        TranslationBridge.cancelChapterTranslation()
        if (root.isFullscreen) {
            root.fullscreenToggleRequested(false)
        }
        TranslationBridge.closeTranslationCard()
        MangaReader.close()
        root.backRequested()
    }

    // Save single translated page (baked image PNG/JPG)
    FileDialog {
        id: savePageDialog
        title: L10n.t("reader.save_page")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: ["PNG Image (*.png)", "JPEG Image (*.jpg *.jpeg)"]
        onAccepted: TranslationBridge.exportTranslatedPageImage(
                        MangaReader.itemId, MangaReader.currentPage, selectedFile)
    }

    // Unified Translate Scope Dialog (Region / Page / Chapter)
    Popup {
        id: translateMenuPopup
        padding: Theme.spacingXs
        width: Theme.sidebarWidth
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: Theme.bgCard
            radius: Theme.radiusMd
            border.width: Theme.borderWidth
            border.color: Theme.borderStrong
        }

        contentItem: ColumnLayout {
            spacing: Theme.spacingXs / 2

            // 1. Region
            Rectangle {
                Layout.fillWidth: true
                height: Theme.controlHeight
                radius: Theme.radiusSm
                color: scopeRegionMa.containsMouse ? Theme.accentSoft : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingSm
                    anchors.rightMargin: Theme.spacingSm
                    spacing: Theme.spacingSm

                    WakaruIcon {
                        name: "crop"
                        size: Theme.iconSm
                        tint: Theme.accent
                    }

                    Text {
                        text: L10n.t("reader.translate_scope_region")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }
                }

                MouseArea {
                    id: scopeRegionMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        translateMenuPopup.close()
                        root.regionSelectActive = true
                    }
                }
            }

            // 2. Page
            Rectangle {
                Layout.fillWidth: true
                height: Theme.controlHeight
                radius: Theme.radiusSm
                color: scopePageMa.containsMouse ? Theme.accentSoft : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingSm
                    anchors.rightMargin: Theme.spacingSm
                    spacing: Theme.spacingSm

                    WakaruIcon {
                        name: "image"
                        size: Theme.iconSm
                        tint: Theme.accentAi
                    }

                    Text {
                        text: L10n.t("reader.translate_scope_page")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }
                }

                MouseArea {
                    id: scopePageMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        translateMenuPopup.close()
                        root.regionSelectActive = false
                        TranslationBridge.translateMangaRegionForCard(
                            MangaReader.itemId, MangaReader.currentPage,
                            0, 0, 0, 0, MangaReader.seriesKey)
                    }
                }
            }

            // 3. Chapter
            Rectangle {
                Layout.fillWidth: true
                height: Theme.controlHeight
                radius: Theme.radiusSm
                color: scopeChapterMa.containsMouse ? Theme.accentSoft : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingSm
                    anchors.rightMargin: Theme.spacingSm
                    spacing: Theme.spacingSm

                    WakaruIcon {
                        name: "manga"
                        size: Theme.iconSm
                        tint: Theme.accentSecondary
                    }

                    Text {
                        text: L10n.t("reader.translate_scope_chapter")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }
                }

                MouseArea {
                    id: scopeChapterMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        translateMenuPopup.close()
                        root.regionSelectActive = false
                        TranslationBridge.translateChapterPages(
                            MangaReader.itemId, MangaReader.seriesKey)
                    }
                }
            }
        }
    }

    function cycleFitMode() {
        if (MangaReader.fitMode === "screen") {
            MangaReader.fitMode = "width"
        } else if (MangaReader.fitMode === "width") {
            MangaReader.fitMode = "height"
        } else {
            MangaReader.fitMode = "screen"
        }
    }

    function computeFitWidth(imgObj, availW, availH) {
        if (!imgObj || imgObj.implicitWidth <= 0 || imgObj.implicitHeight <= 0) {
            return availW * MangaReader.zoomLevel
        }
        const aspect = imgObj.implicitWidth / imgObj.implicitHeight
        let baseW = availW
        if (MangaReader.fitMode === "screen") {
            baseW = Math.min(availW, availH * aspect)
        } else if (MangaReader.fitMode === "height") {
            baseW = availH * aspect
        } else {
            baseW = availW
        }
        return Math.max(Theme.cardWidth, baseW * MangaReader.zoomLevel)
    }

    function computeFitHeight(imgObj, availW, availH) {
        if (!imgObj || imgObj.implicitWidth <= 0 || imgObj.implicitHeight <= 0) {
            return availH * MangaReader.zoomLevel
        }
        const aspect = imgObj.implicitWidth / imgObj.implicitHeight
        return computeFitWidth(imgObj, availW, availH) / aspect
    }

    // Maps a screen-space selection rect (on regionOverlay) onto the exact manga page image!
    function submitRegionSelection(rx, ry, rw, rh) {
        let targetImg = null
        let targetPage = MangaReader.currentPage

        if (MangaReader.readingMode === "webtoon") {
            const centerX = rx + rw * 0.5
            const centerY = ry + rh * 0.5
            const ptInList = webtoonList.mapFromItem(regionOverlay, centerX, centerY)
            const idx = webtoonList.indexAt(webtoonList.width * 0.5, webtoonList.contentY + ptInList.y)
            if (idx >= 0) {
                targetPage = idx
                const delItem = webtoonList.itemAtIndex(idx)
                if (delItem && delItem.pageImageItem) {
                    targetImg = delItem.pageImageItem
                }
            }
        } else if (MangaReader.readingMode === "double") {
            const centerX = rx + rw * 0.5
            const centerY = ry + rh * 0.5
            if (leftSpreadImg.visible && doubleSpreadRow.leftIdx >= 0) {
                const pL = leftSpreadImg.mapFromItem(regionOverlay, centerX, centerY)
                if (pL.x >= 0 && pL.x <= leftSpreadImg.width && pL.y >= 0 && pL.y <= leftSpreadImg.height) {
                    targetImg = leftSpreadImg
                    targetPage = doubleSpreadRow.leftIdx
                }
            }
            if (!targetImg && rightSpreadImg.visible && doubleSpreadRow.rightIdx >= 0) {
                targetImg = rightSpreadImg
                targetPage = doubleSpreadRow.rightIdx
            }
            if (!targetImg && leftSpreadImg.visible && doubleSpreadRow.leftIdx >= 0) {
                targetImg = leftSpreadImg
                targetPage = doubleSpreadRow.leftIdx
            }
        } else {
            targetImg = singlePageImg
            targetPage = MangaReader.currentPage
        }

        if (!targetImg || targetImg.width <= 10 || targetImg.height <= 10) {
            return
        }

        // If user clicked a single point instead of dragging a box, capture a smart bubble box around the click
        let topLeft = targetImg.mapFromItem(regionOverlay, rx, ry)
        let botRight = targetImg.mapFromItem(regionOverlay, rx + rw, ry + rh)

        let x0 = Math.max(0, Math.min(targetImg.width, Math.min(topLeft.x, botRight.x)))
        let y0 = Math.max(0, Math.min(targetImg.height, Math.min(topLeft.y, botRight.y)))
        let x1 = Math.max(0, Math.min(targetImg.width, Math.max(topLeft.x, botRight.x)))
        let y1 = Math.max(0, Math.min(targetImg.height, Math.max(topLeft.y, botRight.y)))

        if ((x1 - x0) < 12 || (y1 - y0) < 12) {
            const cx = (x0 + x1) * 0.5
            const cy = (y0 + y1) * 0.5
            const halfW = targetImg.width * 0.16
            const halfH = targetImg.height * 0.10
            x0 = Math.max(0, cx - halfW)
            y0 = Math.max(0, cy - halfH)
            x1 = Math.min(targetImg.width, cx + halfW)
            y1 = Math.min(targetImg.height, cy + halfH)
        }

        const xNorm = x0 / targetImg.width
        const yNorm = y0 / targetImg.height
        const wNorm = Math.max(0.04, (x1 - x0) / targetImg.width)
        const hNorm = Math.max(0.03, (y1 - y0) / targetImg.height)

        TranslationBridge.translateMangaRegionForCard(
            MangaReader.itemId, targetPage, xNorm, yNorm, wNorm, hNorm, MangaReader.seriesKey)
    }

    // Adaptive split: Side-by-side on Desktop/Tablet, Stacked with Bottom Sheet Translation Card on Portrait Phones!
    GridLayout {
        anchors.fill: parent
        columns: Theme.isCompact ? 1 : 2
        columnSpacing: Theme.spacingMd
        rowSpacing: Theme.spacingSm

        // ==================== MANGA READING CANVAS ====================
        Item {
            id: readerStage
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Rectangle {
                anchors.fill: parent
                color: Theme.bgCanvas
                radius: MangaReader.focusMode ? 0 : Theme.radiusMd
                border.width: MangaReader.focusMode ? 0 : Theme.borderWidth
                border.color: Theme.border
            }

            // -------- MODE 1 & 2: SINGLE PAGE & DOUBLE PAGE (Zoomable + Fast Scroll) --------
            Flickable {
                id: pageFlick
                visible: MangaReader.readingMode !== "webtoon"
                anchors.fill: parent
                anchors.margins: MangaReader.focusMode ? 0 : Theme.borderWidth
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                maximumFlickVelocity: 6000
                flickDeceleration: 2400
                interactive: !root.regionSelectActive && (contentWidth > width + 2 || contentHeight > height + 2)
                contentWidth: Math.max(width, pageContainer.width)
                contentHeight: Math.max(height, pageContainer.height)

                // Fast smooth wheel scroll (+ Ctrl+Wheel zoom)
                WheelHandler {
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function(ev) {
                        if (ev.modifiers & Qt.ControlModifier) {
                            if (ev.angleDelta.y > 0) MangaReader.zoomIn()
                            else if (ev.angleDelta.y < 0) MangaReader.zoomOut()
                        } else {
                            const maxY = Math.max(0, pageFlick.contentHeight - pageFlick.height)
                            if (maxY > 2) {
                                const step = -ev.angleDelta.y * 2.4
                                pageFlick.contentY = Math.max(0, Math.min(maxY, pageFlick.contentY + step))
                            }
                        }
                    }
                }

                // Pinch-to-zoom on Android/touchpads
                PinchHandler {
                    target: null
                    enabled: !root.regionSelectActive
                    property real startZoom: 1.0
                    onActiveChanged: {
                        if (active) {
                            startZoom = MangaReader.zoomLevel
                        }
                    }
                    onActiveScaleChanged: {
                        if (active) {
                            const next = Math.max(0.5, Math.min(3.5, startZoom * activeScale))
                            MangaReader.zoomLevel = Math.round(next * 20) / 20
                        }
                    }
                }

                // Single-tap toggles Focus Mode; horizontal swipe turns pages in Single & Double modes!
                MouseArea {
                    anchors.fill: parent
                    enabled: !root.regionSelectActive
                    property real pressX: 0
                    property real pressY: 0
                    property bool canSwipeTurn: false
                    onPressed: function(mouse) {
                        pressX = mouse.x
                        pressY = mouse.y
                        canSwipeTurn = (pageFlick.contentWidth <= pageFlick.width + 6)
                        root.swipingHorizontal = false
                        mouse.accepted = true
                    }
                    onPositionChanged: function(mouse) {
                        if (!canSwipeTurn) return
                        const dx = mouse.x - pressX
                        const dy = mouse.y - pressY
                        if (Math.abs(dx) > 14 && Math.abs(dx) > Math.abs(dy) * 1.15) {
                            root.swipingHorizontal = true
                            root.swipeOffsetX = Math.max(-pageFlick.width * 0.35,
                                                         Math.min(pageFlick.width * 0.35, dx * 0.45))
                        }
                    }
                    onReleased: function(mouse) {
                        const dx = mouse.x - pressX
                        const dy = mouse.y - pressY
                        const dist = Math.hypot(dx, dy)
                        const wasSwiping = root.swipingHorizontal
                        root.swipingHorizontal = false
                        root.swipeOffsetX = 0

                        if (dist < 10) {
                            MangaReader.toggleFocusMode()
                        } else if (canSwipeTurn && (wasSwiping || (Math.abs(dx) > 48 && Math.abs(dx) > Math.abs(dy) * 1.2))) {
                            if (dx < -44) {
                                MangaReader.nextPage()
                            } else if (dx > 44) {
                                MangaReader.prevPage()
                            }
                        }
                    }
                    onCanceled: {
                        root.swipingHorizontal = false
                        root.swipeOffsetX = 0
                    }
                }

                Item {
                    id: pageContainer
                    width: MangaReader.readingMode === "double"
                           ? (leftSpreadImg.width + (rightSpreadImg.visible ? rightSpreadImg.width + Theme.spacingXs : 0))
                           : singlePageImg.width
                    height: MangaReader.readingMode === "double"
                            ? Math.max(leftSpreadImg.height, rightSpreadImg.height)
                            : singlePageImg.height
                    x: Math.max(0, (pageFlick.width - width) / 2) + root.swipeOffsetX
                    y: Math.max(0, (pageFlick.height - height) / 2)

                    Behavior on x {
                        enabled: !root.swipingHorizontal
                        NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                    }

                    // Single page image + coordinate-mapped AI bubble overlay
                    Image {
                        id: singlePageImg
                        visible: MangaReader.readingMode === "single"
                        source: MangaReader.isOpen ? MangaReader.pageImageUrl(MangaReader.currentPage) : ""
                        asynchronous: true
                        cache: false
                        smooth: true
                        mipmap: true
                        fillMode: Image.PreserveAspectFit
                        width: root.computeFitWidth(singlePageImg, pageFlick.width, pageFlick.height)
                        height: root.computeFitHeight(singlePageImg, pageFlick.width, pageFlick.height)

                        MangaBubbleOverlay {
                            itemId: MangaReader.itemId
                            pageIndex: MangaReader.currentPage
                        }
                    }

                    // Double-page spread (honors RTL/LTR visual spread ordering + AI bubble overlays!)
                    Row {
                        id: doubleSpreadRow
                        visible: MangaReader.readingMode === "double"
                        spacing: Theme.spacingXs

                        readonly property int firstPageIdx: MangaReader.currentPage
                        readonly property int secondPageIdx: MangaReader.currentPage + 1
                        readonly property bool hasSecond: secondPageIdx < MangaReader.pageCount
                        readonly property int leftIdx: MangaReader.readingDirection === "rtl"
                                                       ? (hasSecond ? secondPageIdx : -1)
                                                       : firstPageIdx
                        readonly property int rightIdx: MangaReader.readingDirection === "rtl"
                                                        ? firstPageIdx
                                                        : (hasSecond ? secondPageIdx : -1)

                        Image {
                            id: leftSpreadImg
                            visible: doubleSpreadRow.leftIdx >= 0
                            source: visible && MangaReader.isOpen
                                    ? MangaReader.pageImageUrl(doubleSpreadRow.leftIdx)
                                    : ""
                            asynchronous: true
                            cache: false
                            smooth: true
                            mipmap: true
                            fillMode: Image.PreserveAspectFit
                            width: visible ? root.computeFitWidth(leftSpreadImg, pageFlick.width * 0.49, pageFlick.height) : 0
                            height: visible ? root.computeFitHeight(leftSpreadImg, pageFlick.width * 0.49, pageFlick.height) : 0

                            MangaBubbleOverlay {
                                itemId: MangaReader.itemId
                                pageIndex: doubleSpreadRow.leftIdx
                            }
                        }

                        Image {
                            id: rightSpreadImg
                            visible: doubleSpreadRow.rightIdx >= 0
                            source: visible && MangaReader.isOpen
                                    ? MangaReader.pageImageUrl(doubleSpreadRow.rightIdx)
                                    : ""
                            asynchronous: true
                            cache: false
                            smooth: true
                            mipmap: true
                            fillMode: Image.PreserveAspectFit
                            width: visible ? root.computeFitWidth(rightSpreadImg, pageFlick.width * 0.49, pageFlick.height) : 0
                            height: visible ? root.computeFitHeight(rightSpreadImg, pageFlick.width * 0.49, pageFlick.height) : 0

                            MangaBubbleOverlay {
                                itemId: MangaReader.itemId
                                pageIndex: doubleSpreadRow.rightIdx
                            }
                        }
                    }
                }
            }

            // -------- MODE 3: VERTICAL CONTINUOUS (WEBTOON) WITH BUTTERY-SMOOTH TOUCH MOMENTUM --------
            ListView {
                id: webtoonList
                visible: MangaReader.readingMode === "webtoon"
                anchors.fill: parent
                anchors.margins: MangaReader.focusMode ? 0 : Theme.borderWidth
                clip: true
                spacing: 0
                cacheBuffer: 3600
                pixelAligned: true
                boundsBehavior: Flickable.DragAndOvershootBounds
                maximumFlickVelocity: 9500
                flickDeceleration: 900
                interactive: !root.regionSelectActive
                model: MangaReader.isOpen ? MangaReader.pageCount : 0

                // Fast smooth wheel scroll (+ Ctrl+Wheel zoom) for Desktop Webtoon!
                WheelHandler {
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function(ev) {
                        if (ev.modifiers & Qt.ControlModifier) {
                            if (ev.angleDelta.y > 0) MangaReader.zoomIn()
                            else if (ev.angleDelta.y < 0) MangaReader.zoomOut()
                        } else {
                            const maxY = Math.max(0, webtoonList.contentHeight - webtoonList.height)
                            const step = -ev.angleDelta.y * 2.5
                            webtoonList.contentY = Math.max(0, Math.min(maxY, webtoonList.contentY + step))
                        }
                    }
                }

                // Non-stealing tap handler so rapid touch flicking is never delayed!
                TapHandler {
                    enabled: !root.regionSelectActive
                    onTapped: MangaReader.toggleFocusMode()
                }

                onContentYChanged: {
                    if (!visible || count <= 0) return
                    const idx = indexAt(width * 0.5, contentY + height * 0.35)
                    if (idx >= 0 && idx !== MangaReader.currentPage) {
                        root.pendingWebtoonPage = idx
                        webtoonPageSyncTimer.restart()
                    }
                }

                delegate: Item {
                    required property int index
                    readonly property Item pageImageItem: wtImg
                    width: webtoonList.width
                    height: wtImg.height

                    Image {
                        id: wtImg
                        anchors.horizontalCenter: parent.horizontalCenter
                        source: MangaReader.isOpen ? MangaReader.pageImageUrl(index) : ""
                        asynchronous: true
                        cache: true
                        smooth: true
                        fillMode: Image.PreserveAspectFit
                        width: Theme.isCompact
                               ? webtoonList.width * MangaReader.zoomLevel
                               : Math.min(webtoonList.width, Math.max(Theme.cardWidth * 2, webtoonList.width * 0.72 * MangaReader.zoomLevel))
                        height: implicitWidth > 0 ? width * (implicitHeight / implicitWidth) : webtoonList.height * 0.85

                        // Coordinate-mapped AI bubbles rendered right on top of each webtoon page!
                        MangaBubbleOverlay {
                            itemId: MangaReader.itemId
                            pageIndex: index
                        }
                    }
                }
            }

            // -------- TOP-LEVEL INTERACTIVE REGION SELECTOR (Works in Single, Double & Webtoon!) --------
            MouseArea {
                id: regionOverlay
                visible: root.regionSelectActive
                anchors.fill: parent
                z: 25
                cursorShape: Qt.CrossCursor
                preventStealing: true

                onPressed: function(mouse) {
                    root.dragStartX = mouse.x
                    root.dragStartY = mouse.y
                    root.dragEndX = mouse.x
                    root.dragEndY = mouse.y
                    root.draggingRegion = true
                }
                onPositionChanged: function(mouse) {
                    if (root.draggingRegion) {
                        root.dragEndX = Math.max(0, Math.min(width, mouse.x))
                        root.dragEndY = Math.max(0, Math.min(height, mouse.y))
                    }
                }
                onReleased: {
                    root.draggingRegion = false
                    const rx = Math.min(root.dragStartX, root.dragEndX)
                    const ry = Math.min(root.dragStartY, root.dragEndY)
                    const rw = Math.abs(root.dragEndX - root.dragStartX)
                    const rh = Math.abs(root.dragEndY - root.dragStartY)
                    root.regionSelectActive = false
                    root.submitRegionSelection(rx, ry, rw, rh)
                }

                Rectangle {
                    visible: root.draggingRegion
                    x: Math.min(root.dragStartX, root.dragEndX)
                    y: Math.min(root.dragStartY, root.dragEndY)
                    width: Math.abs(root.dragEndX - root.dragStartX)
                    height: Math.abs(root.dragEndY - root.dragStartY)
                    color: Theme.readerSelectionFill
                    border.width: Theme.borderWidth + 1
                    border.color: Theme.accent
                    radius: Theme.radiusXs
                }
            }

            // Region Select Hint Pill (shown only while selecting a region)
            Rectangle {
                visible: root.regionSelectActive
                anchors.top: topFloatingBar.bottom
                anchors.topMargin: Theme.spacingSm
                anchors.horizontalCenter: parent.horizontalCenter
                z: 28
                radius: Theme.radiusPill
                color: Theme.accent
                implicitWidth: hintRow.implicitWidth + Theme.spacingMd * 2
                implicitHeight: hintRow.implicitHeight + Theme.spacingSm

                RowLayout {
                    id: hintRow
                    anchors.centerIn: parent
                    spacing: Theme.spacingXs

                    WakaruIcon {
                        name: "crop"
                        size: Theme.iconSm
                        tint: Theme.textOnAccent
                    }

                    Text {
                        text: L10n.t("reader.select_region_hint")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        font.weight: Font.Medium
                        color: Theme.textOnAccent
                    }
                }
            }

            // Live Full-Chapter Translation Progress Pill (shown while translating all chapter pages)
            WakaruCard {
                visible: TranslationBridge.chapterTranslateActive
                anchors.top: topFloatingBar.bottom
                anchors.topMargin: Theme.spacingSm
                anchors.horizontalCenter: parent.horizontalCenter
                z: 28
                implicitWidth: chProgRow.implicitWidth + Theme.spacingMd * 2
                implicitHeight: chProgRow.implicitHeight + Theme.spacingSm * 2

                RowLayout {
                    id: chProgRow
                    anchors.centerIn: parent
                    spacing: Theme.spacingSm

                    WakaruSpinner {
                        running: TranslationBridge.chapterTranslateActive
                        size: Theme.iconSm
                    }

                    Text {
                        text: L10n.t("reader.translating_chapter") + " "
                              + TranslationBridge.chapterTranslateDone + " / "
                              + TranslationBridge.chapterTranslateTotal
                        font.family: Theme.monoFontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textPrimary
                    }

                    WakaruButton {
                        iconName: "close"
                        subtle: true
                        compact: true
                        onClicked: TranslationBridge.cancelChapterTranslation()
                    }
                }
            }

            // ==================== FLOATING TOP BAR (Hidden in Focus Mode) ====================
            WakaruCard {
                id: topFloatingBar
                visible: !MangaReader.focusMode
                z: 30
                anchors.top: parent.top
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
                        text: Theme.isCompact ? "" : L10n.t("common.back")
                        iconName: "arrow_left"
                        subtle: true
                        compact: true
                        onClicked: root.closeReader()
                    }

                    Text {
                        text: MangaReader.title
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.isCompact ? Theme.fontSizeBody : (Theme.fontSizeBody + 1)
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    // Page Counter Pill
                    Rectangle {
                        radius: Theme.radiusPill
                        color: Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: Theme.border
                        implicitWidth: pgCntLbl.implicitWidth + (Theme.isCompact ? Theme.spacingSm : Theme.spacingMd)
                        implicitHeight: pgCntLbl.implicitHeight + Theme.spacingXs

                        Text {
                            id: pgCntLbl
                            anchors.centerIn: parent
                            text: (Theme.isCompact ? "" : (L10n.t("reader.page") + " "))
                                  + (MangaReader.currentPage + 1) + " / " + MangaReader.pageCount
                            font.family: Theme.monoFontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.textSecondary
                        }
                    }

                    WakaruButton {
                        iconName: "bookmarks"
                        text: Theme.isCompact
                              ? ""
                              : (MangaReader.isBookmarkedCurrentPage
                                 ? L10n.t("reader.bookmark_added")
                                 : L10n.t("reader.bookmark_add"))
                        primary: MangaReader.isBookmarkedCurrentPage
                        compact: true
                        onClicked: MangaReader.toggleBookmark()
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

            // ==================== FLOATING BOTTOM CONTROL BAR (Hidden in Focus Mode) ====================
            WakaruCard {
                id: bottomFloatingBar
                visible: !MangaReader.focusMode
                z: 30
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.isCompact ? Theme.spacingSm : Theme.spacingMd
                implicitHeight: bottomBarCol.implicitHeight + Theme.spacingSm * 2

                ColumnLayout {
                    id: bottomBarCol
                    anchors.fill: parent
                    anchors.margins: Theme.spacingSm
                    spacing: Theme.spacingXs

                    // Row 1: Page Navigation (← Prev | Slider | Next →)
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm

                        WakaruButton {
                            iconName: "arrow_left"
                            subtle: true
                            compact: true
                            enabled: MangaReader.currentPage > 0
                            onClicked: MangaReader.prevPage()
                        }

                        Slider {
                            id: pageSlider
                            Layout.fillWidth: true
                            from: 0
                            to: Math.max(0, MangaReader.pageCount - 1)
                            stepSize: 1
                            value: MangaReader.currentPage
                            onMoved: MangaReader.goToPage(Math.round(value))

                            background: Rectangle {
                                x: pageSlider.leftPadding
                                y: pageSlider.topPadding + pageSlider.availableHeight / 2 - height / 2
                                width: pageSlider.availableWidth
                                height: Theme.sliderTrackHeight
                                radius: Theme.radiusPill
                                color: Theme.bgSidebar

                                Rectangle {
                                    width: pageSlider.visualPosition * parent.width
                                    height: parent.height
                                    radius: Theme.radiusPill
                                    color: Theme.accent
                                }
                            }

                            handle: Rectangle {
                                x: pageSlider.leftPadding + pageSlider.visualPosition * (pageSlider.availableWidth - width)
                                y: pageSlider.topPadding + pageSlider.availableHeight / 2 - height / 2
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
                            enabled: MangaReader.currentPage + 1 < MangaReader.pageCount
                            onClicked: MangaReader.nextPage()
                        }
                    }

                    // Row 2: Reading Mode, Fit, Zoom, Overlay Eye, Save Page, Unified Translate
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingXs

                        SegmentedControl {
                            visible: !Theme.isCompact
                            currentId: MangaReader.readingMode
                            options: [
                                { id: "single", label: L10n.t("reader.mode_single") },
                                { id: "double", label: L10n.t("reader.mode_double") },
                                { id: "webtoon", label: L10n.t("reader.mode_webtoon") }
                            ]
                            onSelected: function(m) {
                                MangaReader.readingMode = m
                                if (m === "webtoon") {
                                    webtoonList.positionViewAtIndex(MangaReader.currentPage, ListView.Beginning)
                                }
                            }
                        }

                        // Compact Mobile Mode Cycle Pill (Single -> Webtoon -> Double)
                        WakaruButton {
                            visible: Theme.isCompact
                            text: MangaReader.readingMode === "webtoon"
                                  ? L10n.t("reader.mode_webtoon")
                                  : (MangaReader.readingMode === "double"
                                     ? L10n.t("reader.mode_double")
                                     : L10n.t("reader.mode_single"))
                            compact: true
                            pill: true
                            onClicked: {
                                const next = MangaReader.readingMode === "single"
                                             ? "webtoon"
                                             : (MangaReader.readingMode === "webtoon" ? "double" : "single")
                                MangaReader.readingMode = next
                                if (next === "webtoon") {
                                    webtoonList.positionViewAtIndex(MangaReader.currentPage, ListView.Beginning)
                                }
                            }
                        }

                        WakaruButton {
                            visible: !Theme.isCompact && MangaReader.readingMode === "double"
                            text: MangaReader.readingDirection === "rtl"
                                  ? L10n.t("reader.dir_rtl")
                                  : L10n.t("reader.dir_ltr")
                            compact: true
                            onClicked: MangaReader.readingDirection =
                                       (MangaReader.readingDirection === "rtl" ? "ltr" : "rtl")
                        }

                        WakaruButton {
                            visible: MangaReader.readingMode !== "webtoon"
                            text: MangaReader.fitMode === "screen"
                                  ? L10n.t("reader.fit_screen")
                                  : (MangaReader.fitMode === "width"
                                     ? L10n.t("reader.fit_width")
                                     : L10n.t("reader.fit_height"))
                            compact: true
                            onClicked: root.cycleFitMode()
                        }

                        WakaruButton {
                            visible: !Theme.isCompact
                            iconName: "zoom_out"
                            subtle: true
                            compact: true
                            onClicked: MangaReader.zoomOut()
                        }

                        Text {
                            visible: !Theme.isCompact
                            text: Math.round(MangaReader.zoomLevel * 100) + "%"
                            font.family: Theme.monoFontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.textSecondary
                        }

                        WakaruButton {
                            visible: !Theme.isCompact
                            iconName: "zoom_in"
                            subtle: true
                            compact: true
                            onClicked: MangaReader.zoomIn()
                        }

                        Item { Layout.fillWidth: true }

                        // Toggle visibility of translated bubbles rendered on the manga image
                        WakaruButton {
                            iconName: TranslationBridge.showOverlaysOnImage ? "eye" : "eye_off"
                            subtle: true
                            compact: true
                            onClicked: TranslationBridge.showOverlaysOnImage = !TranslationBridge.showOverlaysOnImage
                        }

                        // Save SINGLE page with translated bubbles baked into PNG/JPG
                        WakaruButton {
                            text: Theme.isCompact ? "" : L10n.t("reader.save_page")
                            iconName: "download"
                            compact: true
                            onClicked: savePageDialog.open()
                        }

                        // Unified Translate button opening Region / Page / Chapter scope dialog
                        WakaruButton {
                            id: translateBtnAnchor
                            text: Theme.isCompact ? "" : L10n.t("reader.translate_btn")
                            iconName: "translate"
                            primary: true
                            compact: true
                            onClicked: {
                                if (translateMenuPopup.opened) {
                                    translateMenuPopup.close()
                                } else {
                                    const pt = translateBtnAnchor.mapToItem(root, 0, 0)
                                    translateMenuPopup.x = Math.max(Theme.spacingSm,
                                        pt.x + translateBtnAnchor.width - translateMenuPopup.width)
                                    translateMenuPopup.y = Math.max(Theme.spacingSm,
                                        pt.y - translateMenuPopup.height - Theme.spacingXs)
                                    translateMenuPopup.open()
                                }
                            }
                        }
                    }
                }
            }
        }

        // ==================== SIDE TRANSLATION CARD (Details, Original, Explanation & Copy) ====================
        TranslationSideCard {
            visible: TranslationBridge.cardVisible && !MangaReader.focusMode
        }
    }
}
