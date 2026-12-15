import QtQuick
import Wakaru.Desktop

Item {
    id: root
    property string name: "home"
    property int size: Theme.iconMd
    property color tint: Theme.textPrimary
    property bool preserveColors: false

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    Image {
        anchors.fill: parent
        sourceSize.width: Math.max(48, root.size * 3)
        sourceSize.height: Math.max(48, root.size * 3)
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        source: "image://icon/" + root.name + "/" + (root.preserveColors ? "orig" : Theme.hexOf(root.tint))
    }
}
