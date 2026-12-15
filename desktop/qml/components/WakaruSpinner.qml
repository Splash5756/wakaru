import QtQuick
import Wakaru.Desktop

Item {
    id: root
    property bool running: true
    property int size: Theme.iconMd

    width: size
    height: size
    visible: running

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "transparent"
        border.width: 2
        border.color: Theme.accentSoft
    }

    Item {
        anchors.fill: parent
        RotationAnimator on rotation {
            from: 0
            to: 360
            duration: 900
            loops: Animation.Infinite
            running: root.running && root.visible
        }

        Rectangle {
            width: parent.width * 0.42
            height: 2
            radius: Theme.radiusSm
            color: Theme.accent
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
        }
    }
}
