import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ColumnLayout {
    id: root
    spacing: Theme.spacingMd

    FileDialog {
        id: customLangDialog
        fileMode: FileDialog.OpenFile
        nameFilters: ["JSON Language File (*.json)", "All files (*)"]
        onAccepted: {
            I18nEngine.importCustomLanguageFile(selectedFile)
        }
    }

    // 1. Interface Language (right-aligned control + expandable Other JSON import!)
    WakaruCard {
        Layout.fillWidth: true
        implicitHeight: langCol.implicitHeight + Theme.cardPadding * 2

        ColumnLayout {
            id: langCol
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.spacingSm

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingMd
                rowSpacing: Theme.spacingSm

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingXs / 2

                    Text {
                        text: L10n.t("settings.language_section")
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeSubtitle
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }

                    Text {
                        text: L10n.t("settings.language_desc")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }

                SegmentedControl {
                    Layout.fillWidth: Theme.isCompact
                    Layout.alignment: Theme.isCompact ? Qt.AlignLeft : (Qt.AlignRight | Qt.AlignVCenter)
                    currentId: I18nEngine.language
                    options: [
                        { id: "tr", label: L10n.t("settings.language_tr") },
                        { id: "en", label: L10n.t("settings.language_en") },
                        { id: "other", label: L10n.t("settings.language_other") }
                    ]
                    onSelected: function(id) {
                        I18nEngine.setLanguage(id)
                    }
                }
            }

            // Smoothly expands underneath when "Other" is selected — pure file import, no text box!
            ColumnLayout {
                visible: I18nEngine.language === "other"
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

                GridLayout {
                    Layout.fillWidth: true
                    columns: Theme.isCompact ? 1 : 2
                    columnSpacing: Theme.spacingSm
                    rowSpacing: Theme.spacingXs

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingXs / 2

                        Text {
                            text: L10n.t("settings.language_custom_title")
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeBody
                            font.weight: Font.Medium
                            color: Theme.textPrimary
                            Layout.fillWidth: true
                        }

                        Text {
                            text: I18nEngine.customLanguageFile.length > 0
                                  ? I18nEngine.customLanguageFile
                                  : L10n.t("settings.language_custom_hint")
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.textMuted
                            wrapMode: Text.WordWrap
                            Layout.fillWidth: true
                        }
                    }

                    WakaruButton {
                        Layout.alignment: Theme.isCompact ? Qt.AlignLeft : (Qt.AlignRight | Qt.AlignVCenter)
                        text: L10n.t("settings.language_import_btn")
                        iconName: "upload"
                        primary: true
                        compact: Theme.isCompact
                        onClicked: customLangDialog.open()
                    }
                }
            }
        }
    }

    // 2. MyAnimeList & AniList Account / API Sign-In Settings
    WakaruCard {
        Layout.fillWidth: true
        implicitHeight: accCol.implicitHeight + Theme.cardPadding * 2

        ColumnLayout {
            id: accCol
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.spacingSm

            Text {
                text: L10n.t("settings.accounts_section")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeSubtitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Layout.fillWidth: true
            }

            Text {
                text: L10n.t("settings.accounts_desc")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingMd
                rowSpacing: Theme.spacingXs

                Text {
                    text: "MyAnimeList Client ID"
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                    Layout.fillWidth: Theme.isCompact
                    Layout.preferredWidth: Theme.isCompact ? -1 : Theme.sidebarWidth * 0.85
                }

                WakaruTextField {
                    Layout.fillWidth: true
                    canvasFill: true
                    placeholderText: L10n.t("settings.mal_client_id_hint")
                    text: WebSourceBridge.malClientId
                    onEditingFinished: WebSourceBridge.malClientId = text
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingMd
                rowSpacing: Theme.spacingXs

                Text {
                    text: "MyAnimeList Token"
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                    Layout.fillWidth: Theme.isCompact
                    Layout.preferredWidth: Theme.isCompact ? -1 : Theme.sidebarWidth * 0.85
                }

                WakaruTextField {
                    Layout.fillWidth: true
                    canvasFill: true
                    echoMode: TextInput.Password
                    placeholderText: L10n.t("settings.optional_oauth_hint")
                    text: WebSourceBridge.malAccessToken
                    onEditingFinished: WebSourceBridge.malAccessToken = text
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingMd
                rowSpacing: Theme.spacingXs

                Text {
                    text: "AniList Token"
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                    Layout.fillWidth: Theme.isCompact
                    Layout.preferredWidth: Theme.isCompact ? -1 : Theme.sidebarWidth * 0.85
                }

                WakaruTextField {
                    Layout.fillWidth: true
                    canvasFill: true
                    echoMode: TextInput.Password
                    placeholderText: L10n.t("settings.optional_oauth_hint")
                    text: WebSourceBridge.anilistToken
                    onEditingFinished: WebSourceBridge.anilistToken = text
                }
            }
        }
    }

    // 3. Experimental Features
    WakaruCard {
        Layout.fillWidth: true
        implicitHeight: expCol.implicitHeight + Theme.cardPadding * 2

        ColumnLayout {
            id: expCol
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.spacingSm

            Text {
                text: L10n.t("settings.experimental_section")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeSubtitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Layout.fillWidth: true
            }

            Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

            WakaruSwitch {
                Layout.fillWidth: true
                text: L10n.t("settings.concurrent_audio")
                subtitle: L10n.t("settings.concurrent_audio_desc")
                checked: TranslationBridge.experimentalConcurrentAudio
                onToggled: function(state) {
                    TranslationBridge.experimentalConcurrentAudio = state
                }
            }
        }
    }
}
