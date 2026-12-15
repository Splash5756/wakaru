import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

Popup {
    id: root
    modal: true
    focus: true
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - (Theme.isCompact ? Theme.spacingSm * 2 : Theme.spacingLg * 2) : 700, 700)
    height: Math.min(parent ? parent.height - (Theme.isCompact ? Theme.spacingMd * 2 : Theme.spacingLg * 2) : 660, 660)
    padding: Theme.isCompact ? Theme.spacingMd : (Theme.cardPadding + 4)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    property var itemId: -1
    property string seriesKey: ""
    property string seriesTitle: ""
    property string chapterTitle: ""
    property var pages: []
    property bool sendFullChapterToAi: false

    function openForChapter(id, sKey, sTitle, cTitle) {
        itemId = id
        seriesKey = sKey || ""
        seriesTitle = sTitle || ""
        chapterTitle = cTitle || ""
        sendFullChapterToAi = false
        chapterNameInput.text = chapterTitle
        reloadPages()
        const ctx = TranslationBridge.getSeriesContext("chapter_" + itemId)
        chapterCtxInput.text = ctx.synopsis || ""
        open()
    }

    function reloadPages() {
        if (itemId < 0) {
            pages = []
            return
        }
        pages = LibraryBridge.listChapterPages(itemId)
    }

    Connections {
        target: LibraryBridge
        function onDataChanged() {
            if (root.visible && root.itemId >= 0) {
                root.reloadPages()
            }
        }
    }

    Connections {
        target: TranslationBridge
        function onAiChapterSummaryReady(id, summary) {
            if (id === root.itemId) {
                chapterCtxInput.text = summary
            }
        }
    }

    Overlay.modal: Rectangle { color: Theme.surfaceShadow }

    background: Rectangle {
        color: Theme.bgCard
        radius: Theme.radiusLg
        border.width: Theme.borderWidth
        border.color: Theme.borderStrong
    }

    FileDialog {
        id: addPagesDialog
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Images (*.png *.jpg *.jpeg *.webp *.avif)", "All files (*)"]
        onAccepted: {
            if (selectedFiles.length > 0 && root.itemId >= 0) {
                LibraryBridge.addChapterPages(root.itemId, selectedFiles)
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacingMd

        // Header
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            Text {
                text: L10n.t("chapter_edit.title")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeTitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Layout.fillWidth: true
            }

            WakaruButton {
                iconName: "close"
                subtle: true
                compact: true
                onClicked: root.close()
            }
        }

        // 1. Rename Chapter
        GridLayout {
            Layout.fillWidth: true
            columns: Theme.isCompact ? 1 : 2
            columnSpacing: Theme.spacingSm
            rowSpacing: Theme.spacingXs

            Text {
                text: L10n.t("chapter_edit.name_label")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
                font.weight: Font.Medium
                color: Theme.textPrimary
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                WakaruTextField {
                    id: chapterNameInput
                    Layout.fillWidth: true
                    canvasFill: true
                    onAccepted: {
                        if (LibraryBridge.renameLibraryItem(root.itemId, chapterNameInput.text)) {
                            root.chapterTitle = chapterNameInput.text.trim()
                        }
                    }
                }

                WakaruButton {
                    text: L10n.t("common.save")
                    primary: true
                    compact: Theme.isCompact
                    onClicked: {
                        if (LibraryBridge.renameLibraryItem(root.itemId, chapterNameInput.text)) {
                            root.chapterTitle = chapterNameInput.text.trim()
                        }
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

        // 2. Chapter Context + "Summary with AI" + Lightning Toggle (send full chapter!)
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingXs

            GridLayout {
                Layout.fillWidth: true
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingSm
                rowSpacing: Theme.spacingXs

                Text {
                    text: L10n.t("chapter_edit.context_title")
                    font.family: Theme.displayFontFamily
                    font.pixelSize: Theme.fontSizeSubtitle
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                    Layout.fillWidth: true
                }

                RowLayout {
                    Layout.alignment: Theme.isCompact ? Qt.AlignLeft : (Qt.AlignRight | Qt.AlignVCenter)
                    spacing: Theme.spacingXs

                    WakaruSpinner {
                        running: TranslationBridge.busy
                        size: Theme.iconSm
                    }

                    // Summary with AI (shown when API key is connected!)
                    WakaruButton {
                        visible: TranslationBridge.hasApiConfigured
                        text: L10n.t("ai.summary_btn")
                        iconName: "sparkles"
                        compact: true
                        enabled: !TranslationBridge.busy
                        onClicked: TranslationBridge.summarizeChapterWithAi(
                                       root.seriesTitle,
                                       chapterNameInput.text,
                                       root.itemId,
                                       root.sendFullChapterToAi)
                    }

                    // Lightning toggle next to Summary with AI: send chapter pages/archive directly!
                    Rectangle {
                        visible: TranslationBridge.hasApiConfigured
                        width: Theme.controlHeight
                        height: Theme.controlHeight
                        radius: Theme.radiusSm
                        color: root.sendFullChapterToAi ? Theme.accentSecondary : Theme.bgCanvas
                        border.width: Theme.borderWidth
                        border.color: root.sendFullChapterToAi ? Theme.accentSecondary : Theme.borderStrong

                        Behavior on color { ColorAnimation { duration: 130 } }

                        WakaruIcon {
                            anchors.centerIn: parent
                            name: "zap"
                            size: Theme.iconSm
                            tint: root.sendFullChapterToAi ? Theme.textOnAccent : Theme.textSecondary
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.sendFullChapterToAi = !root.sendFullChapterToAi
                        }
                    }

                    WakaruButton {
                        text: L10n.t("common.save")
                        iconName: "check"
                        compact: true
                        primary: true
                        onClicked: TranslationBridge.upsertSeriesContext(
                                       "chapter_" + root.itemId,
                                       chapterNameInput.text,
                                       chapterCtxInput.text,
                                       "",
                                       "")
                    }
                }
            }

            Text {
                visible: TranslationBridge.hasApiConfigured && root.sendFullChapterToAi
                text: L10n.t("ai.lightning_active_hint")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeMicro
                color: Theme.accentSecondary
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 88
                radius: Theme.radiusSm
                color: Theme.bgCanvas
                border.width: Theme.borderWidth
                border.color: chapterCtxInput.activeFocus ? Theme.accent : Theme.border

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: Theme.spacingXs

                    TextArea {
                        id: chapterCtxInput
                        wrapMode: TextArea.WordWrap
                        selectByMouse: true
                        background: null
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSizeBody
                        color: Theme.textPrimary
                        placeholderTextColor: Theme.textMuted
                        placeholderText: L10n.t("chapter_edit.context_placeholder")
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; height: Theme.borderWidth; color: Theme.border }

        // 3. Manga Pages Manager (Reorder, Add, Delete!)
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            Text {
                text: L10n.t("chapter_edit.pages_title") + " (" + root.pages.length + ")"
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeSubtitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }

            Item { Layout.fillWidth: true }

            WakaruButton {
                text: L10n.t("chapter_edit.add_pages")
                iconName: "plus"
                compact: true
                primary: true
                onClicked: addPagesDialog.open()
            }
        }

        Text {
            visible: root.pages.length === 0
            text: L10n.t("chapter_edit.no_pages")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeCaption
            color: Theme.textMuted
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spacingXs
            clip: true
            model: root.pages

            delegate: Rectangle {
                required property var modelData
                required property int index

                width: ListView.view.width
                height: Theme.controlHeight + Theme.spacingMd
                radius: Theme.radiusSm
                color: Theme.bgCanvas
                border.width: Theme.borderWidth
                border.color: Theme.border

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spacingSm
                    anchors.rightMargin: Theme.spacingXs
                    spacing: Theme.spacingSm

                    Rectangle {
                        width: Theme.controlHeight
                        height: Theme.controlHeight + Theme.spacingXs
                        radius: Theme.radiusXs
                        color: Theme.bgSidebar
                        clip: true

                        Image {
                            anchors.fill: parent
                            source: modelData.previewUrl
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                        }
                    }

                    Text {
                        text: "#" + (index + 1)
                        font.family: Theme.monoFontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textMuted
                    }

                    Text {
                        text: modelData.name
                        font.family: Theme.monoFontFamily
                        font.pixelSize: Theme.fontSizeCaption
                        color: Theme.textPrimary
                        elide: Text.ElideMiddle
                        Layout.fillWidth: true
                    }

                    WakaruButton {
                        iconName: "arrow_up"
                        subtle: true
                        compact: true
                        enabled: index > 0
                        onClicked: LibraryBridge.moveChapterPage(root.itemId, index, index - 1)
                    }

                    WakaruButton {
                        iconName: "arrow_down"
                        subtle: true
                        compact: true
                        enabled: index < root.pages.length - 1
                        onClicked: LibraryBridge.moveChapterPage(root.itemId, index, index + 1)
                    }

                    WakaruButton {
                        iconName: "trash"
                        subtle: true
                        compact: true
                        onClicked: LibraryBridge.removeChapterPage(root.itemId, index)
                    }
                }
            }
        }
    }
}
