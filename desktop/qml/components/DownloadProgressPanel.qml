import QtQuick
import QtQuick.Layouts
import Wakaru.Core
import Wakaru.Desktop

WakaruCard {
    id: root
    visible: WebSourceBridge.activeDownloads.length > 0
    width: Theme.sidebarWidth * 1.45
    implicitHeight: dlCol.implicitHeight + Theme.spacingMd * 2

    ColumnLayout {
        id: dlCol
        anchors.fill: parent
        anchors.margins: Theme.spacingMd
        spacing: Theme.spacingSm

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingXs

            WakaruSpinner {
                running: WebSourceBridge.activeDownloadCount > 0
                size: Theme.iconSm
            }

            Text {
                text: L10n.t("downloads.title")
                      + (WebSourceBridge.activeDownloadCount > 0
                         ? (" (" + WebSourceBridge.activeDownloadCount + ")")
                         : "")
                font.family: Theme.displayFontFamily
                font.pixelSize: Theme.fontSizeBody
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Layout.fillWidth: true
            }

            WakaruButton {
                iconName: "close"
                subtle: true
                compact: true
                onClicked: WebSourceBridge.clearFinishedDownloads()
            }
        }

        Repeater {
            model: WebSourceBridge.activeDownloads
            delegate: Rectangle {
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: itemCol.implicitHeight + Theme.spacingSm * 2
                radius: Theme.radiusSm
                color: Theme.bgCanvas
                border.width: Theme.borderWidth
                border.color: Theme.border

                ColumnLayout {
                    id: itemCol
                    anchors.fill: parent
                    anchors.margins: Theme.spacingSm
                    spacing: Theme.spacingXs

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingXs

                        Text {
                            text: modelData.title
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSizeCaption
                            font.weight: Font.Medium
                            color: Theme.textPrimary
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            text: modelData.status === "done"
                                  ? "100%"
                                  : (modelData.totalPages > 0
                                     ? (modelData.completedPages + "/" + modelData.totalPages + " · " + modelData.percent + "%")
                                     : modelData.message)
                            font.family: Theme.monoFontFamily
                            font.pixelSize: Theme.fontSizeMicro
                            color: modelData.status === "error" ? Theme.statusNotice : Theme.accent
                        }

                        WakaruButton {
                            visible: modelData.status !== "downloading"
                            iconName: "close"
                            subtle: true
                            compact: true
                            onClicked: WebSourceBridge.dismissDownload(modelData.id)
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: Theme.progressBarHeight
                        radius: Theme.radiusPill
                        color: Theme.border

                        Rectangle {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: parent.width * Math.max(0.0, Math.min(1.0, modelData.percent / 100.0))
                            radius: Theme.radiusPill
                            color: modelData.status === "error" ? Theme.accentSecondary : Theme.accent

                            Behavior on width { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                        }
                    }
                }
            }
        }
    }
}
