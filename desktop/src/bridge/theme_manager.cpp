#include "bridge/theme_manager.hpp"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace wakaru::desktop {

namespace {

QString blend_colors(const QColor& base, const QColor& tint, qreal alpha) {
    const qreal inv = 1.0 - alpha;
    QColor out;
    out.setRed(std::clamp(static_cast<int>(base.red() * inv + tint.red() * alpha), 0, 255));
    out.setGreen(std::clamp(static_cast<int>(base.green() * inv + tint.green() * alpha), 0, 255));
    out.setBlue(std::clamp(static_cast<int>(base.blue() * inv + tint.blue() * alpha), 0, 255));
    return out.name();
}

}  // namespace

ThemeManager::ThemeManager(QString config_path, QObject* parent)
    : QObject(parent), config_path_(std::move(config_path)) {
    applyPreset(QStringLiteral("bal_washi"));
    if (!config_path_.isEmpty() && QFileInfo::exists(config_path_)) {
        (void)loadFromFile(config_path_);
    }
}

void ThemeManager::recomputeDerivedTokens() {
    const QColor canvas(bg_canvas_);
    const QColor card(bg_card_);
    const QColor acc(accent_);
    const QColor ai(accent_ai_);
    const QColor honey(accent_secondary_);
    const bool is_dark = canvas.lightness() < 128;

    // Shoin Lounge: calm, flat warm paper surfaces without loud glossy bars
    bg_gradient_start_ = bg_canvas_;
    bg_gradient_end_ = bg_canvas_;
    glass_surface_ = bg_card_;
    glass_highlight_ = is_dark ? QStringLiteral("#14FFFFFF") : QStringLiteral("#66FFFFFF");
    surface_shadow_ = is_dark ? QStringLiteral("#48000000") : QStringLiteral("#12342A18");
    glass_shadow_ = surface_shadow_;

    accent_hover_ = (is_dark ? acc.lighter(112) : acc.darker(114)).name();
    accent_soft_ = blend_colors(card, acc, is_dark ? 0.22 : 0.13);
    accent_ai_soft_ = blend_colors(card, ai, is_dark ? 0.22 : 0.13);
    accent_secondary_soft_ = blend_colors(card, honey, is_dark ? 0.22 : 0.15);
    border_strong_ = (is_dark ? QColor(border_).lighter(128) : QColor(border_).darker(110)).name();
    QColor sel = acc;
    sel.setAlpha(is_dark ? 78 : 54);
    reader_selection_fill_ = sel.name(QColor::HexArgb);
}

bool ThemeManager::setColorField(QString& field, const QString& value) {
    const QString trimmed = value.trimmed();
    if (!QColor::isValidColorName(trimmed)) {
        return false;
    }
    if (field == trimmed) {
        return false;
    }
    field = trimmed;
    preset_ = QStringLiteral("custom");
    recomputeDerivedTokens();
    emit themeChanged();
    return true;
}

void ThemeManager::setLastStatus(const QString& status) {
    if (last_status_ != status) {
        last_status_ = status;
        emit lastStatusChanged();
    }
}

QVariantList ThemeManager::presetPreviews() const {
    auto make = [](const char* id, const char* labelKey, const char* descKey, const char* modeKey,
                   const char* s1, const char* s2, const char* s3, const char* s4) {
        QVariantMap m;
        m[QStringLiteral("id")] = QString::fromLatin1(id);
        m[QStringLiteral("labelKey")] = QString::fromLatin1(labelKey);
        m[QStringLiteral("descKey")] = QString::fromLatin1(descKey);
        m[QStringLiteral("modeKey")] = QString::fromLatin1(modeKey);
        m[QStringLiteral("swatch1")] = QString::fromLatin1(s1);
        m[QStringLiteral("swatch2")] = QString::fromLatin1(s2);
        m[QStringLiteral("swatch3")] = QString::fromLatin1(s3);
        m[QStringLiteral("swatch4")] = QString::fromLatin1(s4);
        return m;
    };
    return {
        make("bal_washi", "settings.preset_bal_washi", "settings.preset_bal_washi_desc",
             "settings.mode_light", "#F5EFE0", "#C98D26", "#2B7A69", "#2E5E8E"),
        make("gece_bakir", "settings.preset_gece_bakir", "settings.preset_gece_bakir_desc",
             "settings.mode_dark", "#131716", "#DDA547", "#4DA893", "#6DA0CF"),
        make("sumi", "settings.preset_sumi", "settings.preset_sumi_desc",
             "settings.mode_dark", "#141312", "#D9A85B", "#B8864B", "#7E9EB8"),
        make("aizome", "settings.preset_aizome", "settings.preset_aizome_desc",
             "settings.mode_dark", "#10151F", "#E3B866", "#D8A24A", "#71A6D8"),
        make("amoled", "settings.preset_amoled", "settings.preset_amoled_desc",
             "settings.mode_dark", "#000000", "#DDA547", "#4DA893", "#6DA0CF"),
    };
}

