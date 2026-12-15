import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

Item {
    id: root
    signal openAddWizardRequested(string initialMode, string seriesKey)
    signal openSeriesRequested(string seriesKey)
    signal editSeriesRequested(string seriesKey)
    signal navigatePageRequested(string pageId)
    signal openOverlayRequested(string overlayId)

    // Up to 10 recently read items for the first shelf inside Library
    readonly property var recentShelfItems: {
        const src = LibraryBridge.recentItems
        return src.length > 10 ? src.slice(0, 10) : src
    }

    // True Qt Quick Overlay Popup for (+) menu — ALWAYS floats above Recently Read & all cards!
    Popup {
        id: addMenuPopup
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

            Rectangle {
                Layout.fillWidth: true
                height: Theme.controlHeight
                radius: Theme.radiusSm
                color: newSerMouse.containsMouse ? Theme.accentSoft : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingSm
                    anchors.rightMargin: Theme.spacingSm
                    spacing: Theme.spacingSm

                    WakaruIcon {
                        name: "plus"
                        size: Theme.iconSm
                        tint: Theme.accent
                    }

                    Text {
                        text: L10n.t("library.menu_create_series")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }
                }

                MouseArea {
                    id: newSerMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        addMenuPopup.close()
                        root.openAddWizardRequested("new", "")
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: Theme.controlHeight
                radius: Theme.radiusSm
                color: addChMouse.containsMouse ? Theme.accentSoft : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingSm
                    anchors.rightMargin: Theme.spacingSm
                    spacing: Theme.spacingSm

                    WakaruIcon {
                        name: "upload"
                        size: Theme.iconSm
                        tint: Theme.accentAi
                    }

                    Text {
                        text: L10n.t("library.menu_add_chapter")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }
                }

                MouseArea {
                    id: addChMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        addMenuPopup.close()
                        root.openAddWizardRequested("existing", "")
                    }
                }
            }
        }
    }

    ScrollView {
        id: mainScroller
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: mainScroller.availableWidth
            spacing: Theme.spacingLg

            // ==================== LIBRARY HEADER (Desktop single-row / Mobile stacked Android header) ====================
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                // Row 1: Title + (Desktop inline filter/search) + (+) & Refresh
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingSm

                    SectionHeader {
                        title: L10n.t("library.title")
                        Layout.fillWidth: true
                    }

                    SegmentedControl {
                        visible: !Theme.isCompact
                        currentId: LibraryBridge.filterMediaType
                        options: [
                            { id: "all", label: L10n.t("library.filter_all") },
                            { id: "manga", label: L10n.t("library.filter_manga") },
                            { id: "books", label: L10n.t("library.filter_books") },
                            { id: "audiobook", label: L10n.t("library.filter_audio") }
                        ]
                        onSelected: function(id) {
                            LibraryBridge.filterMediaType = id
                        }
                    }

                    // (+) Button
                    Rectangle {
                        id: addBtnAnchor
                        width: Theme.controlHeight
                        height: Theme.controlHeight
                        radius: Theme.radiusPill
                        color: addMouse.containsMouse || addMenuPopup.opened ? Theme.accentHover : Theme.accent

                        Behavior on color { ColorAnimation { duration: 130 } }

                        WakaruIcon {
                            anchors.centerIn: parent
                            name: "plus"
                            size: Theme.iconMd
                            tint: Theme.textOnAccent
                        }

                        MouseArea {
                            id: addMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (addMenuPopup.opened) {
                                    addMenuPopup.close()
                                } else {
                                    const pt = addBtnAnchor.mapToItem(root, 0, addBtnAnchor.height + Theme.spacingXs)
                                    addMenuPopup.x = Math.max(0, pt.x + addBtnAnchor.width - addMenuPopup.width)
                                    addMenuPopup.y = pt.y
                                    addMenuPopup.open()
                                }
                            }
                        }
                    }

                    WakaruTextField {
                        visible: !Theme.isCompact
                        Layout.preferredWidth: Theme.sidebarWidth * 1.05
                        pill: true
                        placeholderText: L10n.t("library.search_placeholder")
                        text: LibraryBridge.searchQuery
                        onTextChanged: LibraryBridge.searchQuery = text
                    }

                    WakaruButton {
                        iconName: "refresh"
                        compact: true
                        pill: true
                        onClicked: LibraryBridge.rescanAll()
                    }
                }

                // Mobile Row 2: Full-width Filter Bar
                SegmentedControl {
                    visible: Theme.isCompact
                    Layout.fillWidth: true
                    currentId: LibraryBridge.filterMediaType
                    options: [
                        { id: "all", label: L10n.t("library.filter_all") },
                        { id: "manga", label: L10n.t("library.filter_manga") },
                        { id: "books", label: L10n.t("library.filter_books") },
                        { id: "audiobook", label: L10n.t("library.filter_audio") }
                    ]
                    onSelected: function(id) {
                        LibraryBridge.filterMediaType = id
                    }
                }

                // Mobile Row 3: Full-width Search Bar
                WakaruTextField {
                    visible: Theme.isCompact
                    Layout.fillWidth: true
                    pill: true
                    placeholderText: L10n.t("library.search_placeholder")
                    text: LibraryBridge.searchQuery
                    onTextChanged: LibraryBridge.searchQuery = text
                }
            }

            // ==================== SHELF 1 (INSIDE LIBRARY): Recently Read (Single Row, max 10) ====================
            WakaruCard {
                Layout.fillWidth: true
                elevated: false
                implicitHeight: shelfCol.implicitHeight + Theme.cardPadding * 2

                ColumnLayout {
                    id: shelfCol
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingSm

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm

                        WakaruIcon {
                            name: "recent"
                            size: Theme.iconSm
                            tint: Theme.accent
                        }

                        Text {
                            text: L10n.t("recent.title")
                            font.family: Theme.displayFontFamily
                            font.pixelSize: Theme.fontSizeSubtitle
                            font.weight: Font.DemiBold
                            color: Theme.textPrimary
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            visible: root.recentShelfItems.length > 0
                            text: root.recentShelfItems.length + " / 10"
                            font.family: Theme.monoFontFamily
                            font.pixelSize: Theme.fontSizeMicro
                            color: Theme.textMuted
                        }
                    }

                    Text {
                        visible: root.recentShelfItems.length === 0
                        text: L10n.t("recent.empty")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                    }

                    ListView {
                        visible: root.recentShelfItems.length > 0
                        Layout.fillWidth: true
                        Layout.preferredHeight: (Theme.isCompact ? Theme.compactCardHeight : Theme.cardHeight) + Theme.spacingXs
                        orientation: ListView.Horizontal
                        spacing: Theme.isCompact ? Theme.spacingSm : Theme.spacingMd
                        clip: true
                        model: root.recentShelfItems

                        delegate: MediaGridCard {
                            required property var modelData
                            width: Theme.isCompact ? Theme.compactCardWidth : Theme.cardWidth
                            height: Theme.isCompact ? Theme.compactCardHeight : Theme.cardHeight
                            title: modelData.title
                            subtitle: "p." + (modelData.pageIndex + 1) + " / " + modelData.totalPages
                            formatTag: modelData.formatExt || modelData.mediaType.toUpperCase()
                            progressPercent: modelData.percent
                            coverUrl: modelData.coverUrl
                            fallbackIcon: modelData.mediaType === "manga" ? "manga" : "books"
                            onActivated: root.openSeriesRequested(modelData.seriesKey)
                            onEditRequested: root.editSeriesRequested(modelData.seriesKey)
                        }
                    }
                }
            }

            Text {
                visible: LibraryBridge.lastStatus.length > 0
                text: LibraryBridge.lastStatus
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.statusNotice
            }

            // ==================== SERIES GRID ====================
            WakaruCard {
                visible: seriesRepeater.count === 0
                Layout.fillWidth: true
                implicitHeight: emptyCol.implicitHeight + Theme.cardPadding * 2

                ColumnLayout {
                    id: emptyCol
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingSm

                    Text {
                        text: L10n.t("library.empty")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        color: Theme.textSecondary
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    WakaruButton {
                        text: L10n.t("library.menu_create_series")
                        iconName: "plus"
                        primary: true
                        onClicked: root.openAddWizardRequested("new", "")
                    }
                }
            }

            Flow {
                visible: seriesRepeater.count > 0
                Layout.fillWidth: true
                Layout.bottomMargin: Theme.isCompact ? Theme.spacingMd : (Theme.fabSize + Theme.spacingLg)
                spacing: Theme.isCompact ? Theme.spacingSm : Theme.spacingMd

                readonly property real mobileCardW: Math.max(Theme.compactCardWidth * 0.85,
                    Math.floor((mainScroller.availableWidth - Theme.spacingSm) / 2))

                Repeater {
                    id: seriesRepeater
                    model: LibraryBridge.filteredSeriesList

                    delegate: MediaGridCard {
                        required property var modelData
                        width: Theme.isCompact ? parent.mobileCardW : Theme.cardWidth
                        height: Theme.isCompact ? Math.round(parent.mobileCardW * 1.56) : Theme.cardHeight

                        title: modelData.title
                        subtitle: modelData.itemCount + " " + L10n.t("edit.items_suffix")
                        formatTag: modelData.formatExt && modelData.formatExt.length > 0
                                   ? modelData.formatExt
                                   : modelData.mediaType.toUpperCase()
                        badgeText: modelData.trackerProvider && modelData.trackerProvider.length > 0
                                   ? modelData.trackerProvider.toUpperCase()
                                   : ""
                        progressPercent: modelData.progressPercent || 0
                        coverUrl: modelData.coverUrl || ""
                        fallbackIcon: modelData.mediaType === "manga" ? "manga" : "books"
                        onActivated: root.openSeriesRequested(modelData.seriesKey)
                        onEditRequested: root.editSeriesRequested(modelData.seriesKey)
                    }
                }
            }
        }
    }

    // Unified 3-Line Circular Floating Menu (Desktop/Tablet only; mobile uses MobileBottomNav!)
    FloatingMenuFab {
        visible: !Theme.isCompact
        primaryNavId: "home"
        primaryNavIcon: "home"
        primaryNavLabelKey: "menu.turn_back_home"
        onNavigatePage: function(pageId) { root.navigatePageRequested(pageId) }
        onOpenOverlay: function(overlayId) { root.openOverlayRequested(overlayId) }
    }
}
