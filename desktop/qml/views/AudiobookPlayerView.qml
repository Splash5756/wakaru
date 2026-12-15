import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

Item {
    id: root
    signal backRequested()

    readonly property var speedPresets: [0.5, 0.75, 1.0, 1.25, 1.5, 2.0, 2.5, 3.0]
    readonly property var sleepPresets: [0, 5, 15, 30, 60]

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacingLg

        // Top Bar
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            WakaruButton {
                text: Theme.isCompact ? "" : L10n.t("common.back")
                iconName: "arrow_left"
                compact: Theme.isCompact
                onClicked: {
                    AudioPlayer.closeView(!TranslationBridge.experimentalConcurrentAudio)
                    root.backRequested()
                }
            }

            SectionHeader {
                title: L10n.t("audio.title")
                Layout.fillWidth: true
            }

            Rectangle {
                visible: AudioPlayer.codec.length > 0
                radius: Theme.radiusPill
                color: Theme.accentSoft
                implicitWidth: codecLbl.implicitWidth + Theme.spacingMd
                implicitHeight: codecLbl.implicitHeight + Theme.spacingXs

                Text {
                    id: codecLbl
                    anchors.centerIn: parent
                    text: AudioPlayer.codec
                    font.family: Theme.monoFontFamily
                    font.pixelSize: Theme.fontSizeMicro
                    font.weight: Font.DemiBold
                    color: Theme.accent
                }
            }

            WakaruButton {
                iconName: "close"
                subtle: true
                compact: true
                onClicked: {
                    AudioPlayer.stopAndUnload()
                    root.backRequested()
                }
            }
        }

        // Adaptive Audio Layout: Side-by-side on Desktop/Tablet, Vertically Stacked on Portrait Phones!
        GridLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            columns: Theme.isCompact ? 1 : 2
            columnSpacing: Theme.spacingLg
            rowSpacing: Theme.spacingMd

            // Left/Top: Cover + Transport + Speed + Sleep Timer
            WakaruCard {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: Theme.isCompact ? Theme.spacingMd : Theme.cardPadding
                    clip: true
                    contentWidth: availableWidth

                    ColumnLayout {
                        width: parent.width
                        spacing: Theme.spacingMd

                        // Cover Art Card
                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            width: Theme.isCompact ? Theme.compactCardWidth : Theme.audioCoverSize
                            height: Theme.isCompact ? Theme.compactCardWidth : Theme.audioCoverSize
                            radius: Theme.radiusLg
                            color: Theme.bgSidebar
                            border.width: Theme.borderWidth
                            border.color: Theme.border
                            clip: true

                            Image {
                                anchors.fill: parent
                                visible: AudioPlayer.coverUrl.length > 0
                                source: AudioPlayer.coverUrl
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                            }

                            WakaruIcon {
                                anchors.centerIn: parent
                                visible: AudioPlayer.coverUrl.length === 0
                                name: "headphones"
                                size: Theme.logoHeroSize
                                tint: Theme.accent
                            }
                        }

                        // Title, Author, Current Chapter
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingXs / 2

                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: AudioPlayer.title
                                font.family: Theme.displayFontFamily
                                font.pixelSize: Theme.fontSizeTitle
                                font.weight: Font.DemiBold
                                color: Theme.textPrimary
                                wrapMode: Text.WordWrap
                            }

                            Text {
                                visible: AudioPlayer.author.length > 0 || AudioPlayer.narrator.length > 0
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: AudioPlayer.author
                                      + (AudioPlayer.author.length > 0 && AudioPlayer.narrator.length > 0 ? " · " : "")
                                      + AudioPlayer.narrator
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeCaption
                                color: Theme.textSecondary
                            }

                            Text {
                                visible: AudioPlayer.currentChapterTitle.length > 0
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: AudioPlayer.currentChapterTitle
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeCaption
                                color: Theme.accent
                                elide: Text.ElideRight
                            }
                        }

                        // Error Banner (calm amber, zero red)
                        Rectangle {
                            visible: AudioPlayer.lastError.length > 0
                            Layout.fillWidth: true
                            implicitHeight: audErr.implicitHeight + Theme.spacingSm * 2
                            radius: Theme.radiusSm
                            color: Theme.accentSecondarySoft
                            border.width: Theme.borderWidth
                            border.color: Theme.accentSecondary

                            Text {
                                id: audErr
                                anchors.fill: parent
                                anchors.margins: Theme.spacingSm
                                text: AudioPlayer.lastError
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeCaption
                                color: Theme.textPrimary
                                wrapMode: Text.WordWrap
                            }
                        }

                        // Seek Slider + Elapsed / Total Timestamps
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingXs / 2

                            Slider {
                                id: seekSlider
                                Layout.fillWidth: true
                                from: 0
                                to: Math.max(1, AudioPlayer.durationSeconds)
                                value: AudioPlayer.positionSeconds
                                onMoved: AudioPlayer.seekSeconds(value)

                                background: Rectangle {
                                    x: seekSlider.leftPadding
                                    y: seekSlider.topPadding + seekSlider.availableHeight / 2 - height / 2
                                    width: seekSlider.availableWidth
                                    height: Theme.sliderTrackHeight
                                    radius: Theme.radiusPill
                                    color: Theme.bgSidebar

                                    Rectangle {
                                        width: seekSlider.visualPosition * parent.width
                                        height: parent.height
                                        radius: Theme.radiusPill
                                        color: Theme.accent
                                    }
                                }

                                handle: Rectangle {
                                    x: seekSlider.leftPadding + seekSlider.visualPosition * (seekSlider.availableWidth - width)
                                    y: seekSlider.topPadding + seekSlider.availableHeight / 2 - height / 2
                                    implicitWidth: Theme.sliderHandleSize
                                    implicitHeight: Theme.sliderHandleSize
                                    radius: Theme.radiusPill
                                    color: Theme.bgCard
                                    border.width: Theme.borderWidth + 1
                                    border.color: Theme.accent
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true

                                Text {
                                    text: AudioPlayer.formatTime(AudioPlayer.positionSeconds)
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    color: Theme.textSecondary
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    text: AudioPlayer.formatTime(AudioPlayer.durationSeconds)
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    color: Theme.textMuted
                                }
                            }
                        }

                        // Primary Transport Controls: -15s / Play-Pause / +15s
                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter
                            spacing: Theme.spacingMd

                            WakaruButton {
                                text: L10n.t("audio.skip_back")
                                iconName: "skip_back"
                                pill: true
                                onClicked: AudioPlayer.skipBackward(15)
                            }

                            Rectangle {
                                width: Theme.fabSize
                                height: Theme.fabSize
                                radius: Theme.radiusPill
                                color: playHover.containsMouse ? Theme.accentHover : Theme.accent

                                Behavior on color { ColorAnimation { duration: 120 } }

                                WakaruIcon {
                                    anchors.centerIn: parent
                                    name: AudioPlayer.isPlaying ? "pause" : "play"
                                    size: Theme.iconLg
                                    tint: Theme.textOnAccent
                                }

                                MouseArea {
                                    id: playHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: AudioPlayer.togglePlayPause()
                                }
                            }

                            WakaruButton {
                                text: L10n.t("audio.skip_forward")
                                iconName: "skip_forward"
                                pill: true
                                onClicked: AudioPlayer.skipForward(15)
                            }
                        }

                        // Playback Speed Selector (0.5x - 3.0x)
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingXs

                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: L10n.t("audio.speed")
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    font.weight: Font.Medium
                                    color: Theme.textSecondary
                                }
                                Item { Layout.fillWidth: true }
                                Text {
                                    text: AudioPlayer.playbackRate.toFixed(2).replace(/\.00$/, "") + "x"
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    font.weight: Font.DemiBold
                                    color: Theme.accent
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: Theme.spacingXs

                                Repeater {
                                    model: root.speedPresets
                                    delegate: WakaruButton {
                                        required property real modelData
                                        text: modelData + "x"
                                        compact: true
                                        pill: true
                                        primary: Math.abs(AudioPlayer.playbackRate - modelData) < 0.05
                                        onClicked: AudioPlayer.playbackRate = modelData
                                    }
                                }
                            }
                        }

                        // Sleep Timer Selector
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingXs

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spacingXs

                                WakaruIcon {
                                    name: "clock"
                                    size: Theme.iconSm
                                    tint: Theme.accentSecondary
                                }

                                Text {
                                    text: L10n.t("audio.sleep_timer")
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    font.weight: Font.Medium
                                    color: Theme.textSecondary
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    visible: AudioPlayer.sleepTimerActive
                                    text: AudioPlayer.formatTime(AudioPlayer.sleepTimerRemainingSeconds)
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    font.weight: Font.DemiBold
                                    color: Theme.accentSecondary
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: Theme.spacingXs

                                Repeater {
                                    model: root.sleepPresets
                                    delegate: WakaruButton {
                                        required property int modelData
                                        text: modelData === 0
                                              ? L10n.t("audio.sleep_off")
                                              : (modelData + " " + L10n.t("audio.sleep_minutes"))
                                        compact: true
                                        pill: true
                                        primary: (modelData === 0 && !AudioPlayer.sleepTimerActive)
                                                 || (modelData > 0 && AudioPlayer.sleepTimerActive
                                                     && Math.ceil(AudioPlayer.sleepTimerRemainingSeconds / 60) === modelData)
                                        onClicked: AudioPlayer.setSleepTimerMinutes(modelData)
                                    }
                                }
                            }
                        }

                        // Volume Slider
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingSm

                            Text {
                                text: L10n.t("audio.volume")
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeCaption
                                color: Theme.textSecondary
                            }

                            Slider {
                                id: volSlider
                                Layout.fillWidth: true
                                from: 0.0
                                to: 1.0
                                value: AudioPlayer.volume
                                onMoved: AudioPlayer.volume = value

                                background: Rectangle {
                                    x: volSlider.leftPadding
                                    y: volSlider.topPadding + volSlider.availableHeight / 2 - height / 2
                                    width: volSlider.availableWidth
                                    height: Theme.sliderTrackHeight
                                    radius: Theme.radiusPill
                                    color: Theme.bgSidebar

                                    Rectangle {
                                        width: volSlider.visualPosition * parent.width
                                        height: parent.height
                                        radius: Theme.radiusPill
                                        color: Theme.accent
                                    }
                                }

                                handle: Rectangle {
                                    x: volSlider.leftPadding + volSlider.visualPosition * (volSlider.availableWidth - width)
                                    y: volSlider.topPadding + volSlider.availableHeight / 2 - height / 2
                                    implicitWidth: Theme.sliderHandleSize
                                    implicitHeight: Theme.sliderHandleSize
                                    radius: Theme.radiusPill
                                    color: Theme.bgCard
                                    border.width: Theme.borderWidth + 1
                                    border.color: Theme.accent
                                }
                            }

                            Text {
                                text: Math.round(AudioPlayer.volume * 100) + "%"
                                font.family: Theme.monoFontFamily
                                font.pixelSize: Theme.fontSizeMicro
                                color: Theme.textMuted
                            }
                        }
                    }
                }
            }

            // Right/Bottom: Chapters List Card
            WakaruCard {
                Layout.fillWidth: Theme.isCompact
                Layout.preferredWidth: Theme.isCompact ? -1 : (Theme.translationCardWidth + Theme.spacingLg)
                Layout.fillHeight: !Theme.isCompact
                Layout.preferredHeight: Theme.isCompact ? Theme.cardHeight * 0.72 : -1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingSm

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            text: L10n.t("audio.chapters")
                            font.family: Theme.displayFontFamily
                            font.pixelSize: Theme.fontSizeSubtitle
                            font.weight: Font.DemiBold
                            color: Theme.textPrimary
                            Layout.fillWidth: true
                        }

                        Text {
                            text: AudioPlayer.chapters.length + ""
                            font.family: Theme.monoFontFamily
                            font.pixelSize: Theme.fontSizeMicro
                            color: Theme.textMuted
                        }
                    }

                    Text {
                        visible: AudioPlayer.chapters.length === 0
                        text: L10n.t("audio.no_chapters")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: Theme.spacingXs
                        model: AudioPlayer.chapters

                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            readonly property bool isCurrent: index === AudioPlayer.currentChapterIndex

                            width: ListView.view.width
                            implicitHeight: chRow.implicitHeight + Theme.spacingSm * 2
                            radius: Theme.radiusSm
                            color: isCurrent ? Theme.accentSoft : (chMa.containsMouse ? Theme.bgSidebar : Theme.bgCanvas)
                            border.width: Theme.borderWidth
                            border.color: isCurrent ? Theme.accent : Theme.border

                            RowLayout {
                                id: chRow
                                anchors.fill: parent
                                anchors.margins: Theme.spacingSm
                                spacing: Theme.spacingSm

                                Text {
                                    text: "#" + (index + 1)
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeMicro
                                    color: isCurrent ? Theme.accent : Theme.textMuted
                                }

                                Text {
                                    text: modelData.title
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    font.weight: isCurrent ? Font.DemiBold : Font.Normal
                                    color: Theme.textPrimary
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: AudioPlayer.formatTime(modelData.startSeconds)
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeMicro
                                    color: Theme.textMuted
                                }
                            }

                            MouseArea {
                                id: chMa
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: AudioPlayer.jumpToChapter(index)
                            }
                        }
                    }
                }
            }
        }
    }
}
