import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

// Compact floating audiobook mini-bar displayed only when Experimental Concurrent Audio is ON.
WakaruCard {
    id: root
    visible: TranslationBridge.experimentalConcurrentAudio && AudioPlayer.isLoaded && !AudioPlayer.isOpen
    width: Theme.miniPlayerWidth
    implicitHeight: miniCol.implicitHeight + Theme.spacingSm * 2

    signal openFullPlayerRequested()

    ColumnLayout {
        id: miniCol
        anchors.fill: parent
        anchors.margins: Theme.spacingSm
        spacing: Theme.spacingXs

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            // Mini cover or headphones badge
            Rectangle {
                width: Theme.controlHeight
                height: Theme.controlHeight
                radius: Theme.radiusSm
                color: Theme.accentSoft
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
                    size: Theme.iconSm
                    tint: Theme.accent
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.openFullPlayerRequested()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                Text {
                    text: AudioPlayer.title
                    font.family: Theme.displayFontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Text {
                    text: AudioPlayer.formatTime(AudioPlayer.positionSeconds) + " / "
                          + AudioPlayer.formatTime(AudioPlayer.durationSeconds)
                          + " · " + AudioPlayer.playbackRate.toFixed(2).replace(/\.00$/, "") + "x"
                    font.family: Theme.monoFontFamily
                    font.pixelSize: Theme.fontSizeMicro
                    color: Theme.textMuted
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            WakaruButton {
                iconName: "skip_back"
                subtle: true
                compact: true
                onClicked: AudioPlayer.skipBackward(15)
            }

            WakaruButton {
                iconName: AudioPlayer.isPlaying ? "pause" : "play"
                primary: true
                compact: true
                pill: true
                onClicked: AudioPlayer.togglePlayPause()
            }

            WakaruButton {
                iconName: "skip_forward"
                subtle: true
                compact: true
                onClicked: AudioPlayer.skipForward(15)
            }

            WakaruButton {
                iconName: "maximize"
                subtle: true
                compact: true
                onClicked: root.openFullPlayerRequested()
            }

            WakaruButton {
                iconName: "close"
                subtle: true
                compact: true
                onClicked: AudioPlayer.stopAndUnload()
            }
        }

        // Thin progress track
        Rectangle {
            Layout.fillWidth: true
            height: Theme.progressBarHeight
            radius: Theme.radiusPill
            color: Theme.bgSidebar

            Rectangle {
                height: parent.height
                radius: Theme.radiusPill
                color: Theme.accent
                width: AudioPlayer.durationSeconds > 0
                       ? parent.width * Math.min(1.0, AudioPlayer.positionSeconds / AudioPlayer.durationSeconds)
                       : 0
            }
        }
    }
}
