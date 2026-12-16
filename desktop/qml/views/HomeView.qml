import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

Item {
    id: root
    signal navigatePageRequested(string pageId)
    signal openOverlayRequested(string overlayId)
    signal openSeriesRequested(string seriesKey)

    // Up to 6 recently read items for quick resume on Home
    readonly property var recentItems: {
        const src = LibraryBridge.recentItems
        return src.length > 6 ? src.slice(0, 6) : src
    }

    // Series linked to MAL or AniList
    readonly property var trackedSeries: {
        const out = []
        const all = LibraryBridge.seriesList
        for (let i = 0; i < all.length; ++i) {
            if (all[i].trackerProvider && all[i].trackerProvider.length > 0) {
                out.push(all[i])
            }
        }
        return out
    }

    ScrollView {
        id: scroller
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: scroller.availableWidth
            spacing: Theme.spacingLg

            // Clean Minimalist Hero Header: New Logo + Wakaru (no clutter subtitle!)
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                WakaruIcon {
                    name: "wakaru_logo"
                    size: Theme.isCompact ? Theme.controlHeight : (Theme.logoHeroSize + Theme.spacingXs)
                    preserveColors: true
                }

                Text {
                    text: L10n.t("app.name")
                    font.family: Theme.displayFontFamily
                    font.pixelSize: Theme.isCompact ? Theme.fontSizeTitle : (Theme.fontSizeHeading + 4)
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                WakaruSpinner {
                    running: WebSourceBridge.busy
                    size: Theme.iconMd
                }

                WakaruButton {
                    text: Theme.isCompact ? "" : L10n.t("home.refresh_feed")
                    iconName: "refresh"
                    compact: Theme.isCompact
                    pill: Theme.isCompact
                    enabled: !WebSourceBridge.busy
                    onClicked: {
                        WebSourceBridge.refreshHomeFeed()
                        if (root.trackedSeries.length > 0) {
                            WebSourceBridge.checkTrackedSeriesList(root.trackedSeries)
                        }
                    }
                }
            }

            // 1. Recently Read (Continue Reading)
            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                Text {
                    text: L10n.t("home.continue_reading")
                    font.family: Theme.displayFontFamily
                    font.pixelSize: Theme.fontSizeTitle
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                }

                WakaruCard {
                    visible: root.recentItems.length === 0
                    Layout.fillWidth: true
                    elevated: false
                    implicitHeight: emptyRecLbl.implicitHeight + Theme.spacingMd * 2

                    Text {
                        id: emptyRecLbl
                        anchors.fill: parent
                        anchors.margins: Theme.spacingMd
                        text: L10n.t("home.empty_recent")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                    }
                }

                ListView {
                    visible: root.recentItems.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: (Theme.isCompact ? Theme.compactCardHeight : Theme.cardHeight) + Theme.spacingXs
                    orientation: ListView.Horizontal
                    spacing: Theme.isCompact ? Theme.spacingSm : Theme.spacingMd
                    clip: true
                    model: root.recentItems

                    delegate: MediaGridCard {
                        required property var modelData
                        width: Theme.isCompact ? Theme.compactCardWidth : Theme.cardWidth
                        height: Theme.isCompact ? Theme.compactCardHeight : Theme.cardHeight
                        title: modelData.title
                        subtitle: "p." + (modelData.pageIndex + 1) + " / " + modelData.totalPages
                        formatTag: modelData.formatExt || modelData.mediaType.toUpperCase()
                        progressPercent: modelData.percent
                        coverUrl: modelData.coverUrl
                        showEditButton: false
                        fallbackIcon: modelData.mediaType === "manga" ? "manga" : "books"
                        onActivated: root.openSeriesRequested(modelData.seriesKey)
                    }
                }
            }

            // 2. Tracked Series & New Chapters (MAL / AniList)
            WakaruCard {
                Layout.fillWidth: true
                implicitHeight: trackedCol.implicitHeight + Theme.cardPadding * 2

                ColumnLayout {
                    id: trackedCol
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingSm

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm

                        Text {
                            text: L10n.t("home.tracked_updates")
                            font.family: Theme.displayFontFamily
                            font.pixelSize: Theme.fontSizeSubtitle
                            font.weight: Font.DemiBold
                            color: Theme.textPrimary
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        WakaruButton {
                            visible: root.trackedSeries.length > 0
                            text: Theme.isCompact ? "" : L10n.t("web.check_updates")
                            iconName: "refresh"
                            compact: true
                            enabled: !WebSourceBridge.busy
                            onClicked: WebSourceBridge.checkTrackedSeriesList(root.trackedSeries)
                        }
                    }

                    Text {
                        visible: root.trackedSeries.length === 0
                        text: L10n.t("home.no_tracked_series")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    // Show checked update results when available, otherwise list tracked series
                    Repeater {
                        model: WebSourceBridge.trackedUpdates.length > 0
                               ? WebSourceBridge.trackedUpdates
                               : root.trackedSeries

                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: trRow.implicitHeight + Theme.spacingSm * 2
                            radius: Theme.radiusSm
                            color: Theme.bgCanvas
                            border.width: Theme.borderWidth
                            border.color: Theme.border

                            RowLayout {
                                id: trRow
                                anchors.fill: parent
                                anchors.margins: Theme.spacingSm
                                spacing: Theme.spacingSm

                                WakaruIcon {
                                    name: "link"
                                    size: Theme.iconSm
                                    tint: Theme.accentAi
                                }

                                Text {
                                    text: modelData.title
                                    font.family: Theme.displayFontFamily
                                    font.pixelSize: Theme.fontSizeBody
                                    font.weight: Font.DemiBold
                                    color: Theme.textPrimary
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Rectangle {
                                    visible: Boolean(modelData.hasNew)
                                    radius: Theme.radiusPill
                                    color: Theme.accentSecondarySoft
                                    implicitWidth: newLbl.implicitWidth + Theme.spacingMd
                                    implicitHeight: newLbl.implicitHeight + Theme.spacingXs / 2

                                    Text {
                                        id: newLbl
                                        anchors.centerIn: parent
                                        text: "+" + modelData.newCount + " " + L10n.t("home.new_badge")
                                        font.family: Theme.monoFontFamily
                                        font.pixelSize: Theme.fontSizeMicro
                                        font.weight: Font.Bold
                                        color: Theme.accentSecondary
                                    }
                                }

                                Text {
                                    text: (modelData.provider || (modelData.trackerProvider || "").toUpperCase())
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeMicro
                                    color: Theme.textMuted
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.openSeriesRequested(modelData.seriesKey)
                            }
                        }
                    }
                }
            }

            // 3. AniList / MAL Trending & News Feed
            WakaruCard {
                Layout.fillWidth: true
                Layout.bottomMargin: Theme.isCompact ? Theme.spacingMd : (Theme.fabSize + Theme.spacingLg)
                implicitHeight: feedCol.implicitHeight + Theme.cardPadding * 2

                ColumnLayout {
                    id: feedCol
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingMd

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm

                        Text {
                            text: L10n.t("home.news_feed")
                            font.family: Theme.displayFontFamily
                            font.pixelSize: Theme.fontSizeSubtitle
                            font.weight: Font.DemiBold
                            color: Theme.textPrimary
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        WakaruButton {
                            text: Theme.isCompact ? "" : L10n.t("home.load_feed")
                            iconName: "web"
                            compact: true
                            enabled: !WebSourceBridge.busy
                            onClicked: WebSourceBridge.refreshHomeFeed()
                        }
                    }

                    Text {
                        visible: WebSourceBridge.homeNews.length === 0
                        text: WebSourceBridge.lastStatus.length > 0
                              ? WebSourceBridge.lastStatus
                              : L10n.t("home.feed_empty")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: WebSourceBridge.lastStatus.length > 0 ? Theme.statusNotice : Theme.textMuted
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    GridLayout {
                        visible: WebSourceBridge.homeNews.length > 0
                        Layout.fillWidth: true
                        columns: Theme.isCompact ? 1 : 2
                        columnSpacing: Theme.spacingSm
                        rowSpacing: Theme.spacingSm

                        Repeater {
                            model: WebSourceBridge.homeNews
                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: newsRow.implicitHeight + Theme.spacingSm * 2
                                radius: Theme.radiusSm
                                color: Theme.bgCanvas
                                border.width: Theme.borderWidth
                                border.color: Theme.border

                                RowLayout {
                                    id: newsRow
                                    anchors.fill: parent
                                    anchors.margins: Theme.spacingSm
                                    spacing: Theme.spacingSm

                                    Rectangle {
                                        width: Theme.controlHeight + Theme.spacingXs
                                        height: Theme.controlHeight + Theme.spacingMd
                                        radius: Theme.radiusXs
                                        color: Theme.bgSidebar
                                        clip: true

                                        Image {
                                            anchors.fill: parent
                                            visible: modelData.coverUrl.length > 0
                                            source: modelData.coverUrl.length > 0
                                                    ? WebSourceBridge.previewImageUrl(modelData.coverUrl)
                                                    : ""
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.spacingXs / 2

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
                                            text: modelData.source + " · " + modelData.status
                                                  + (modelData.score > 0 ? (" · ★ " + modelData.score.toFixed(1)) : "")
                                            font.family: Theme.monoFontFamily
                                            font.pixelSize: Theme.fontSizeMicro
                                            color: Theme.textMuted
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Unified 3-Line Circular Floating Menu (Desktop/Tablet only; mobile uses MobileBottomNav!)
    FloatingMenuFab {
        visible: !Theme.isCompact
        primaryNavId: "library"
        primaryNavIcon: "library"
        primaryNavLabelKey: "nav.library"
        onNavigatePage: function(pageId) { root.navigatePageRequested(pageId) }
        onOpenOverlay: function(overlayId) { root.openOverlayRequested(overlayId) }
    }
}
