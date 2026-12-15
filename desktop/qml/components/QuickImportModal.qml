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
    width: Math.min(parent ? parent.width - Theme.spacingLg * 2 : 480, 480)
    padding: Theme.cardPadding + 4
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle {
        color: Theme.surfaceShadow
    }

    background: Rectangle {
        color: Theme.bgInput
        radius: Theme.radiusLg
        border.width: Theme.borderWidth
        border.color: Theme.borderStrong
    }

    FolderDialog {
        id: watchFolderDialog
        onAccepted: {
            const p = LibraryBridge.urlToLocalFile(selectedFolder)
            if (p.length > 0) {
                LibraryBridge.scanWatchedFolder(p, true)
                root.close()
            }
        }
    }

    FileDialog {
        id: importFileDialog
        fileMode: FileDialog.OpenFile
        nameFilters: [
            "Supported Media (*.cbz *.zip *.cbr *.rar *.cb7 *.7z *.cbt *.tar *.pdf *.epub *.docx *.txt *.md *.mp3 *.m4b *.flac *.ogg *.opus)",
            "All files (*)"
        ]
        onAccepted: {
            const p = LibraryBridge.urlToLocalFile(selectedFile)
            if (p.length > 0) {
                LibraryBridge.importManualFile(p)
                root.close()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacingMd

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            Text {
                text: L10n.t("import.title")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeTitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Layout.fillWidth: true
            }

            WakaruButton {
                text: L10n.t("common.close")
                subtle: true
                compact: true
                onClicked: root.close()
            }
        }

        Text {
            text: L10n.t("import.subtitle")
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSizeCaption
            color: Theme.textSecondary
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        // Calm drop-style action sheet for local file or watched folder
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: localCol.implicitHeight + Theme.cardPadding * 2
            radius: Theme.radiusMd
            color: Theme.bgCanvas
            border.width: Theme.borderWidth
            border.color: Theme.borderStrong

            ColumnLayout {
                id: localCol
                anchors.fill: parent
                anchors.margins: Theme.cardPadding
                spacing: Theme.spacingSm

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spacingSm

                    WakaruButton {
                        Layout.fillWidth: true
                        text: L10n.t("import.pick_file")
                        iconName: "plus"
                        primary: true
                        onClicked: importFileDialog.open()
                    }

                    WakaruButton {
                        Layout.fillWidth: true
                        text: L10n.t("import.pick_folder")
                        iconName: "folder"
                        onClicked: watchFolderDialog.open()
                    }
                }

                Text {
                    text: L10n.t("import.formats_hint")
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSizeMicro
                    color: Theme.textMuted
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
            }
        }

        // Quick URL paste -> jumps straight to Web tab & fetches images
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSm

            WakaruTextField {
                id: quickUrlField
                Layout.fillWidth: true
                canvasFill: true
                placeholderText: L10n.t("import.web_placeholder")
                onAccepted: {
                    if (quickUrlField.text.trim().length > 0) {
                        NavModel.setCurrentTabId("web")
                        WebSourceBridge.fetchWebImages(quickUrlField.text.trim())
                        quickUrlField.text = ""
                        root.close()
                    }
                }
            }

            WakaruButton {
                text: L10n.t("import.web_fetch")
                iconName: "web"
                onClicked: {
                    if (quickUrlField.text.trim().length > 0) {
                        NavModel.setCurrentTabId("web")
                        WebSourceBridge.fetchWebImages(quickUrlField.text.trim())
                        quickUrlField.text = ""
                        root.close()
                    }
                }
            }
        }
    }
}
