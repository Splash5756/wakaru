import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ScrollView {
    id: root
    clip: true
    contentWidth: availableWidth

    property string subTab: "fetcher"
    property string trackerProvider: "anilist"

    ColumnLayout {
        width: root.availableWidth
        spacing: Theme.spacingMd

        // Calm header row: Serif title on left + Segmented source switcher + live spinner on right
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingMd

            SectionHeader {
                title: L10n.t("web.title")
                subtitle: L10n.t("web.subtitle")
                Layout.fillWidth: true
            }

            RowLayout {
                visible: WebSourceBridge.busy
                spacing: Theme.spacingXs
                WakaruSpinner {
                    running: WebSourceBridge.busy
                    size: Theme.iconMd
                }
                Text {
                    text: WebSourceBridge.busyMessage.length > 0 ? WebSourceBridge.busyMessage : L10n.t("common.loading")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.accent
                }
            }

            SegmentedControl {
                currentId: root.subTab
                options: [
                    { id: "fetcher", label: L10n.t("web.tab_fetcher") },
                    { id: "mangadex", label: L10n.t("web.tab_mangadex") },
                    { id: "tracker", label: L10n.t("web.tab_tracker") }
                ]
                onSelected: function(id) {
                    root.subTab = id
                }
            }
        }

        Text {
            visible: WebSourceBridge.lastStatus.length > 0 && !WebSourceBridge.busy
            text: WebSourceBridge.lastStatus
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeCaption
            color: Theme.statusNotice
        }

        // 0: CORS-free Web Image Fetcher with Preview Grid + Download to Library
        ColumnLayout {
            visible: root.subTab === "fetcher"
            Layout.fillWidth: true
            spacing: Theme.spacingMd

            WakaruCard {
                Layout.fillWidth: true
                implicitHeight: fetchRow.implicitHeight + Theme.cardPadding * 2

                RowLayout {
                    id: fetchRow
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingSm

                    WakaruTextField {
                        id: urlInput
                        Layout.fillWidth: true
                        canvasFill: true
                        placeholderText: L10n.t("web.url_placeholder")
                        onAccepted: WebSourceBridge.fetchWebImages(urlInput.text)
                    }
                    WakaruButton {
                        text: L10n.t("web.fetch_images")
                        iconName: "web"
                        primary: true
                        enabled: !WebSourceBridge.busy
                        onClicked: WebSourceBridge.fetchWebImages(urlInput.text)
                    }
                    WakaruButton {
                        text: L10n.t("web.download_to_library")
                        iconName: "download"
                        enabled: !WebSourceBridge.busy && WebSourceBridge.webImages.length > 0
                        onClicked: WebSourceBridge.downloadWebImagesToLibrary(WebSourceBridge.webPageTitle)
                    }
                }
            }

            WakaruCard {
                visible: WebSourceBridge.webImages.length === 0
                Layout.fillWidth: true
                implicitHeight: emptyWebCol.implicitHeight + Theme.cardPadding * 2

                ColumnLayout {
                    id: emptyWebCol
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingXs

                    WakaruIcon {
                        name: "image"
                        size: Theme.iconLg
                        tint: Theme.accent
                        Layout.alignment: Qt.AlignHCenter
                    }
                    Text {
                        text: L10n.t("web.empty_images")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        color: Theme.textSecondary
                        horizontalAlignment: Text.AlignHCenter
                        Layout.fillWidth: true
                    }
                }
            }

            Text {
                visible: WebSourceBridge.webImages.length > 0
                text: (WebSourceBridge.webPageTitle.length > 0 ? WebSourceBridge.webPageTitle : WebSourceBridge.webPageUrl)
                      + " — " + WebSourceBridge.webImages.length + " " + L10n.t("web.images_found")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeSubtitle
                font.weight: Font.Medium
                color: Theme.textPrimary
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            // Image Preview Grid
            Flow {
                visible: WebSourceBridge.webImages.length > 0
                Layout.fillWidth: true
                spacing: Theme.spacingMd

                Repeater {
                    model: WebSourceBridge.webImages
                    delegate: MediaGridCard {
                        required property var modelData
                        required property int index
                        title: modelData.alt.length > 0 ? modelData.alt : ("#" + (index + 1))
                        subtitle: modelData.url
                        badgeText: "#" + (index + 1)
                        showProgress: false
                        coverUrl: WebSourceBridge.previewImageUrl(modelData.url)
                        fallbackIcon: "image"
                    }
                }
            }
        }

        // 1: MangaDex API v5 Search, Chapters & Direct CBZ Download to Library
        ColumnLayout {
            visible: root.subTab === "mangadex"
            Layout.fillWidth: true
            spacing: Theme.spacingMd

            WakaruCard {
                Layout.fillWidth: true
                implicitHeight: mdRow.implicitHeight + Theme.cardPadding * 2

                RowLayout {
                    id: mdRow
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingSm

                    WakaruTextField {
                        id: mdSearchInput
                        Layout.fillWidth: true
                        canvasFill: true
                        placeholderText: L10n.t("web.mangadex_placeholder")
                        onAccepted: WebSourceBridge.searchMangaDex(mdSearchInput.text)
                    }
                    WakaruButton {
                        text: L10n.t("web.search")
                        iconName: "search"
                        primary: true
                        enabled: !WebSourceBridge.busy
                        onClicked: WebSourceBridge.searchMangaDex(mdSearchInput.text)
                    }
                }
            }

            // MangaDex Results Sheet
            WakaruCard {
                visible: WebSourceBridge.mangaDexResults.length > 0
                Layout.fillWidth: true
                implicitHeight: mdResCol.implicitHeight + Theme.cardPadding * 2

                ColumnLayout {
                    id: mdResCol
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingSm

                    Repeater {
                        model: WebSourceBridge.mangaDexResults
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: resRow.implicitHeight + Theme.spacingSm * 2
                            radius: Theme.radiusSm
                            color: Theme.bgCanvas
                            border.width: Theme.borderWidth
                            border.color: Theme.border

                            RowLayout {
                                id: resRow
                                anchors.fill: parent
                                anchors.margins: Theme.spacingSm
                                spacing: Theme.spacingMd

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingXs / 2

                                    Text {
                                        text: modelData.title
                                        font.family: Theme.displayFontFamily
                                        font.pixelSize: Theme.fontSizeBody + 1
                                        font.weight: Font.DemiBold
                                        color: Theme.textPrimary
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        text: modelData.status + (modelData.malId.length > 0 ? (" · MAL #" + modelData.malId) : "")
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSizeCaption
                                        color: Theme.textMuted
                                    }
                                }

                                WakaruButton {
                                    text: L10n.t("web.load_chapters")
                                    enabled: !WebSourceBridge.busy
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: WebSourceBridge.loadMangaDexChapters(modelData.id, modelData.title, "en")
                                }
                            }
                        }
                    }
                }
            }

            // MangaDex Chapters Sheet
            WakaruCard {
                visible: WebSourceBridge.mangaDexChapters.length > 0
                Layout.fillWidth: true
                implicitHeight: mdChCol.implicitHeight + Theme.cardPadding * 2

                ColumnLayout {
                    id: mdChCol
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingSm

                    Text {
                        visible: WebSourceBridge.selectedMangaTitle.length > 0
                        text: WebSourceBridge.selectedMangaTitle
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeSubtitle
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                    }

                    Repeater {
                        model: WebSourceBridge.mangaDexChapters
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: chRow.implicitHeight + Theme.spacingSm * 2
                            radius: Theme.radiusSm
                            color: Theme.bgCanvas
                            border.width: Theme.borderWidth
                            border.color: Theme.border

                            RowLayout {
                                id: chRow
                                anchors.fill: parent
                                anchors.margins: Theme.spacingSm
                                spacing: Theme.spacingMd

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingXs / 2

                                    Text {
                                        text: "Ch. " + modelData.chapter + (modelData.title.length > 0 ? (" — " + modelData.title) : "")
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSizeBody
                                        font.weight: Font.Medium
                                        color: Theme.textPrimary
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        text: modelData.group + " · " + modelData.pages + " " + L10n.t("library.pages")
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSizeCaption
                                        color: Theme.textMuted
                                    }
                                }

                                WakaruButton {
                                    text: L10n.t("web.download_chapter")
                                    iconName: "download"
                                    primary: true
                                    enabled: !WebSourceBridge.busy
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: WebSourceBridge.downloadMangaDexChapter(
                                                   WebSourceBridge.selectedMangaTitle,
                                                   modelData.id,
                                                   modelData.chapter)
                                }
                            }
                        }
                    }
                }
            }
        }

        // 2: MAL / AniList Tracker
        ColumnLayout {
            visible: root.subTab === "tracker"
            Layout.fillWidth: true
            spacing: Theme.spacingMd

            WakaruCard {
                Layout.fillWidth: true
                implicitHeight: trCol.implicitHeight + Theme.cardPadding * 2

                ColumnLayout {
                    id: trCol
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingSm

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm

                        SegmentedControl {
                            currentId: root.trackerProvider
                            options: [
                                { id: "anilist", label: "AniList" },
                                { id: "mal", label: "MyAnimeList" }
                            ]
                            onSelected: function(id) {
                                root.trackerProvider = id
                            }
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            text: L10n.t("web.local_chapter")
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.textMuted
                        }
                        WakaruTextField {
                            id: localChInput
                            canvasFill: true
                            Layout.preferredWidth: Theme.sidebarWidth * 0.35
                            text: "1"
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingSm

                        WakaruTextField {
                            id: trackerSearchInput
                            Layout.fillWidth: true
                            canvasFill: true
                            placeholderText: L10n.t("web.tracker_placeholder")
                            onAccepted: WebSourceBridge.searchTracker(root.trackerProvider, trackerSearchInput.text)
                        }
                        WakaruButton {
                            text: L10n.t("web.search")
                            iconName: "search"
                            primary: true
                            enabled: !WebSourceBridge.busy
                            onClicked: WebSourceBridge.searchTracker(root.trackerProvider, trackerSearchInput.text)
                        }
                    }
                }
            }

            WakaruCard {
                visible: WebSourceBridge.trackerResults.length > 0
                Layout.fillWidth: true
                implicitHeight: trResCol.implicitHeight + Theme.cardPadding * 2

                ColumnLayout {
                    id: trResCol
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingSm

                    Repeater {
                        model: WebSourceBridge.trackerResults
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: tRow.implicitHeight + Theme.spacingSm * 2
                            radius: Theme.radiusSm
                            color: Theme.bgCanvas
                            border.width: Theme.borderWidth
                            border.color: Theme.border

                            RowLayout {
                                id: tRow
                                anchors.fill: parent
                                anchors.margins: Theme.spacingSm
                                spacing: Theme.spacingMd

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spacingXs / 2

                                    Text {
                                        text: modelData.title
                                        font.family: Theme.displayFontFamily
                                        font.pixelSize: Theme.fontSizeBody + 1
                                        font.weight: Font.DemiBold
                                        color: Theme.textPrimary
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Text {
                                        text: modelData.status + " · Ch: " + modelData.chapters + " · Score: " + modelData.score
                                        font.family: Theme.monoFontFamily
                                        font.pixelSize: Theme.fontSizeCaption
                                        color: Theme.textMuted
                                    }
                                }

                                WakaruButton {
                                    text: L10n.t("web.check_updates")
                                    enabled: !WebSourceBridge.busy
                                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                    onClicked: WebSourceBridge.checkTrackerUpdates(
                                                   modelData.trackerId,
                                                   modelData.mediaId,
                                                   parseInt(localChInput.text) || 0)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
