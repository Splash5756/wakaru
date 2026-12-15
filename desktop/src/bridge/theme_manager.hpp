#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QVariantList>

namespace wakaru::desktop {

class ThemeManager final : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString preset READ preset NOTIFY themeChanged)
    Q_PROPERTY(QString bgCanvas READ bgCanvas WRITE setBgCanvas NOTIFY themeChanged)
    Q_PROPERTY(QString bgGradientStart READ bgGradientStart NOTIFY themeChanged)
    Q_PROPERTY(QString bgGradientEnd READ bgGradientEnd NOTIFY themeChanged)
    Q_PROPERTY(QString bgSidebar READ bgSidebar WRITE setBgSidebar NOTIFY themeChanged)
    Q_PROPERTY(QString bgCard READ bgCard WRITE setBgCard NOTIFY themeChanged)
    Q_PROPERTY(QString bgInput READ bgInput WRITE setBgInput NOTIFY themeChanged)
    Q_PROPERTY(QString glassSurface READ glassSurface NOTIFY themeChanged)
    Q_PROPERTY(QString glassHighlight READ glassHighlight NOTIFY themeChanged)
    Q_PROPERTY(QString glassShadow READ glassShadow NOTIFY themeChanged)
    Q_PROPERTY(QString surfaceShadow READ surfaceShadow NOTIFY themeChanged)
    Q_PROPERTY(QString accent READ accent WRITE setAccent NOTIFY themeChanged)
    Q_PROPERTY(QString accentHover READ accentHover WRITE setAccentHover NOTIFY themeChanged)
    Q_PROPERTY(QString accentSoft READ accentSoft WRITE setAccentSoft NOTIFY themeChanged)
    Q_PROPERTY(QString accentAi READ accentAi WRITE setAccentAi NOTIFY themeChanged)
    Q_PROPERTY(QString accentAiSoft READ accentAiSoft NOTIFY themeChanged)
    Q_PROPERTY(QString accentSecondary READ accentSecondary WRITE setAccentSecondary NOTIFY themeChanged)
    Q_PROPERTY(QString accentSecondarySoft READ accentSecondarySoft NOTIFY themeChanged)
    Q_PROPERTY(QString textPrimary READ textPrimary WRITE setTextPrimary NOTIFY themeChanged)
    Q_PROPERTY(QString textSecondary READ textSecondary WRITE setTextSecondary NOTIFY themeChanged)
    Q_PROPERTY(QString textMuted READ textMuted WRITE setTextMuted NOTIFY themeChanged)
    Q_PROPERTY(QString textOnAccent READ textOnAccent WRITE setTextOnAccent NOTIFY themeChanged)
    Q_PROPERTY(QString border READ border WRITE setBorder NOTIFY themeChanged)
    Q_PROPERTY(QString borderStrong READ borderStrong WRITE setBorderStrong NOTIFY themeChanged)
    Q_PROPERTY(QString statusNotice READ statusNotice WRITE setStatusNotice NOTIFY themeChanged)
    Q_PROPERTY(QString readerPaperWarm READ readerPaperWarm CONSTANT)
    Q_PROPERTY(QString readerPaperSepia READ readerPaperSepia CONSTANT)
    Q_PROPERTY(QString readerPaperNight READ readerPaperNight CONSTANT)
    Q_PROPERTY(QString readerInkLight READ readerInkLight CONSTANT)
    Q_PROPERTY(QString readerInkNight READ readerInkNight CONSTANT)
    Q_PROPERTY(QString readerSelectionFill READ readerSelectionFill NOTIFY themeChanged)

    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY themeChanged)
    Q_PROPERTY(QString displayFontFamily READ displayFontFamily WRITE setDisplayFontFamily NOTIFY themeChanged)
    Q_PROPERTY(QString monoFontFamily READ monoFontFamily CONSTANT)
    Q_PROPERTY(int baseFontSize READ baseFontSize WRITE setBaseFontSize NOTIFY themeChanged)
    Q_PROPERTY(int cornerRadius READ cornerRadius WRITE setCornerRadius NOTIFY themeChanged)
    Q_PROPERTY(QString cardDensity READ cardDensity WRITE setCardDensity NOTIFY themeChanged)
    Q_PROPERTY(QString configPath READ configPath CONSTANT)
    Q_PROPERTY(QString lastStatus READ lastStatus NOTIFY lastStatusChanged)
    Q_PROPERTY(QVariantList presetPreviews READ presetPreviews CONSTANT)
    Q_PROPERTY(bool compactLayout READ compactLayout WRITE setCompactLayout NOTIFY compactLayoutChanged)

