import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ColumnLayout {
    id: root
    spacing: Theme.spacingMd

    property string activeLocalPicker: ""

    FileDialog {
        id: localModelDialog
        fileMode: FileDialog.OpenFile
        nameFilters: ["Local Model Files (*.gguf *.onnx *.bin *.pt *.safetensors)", "All files (*)"]
        onAccepted: {
            const p = TranslationBridge.urlToLocalFile(selectedFile)
            if (p.length === 0) return
            if (root.activeLocalPicker === "all_in_one") {
                TranslationBridge.localAllInOneModelPath = p
            } else if (root.activeLocalPicker === "ocr") {
                TranslationBridge.localOcrModelPath = p
            } else if (root.activeLocalPicker === "translator") {
                TranslationBridge.localTranslatorModelPath = p
            }
        }
    }

    function fileNameOf(path) {
        if (!path || path.length === 0) return L10n.t("settings.local_not_selected")
        const parts = path.split("/")
        return parts[parts.length - 1]
    }

    // Clean, calm Translation & AI Model configuration card (Series Context moved to Series Modals!)
    WakaruCard {
        Layout.fillWidth: true
        implicitHeight: apiCol.implicitHeight + Theme.cardPadding * 2

        ColumnLayout {
            id: apiCol
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.spacingMd

            // Card Header
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingXs / 2

                    Text {
                        text: L10n.t("settings.translation_section")
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeSubtitle
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }

                    Text {
                        text: L10n.t("settings.translation_desc")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                        Layout.fillWidth: true
                    }
                }

                WakaruSpinner {
                    running: TranslationBridge.busy
                    size: Theme.iconMd
                }
            }

            Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

            // Model Family selector: Local | ChatGPT | Gemini | Other
            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingSm
                rowSpacing: Theme.spacingXs

                Text {
                    text: L10n.t("settings.model_family")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                    Layout.fillWidth: true
                }

                SegmentedControl {
                    Layout.fillWidth: Theme.isCompact
                    Layout.alignment: Theme.isCompact ? Qt.AlignLeft : (Qt.AlignRight | Qt.AlignVCenter)
                    currentId: TranslationBridge.provider
                    options: [
                        { id: "local", label: L10n.t("settings.family_local") },
                        { id: "openai", label: "ChatGPT" },
                        { id: "gemini", label: "Gemini" },
                        { id: "other", label: L10n.t("settings.family_other") }
                    ]
                    onSelected: function(id) {
                        TranslationBridge.provider = id
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

            // ==================== LOCAL MODEL FILE SELECTION ====================
            ColumnLayout {
                visible: TranslationBridge.provider === "local"
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                GridLayout {
                    Layout.fillWidth: true
                    columns: Theme.isCompact ? 1 : 2
                    columnSpacing: Theme.spacingSm
                    rowSpacing: Theme.spacingXs

                    Text {
                        text: L10n.t("settings.local_mode")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }

                    SegmentedControl {
                        Layout.fillWidth: Theme.isCompact
                        Layout.alignment: Theme.isCompact ? Qt.AlignLeft : (Qt.AlignRight | Qt.AlignVCenter)
                        currentId: TranslationBridge.localMode
                        options: [
                            { id: "all_in_one", label: L10n.t("settings.local_all_in_one") },
                            { id: "split", label: L10n.t("settings.local_split") }
                        ]
                        onSelected: function(id) {
                            TranslationBridge.localMode = id
                        }
                    }
                }

                // All-in-one local model file
                Rectangle {
                    visible: TranslationBridge.localMode === "all_in_one"
                    Layout.fillWidth: true
                    implicitHeight: aioRow.implicitHeight + Theme.spacingSm * 2
                    radius: Theme.radiusSm
                    color: Theme.bgCanvas
                    border.width: Theme.borderWidth
                    border.color: Theme.border

                    RowLayout {
                        id: aioRow
                        anchors.fill: parent
                        anchors.margins: Theme.spacingSm
                        spacing: Theme.spacingSm

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Text {
                                text: L10n.t("settings.local_all_in_one")
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSizeBody
                                font.weight: Font.Medium
                                color: Theme.textPrimary
                                Layout.fillWidth: true
                            }
                            Text {
                                text: root.fileNameOf(TranslationBridge.localAllInOneModelPath)
                                font.family: Theme.monoFontFamily
                                font.pixelSize: Theme.fontSizeCaption
                                color: Theme.textMuted
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                        }

                        WakaruButton {
                            text: L10n.t("common.browse")
                            iconName: "folder"
                            primary: true
                            onClicked: {
                                root.activeLocalPicker = "all_in_one"
                                localModelDialog.open()
                            }
                        }
                    }
                }

                // Split OCR + Translation local model files
                ColumnLayout {
                    visible: TranslationBridge.localMode === "split"
                    Layout.fillWidth: true
                    spacing: Theme.spacingSm

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: ocrRow.implicitHeight + Theme.spacingSm * 2
                        radius: Theme.radiusSm
                        color: Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: Theme.border

                        RowLayout {
                            id: ocrRow
                            anchors.fill: parent
                            anchors.margins: Theme.spacingSm
                            spacing: Theme.spacingSm

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    text: L10n.t("settings.local_ocr_model")
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeBody
                                    font.weight: Font.Medium
                                    color: Theme.textPrimary
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: root.fileNameOf(TranslationBridge.localOcrModelPath)
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    color: Theme.textMuted
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                            }

                            WakaruButton {
                                text: L10n.t("common.browse")
                                iconName: "folder"
                                onClicked: {
                                    root.activeLocalPicker = "ocr"
                                    localModelDialog.open()
                                }
                            }
                        }
                    }

                    Rectangle {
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

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    text: L10n.t("settings.local_translator_model")
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeBody
                                    font.weight: Font.Medium
                                    color: Theme.textPrimary
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: root.fileNameOf(TranslationBridge.localTranslatorModelPath)
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    color: Theme.textMuted
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                            }

                            WakaruButton {
                                text: L10n.t("common.browse")
                                iconName: "folder"
                                onClicked: {
                                    root.activeLocalPicker = "translator"
                                    localModelDialog.open()
                                }
                            }
                        }
                    }
                }
            }

            // ==================== CLOUD API (ChatGPT / Gemini / Other) ====================
            ColumnLayout {
                visible: TranslationBridge.provider !== "local"
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                // API Key (+ optional Base URL only for "Other")
                GridLayout {
                    Layout.fillWidth: true
                    columns: Theme.isCompact ? 1 : (TranslationBridge.provider === "other" ? 2 : 1)
                    columnSpacing: Theme.spacingSm
                    rowSpacing: Theme.spacingSm

                    WakaruTextField {
                        Layout.fillWidth: true
                        canvasFill: true
                        placeholderText: L10n.t("settings.api_key")
                        echoMode: TextInput.Password
                        text: TranslationBridge.apiKey
                        onTextChanged: TranslationBridge.apiKey = text
                    }

                    WakaruTextField {
                        visible: TranslationBridge.provider === "other"
                        Layout.fillWidth: true
                        canvasFill: true
                        placeholderText: L10n.t("settings.base_url")
                        text: TranslationBridge.baseUrl
                        onTextChanged: TranslationBridge.baseUrl = text
                    }
                }

                // Model List header + Reload button on the right (auto-refreshes cache!)
                GridLayout {
                    Layout.fillWidth: true
                    columns: Theme.isCompact ? 1 : 2
                    columnSpacing: Theme.spacingSm
                    rowSpacing: Theme.spacingXs

                    Text {
                        text: L10n.t("settings.selected_model") + ": "
                              + (TranslationBridge.selectedModel.length > 0 ? TranslationBridge.selectedModel : "—")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        font.weight: Font.Medium
                        color: Theme.accent
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    RowLayout {
                        Layout.fillWidth: Theme.isCompact
                        spacing: Theme.spacingSm

                        WakaruTextField {
                            Layout.fillWidth: Theme.isCompact
                            Layout.preferredWidth: Theme.isCompact ? -1 : Theme.sidebarWidth * 0.9
                            canvasFill: true
                            pill: true
                            placeholderText: L10n.t("settings.search_models")
                            text: TranslationBridge.modelSearchFilter
                            onTextChanged: TranslationBridge.modelSearchFilter = text
                        }

                        WakaruButton {
                            iconName: "refresh"
                            compact: true
                            primary: true
                            enabled: !TranslationBridge.busy
                            onClicked: TranslationBridge.fetchModels()
                        }
                    }
                }

                // Selectable Model List
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: TranslationBridge.filteredModels.length > 0 ? 190 : 54
                    radius: Theme.radiusSm
                    color: Theme.bgCanvas
                    border.width: Theme.borderWidth
                    border.color: Theme.border
                    clip: true

                    Text {
                        anchors.centerIn: parent
                        visible: TranslationBridge.filteredModels.length === 0
                        text: L10n.t("settings.no_models")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                    }

                    ListView {
                        anchors.fill: parent
                        anchors.margins: Theme.spacingXs
                        visible: TranslationBridge.filteredModels.length > 0
                        spacing: Theme.spacingXs / 2
                        clip: true
                        model: TranslationBridge.filteredModels

                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool active: TranslationBridge.selectedModel === modelData.id

                            width: ListView.view.width
                            height: Theme.controlHeight - 4
                            radius: Theme.radiusXs
                            color: active ? Theme.accentSoft : (mHover.containsMouse ? Theme.bgCard : "transparent")

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.spacingSm
                                anchors.rightMargin: Theme.spacingSm
                                spacing: Theme.spacingSm

                                Text {
                                    text: modelData.id
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    font.weight: active ? Font.DemiBold : Font.Normal
                                    color: active ? Theme.accent : Theme.textPrimary
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Rectangle {
                                    visible: modelData.supportsVision
                                    radius: Theme.radiusPill
                                    color: Theme.accentAiSoft
                                    implicitWidth: visLbl.implicitWidth + Theme.spacingSm + 2
                                    implicitHeight: visLbl.implicitHeight + Theme.spacingXs / 2

                                    Text {
                                        id: visLbl
                                        anchors.centerIn: parent
                                        text: "Vision"
                                        font.family: Theme.monoFontFamily
                                        font.pixelSize: Theme.fontSizeMicro
                                        font.weight: Font.DemiBold
                                        color: Theme.accentAi
                                    }
                                }

                                WakaruIcon {
                                    visible: active
                                    name: "check"
                                    size: Theme.iconSm
                                    tint: Theme.accent
                                }
                            }

                            MouseArea {
                                id: mHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: TranslationBridge.selectedModel = modelData.id
                            }
                        }
                    }
                }

                Text {
                    visible: TranslationBridge.lastStatus.length > 0
                    text: TranslationBridge.lastStatus
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeCaption
                    color: Theme.statusNotice
                    Layout.fillWidth: true
                }
            }
        }
    }
}