void ThemeManager::setBgCanvas(const QString& v) { setColorField(bg_canvas_, v); }
void ThemeManager::setBgSidebar(const QString& v) { setColorField(bg_sidebar_, v); }
void ThemeManager::setBgCard(const QString& v) { setColorField(bg_card_, v); }
void ThemeManager::setBgInput(const QString& v) { setColorField(bg_input_, v); }
void ThemeManager::setAccent(const QString& v) { setColorField(accent_, v); }
void ThemeManager::setAccentHover(const QString& v) { setColorField(accent_hover_, v); }
void ThemeManager::setAccentSoft(const QString& v) { setColorField(accent_soft_, v); }
void ThemeManager::setAccentAi(const QString& v) { setColorField(accent_ai_, v); }
void ThemeManager::setAccentSecondary(const QString& v) { setColorField(accent_secondary_, v); }
void ThemeManager::setTextPrimary(const QString& v) { setColorField(text_primary_, v); }
void ThemeManager::setTextSecondary(const QString& v) { setColorField(text_secondary_, v); }
void ThemeManager::setTextMuted(const QString& v) { setColorField(text_muted_, v); }
void ThemeManager::setTextOnAccent(const QString& v) { setColorField(text_on_accent_, v); }
void ThemeManager::setBorder(const QString& v) { setColorField(border_, v); }
void ThemeManager::setBorderStrong(const QString& v) { setColorField(border_strong_, v); }
void ThemeManager::setStatusNotice(const QString& v) { setColorField(status_notice_, v); }

void ThemeManager::setFontFamily(const QString& v) {
    const QString trimmed = v.trimmed();
    if (trimmed.isEmpty() || font_family_ == trimmed) return;
    font_family_ = trimmed;
    emit themeChanged();
}

void ThemeManager::setDisplayFontFamily(const QString& v) {
    const QString trimmed = v.trimmed();
    if (trimmed.isEmpty() || display_font_family_ == trimmed) return;
    display_font_family_ = trimmed;
    emit themeChanged();
}

void ThemeManager::setBaseFontSize(int v) {
    const int clamped = std::clamp(v, 11, 20);
    if (base_font_size_ == clamped) return;
    base_font_size_ = clamped;
    emit themeChanged();
}

void ThemeManager::setCornerRadius(int v) {
    const int clamped = std::clamp(v, 0, 24);
    if (corner_radius_ == clamped) return;
    corner_radius_ = clamped;
    emit themeChanged();
}

void ThemeManager::setCardDensity(const QString& v) {
    if (v != QStringLiteral("compact") && v != QStringLiteral("comfortable") &&
        v != QStringLiteral("spacious")) {
        return;
    }
    if (card_density_ == v) return;
    card_density_ = v;
    emit themeChanged();
}

void ThemeManager::setCompactLayout(bool compact) {
    if (compact_layout_ == compact) return;
    compact_layout_ = compact;
    emit compactLayoutChanged();
}

