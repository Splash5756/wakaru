import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

// Adaptive translation panel: sits BESIDE content on desktop/tablet, and docks as a BOTTOM SHEET on portrait phones!
WakaruCard {
    id: root
    implicitWidth: Theme.translationCardWidth
    Layout.fillWidth: Theme.isCompact
    Layout.preferredWidth: Theme.isCompact ? -1 : Theme.translationCardWidth
    Layout.fillHeight: !Theme.isCompact
    Layout.preferredHeight: Theme.isCompact ? Math.max(Theme.cardHeight, parent ? parent.height * 0.42 : Theme.cardHeight) : -1

    property bool justCopied: false

    Timer {
        id: copiedResetTimer
        interval: 1400
        onTriggered: root.justCopied = false
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.cardPadding
        spacing: Theme.spacingSm

        // Card Header
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingXs

            WakaruIcon {
                name: "translate"
                size: Theme.iconMd
                tint: Theme.accentAi
            }

            Text {
                text: L10n.t("translate.card_title")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeSubtitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Layout.fillWidth: true
            }

            Rectangle {
                visible: TranslationBridge.cardFromCache && !TranslationBridge.cardBusy
                radius: Theme.radiusPill
                color: Theme.accentSoft
                implicitWidth: cacheLbl.implicitWidth + Theme.spacingSm
                implicitHeight: cacheLbl.implicitHeight + Theme.spacingXs / 2

                Text {
                    id: cacheLbl
                    anchors.centerIn: parent
                    text: L10n.t("translate.cached")
                    font.family: Theme.monoFontFamily
                    font.pixelSize: Theme.fontSizeMicro
                    font.weight: Font.DemiBold
                    color: Theme.accent
                }
            }

            WakaruSpinner {
                running: TranslationBridge.cardBusy
                size: Theme.iconSm
            }

            WakaruButton {
                iconName: "close"
                subtle: true
                compact: true
                onClicked: TranslationBridge.closeTranslationCard()
            }
        }

        // Target Language + Optional Explain Toggle
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingXs

            SegmentedControl {
                currentId: TranslationBridge.targetLanguage
                options: [
                    { id: "tr", label: "TR" },
                    { id: "en", label: "EN" },
                    { id: "ja", label: "JA" }
                ]
                onSelected: function(lang) {
                    TranslationBridge.targetLanguage = lang
                }
            }

            Item { Layout.fillWidth: true }

            Text {
                text: L10n.t("translate.explain_toggle")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textSecondary
            }

            WakaruSwitch {
                checked: TranslationBridge.explainEnabled
                onToggled: TranslationBridge.explainEnabled = checked
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: Theme.borderWidth
            color: Theme.border
        }

        // Scrollable Translation Content
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: Theme.spacingMd

                // Error Notice (calm honey/amber tone — never red!)
                Rectangle {
                    visible: TranslationBridge.cardError.length > 0
                    Layout.fillWidth: true
                    implicitHeight: errTxt.implicitHeight + Theme.spacingSm * 2
                    radius: Theme.radiusSm
                    color: Theme.accentSecondarySoft
                    border.width: Theme.borderWidth
                    border.color: Theme.accentSecondary

                    Text {
                        id: errTxt
                        anchors.fill: parent
                        anchors.margins: Theme.spacingSm
                        text: TranslationBridge.cardError
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textPrimary
                        wrapMode: Text.WordWrap
                    }
                }

                // Original Text Box
                ColumnLayout {
                    visible: TranslationBridge.cardOriginal.length > 0
                    Layout.fillWidth: true
                    spacing: Theme.spacingXs

                    Text {
                        text: L10n.t("translate.original").toUpperCase()
                        font.family: Theme.monoFontFamily
                        font.pixelSize: Theme.fontSizeMicro
                        font.weight: Font.DemiBold
                        color: Theme.textMuted
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: origEdit.implicitHeight + Theme.spacingSm * 2
                        radius: Theme.radiusSm
                        color: Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: Theme.border

                        TextEdit {
                            id: origEdit
                            anchors.fill: parent
                            anchors.margins: Theme.spacingSm
                            text: TranslationBridge.cardOriginal
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.Wrap
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                            color: Theme.textSecondary
                            selectionColor: Theme.accentSoft
                            selectedTextColor: Theme.textPrimary
                        }
                    }
                }

                // Working Indicator
                RowLayout {
                    visible: TranslationBridge.cardBusy
                    Layout.fillWidth: true
                    spacing: Theme.spacingSm

                    WakaruSpinner {
                        running: TranslationBridge.cardBusy
                        size: Theme.iconMd
                    }

                    Text {
                        text: L10n.t("translate.working")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        color: Theme.textSecondary
                    }
                }

                // Translated Text Box
                ColumnLayout {
                    visible: !TranslationBridge.cardBusy && TranslationBridge.cardTranslation.length > 0
                    Layout.fillWidth: true
                    spacing: Theme.spacingXs

                    Text {
                        text: L10n.t("translate.translation").toUpperCase()
                        font.family: Theme.monoFontFamily
                        font.pixelSize: Theme.fontSizeMicro
                        font.weight: Font.DemiBold
                        color: Theme.accent
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: transEdit.implicitHeight + Theme.spacingMd * 2
                        radius: Theme.radiusSm
                        color: Theme.accentSoft
                        border.width: Theme.borderWidth
                        border.color: Theme.accent

                        TextEdit {
                            id: transEdit
                            anchors.fill: parent
                            anchors.margins: Theme.spacingMd
                            text: TranslationBridge.cardTranslation
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.Wrap
                            font.family: Theme.displayFontFamily
                            font.pixelSize: Theme.fontSizeBody + 1
                            color: Theme.textPrimary
                            selectionColor: Theme.accentAiSoft
                            selectedTextColor: Theme.textPrimary
                        }
                    }
                }

                // Optional Explanation Box
                ColumnLayout {
                    visible: !TranslationBridge.cardBusy && TranslationBridge.cardExplanation.length > 0
                    Layout.fillWidth: true
                    spacing: Theme.spacingXs

                    Text {
                        text: L10n.t("translate.explanation").toUpperCase()
                        font.family: Theme.monoFontFamily
                        font.pixelSize: Theme.fontSizeMicro
                        font.weight: Font.DemiBold
                        color: Theme.accentAi
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: expTxt.implicitHeight + Theme.spacingSm * 2
                        radius: Theme.radiusSm
                        color: Theme.accentAiSoft
                        border.width: Theme.borderWidth
                        border.color: Theme.border

                        Text {
                            id: expTxt
                            anchors.fill: parent
                            anchors.margins: Theme.spacingSm
                            text: TranslationBridge.cardExplanation
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.textPrimary
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                // Empty State
                Text {
                    visible: !TranslationBridge.cardBusy
                             && TranslationBridge.cardTranslation.length === 0
                             && TranslationBridge.cardError.length === 0
                    Layout.fillWidth: true
                    text: L10n.t("translate.empty_hint")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Provider / Model Metadata + Actions Footer
        Rectangle {
            Layout.fillWidth: true
            height: Theme.borderWidth
            color: Theme.border
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingXs

            Text {
                visible: TranslationBridge.cardModel.length > 0
                text: TranslationBridge.cardModel
                font.family: Theme.monoFontFamily
                font.pixelSize: Theme.fontSizeMicro
                color: Theme.textMuted
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Item {
                visible: TranslationBridge.cardModel.length === 0
                Layout.fillWidth: true
            }

            WakaruButton {
                text: L10n.t("translate.retry")
                iconName: "refresh"
                compact: true
                enabled: !TranslationBridge.cardBusy && TranslationBridge.cardOriginal.length > 0
                onClicked: TranslationBridge.retranslateCard()
            }

            WakaruButton {
                text: root.justCopied ? L10n.t("translate.copied") : L10n.t("translate.copy")
                iconName: root.justCopied ? "check" : "copy"
                primary: true
                compact: true
                enabled: TranslationBridge.cardTranslation.length > 0
                onClicked: {
                    TranslationBridge.copyTranslationToClipboard()
                    root.justCopied = true
                    copiedResetTimer.restart()
                }
            }
        }
    }
}
