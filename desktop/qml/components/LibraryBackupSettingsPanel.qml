import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

ColumnLayout {
    id: root
    spacing: Theme.spacingMd

    FileDialog {
        id: exportBackupDialog
        fileMode: FileDialog.SaveFile
        nameFilters: ["SQLite Backup (*.db)", "All files (*)"]
        onAccepted: {
            const p = LibraryBridge.urlToLocalFile(selectedFile)
            if (p.length > 0) {
                backupPathInput.text = p
                StatsBridge.exportBackup(p)
            }
        }
    }

    FileDialog {
        id: importBackupDialog
        fileMode: FileDialog.OpenFile
        nameFilters: ["SQLite Backup (*.db)", "All files (*)"]
        onAccepted: {
            const p = LibraryBridge.urlToLocalFile(selectedFile)
            if (p.length > 0) {
                backupPathInput.text = p
                StatsBridge.importBackup(p)
            }
        }
    }

    // 1. Per-Series Watch Folders
    WakaruCard {
        Layout.fillWidth: true
        implicitHeight: wfCol.implicitHeight + Theme.cardPadding * 2

        ColumnLayout {
            id: wfCol
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.spacingSm

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm
                Text {
                    text: L10n.t("library.watched_folders")
                    font.family: Theme.displayFontFamily
                    font.pixelSize: Theme.fontSizeSubtitle
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                WakaruButton {
                    text: Theme.isCompact ? "" : L10n.t("library.rescan")
                    iconName: "refresh"
                    compact: Theme.isCompact
                    primary: true
                    onClicked: LibraryBridge.rescanAll()
                }
            }

            Text {
                text: L10n.t("library.series_folders_desc")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Text {
                visible: LibraryBridge.seriesFolders.length === 0 && LibraryBridge.watchedFolders.length === 0
                text: L10n.t("library.no_series_folders")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Repeater {
                model: LibraryBridge.seriesFolders
                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: sfRow.implicitHeight + Theme.spacingXs * 2
                    radius: Theme.radiusSm
                    color: Theme.bgCanvas
                    border.width: Theme.borderWidth
                    border.color: Theme.border

                    RowLayout {
                        id: sfRow
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spacingSm
                        anchors.rightMargin: Theme.spacingXs
                        anchors.topMargin: Theme.spacingXs
                        anchors.bottomMargin: Theme.spacingXs
                        spacing: Theme.spacingSm

                        WakaruIcon { name: "folder"; size: Theme.iconSm; tint: Theme.accent }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            spacing: 0

                            Text {
                                text: modelData.title
                                font.family: Theme.displayFontFamily
                                font.pixelSize: Theme.fontSizeBody
                                font.weight: Font.Medium
                                color: Theme.textPrimary
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Text {
                                text: modelData.watchFolder
                                font.family: Theme.monoFontFamily
                                font.pixelSize: Theme.fontSizeMicro
                                color: Theme.textMuted
                                elide: Text.ElideMiddle
                                Layout.fillWidth: true
                            }
                        }

                        WakaruButton {
                            iconName: "refresh"
                            subtle: true
                            compact: true
                            onClicked: LibraryBridge.scanSeriesFolder(modelData.seriesKey)
                        }
                    }
                }
            }

            // Legacy standalone watched folders (shown only if any exist so user can remove them)
            Repeater {
                model: LibraryBridge.watchedFolders
                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: wfRow.implicitHeight + Theme.spacingXs * 2
                    radius: Theme.radiusSm
                    color: Theme.bgCanvas
                    border.width: Theme.borderWidth
                    border.color: Theme.border

                    RowLayout {
                        id: wfRow
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spacingSm
                        anchors.rightMargin: Theme.spacingXs
                        anchors.topMargin: Theme.spacingXs
                        anchors.bottomMargin: Theme.spacingXs
                        spacing: Theme.spacingSm

                        WakaruIcon { name: "folder"; size: Theme.iconSm; tint: Theme.textMuted }
                        Text {
                            text: modelData.path
                            font.family: Theme.monoFontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            color: Theme.textPrimary
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                        WakaruButton {
                            iconName: "trash"
                            subtle: true
                            compact: true
                            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                            onClicked: LibraryBridge.removeWatchedFolder(modelData.path)
                        }
                    }
                }
            }
        }
    }

    // 2. Database Backup & Restore
    WakaruCard {
        Layout.fillWidth: true
        implicitHeight: bkCol.implicitHeight + Theme.cardPadding * 2

        ColumnLayout {
            id: bkCol
            anchors.fill: parent
            anchors.margins: Theme.cardPadding
            spacing: Theme.spacingSm

            Text {
                text: L10n.t("settings.backup_section")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeSubtitle
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }

            Text {
                text: L10n.t("settings.backup_desc")
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            GridLayout {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spacingXs
                columns: Theme.isCompact ? 1 : 2
                columnSpacing: Theme.spacingSm
                rowSpacing: Theme.spacingXs

                WakaruTextField {
                    id: backupPathInput
                    canvasFill: true
                    Layout.fillWidth: true
                    placeholderText: L10n.t("settings.backup_path")
                }

                Flow {
                    Layout.fillWidth: Theme.isCompact
                    spacing: Theme.spacingXs

                    WakaruButton {
                        text: L10n.t("common.browse")
                        iconName: "folder"
                        compact: Theme.isCompact
                        onClicked: exportBackupDialog.open()
                    }
                    WakaruButton {
                        text: L10n.t("settings.export_backup")
                        iconName: "download"
                        primary: true
                        compact: Theme.isCompact
                        onClicked: {
                            if (backupPathInput.text.trim().length > 0) {
                                StatsBridge.exportBackup(backupPathInput.text)
                            } else {
                                exportBackupDialog.open()
                            }
                        }
                    }
                    WakaruButton {
                        text: L10n.t("settings.import_backup")
                        iconName: "upload"
                        compact: Theme.isCompact
                        onClicked: {
                            if (backupPathInput.text.trim().length > 0) {
                                StatsBridge.importBackup(backupPathInput.text)
                            } else {
                                importBackupDialog.open()
                            }
                        }
                    }
                }
            }

            Text {
                visible: StatsBridge.lastStatus.length > 0
                text: StatsBridge.lastStatus
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.statusNotice
            }
        }
    }
}
