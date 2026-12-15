import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ScrollView {
    id: root
    property bool isPopup: false
    signal backRequested()
    clip: true
    contentWidth: availableWidth

    ColumnLayout {
        width: root.availableWidth
        spacing: Theme.spacingLg

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingMd

            SectionHeader {
                title: L10n.t("stats.title")
                subtitle: L10n.t("stats.subtitle")
                Layout.fillWidth: true
            }

            WakaruButton {
                text: Theme.isCompact ? "" : L10n.t("stats.refresh")
                iconName: "refresh"
                compact: Theme.isCompact
                onClicked: StatsBridge.refresh()
            }

            WakaruButton {
                visible: root.isPopup || !Theme.isCompact
                iconName: root.isPopup ? "close" : "arrow_left"
                text: root.isPopup ? "" : L10n.t("common.back")
                subtle: root.isPopup
                compact: root.isPopup
                onClicked: root.backRequested()
            }
        }

        // Top 3 spacious editorial KPI tiles + second row (screenshot 3 rhythm)
        GridLayout {
            Layout.fillWidth: true
            columns: Theme.isCompact ? 2 : 3
            columnSpacing: Theme.isCompact ? Theme.spacingSm : Theme.spacingMd
            rowSpacing: Theme.isCompact ? Theme.spacingSm : Theme.spacingMd

            Repeater {
                model: [
                    { labelKey: "stats.duration", value: StatsBridge.totalDurationMinutes + " dk", noteKey: "stats.note_local" },
                    { labelKey: "stats.pages_read", value: String(StatsBridge.totalPagesRead), noteKey: "stats.sessions" },
                    { labelKey: "stats.words_translated", value: String(StatsBridge.totalWordsTranslated), noteKey: "stats.note_words" },
                    { labelKey: "stats.sessions", value: String(StatsBridge.totalSessions), noteKey: "stats.note_local" },
                    { labelKey: "stats.active_days", value: String(StatsBridge.activeDays), noteKey: "stats.note_streak" },
                    { labelKey: "stats.streak", value: String(StatsBridge.currentStreakDays), noteKey: "stats.note_streak" }
                ]

                delegate: WakaruCard {
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: col.implicitHeight + Theme.cardPadding * 2

                    ColumnLayout {
                        id: col
                        anchors.fill: parent
                        anchors.margins: Theme.cardPadding
                        spacing: Theme.spacingXs

                        Text {
                            text: L10n.t(modelData.labelKey)
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.textMuted
                        }

                        Text {
                            text: modelData.value
                            font.family: Theme.displayFontFamily
                            font.pixelSize: Theme.fontSizeHeading
                            font.weight: Font.DemiBold
                            color: Theme.textPrimary
                        }

                        Text {
                            text: L10n.t(modelData.noteKey)
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.accent
                        }
                    }
                }
            }
        }

        // Breakdown by Media Type Sheet Card with horizontal progress bars & refined empty state
        WakaruCard {
            Layout.fillWidth: true
            implicitHeight: bdCol.implicitHeight + Theme.cardPadding * 2

            ColumnLayout {
                id: bdCol
                anchors.fill: parent
                anchors.margins: Theme.cardPadding
                spacing: Theme.spacingMd

                Text {
                    text: L10n.t("stats.breakdown")
                    font.family: Theme.displayFontFamily
                    font.pixelSize: Theme.fontSizeSubtitle
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                }

                // Refined empty state when no sessions recorded yet
                ColumnLayout {
                    visible: StatsBridge.breakdown.length === 0
                    Layout.fillWidth: true
                    Layout.topMargin: Theme.spacingSm
                    Layout.bottomMargin: Theme.spacingSm
                    spacing: Theme.spacingSm

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        width: Theme.iconLg * 2
                        height: Theme.iconLg * 2
                        radius: Theme.radiusPill
                        color: Theme.accentSoft

                        WakaruIcon {
                            anchors.centerIn: parent
                            name: "statistics"
                            size: Theme.iconLg
                            tint: Theme.accent
                        }
                    }

                    Text {
                        text: L10n.t("stats.empty_breakdown")
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeBody + 1
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        horizontalAlignment: Text.AlignHCenter
                        Layout.fillWidth: true
                    }

                    Text {
                        text: L10n.t("stats.empty_breakdown_hint")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }

                // Horizontal progress distribution bars inside subtle canvas-inset rows
                Repeater {
                    model: StatsBridge.breakdown
                    delegate: Rectangle {
                        required property var modelData
                        readonly property real share: StatsBridge.totalSessions > 0
                                                      ? Math.min(1.0, Math.max(0.05, modelData.sessions / StatsBridge.totalSessions))
                                                      : 0.0

                        Layout.fillWidth: true
                        implicitHeight: barCol.implicitHeight + Theme.spacingSm * 2
                        radius: Theme.radiusSm
                        color: Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: Theme.border

                        ColumnLayout {
                            id: barCol
                            anchors.fill: parent
                            anchors.margins: Theme.spacingSm
                            spacing: Theme.spacingXs

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spacingSm

                                WakaruIcon {
                                    name: modelData.mediaType === "manga" ? "manga" : "books"
                                    size: Theme.iconSm
                                    tint: Theme.accent
                                }

                                Text {
                                    text: modelData.mediaType.toUpperCase()
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeBody
                                    font.weight: Font.DemiBold
                                    color: Theme.textPrimary
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    text: Math.round(share * 100) + "% · " + modelData.sessions + " · "
                                          + modelData.minutes + "m · " + modelData.pages + "p"
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    color: Theme.textSecondary
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                height: Theme.statsBarHeight
                                radius: Theme.radiusPill
                                color: Theme.border

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: parent.width * share
                                    radius: Theme.radiusPill
                                    color: modelData.mediaType === "manga" ? Theme.accent : Theme.accentAi

                                    Behavior on width { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