void ThemeManager::applyPreset(const QString& preset_name) {
    if (preset_name == QStringLiteral("gece_bakir") || preset_name == QStringLiteral("dark")) {
        // Gece Bakir: Dark Patina + Copper Green & Honey
        preset_ = QStringLiteral("gece_bakir");
        bg_canvas_ = QStringLiteral("#131716");
        bg_sidebar_ = QStringLiteral("#181E1C");
        bg_card_ = QStringLiteral("#1F2624");
        bg_input_ = QStringLiteral("#27302D");
        accent_ = QStringLiteral("#4DA893");
        accent_ai_ = QStringLiteral("#6DA0CF");
        accent_secondary_ = QStringLiteral("#DDA547");
        text_primary_ = QStringLiteral("#F0ECE2");
        text_secondary_ = QStringLiteral("#9FA9A3");
        text_muted_ = QStringLiteral("#6B7670");
        text_on_accent_ = QStringLiteral("#0D1715");
        border_ = QStringLiteral("#2C3633");
        status_notice_ = QStringLiteral("#DDA547");
        recomputeDerivedTokens();
        border_strong_ = QStringLiteral("#42524D");
    } else if (preset_name == QStringLiteral("sumi")) {
        // Sumi: Warm Charcoal & Clay-Ochre (strictly zero red!)
        preset_ = QStringLiteral("sumi");
        bg_canvas_ = QStringLiteral("#141312");
        bg_sidebar_ = QStringLiteral("#1A1917");
        bg_card_ = QStringLiteral("#211F1D");
        bg_input_ = QStringLiteral("#2A2825");
        accent_ = QStringLiteral("#B8864B");
        accent_ai_ = QStringLiteral("#7E9EB8");
        accent_secondary_ = QStringLiteral("#D9A85B");
        text_primary_ = QStringLiteral("#F1EDE6");
        text_secondary_ = QStringLiteral("#A69F95");
        text_muted_ = QStringLiteral("#706A61");
        text_on_accent_ = QStringLiteral("#141312");
        border_ = QStringLiteral("#302D29");
        status_notice_ = QStringLiteral("#D9A85B");
        recomputeDerivedTokens();
        border_strong_ = QStringLiteral("#4A453F");
    } else if (preset_name == QStringLiteral("aizome")) {
        // Aizome: Night Indigo & Brass
        preset_ = QStringLiteral("aizome");
        bg_canvas_ = QStringLiteral("#10151F");
        bg_sidebar_ = QStringLiteral("#151C29");
        bg_card_ = QStringLiteral("#1B2435");
        bg_input_ = QStringLiteral("#243045");
        accent_ = QStringLiteral("#D8A24A");
        accent_ai_ = QStringLiteral("#71A6D8");
        accent_secondary_ = QStringLiteral("#E3B866");
        text_primary_ = QStringLiteral("#EDF1F8");
        text_secondary_ = QStringLiteral("#96A5BC");
        text_muted_ = QStringLiteral("#607089");
        text_on_accent_ = QStringLiteral("#111620");
        border_ = QStringLiteral("#27344A");
        status_notice_ = QStringLiteral("#E3B866");
        recomputeDerivedTokens();
        border_strong_ = QStringLiteral("#415475");
    } else if (preset_name == QStringLiteral("amoled")) {
        // AMOLED: Pure Black + Copper Green & Honey
        preset_ = QStringLiteral("amoled");
        bg_canvas_ = QStringLiteral("#000000");
        bg_sidebar_ = QStringLiteral("#080A09");
        bg_card_ = QStringLiteral("#101312");
        bg_input_ = QStringLiteral("#181C1A");
        accent_ = QStringLiteral("#4DA893");
        accent_ai_ = QStringLiteral("#6DA0CF");
        accent_secondary_ = QStringLiteral("#DDA547");
        text_primary_ = QStringLiteral("#F2EFE8");
        text_secondary_ = QStringLiteral("#9CA39E");
        text_muted_ = QStringLiteral("#676F6A");
        text_on_accent_ = QStringLiteral("#000000");
        border_ = QStringLiteral("#202624");
        status_notice_ = QStringLiteral("#DDA547");
        recomputeDerivedTokens();
        border_strong_ = QStringLiteral("#333C39");
    } else {
        // Default: Bal Washi (Honey Washi + Copper Green + Mineral Blue, zero red)
        preset_ = QStringLiteral("bal_washi");
        bg_canvas_ = QStringLiteral("#F5EFE0");
        bg_sidebar_ = QStringLiteral("#ECE3CE");
        bg_card_ = QStringLiteral("#FBF8F0");
        bg_input_ = QStringLiteral("#FFFFFF");
        accent_ = QStringLiteral("#2B7A69");
        accent_ai_ = QStringLiteral("#2E5E8E");
        accent_secondary_ = QStringLiteral("#C98D26");
        text_primary_ = QStringLiteral("#1F2623");
        text_secondary_ = QStringLiteral("#55615C");
        text_muted_ = QStringLiteral("#858F89");
        text_on_accent_ = QStringLiteral("#FAFDFB");
        border_ = QStringLiteral("#DDD2BA");
        status_notice_ = QStringLiteral("#9B6E1D");
        recomputeDerivedTokens();
        border_strong_ = QStringLiteral("#C7B898");
    }
    emit themeChanged();
}

