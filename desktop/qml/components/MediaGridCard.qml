import QtQuick
import QtQuick.Layouts
import Wakaru.Desktop

Rectangle {
    id: root
    property string title: ""
    property string subtitle: ""
    property string formatTag: ""
    property string badgeText: ""
    property real progressPercent: 0
    property bool showProgress: true
    property bool showEditButton: true
    property string coverUrl: ""
    property string fallbackIcon: "manga"
    signal activated()
    signal editRequested()

    width: Theme.cardWidth
    height: Theme.cardHeight
    radius: Theme.radiusMd
    color: Theme.bgCard
    border.width: Theme.borderWidth
    border.color: hoverHandler.hovered ? Theme.accent : Theme.border

    Behavior on border.color { ColorAnimation { duration: 140 } }

    // Subtle ambient card shadow
    Rectangle {
        z: -1
        anchors.fill: parent
        anchors.topMargin: Theme.borderWidth + 1
        anchors.bottomMargin: -(Theme.borderWidth + 1)
        radius: root.radius
        color: Theme.surfaceShadow
    }

    // HoverHandler covers both card body and floating pencil button without flicker!
    HoverHandler {
        id: hoverHandler
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.activated()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spacingSm
        spacing: Theme.spacingXs

        // Poster Cover Frame inside bordered card (scales smoothly to any mobile/desktop card size)
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radiusSm
            color: Theme.bgSidebar
            border.width: Theme.borderWidth
            border.color: Theme.border
            clip: true

            Image {
                anchors.fill: parent
                visible: root.coverUrl.length > 0
                source: root.coverUrl
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }

            WakaruIcon {
                anchors.centerIn: parent
                visible: root.coverUrl.length === 0
                name: root.fallbackIcon
                size: Theme.iconLg
                tint: Theme.accent
            }

            // Quiet Honey-Gold Pill Badge (shifts left or hides cleanly if pencil button appears)
            Rectangle {
                visible: root.badgeText.length > 0
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.margins: Theme.spacingXs + 1
                radius: Theme.radiusPill
                color: Theme.accentSecondary
                implicitWidth: badgeLbl.implicitWidth + Theme.spacingSm + 2
                implicitHeight: badgeLbl.implicitHeight + Theme.spacingXs / 2

                Text {
                    id: badgeLbl
                    anchors.centerIn: parent
                    text: root.badgeText
                    font.family: Theme.monoFontFamily
                    font.pixelSize: Theme.fontSizeMicro
                    font.weight: Font.Bold
                    color: Theme.textOnAccent
                }
            }
        }

        // Editorial Serif Title
        Text {
            text: root.title
            font.family: Theme.displayFontFamily
            font.pixelSize: Theme.fontSizeBody
            font.weight: Font.DemiBold
            color: Theme.textPrimary
            elide: Text.ElideRight
            Layout.fillWidth: true
        }

        // Metadata on left + Format tag on right
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingXs

            Text {
                text: root.subtitle
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSizeCaption
                color: Theme.textMuted
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            Text {
                visible: root.formatTag.length > 0
                text: root.formatTag
                font.family: Theme.monoFontFamily
                font.pixelSize: Theme.fontSizeMicro
                color: Theme.textMuted
            }
        }

        // Sleek horizontal reading progress bar
        Rectangle {
            visible: root.showProgress
            Layout.fillWidth: true
            height: Theme.progressBarHeight
            radius: Theme.radiusPill
            color: Theme.border

            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: parent.width * Math.max(0.0, Math.min(1.0, root.progressPercent / 100.0))
                radius: Theme.radiusPill
                color: Theme.accent

                Behavior on width { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
            }
        }
    }

    // Hover Pencil Edit Button (always visible & tappable on touch/compact mobile screens!)
    Rectangle {
        id: editBtn
        visible: root.showEditButton
        opacity: (hoverHandler.hovered || Theme.isCompact) ? 1.0 : 0.0
        enabled: hoverHandler.hovered || Theme.isCompact
        z: 10
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: Theme.spacingSm + Theme.spacingXs
        width: Theme.fabSmallSize
        height: Theme.fabSmallSize
        radius: Theme.radiusPill
        color: pencilMouse.containsMouse ? Theme.accent : Theme.bgInput
        border.width: Theme.borderWidth
        border.color: pencilMouse.containsMouse ? Theme.accent : Theme.borderStrong

        Behavior on opacity { NumberAnimation { duration: 140 } }
        Behavior on color { ColorAnimation { duration: 120 } }

        WakaruIcon {
            anchors.centerIn: parent
            name: "pencil"
            size: Theme.iconSm
            tint: pencilMouse.containsMouse ? Theme.textOnAccent : Theme.textPrimary
        }

        MouseArea {
            id: pencilMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: function(mouse) {
                mouse.accepted = true
                root.editRequested()
            }
        }
    }
}
