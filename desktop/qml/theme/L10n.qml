pragma Singleton

import QtQuick
import Wakaru.Core

QtObject {
    function t(key) {
        // Touch revision so QML bindings re-evaluate reactively when language switches.
        var _rev = I18nEngine.revision
        return I18nEngine.translate(key)
    }

    function shortcut(actionId) {
        var _rev = ShortcutEngine.revision
        return ShortcutEngine.sequenceFor(actionId)
    }
}