void ThemeManager::cyclePreset() {
    if (preset_ == QStringLiteral("bal_washi")) {
        applyPreset(QStringLiteral("gece_bakir"));
    } else if (preset_ == QStringLiteral("gece_bakir")) {
        applyPreset(QStringLiteral("sumi"));
    } else if (preset_ == QStringLiteral("sumi")) {
        applyPreset(QStringLiteral("aizome"));
    } else if (preset_ == QStringLiteral("aizome")) {
        applyPreset(QStringLiteral("amoled"));
    } else {
        applyPreset(QStringLiteral("bal_washi"));
    }
}

void ThemeManager::resetToDefault() {
    font_family_ = QStringLiteral("Sans Serif");
    display_font_family_ = QStringLiteral("Serif");
    base_font_size_ = 14;
    corner_radius_ = 12;
    card_density_ = QStringLiteral("comfortable");
    applyPreset(QStringLiteral("bal_washi"));
    setLastStatus(QStringLiteral("Theme reset to Bal Washi default"));
}

QString ThemeManager::exportJsonString() const {
    QJsonObject obj;
    obj[QStringLiteral("preset")] = preset_;
    obj[QStringLiteral("bgCanvas")] = bg_canvas_;
    obj[QStringLiteral("bgSidebar")] = bg_sidebar_;
    obj[QStringLiteral("bgCard")] = bg_card_;
    obj[QStringLiteral("bgInput")] = bg_input_;
    obj[QStringLiteral("accent")] = accent_;
    obj[QStringLiteral("accentHover")] = accent_hover_;
    obj[QStringLiteral("accentSoft")] = accent_soft_;
    obj[QStringLiteral("accentAi")] = accent_ai_;
    obj[QStringLiteral("accentSecondary")] = accent_secondary_;
    obj[QStringLiteral("textPrimary")] = text_primary_;
    obj[QStringLiteral("textSecondary")] = text_secondary_;
    obj[QStringLiteral("textMuted")] = text_muted_;
    obj[QStringLiteral("textOnAccent")] = text_on_accent_;
    obj[QStringLiteral("border")] = border_;
    obj[QStringLiteral("borderStrong")] = border_strong_;
    obj[QStringLiteral("statusNotice")] = status_notice_;
    obj[QStringLiteral("fontFamily")] = font_family_;
    obj[QStringLiteral("displayFontFamily")] = display_font_family_;
    obj[QStringLiteral("baseFontSize")] = base_font_size_;
    obj[QStringLiteral("cornerRadius")] = corner_radius_;
    obj[QStringLiteral("cardDensity")] = card_density_;
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented));
}

QString ThemeManager::exportQmlSnippet() const {
    return QStringLiteral(
               "pragma Singleton\n"
               "import QtQuick\n\n"
               "QtObject {\n"
               "    readonly property color bgCanvas: \"%1\"\n"
               "    readonly property color bgSidebar: \"%2\"\n"
               "    readonly property color bgCard: \"%3\"\n"
               "    readonly property color bgInput: \"%4\"\n"
               "    readonly property color textPrimary: \"%5\"\n"
               "    readonly property color textSecondary: \"%6\"\n"
               "    readonly property color accent: \"%7\"\n"
               "    readonly property color accentAi: \"%8\"\n"
               "    readonly property color accentSecondary: \"%9\"\n"
               "    readonly property color border: \"%10\"\n"
               "    readonly property int baseFontSize: %11\n"
               "    readonly property int cornerRadius: %12\n"
               "}\n")
        .arg(bg_canvas_, bg_sidebar_, bg_card_, bg_input_, text_primary_, text_secondary_, accent_,
             accent_ai_, accent_secondary_, border_)
        .arg(base_font_size_)
        .arg(corner_radius_);
}