public:
    explicit ThemeManager(QString config_path = {}, QObject* parent = nullptr);

    [[nodiscard]] QString preset() const { return preset_; }
    [[nodiscard]] QString bgCanvas() const { return bg_canvas_; }
    [[nodiscard]] QString bgGradientStart() const { return bg_gradient_start_; }
    [[nodiscard]] QString bgGradientEnd() const { return bg_gradient_end_; }
    [[nodiscard]] QString bgSidebar() const { return bg_sidebar_; }
    [[nodiscard]] QString bgCard() const { return bg_card_; }
    [[nodiscard]] QString bgInput() const { return bg_input_; }
    [[nodiscard]] QString glassSurface() const { return glass_surface_; }
    [[nodiscard]] QString glassHighlight() const { return glass_highlight_; }
    [[nodiscard]] QString glassShadow() const { return glass_shadow_; }
    [[nodiscard]] QString surfaceShadow() const { return surface_shadow_; }
    [[nodiscard]] QString accent() const { return accent_; }
    [[nodiscard]] QString accentHover() const { return accent_hover_; }
    [[nodiscard]] QString accentSoft() const { return accent_soft_; }
    [[nodiscard]] QString accentAi() const { return accent_ai_; }
    [[nodiscard]] QString accentAiSoft() const { return accent_ai_soft_; }
    [[nodiscard]] QString accentSecondary() const { return accent_secondary_; }
    [[nodiscard]] QString accentSecondarySoft() const { return accent_secondary_soft_; }
    [[nodiscard]] QString textPrimary() const { return text_primary_; }
    [[nodiscard]] QString textSecondary() const { return text_secondary_; }
    [[nodiscard]] QString textMuted() const { return text_muted_; }
    [[nodiscard]] QString textOnAccent() const { return text_on_accent_; }
    [[nodiscard]] QString border() const { return border_; }
    [[nodiscard]] QString borderStrong() const { return border_strong_; }
    [[nodiscard]] QString statusNotice() const { return status_notice_; }
    [[nodiscard]] QString readerPaperWarm() const { return QStringLiteral("#FAF4E6"); }
    [[nodiscard]] QString readerPaperSepia() const { return QStringLiteral("#EFE4CC"); }
    [[nodiscard]] QString readerPaperNight() const { return QStringLiteral("#181C1B"); }
    [[nodiscard]] QString readerInkLight() const { return QStringLiteral("#232926"); }
    [[nodiscard]] QString readerInkNight() const { return QStringLiteral("#ECE8DF"); }
    [[nodiscard]] QString readerSelectionFill() const { return reader_selection_fill_; }

    [[nodiscard]] QString fontFamily() const { return font_family_; }
    [[nodiscard]] QString displayFontFamily() const { return display_font_family_; }
    [[nodiscard]] QString monoFontFamily() const { return mono_font_family_; }
    [[nodiscard]] int baseFontSize() const { return base_font_size_; }
    [[nodiscard]] int cornerRadius() const { return corner_radius_; }
    [[nodiscard]] QString cardDensity() const { return card_density_; }
    [[nodiscard]] QString configPath() const { return config_path_; }
    [[nodiscard]] QString lastStatus() const { return last_status_; }
    [[nodiscard]] QVariantList presetPreviews() const;
    [[nodiscard]] bool compactLayout() const noexcept { return compact_layout_; }

    void setBgCanvas(const QString& v);
    void setBgSidebar(const QString& v);
    void setBgCard(const QString& v);
    void setBgInput(const QString& v);
    void setAccent(const QString& v);
    void setAccentHover(const QString& v);
    void setAccentSoft(const QString& v);
    void setAccentAi(const QString& v);
    void setAccentSecondary(const QString& v);
    void setTextPrimary(const QString& v);
    void setTextSecondary(const QString& v);
    void setTextMuted(const QString& v);
    void setTextOnAccent(const QString& v);
    void setBorder(const QString& v);
    void setBorderStrong(const QString& v);
    void setStatusNotice(const QString& v);
    void setFontFamily(const QString& v);
    void setDisplayFontFamily(const QString& v);
    void setBaseFontSize(int v);
    void setCornerRadius(int v);
    void setCardDensity(const QString& v);
    void setCompactLayout(bool compact);

    Q_INVOKABLE void applyPreset(const QString& preset_name);
    Q_INVOKABLE void cyclePreset();
    Q_INVOKABLE void resetToDefault();
    Q_INVOKABLE QString exportJsonString() const;
    Q_INVOKABLE QString exportQmlSnippet() const;
    Q_INVOKABLE void copyToClipboard(const QString& text);
    Q_INVOKABLE bool importJsonString(const QString& json_text);
    Q_INVOKABLE bool saveToFile(const QString& path = {});
    Q_INVOKABLE bool loadFromFile(const QString& path = {});

