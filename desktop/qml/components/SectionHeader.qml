import QtQuick
import QtQuick.Layouts
import Wakaru.Desktop

ColumnLayout {
    id: root
    property string title: ""
    property string subtitle: ""

    spacing: Theme.spacingXs / 2

    Text {
        text: root.title
        font.family: Theme.displayFontFamily
        font.pixelSize: Theme.fontSizeHeading
        font.weight: Font.Medium
        color: Theme.textPrimary
        Layout.fillWidth: true
    }

    Text {
        visible: root.subtitle.length > 0
        text: root.subtitle
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSizeBody
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
    }
}
