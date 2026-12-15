pragma Singleton

import QtQuick
import Wakaru.Core

QtObject {
    // Shoin Lounge & Bal Washi palette tokens (zero hardcoded colors in views/components!)
    readonly property color bgCanvas: ThemeEngine.bgCanvas
    readonly property color bgGradientStart: ThemeEngine.bgGradientStart
    readonly property color bgGradientEnd: ThemeEngine.bgGradientEnd
    readonly property color bgSidebar: ThemeEngine.bgSidebar
    readonly property color bgCard: ThemeEngine.bgCard
    readonly property color bgInput: ThemeEngine.bgInput
    readonly property color glassSurface: ThemeEngine.glassSurface
    readonly property color glassHighlight: ThemeEngine.glassHighlight
    readonly property color glassShadow: ThemeEngine.glassShadow
    readonly property color surfaceShadow: ThemeEngine.surfaceShadow

    readonly property color accent: ThemeEngine.accent
    readonly property color accentHover: ThemeEngine.accentHover
    readonly property color accentSoft: ThemeEngine.accentSoft
    readonly property color accentAi: ThemeEngine.accentAi
    readonly property color accentAiSoft: ThemeEngine.accentAiSoft
    readonly property color accentSecondary: ThemeEngine.accentSecondary
    readonly property color accentSecondarySoft: ThemeEngine.accentSecondarySoft

    readonly property color textPrimary: ThemeEngine.textPrimary
    readonly property color textSecondary: ThemeEngine.textSecondary
    readonly property color textMuted: ThemeEngine.textMuted
    readonly property color textOnAccent: ThemeEngine.textOnAccent
    readonly property color border: ThemeEngine.border
    readonly property color borderStrong: ThemeEngine.borderStrong
    readonly property color statusNotice: ThemeEngine.statusNotice
    readonly property color readerPaperWarm: ThemeEngine.readerPaperWarm
    readonly property color readerPaperSepia: ThemeEngine.readerPaperSepia
    readonly property color readerPaperNight: ThemeEngine.readerPaperNight
    readonly property color readerInkLight: ThemeEngine.readerInkLight
    readonly property color readerInkNight: ThemeEngine.readerInkNight
    readonly property color readerSelectionFill: ThemeEngine.readerSelectionFill

    // Preset preview swatches provided centrally by ThemeEngine
    readonly property var presetPreviews: ThemeEngine.presetPreviews

    // Typography tokens (editorial Serif display + clean Sans UI + Monospace)
    readonly property string fontFamily: ThemeEngine.fontFamily
    readonly property string displayFontFamily: ThemeEngine.displayFontFamily
    readonly property string monoFontFamily: ThemeEngine.monoFontFamily
    readonly property int fontSizeMicro: Math.max(10, ThemeEngine.baseFontSize - 3)
    readonly property int fontSizeCaption: Math.max(11, ThemeEngine.baseFontSize - 2)
    readonly property int fontSizeBody: ThemeEngine.baseFontSize
    readonly property int fontSizeSubtitle: ThemeEngine.baseFontSize + 3
    readonly property int fontSizeTitle: ThemeEngine.baseFontSize + 6
    readonly property int fontSizeHeading: ThemeEngine.baseFontSize + 12

    // Shoin Lounge calm radius tokens
    readonly property int radiusXs: Math.max(0, Math.round(ThemeEngine.cornerRadius * 0.5))
    readonly property int radiusSm: Math.max(0, Math.round(ThemeEngine.cornerRadius * 0.78))
    readonly property int radiusMd: ThemeEngine.cornerRadius
    readonly property int radiusLg: Math.round(ThemeEngine.cornerRadius * 1.45)
    readonly property int radiusPill: 999

    // Density-scaled spacing & geometry tokens
    readonly property real densityFactor: ThemeEngine.cardDensity === "compact"
                                          ? 0.85
                                          : (ThemeEngine.cardDensity === "spacious" ? 1.15 : 1.0)
    readonly property int spacingXs: Math.round(6 * densityFactor)
    readonly property int spacingSm: Math.round(10 * densityFactor)
    readonly property int spacingMd: Math.round(16 * densityFactor)
    readonly property int spacingLg: isCompact ? Math.round(14 * densityFactor) : Math.round(24 * densityFactor)

    readonly property int cardPadding: isCompact ? Math.round(12 * densityFactor) : Math.round(18 * densityFactor)
    readonly property int cardWidth: Math.round(178 * densityFactor)
    readonly property int cardHeight: Math.round(304 * densityFactor)
    readonly property int coverHeight: Math.round(220 * densityFactor)
    readonly property int controlHeight: Math.round(36 * densityFactor)
    readonly property int fabSize: 54
    readonly property int fabSmallSize: 32
    readonly property int logoHeroSize: 44
    readonly property int sidebarWidth: 218
    readonly property int settingsNavWidth: 204
    readonly property int borderWidth: 1
    readonly property int ribbonWidth: 4
    readonly property int swatchSize: 22
    readonly property int switchWidth: 42
    readonly property int switchHeight: 23
    readonly property int progressBarHeight: 4
    readonly property int statsBarHeight: 8
    readonly property int readerBarHeight: 52
    readonly property int translationCardWidth: 340
    readonly property int audioCoverSize: 220
    readonly property int miniPlayerWidth: 340
    readonly property int sliderTrackHeight: 5
    readonly property int sliderHandleSize: 16

    // Reactive layout breakpoint (true on portrait phones / narrow windows < 760dp)
    readonly property bool isCompact: ThemeEngine.compactLayout
    readonly property int bottomNavHeight: 64
    readonly property int mobilePageMargin: 12
    readonly property int compactCardWidth: 146
    readonly property int compactCardHeight: 248

    // Icon sizes
    readonly property int iconSm: 16
    readonly property int iconMd: 18
    readonly property int iconLg: 24

    function hexOf(c) {
        return Qt.color(c).toString().replace("#", "")
    }
}