signals:
    void themeChanged();
    void lastStatusChanged();
    void compactLayoutChanged();

private:
    bool setColorField(QString& field, const QString& value);
    void recomputeDerivedTokens();
    void setLastStatus(const QString& status);

    QString config_path_;
    QString last_status_;
    QString preset_ = QStringLiteral("bal_washi");

    QString bg_canvas_ = QStringLiteral("#F5EFE0");
    QString bg_gradient_start_ = QStringLiteral("#F5EFE0");
    QString bg_gradient_end_ = QStringLiteral("#F5EFE0");
    QString bg_sidebar_ = QStringLiteral("#ECE3CE");
    QString bg_card_ = QStringLiteral("#FBF8F0");
    QString bg_input_ = QStringLiteral("#FFFFFF");
    QString glass_surface_ = QStringLiteral("#FBF8F0");
    QString glass_highlight_ = QStringLiteral("#66FFFFFF");
    QString glass_shadow_ = QStringLiteral("#12342A18");
    QString surface_shadow_ = QStringLiteral("#12342A18");

    QString accent_ = QStringLiteral("#2B7A69");
    QString accent_hover_ = QStringLiteral("#236657");
    QString accent_soft_ = QStringLiteral("#DCE9E3");
    QString accent_ai_ = QStringLiteral("#2E5E8E");
    QString accent_ai_soft_ = QStringLiteral("#DFE8F0");
    QString accent_secondary_ = QStringLiteral("#C98D26");
    QString accent_secondary_soft_ = QStringLiteral("#F5EBD6");

    QString text_primary_ = QStringLiteral("#1F2623");
    QString text_secondary_ = QStringLiteral("#55615C");
    QString text_muted_ = QStringLiteral("#858F89");
    QString text_on_accent_ = QStringLiteral("#FAFDFB");
    QString border_ = QStringLiteral("#DDD2BA");
    QString border_strong_ = QStringLiteral("#C7B898");
    QString status_notice_ = QStringLiteral("#9B6E1D");
    QString reader_selection_fill_ = QStringLiteral("#332B7A69");

    QString font_family_ = QStringLiteral("Sans Serif");
    QString display_font_family_ = QStringLiteral("Serif");
    QString mono_font_family_ = QStringLiteral("Monospace");
    int base_font_size_ = 14;
    int corner_radius_ = 12;
    QString card_density_ = QStringLiteral("comfortable");
    bool compact_layout_ = false;
};

}  // namespace wakaru::desktop
