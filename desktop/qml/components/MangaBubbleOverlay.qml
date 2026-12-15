import QtQuick
import Wakaru.Core
import Wakaru.Desktop

// Renders AI coordinate-mapped translated speech bubbles directly on top of a manga page image.
Item {
    id: root
    property var itemId: 0
    property int pageIndex: -1

    // Reactively re-evaluates whenever TranslationBridge updates overlays or switches pages
    readonly property var bubbles: {
        const rev = TranslationBridge.overlayRevision
        if (!TranslationBridge.showOverlaysOnImage || itemId <= 0 || pageIndex < 0 || rev < 0) {
            return []
        }
        return TranslationBridge.pageOverlays(itemId, pageIndex)
    }

    anchors.fill: parent
    visible: TranslationBridge.showOverlaysOnImage && bubbles.length > 0

    Repeater {
        model: root.bubbles
        delegate: Rectangle {
            required property var modelData

            // Normalized [0..1] AI bounding box scaled directly to rendered page dimensions
            x: Math.max(0, (modelData.x || 0) * root.width)
            y: Math.max(0, (modelData.y || 0) * root.height)
            width: Math.max(Theme.controlHeight * 1.4, Math.min(root.width - x, (modelData.w || 0.2) * root.width))
            height: Math.max(Theme.controlHeight, Math.min(root.height - y, (modelData.h || 0.1) * root.height))
            radius: Theme.radiusMd
            color: Theme.bgCard
            border.width: bubbleMa.containsMouse ? Theme.borderWidth + 1 : Theme.borderWidth
            border.color: bubbleMa.containsMouse ? Theme.accent : Theme.borderStrong

            Behavior on border.color { ColorAnimation { duration: 110 } }

            Text {
                anchors.fill: parent
                anchors.margins: Theme.spacingXs / 2
                text: modelData.translation || ""
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeBody
                font.weight: Font.Medium
                fontSizeMode: Text.Fit
                minimumPixelSize: Theme.fontSizeMicro
                color: Theme.textPrimary
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.WordWrap
                elide: Text.ElideRight
            }

            MouseArea {
                id: bubbleMa
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: function(mouse) {
                    mouse.accepted = true
                    TranslationBridge.inspectOverlayBubble(
                        modelData.original || "",
                        modelData.translation || "",
                        modelData.explanation || "")
                }
            }
        }
    }
}
