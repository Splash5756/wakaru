import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ColumnLayout {
    id: root
    spacing: Theme.spacingMd

    property string activeColorProp: ""
    property string exportFormat: "qml"

    ColorDialog {
        id: colorDialog
        onAccepted: {
            const hex = selectedColor.toString()
            if (root.activeColorProp === "bgCanvas") ThemeEngine.bgCanvas = hex
            else if (root.activeColorProp === "bgCard") ThemeEngine.bgCard = hex
            else if (root.activeColorProp === "textPrimary") ThemeEngine.textPrimary = hex
            else if (root.activeColorProp === "accent") ThemeEngine.accent = hex
            else if (root.activeColorProp === "accentAi") ThemeEngine.accentAi = hex
            else if (root.activeColorProp === "accentSecondary") ThemeEngine.accentSecondary = hex
        }
    }

    function pickColor(propName, currentHex) {
        activeColorProp = propName
        colorDialog.selectedColor = currentHex
        colorDialog.open()
    }

    // 1. Theme Selection Cards (4-segment horizontal color bar, serif name + Light/Dark tag)
    WakaruCard {
        Layout.fillWidth: true
        implicitHeight: presetCol.implicitHeight + Theme.cardPadding * 2

        ColumnLayout {
            id: presetCol
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.spacingSm

            Text {
                text: L10n.t("settings.theme_section")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeSubtitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }

            Text {
                text: L10n.t("settings.theme_section_desc")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                Layout.bottomMargin: Theme.spacingXs
            }

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 3
                columnSpacing: Theme.spacingSm + 2
                rowSpacing: Theme.spacingSm + 2

                Repeater {
                    model: Theme.presetPreviews
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool selected: ThemeEngine.preset === modelData.id

                        Layout.fillWidth: true
                        implicitHeight: presetCardCol.implicitHeight + Theme.spacingSm * 2 + 2
                        radius: Theme.radiusSm
                        color: Theme.bgCanvas
                        border.width: selected ? 2 : Theme.borderWidth
                        border.color: selected ? Theme.accent : (cardHover.containsMouse ? Theme.borderStrong : Theme.border)

                        Behavior on border.color { ColorAnimation { duration: 130 } }

                        MouseArea {
                            id: cardHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: ThemeEngine.applyPreset(modelData.id)
                        }

                        ColumnLayout {
                            id: presetCardCol
                            anchors.fill: parent
                            anchors.margins: Theme.spacingSm
                            spacing: Theme.spacingXs + 2

                            // 4-segment horizontal color strip (signature Bal Washi theme card!)
                            Rectangle {
                                Layout.fillWidth: true
                                height: Theme.swatchSize + 4
                                radius: Theme.radiusXs
                                border.width: Theme.borderWidth
                                border.color: Theme.border
                                clip: true

                                RowLayout {
                                    anchors.fill: parent
                                    spacing: 0
                                    Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; color: modelData.swatch1 }
                                    Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; color: modelData.swatch2 }
                                    Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; color: modelData.swatch3 }
                                    Rectangle { Layout.fillWidth: true; Layout.fillHeight: true; color: modelData.swatch4 }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spacingXs

                                Text {
                                    text: L10n.t(modelData.labelKey)
                                    font.family: Theme.displayFontFamily
                                    font.pixelSize: Theme.fontSizeBody + 1
                                    font.weight: Font.DemiBold
                                    color: Theme.textPrimary
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Text {
                                    text: L10n.t(modelData.modeKey)
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSizeMicro
                                    color: Theme.textMuted
                                }
                            }

                            Text {
                                text: L10n.t(modelData.descKey)
                                font.family: Theme.fontFamily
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

    // 2. Customize Your Theme (3-column clean color pill grid + Save/Reset)
    WakaruCard {
        Layout.fillWidth: true
        implicitHeight: colorCol.implicitHeight + Theme.cardPadding * 2

        ColumnLayout {
            id: colorCol
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.spacingSm

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingSm
                rowSpacing: Theme.spacingSm

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingXs / 2

                    Text {
                        text: L10n.t("settings.colors_section")
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeSubtitle
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }

                    Text {
                        text: L10n.t("settings.colors_section_desc")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }

                RowLayout {
                    Layout.alignment: Theme.isCompact ? Qt.AlignLeft : (Qt.AlignRight | Qt.AlignVCenter)
                    spacing: Theme.spacingSm

                    WakaruButton {
                        text: L10n.t("settings.reset_theme")
                        compact: Theme.isCompact
                        onClicked: ThemeEngine.resetToDefault()
                    }

                    WakaruButton {
                        text: L10n.t("settings.save_theme")
                        primary: true
                        compact: Theme.isCompact
                        onClicked: ThemeEngine.saveToFile()
                    }
                }
            }

            GridLayout {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spacingXs
                columns: Theme.isCompact ? 2 : 3
                columnSpacing: Theme.spacingSm
                rowSpacing: Theme.spacingSm

                Repeater {
                    model: [
                        { prop: "bgCanvas", labelKey: "settings.bg_canvas", val: ThemeEngine.bgCanvas },
                        { prop: "bgCard", labelKey: "settings.bg_card", val: ThemeEngine.bgCard },
                        { prop: "textPrimary", labelKey: "settings.text_primary", val: ThemeEngine.textPrimary },
                        { prop: "accent", labelKey: "settings.accent", val: ThemeEngine.accent },
                        { prop: "accentAi", labelKey: "settings.accent_ai", val: ThemeEngine.accentAi },
                        { prop: "accentSecondary", labelKey: "settings.accent_secondary", val: ThemeEngine.accentSecondary }
                    ]

                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: Theme.spacingXs / 2

                        Text {
                            text: L10n.t(modelData.labelKey)
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeMicro
                            color: Theme.textMuted
                            Layout.fillWidth: true
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: Theme.controlHeight
                            radius: Theme.radiusXs
                            color: Theme.bgCanvas
                            border.width: Theme.borderWidth
                            border.color: Theme.border

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.spacingXs + 2
                                anchors.rightMargin: Theme.spacingXs + 2
                                spacing: Theme.spacingXs + 2

                                Rectangle {
                                    width: Theme.swatchSize
                                    height: Theme.swatchSize
                                    radius: Theme.radiusXs / 2
                                    color: modelData.val
                                    border.width: Theme.borderWidth
                                    border.color: Theme.borderStrong

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.pickColor(modelData.prop, modelData.val)
                                    }
                                }

                                TextInput {
                                    Layout.fillWidth: true
                                    text: modelData.val.toUpperCase()
                                    font.family: Theme.monoFontFamily
                                    font.pixelSize: Theme.fontSizeCaption
                                    color: Theme.textPrimary
                                    selectByMouse: true
                                    verticalAlignment: TextInput.AlignVCenter
                                    onEditingFinished: {
                                        if (modelData.prop === "bgCanvas") ThemeEngine.bgCanvas = text
                                        else if (modelData.prop === "bgCard") ThemeEngine.bgCard = text
                                        else if (modelData.prop === "textPrimary") ThemeEngine.textPrimary = text
                                        else if (modelData.prop === "accent") ThemeEngine.accent = text
                                        else if (modelData.prop === "accentAi") ThemeEngine.accentAi = text
                                        else if (modelData.prop === "accentSecondary") ThemeEngine.accentSecondary = text
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Text {
                visible: ThemeEngine.lastStatus.length > 0
                text: ThemeEngine.lastStatus
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.statusNotice
            }
        }
    }

    // 3. Typography & Layout (hairline-divided Shoin Lounge rows)
    WakaruCard {
        Layout.fillWidth: true
        implicitHeight: typoCol.implicitHeight + Theme.cardPadding * 2

        ColumnLayout {
            id: typoCol
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.spacingSm

            Text {
                text: L10n.t("settings.typography_layout")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeSubtitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }

            Text {
                text: L10n.t("settings.typography_layout_desc")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textMuted
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
            }

            Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingMd
                rowSpacing: Theme.spacingXs
                Text {
                    text: L10n.t("settings.font_family")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                    Layout.fillWidth: true
                }
                WakaruTextField {
                    Layout.fillWidth: Theme.isCompact
                    Layout.preferredWidth: Theme.isCompact ? -1 : Theme.sidebarWidth
                    canvasFill: true
                    text: ThemeEngine.fontFamily
                    onEditingFinished: ThemeEngine.fontFamily = text
                }
            }

            Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingMd
                rowSpacing: Theme.spacingXs
                Text {
                    text: L10n.t("settings.display_font_family")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                    Layout.fillWidth: true
                }
                WakaruTextField {
                    Layout.fillWidth: Theme.isCompact
                    Layout.preferredWidth: Theme.isCompact ? -1 : Theme.sidebarWidth
                    canvasFill: true
                    text: ThemeEngine.displayFontFamily
                    onEditingFinished: ThemeEngine.displayFontFamily = text
                }
            }

            Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingSm
                rowSpacing: Theme.spacingXs
                Text {
                    text: L10n.t("settings.font_size") + " (" + ThemeEngine.baseFontSize + "px)"
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                    Layout.fillWidth: Theme.isCompact
                    Layout.preferredWidth: Theme.isCompact ? -1 : Theme.sidebarWidth * 0.9
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: Theme.spacingXs
                    Slider {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        from: 11; to: 20; stepSize: 1
                        value: ThemeEngine.baseFontSize
                        onMoved: ThemeEngine.baseFontSize = Math.round(value)
                    }
                    WakaruButton { text: "-"; compact: true; onClicked: ThemeEngine.baseFontSize = ThemeEngine.baseFontSize - 1 }
                    WakaruButton { text: "+"; compact: true; onClicked: ThemeEngine.baseFontSize = ThemeEngine.baseFontSize + 1 }
                }
            }

            Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingSm
                rowSpacing: Theme.spacingXs
                Text {
                    text: L10n.t("settings.radius") + " (" + ThemeEngine.cornerRadius + "px)"
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                    Layout.fillWidth: Theme.isCompact
                    Layout.preferredWidth: Theme.isCompact ? -1 : Theme.sidebarWidth * 0.9
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    spacing: Theme.spacingXs
                    Slider {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        from: 0; to: 24; stepSize: 2
                        value: ThemeEngine.cornerRadius
                        onMoved: ThemeEngine.cornerRadius = Math.round(value)
                    }
                    WakaruButton { text: "-"; compact: true; onClicked: ThemeEngine.cornerRadius = ThemeEngine.cornerRadius - 2 }
                    WakaruButton { text: "+"; compact: true; onClicked: ThemeEngine.cornerRadius = ThemeEngine.cornerRadius + 2 }
                }
            }

            Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingSm
                rowSpacing: Theme.spacingXs
                Text {
                    text: L10n.t("settings.density")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeBody
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                    Layout.fillWidth: true
                }
                SegmentedControl {
                    Layout.fillWidth: Theme.isCompact
                    currentId: ThemeEngine.cardDensity
                    options: [
                        { id: "compact", label: L10n.t("settings.density_compact") },
                        { id: "comfortable", label: L10n.t("settings.density_comfortable") },
                        { id: "spacious", label: L10n.t("settings.density_spacious") }
                    ]
                    onSelected: function(id) {
                        ThemeEngine.cardDensity = id
                    }
                }
            }
        }
    }

    // 4. QML / JSON Theme Token Export Card (screenshot 4 bottom card!)
    WakaruCard {
        Layout.fillWidth: true
        implicitHeight: exportCol.implicitHeight + Theme.cardPadding * 2

        ColumnLayout {
            id: exportCol
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.spacingSm

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingSm
                rowSpacing: Theme.spacingSm

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingXs / 2

                    Text {
                        text: L10n.t("settings.token_export")
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Theme.fontSizeSubtitle
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                        Layout.fillWidth: true
                    }

                    Text {
                        text: L10n.t("settings.token_export_desc")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                }

                RowLayout {
                    Layout.fillWidth: Theme.isCompact
                    spacing: Theme.spacingSm

                    SegmentedControl {
                        Layout.fillWidth: Theme.isCompact
                        currentId: root.exportFormat
                        options: [
                            { id: "qml", label: "Theme.qml" },
                            { id: "json", label: "JSON" }
                        ]
                        onSelected: function(id) {
                            root.exportFormat = id
                        }
                    }

                    WakaruButton {
                        text: L10n.t("common.copy")
                        pill: true
                        compact: Theme.isCompact
                        onClicked: ThemeEngine.copyToClipboard(tokenPreview.text)
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: Math.min(tokenPreview.implicitHeight + Theme.spacingMd, 210)
                radius: Theme.radiusSm
                color: Theme.bgCanvas
                border.width: Theme.borderWidth
                border.color: Theme.border
                clip: true

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: Theme.spacingSm

                    TextArea {
                        id: tokenPreview
                        readOnly: true
                        selectByMouse: true
                        background: null
                        font.family: Theme.monoFontFamily
                        font.pixelSize: Theme.fontSizeMicro
                        color: Theme.textSecondary
                        text: {
                            // Bind reactively to ThemeEngine tokens
                            const _dep = ThemeEngine.bgCanvas + ThemeEngine.bgCard + ThemeEngine.accent
                                         + ThemeEngine.accentAi + ThemeEngine.accentSecondary
                                         + ThemeEngine.textPrimary + ThemeEngine.baseFontSize
                                         + ThemeEngine.cornerRadius
                            return root.exportFormat === "qml"
                                   ? ThemeEngine.exportQmlSnippet()
                                   : ThemeEngine.exportJsonString()
                        }
                    }
                }
            }
        }
    }
}
