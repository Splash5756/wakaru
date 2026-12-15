#pragma once

#include "wakaru/db/repositories.hpp"
#include "wakaru/document/document_factory.hpp"
#include "wakaru/document/document_interface.hpp"
#include "wakaru/services/stats_tracker.hpp"

#include <QImage>
#include <QObject>
#include <QQuickImageProvider>
#include <QString>
#include <QVariantList>

#include <memory>
#include <mutex>

namespace wakaru::desktop {

class DocumentReaderBridge final : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool isOpen READ isOpen NOTIFY sessionChanged)
    Q_PROPERTY(qint64 itemId READ itemId NOTIFY sessionChanged)
    Q_PROPERTY(QString seriesKey READ seriesKey NOTIFY sessionChanged)
    Q_PROPERTY(QString title READ title NOTIFY sessionChanged)
    Q_PROPERTY(QString author READ author NOTIFY sessionChanged)
    Q_PROPERTY(QString formatName READ formatName NOTIFY sessionChanged)
    Q_PROPERTY(bool isVisualPdf READ isVisualPdf NOTIFY sessionChanged)
    Q_PROPERTY(bool pdfTextMode READ pdfTextMode WRITE setPdfTextMode NOTIFY viewSettingsChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY sessionChanged)
    Q_PROPERTY(int currentPage READ currentPage NOTIFY pageChanged)
    Q_PROPERTY(QString currentPageText READ currentPageText NOTIFY pageChanged)
    Q_PROPERTY(int sessionId READ sessionId NOTIFY sessionChanged)
    Q_PROPERTY(QVariantList tocItems READ tocItems NOTIFY sessionChanged)

    Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY searchChanged)
    Q_PROPERTY(QVariantList searchMatches READ searchMatches NOTIFY searchChanged)

    // Reading typography & layout preferences
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY viewSettingsChanged)
    Q_PROPERTY(int fontSize READ fontSize WRITE setFontSize NOTIFY viewSettingsChanged)
    Q_PROPERTY(double lineHeight READ lineHeight WRITE setLineHeight NOTIFY viewSettingsChanged)
    Q_PROPERTY(int horizontalMargin READ horizontalMargin WRITE setHorizontalMargin NOTIFY viewSettingsChanged)
    // "theme" | "warm" | "sepia" | "night"
    Q_PROPERTY(QString pageTheme READ pageTheme WRITE setPageTheme NOTIFY viewSettingsChanged)

    Q_PROPERTY(bool focusMode READ focusMode WRITE setFocusMode NOTIFY focusModeChanged)
    Q_PROPERTY(bool isBookmarkedCurrentPage READ isBookmarkedCurrentPage NOTIFY bookmarkChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    DocumentReaderBridge(db::ILibraryRepository& library_repo,
                         db::IProgressRepository& progress_repo,
                         db::IBookmarkRepository& bookmark_repo,
                         document::IDocumentFactory& doc_factory,
                         services::IStatsTracker& stats_tracker,
                         QString prefs_path = {},
                         QObject* parent = nullptr);
    ~DocumentReaderBridge() override;

    [[nodiscard]] bool isOpen() const noexcept { return is_open_; }
    [[nodiscard]] qint64 itemId() const noexcept { return item_id_; }
    [[nodiscard]] QString seriesKey() const { return series_key_; }
    [[nodiscard]] QString title() const { return title_; }
    [[nodiscard]] QString author() const { return author_; }
    [[nodiscard]] QString formatName() const { return format_name_; }
    [[nodiscard]] bool isVisualPdf() const noexcept { return is_visual_pdf_; }
    [[nodiscard]] bool pdfTextMode() const noexcept { return pdf_text_mode_; }
    [[nodiscard]] int pageCount() const noexcept { return page_count_; }
    [[nodiscard]] int currentPage() const noexcept { return current_page_; }
    [[nodiscard]] QString currentPageText() const { return current_page_text_; }
    [[nodiscard]] int sessionId() const noexcept { return session_id_; }
    [[nodiscard]] QVariantList tocItems() const { return toc_items_; }
    [[nodiscard]] QString searchQuery() const { return search_query_; }
    [[nodiscard]] QVariantList searchMatches() const { return search_matches_; }

    [[nodiscard]] QString fontFamily() const { return font_family_; }
    [[nodiscard]] int fontSize() const noexcept { return font_size_; }
    [[nodiscard]] double lineHeight() const noexcept { return line_height_; }
    [[nodiscard]] int horizontalMargin() const noexcept { return horizontal_margin_; }
    [[nodiscard]] QString pageTheme() const { return page_theme_; }
    [[nodiscard]] bool focusMode() const noexcept { return focus_mode_; }
    [[nodiscard]] bool isBookmarkedCurrentPage() const noexcept { return is_bookmarked_current_; }
    [[nodiscard]] QString lastError() const { return last_error_; }

    void setPdfTextMode(bool enabled);
    void setFontFamily(const QString& family);
    void setFontSize(int size);
    void setLineHeight(double lh);
    void setHorizontalMargin(int margin);
    void setPageTheme(const QString& theme);
    void setFocusMode(bool enabled);

    Q_INVOKABLE bool openItem(qint64 item_id, int start_page = -1);
    Q_INVOKABLE void close();
    Q_INVOKABLE void goToPage(int page_index);
    Q_INVOKABLE void nextPage();
    Q_INVOKABLE void prevPage();
    Q_INVOKABLE void search(const QString& query);
    Q_INVOKABLE void clearSearch();
    Q_INVOKABLE void jumpToMatch(int match_index);
    Q_INVOKABLE void toggleFocusMode();
    Q_INVOKABLE bool toggleBookmark();
    Q_INVOKABLE QString pageImageUrl(int page_index, int dpi = 150) const;

    // Thread-safe PDF page rasterizer for DocumentPageImageProvider
    [[nodiscard]] QImage renderPdfPage(int session_id, int page_index, int dpi) const;

signals:
    void sessionChanged();
    void pageChanged();
    void searchChanged();
    void viewSettingsChanged();
    void focusModeChanged();
    void bookmarkChanged();
    void progressUpdated();
    void lastErrorChanged();

private:
    void loadCurrentPageText();
    void persistProgress();
    void refreshBookmarkState();
    void loadPrefs();
    void savePrefs() const;
    void setLastError(const QString& err);

    db::ILibraryRepository& library_repo_;
    db::IProgressRepository& progress_repo_;
    db::IBookmarkRepository& bookmark_repo_;
    document::IDocumentFactory& doc_factory_;
    services::IStatsTracker& stats_tracker_;
    QString prefs_path_;

    mutable std::mutex doc_mutex_;
    std::unique_ptr<document::IDocument> doc_;
    int active_session_id_ = 0;

    bool is_open_ = false;
    qint64 item_id_ = 0;
    QString series_key_;
    QString title_;
    QString author_;
    QString format_name_;
    bool is_visual_pdf_ = false;
    bool pdf_text_mode_ = false;
    int page_count_ = 0;
    int current_page_ = 0;
    QString current_page_text_;
    int session_id_ = 0;
    QVariantList toc_items_;

    QString search_query_;
    QVariantList search_matches_;

    QString font_family_ = QStringLiteral("Serif");
    int font_size_ = 16;
    double line_height_ = 1.65;
    int horizontal_margin_ = 56;
    QString page_theme_ = QStringLiteral("theme");

    bool focus_mode_ = false;
    bool is_bookmarked_current_ = false;
    bool stats_session_owned_ = false;
    QString last_error_;
};

class DocumentPageImageProvider final : public QQuickImageProvider {
public:
    explicit DocumentPageImageProvider(DocumentReaderBridge& bridge);

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    DocumentReaderBridge& bridge_;
};

}  // namespace wakaru::desktop