void ThemeManager::copyToClipboard(const QString& text) {
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setText(text);
        setLastStatus(QStringLiteral("Copied theme tokens to clipboard"));
    }
}

bool ThemeManager::importJsonString(const QString& json_text) {
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(json_text.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        setLastStatus(QStringLiteral("Invalid theme JSON: ") + err.errorString());
        return false;
    }

    const QJsonObject obj = doc.object();
    auto read_color = [&](const char* key, QString& target) {
        const QString k = QString::fromLatin1(key);
        if (obj.contains(k) && obj[k].isString()) {
            const QString val = obj[k].toString().trimmed();
            if (QColor::isValidColorName(val)) {
                target = val;
            }
        }
    };

    if (obj.contains(QStringLiteral("preset")) && obj[QStringLiteral("preset")].isString()) {
        preset_ = obj[QStringLiteral("preset")].toString();
    }
    read_color("bgCanvas", bg_canvas_);
    read_color("bgSidebar", bg_sidebar_);
    read_color("bgCard", bg_card_);
    read_color("bgInput", bg_input_);
    read_color("accent", accent_);
    read_color("accentHover", accent_hover_);
    read_color("accentSoft", accent_soft_);
    read_color("accentAi", accent_ai_);
    read_color("accentSecondary", accent_secondary_);
    read_color("textPrimary", text_primary_);
    read_color("textSecondary", text_secondary_);
    read_color("textMuted", text_muted_);
    read_color("textOnAccent", text_on_accent_);
    read_color("border", border_);
    read_color("borderStrong", border_strong_);
    read_color("statusNotice", status_notice_);

    if (obj.contains(QStringLiteral("fontFamily")) &&
        obj[QStringLiteral("fontFamily")].isString()) {
        const QString f = obj[QStringLiteral("fontFamily")].toString().trimmed();
        if (!f.isEmpty()) font_family_ = f;
    }
    if (obj.contains(QStringLiteral("displayFontFamily")) &&
        obj[QStringLiteral("displayFontFamily")].isString()) {
        const QString f = obj[QStringLiteral("displayFontFamily")].toString().trimmed();
        if (!f.isEmpty()) display_font_family_ = f;
    }
    if (obj.contains(QStringLiteral("baseFontSize")) &&
        obj[QStringLiteral("baseFontSize")].isDouble()) {
        base_font_size_ = std::clamp(obj[QStringLiteral("baseFontSize")].toInt(), 11, 20);
    }
    if (obj.contains(QStringLiteral("cornerRadius")) &&
        obj[QStringLiteral("cornerRadius")].isDouble()) {
        corner_radius_ = std::clamp(obj[QStringLiteral("cornerRadius")].toInt(), 0, 24);
    }
    if (obj.contains(QStringLiteral("cardDensity")) &&
        obj[QStringLiteral("cardDensity")].isString()) {
        const QString d = obj[QStringLiteral("cardDensity")].toString();
        if (d == QStringLiteral("compact") || d == QStringLiteral("comfortable") ||
            d == QStringLiteral("spacious")) {
            card_density_ = d;
        }
    }

    recomputeDerivedTokens();
    emit themeChanged();
    setLastStatus(QStringLiteral("Theme loaded from JSON"));
    return true;
}

bool ThemeManager::saveToFile(const QString& path) {
    const QString target = path.isEmpty() ? config_path_ : path;
    if (target.isEmpty()) {
        setLastStatus(QStringLiteral("Theme file path is empty"));
        return false;
    }
    QDir().mkpath(QFileInfo(target).absolutePath());
    QFile file(target);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setLastStatus(QStringLiteral("Failed to write theme JSON: ") + target);
        return false;
    }
    file.write(exportJsonString().toUtf8());
    setLastStatus(QStringLiteral("Theme saved: ") + target);
    return true;
}

bool ThemeManager::loadFromFile(const QString& path) {
    const QString target = path.isEmpty() ? config_path_ : path;
    if (target.isEmpty()) return false;
    QFile file(target);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    return importJsonString(QString::fromUtf8(file.readAll()));
}

}  // namespace wakaru::desktop
