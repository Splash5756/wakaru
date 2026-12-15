import QtQuick
import Wakaru.Desktop

Rectangle {
    id: root
    property bool elevated: true

    color: Theme.bgCard
    radius: Theme.radiusMd
    border.width: Theme.borderWidth
    border.color: Theme.border

    // Calm Shoin Lounge ambient shadow (whisper-soft, no glossy glass clutter)
    Rectangle {
        visible: root.elevated
        z: -1
        anchors.fill: parent
        anchors.topMargin: Theme.borderWidth + 1
        anchors.bottomMargin: -(Theme.borderWidth + 1)
        radius: root.radius
        color: Theme.surfaceShadow
    }
}
