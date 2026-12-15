#include "bridge/translation_bridge.hpp"

#include "bridge/android_uri_helper.hpp"
#include "bridge/manga_reader_bridge.hpp"

#include "wakaru/core/natural_sort.hpp"
#include "wakaru/media/image_decoder.hpp"
#include "wakaru/translation/api_translators.hpp"

#include <archive.h>
#include <archive_entry.h>
#include <nlohmann/json.hpp>

#include <QBuffer>
#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPainter>
#include <QPen>
#include <QPointer>
#include <QRectF>
#include <QThreadPool>
#include <QVariantMap>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <thread>

namespace wakaru::desktop {

namespace {

// Renders translated speech bubbles directly onto a manga page image with crisp auto-fitted typography.
QImage bake_overlays_onto_image(const QImage& source, const QVariantList& overlays) {
    if (source.isNull() || overlays.isEmpty()) {
        return source;
    }

    QImage out = source.convertToFormat(QImage::Format_ARGB32);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const qreal img_w = static_cast<qreal>(out.width());
    const qreal img_h = static_cast<qreal>(out.height());

    for (const auto& entry : overlays) {
        const QVariantMap m = entry.toMap();
        const QString text = m.value(QStringLiteral("translation")).toString().trimmed();
        if (text.isEmpty()) continue;

        const qreal bx = std::clamp(m.value(QStringLiteral("x")).toDouble(), 0.0, 0.96) * img_w;
        const qreal by = std::clamp(m.value(QStringLiteral("y")).toDouble(), 0.0, 0.96) * img_h;
        const qreal bw = std::max(44.0, std::min(img_w - bx, m.value(QStringLiteral("w")).toDouble() * img_w));
        const qreal bh = std::max(28.0, std::min(img_h - by, m.value(QStringLiteral("h")).toDouble() * img_h));

        const QRectF bubble_rect(bx, by, bw, bh);
        const qreal radius = std::min(14.0, std::min(bw, bh) * 0.22);

        painter.setBrush(QColor(0xFB, 0xF8, 0xF0, 248));
        painter.setPen(QPen(QColor(0xC7, 0xB8, 0x98, 220), std::max(1.0, img_w * 0.0014)));
        painter.drawRoundedRect(bubble_rect, radius, radius);

        const qreal pad = std::max(4.0, std::min(bw, bh) * 0.08);
        const QRectF text_rect = bubble_rect.adjusted(pad, pad, -pad, -pad);

        int chosen_px = std::clamp(static_cast<int>(std::round(std::min(bw, bh) * 0.28)), 11, 42);
        QFont font(QStringLiteral("Sans Serif"));
        font.setWeight(QFont::Medium);
        while (chosen_px > 10) {
            font.setPixelSize(chosen_px);
            QFontMetricsF fm(font);
            const QRectF measured =
                fm.boundingRect(text_rect, Qt::AlignCenter | Qt::TextWordWrap, text);
            if (measured.width() <= text_rect.width() + 2.0 &&
                measured.height() <= text_rect.height() + 2.0) {
                break;
            }
            chosen_px -= 1;
        }
        font.setPixelSize(chosen_px);
        painter.setFont(font);
        painter.setPen(QColor(0x1F, 0x26, 0x23));
        painter.drawText(text_rect, Qt::AlignCenter | Qt::TextWordWrap, text);
    }

    painter.end();
    return out;
}

QImage decode_image_bytes(const std::vector<std::uint8_t>& bytes) {
    QImage img;
    if (!bytes.empty()) {
        if (!img.loadFromData(bytes.data(), static_cast<int>(bytes.size())) || img.isNull()) {
            media::NativeImageDecoder decoder;
            if (auto dec = decoder.decode(bytes); dec.is_ok() && !dec.value().empty()) {
                const auto& rgba = dec.value();
                QImage view(rgba.rgba_pixels.data(),
                            static_cast<int>(rgba.width),
                            static_cast<int>(rgba.height),
                            static_cast<int>(rgba.stride),
                            QImage::Format_RGBA8888);
                img = view.copy();
            }
        }
    }
    return img;
}

}  // namespace

TranslationBridge::TranslationBridge(std::shared_ptr<net::IHttpClient> http_client,
                                     db::ITranslationCacheRepository& cache_repo,
                                     db::ISeriesContextRepository& context_repo,
                                     QString config_path,
                                     db::ILibraryRepository* library_repo,
                                     archive::IArchiveFactory* archive_factory,
                                     SecretStore* secret_store,
                                     services::IStatsTracker* stats_tracker,
                                     QObject* parent)
    : QObject(parent),
      http_client_(std::move(http_client)),
      cache_repo_(cache_repo),
      context_repo_(context_repo),
      config_path_(std::move(config_path)),
      library_repo_(library_repo),
      archive_factory_(archive_factory),
      secret_store_(secret_store),
      stats_tracker_(stats_tracker) {
    if (!config_path_.isEmpty()) {
        overlays_path_ = QFileInfo(config_path_).absolutePath() + QStringLiteral("/page_overlays.json");
    }
    loadConfig();
    loadOverlays();
    loadApiKeyForActiveProvider();
    refresh();
}

void TranslationBridge::loadApiKeyForActiveProvider() {
    if (!secret_store_) return;
    if (provider_ == QStringLiteral("local")) {
        api_key_.clear();
        return;
    }
    api_key_ = secret_store_->get(QStringLiteral("translation.api_key.") + provider_);
}

TranslationBridge::~TranslationBridge() {
    QThreadPool::globalInstance()->waitForDone(2000);
}

void TranslationBridge::setLastStatus(const QString& status) {
    if (last_status_ != status) {
        last_status_ = status;
        emit lastStatusChanged();
    }
}

void TranslationBridge::saveConfig() {
    if (config_path_.isEmpty()) return;
    QJsonObject obj;
    obj[QStringLiteral("provider")] = provider_;
    obj[QStringLiteral("baseUrl")] = base_url_;
    obj[QStringLiteral("selectedModel")] = selected_model_;
    obj[QStringLiteral("localMode")] = local_mode_;
    obj[QStringLiteral("localAllInOneModelPath")] = local_all_in_one_path_;
    obj[QStringLiteral("localOcrModelPath")] = local_ocr_path_;
    obj[QStringLiteral("localTranslatorModelPath")] = local_translator_path_;
    obj[QStringLiteral("experimentalConcurrentAudio")] = experimental_concurrent_audio_;
    obj[QStringLiteral("targetLanguage")] = target_language_;
    obj[QStringLiteral("explainEnabled")] = explain_enabled_;

    QDir().mkpath(QFileInfo(config_path_).absolutePath());
    QFile file(config_path_);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    }
}

void TranslationBridge::loadConfig() {
    if (config_path_.isEmpty() || !QFileInfo::exists(config_path_)) return;
    QFile file(config_path_);
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return;
    const QJsonObject obj = doc.object();
    if (obj.contains(QStringLiteral("provider")) && obj[QStringLiteral("provider")].isString()) {
        provider_ = obj[QStringLiteral("provider")].toString();
    }
    if (obj.contains(QStringLiteral("baseUrl")) && obj[QStringLiteral("baseUrl")].isString()) {
        base_url_ = obj[QStringLiteral("baseUrl")].toString();
    }
    if (obj.contains(QStringLiteral("selectedModel")) &&
        obj[QStringLiteral("selectedModel")].isString()) {
        selected_model_ = obj[QStringLiteral("selectedModel")].toString();
    }
    if (obj.contains(QStringLiteral("localMode")) && obj[QStringLiteral("localMode")].isString()) {
        local_mode_ = obj[QStringLiteral("localMode")].toString();
    }
    if (obj.contains(QStringLiteral("localAllInOneModelPath")) &&
        obj[QStringLiteral("localAllInOneModelPath")].isString()) {
        local_all_in_one_path_ = obj[QStringLiteral("localAllInOneModelPath")].toString();
    }
    if (obj.contains(QStringLiteral("localOcrModelPath")) &&
        obj[QStringLiteral("localOcrModelPath")].isString()) {
        local_ocr_path_ = obj[QStringLiteral("localOcrModelPath")].toString();
    }
    if (obj.contains(QStringLiteral("localTranslatorModelPath")) &&
        obj[QStringLiteral("localTranslatorModelPath")].isString()) {
        local_translator_path_ = obj[QStringLiteral("localTranslatorModelPath")].toString();
    }
    if (obj.contains(QStringLiteral("experimentalConcurrentAudio")) &&
        obj[QStringLiteral("experimentalConcurrentAudio")].isBool()) {
        experimental_concurrent_audio_ = obj[QStringLiteral("experimentalConcurrentAudio")].toBool();
    }
    if (obj.contains(QStringLiteral("targetLanguage")) &&
        obj[QStringLiteral("targetLanguage")].isString()) {
        const QString tl = obj[QStringLiteral("targetLanguage")].toString().trimmed();
        if (!tl.isEmpty()) target_language_ = tl;
    }
    if (obj.contains(QStringLiteral("explainEnabled")) &&
        obj[QStringLiteral("explainEnabled")].isBool()) {
        explain_enabled_ = obj[QStringLiteral("explainEnabled")].toBool();
    }
}

void TranslationBridge::setProvider(const QString& p) {
    const QString norm = p.trimmed().toLower();
    if (norm != QStringLiteral("local") && norm != QStringLiteral("openai") &&
        norm != QStringLiteral("gemini") && norm != QStringLiteral("other")) {
        return;
    }
    if (provider_ == norm) return;
    provider_ = norm;
    loadApiKeyForActiveProvider();
    saveConfig();
    emit configChanged();
}

void TranslationBridge::setApiKey(const QString& key) {
    if (api_key_ == key) return;
    api_key_ = key;
    if (secret_store_ && provider_ != QStringLiteral("local")) {
        (void)secret_store_->set(QStringLiteral("translation.api_key.") + provider_, api_key_.trimmed());
    }
    emit configChanged();
}

void TranslationBridge::setBaseUrl(const QString& url) {
    if (base_url_ == url) return;
    base_url_ = url;
    saveConfig();
    emit configChanged();
}

void TranslationBridge::setSelectedModel(const QString& model) {
    if (selected_model_ == model) return;
    selected_model_ = model;
    saveConfig();
    emit configChanged();
}

void TranslationBridge::setModelSearchFilter(const QString& filter) {
    if (model_search_filter_ == filter) return;
    model_search_filter_ = filter;
    rebuildFilteredModels();
    emit modelsChanged();
}

void TranslationBridge::setLocalMode(const QString& mode) {
    const QString norm = mode.trimmed().toLower();
    if (norm != QStringLiteral("all_in_one") && norm != QStringLiteral("split")) return;
    if (local_mode_ == norm) return;
    local_mode_ = norm;
    saveConfig();
    emit configChanged();
}

void TranslationBridge::setLocalAllInOneModelPath(const QString& path) {
    if (local_all_in_one_path_ == path) return;
    local_all_in_one_path_ = path;
    saveConfig();
    emit configChanged();
}

void TranslationBridge::setLocalOcrModelPath(const QString& path) {
    if (local_ocr_path_ == path) return;
    local_ocr_path_ = path;
    saveConfig();
    emit configChanged();
}

void TranslationBridge::setLocalTranslatorModelPath(const QString& path) {
    if (local_translator_path_ == path) return;
    local_translator_path_ = path;
    saveConfig();
    emit configChanged();
}

void TranslationBridge::setExperimentalConcurrentAudio(bool enabled) {
    if (experimental_concurrent_audio_ == enabled) return;
    experimental_concurrent_audio_ = enabled;
    saveConfig();
    emit configChanged();
}

void TranslationBridge::setTargetLanguage(const QString& lang) {
    const QString trimmed = lang.trimmed().toLower();
    if (trimmed.isEmpty() || target_language_ == trimmed) return;
    target_language_ = trimmed;
    saveConfig();
    emit configChanged();
}

void TranslationBridge::setExplainEnabled(bool enabled) {
    if (explain_enabled_ == enabled) return;
    explain_enabled_ = enabled;
    saveConfig();
    emit configChanged();
}

void TranslationBridge::setShowOverlaysOnImage(bool show) {
    if (show_overlays_on_image_ == show) return;
    show_overlays_on_image_ = show;
    emit overlaysChanged();
}

std::string TranslationBridge::overlayKey(qint64 item_id, int page_index) {
    return std::to_string(item_id) + ":" + std::to_string(page_index);
}

void TranslationBridge::loadOverlays() {
    page_overlays_.clear();
    if (overlays_path_.isEmpty() || !QFileInfo::exists(overlays_path_)) return;
    QFile f(overlays_path_);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) return;
    const QJsonObject root = doc.object();
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (!it.value().isArray()) continue;
        QVariantList list;
        for (const auto& v : it.value().toArray()) {
            if (v.isObject()) {
                list.append(v.toObject().toVariantMap());
            }
        }
        if (!list.isEmpty()) {
            page_overlays_[it.key().toStdString()] = std::move(list);
        }
    }
}

void TranslationBridge::saveOverlays() const {
    if (overlays_path_.isEmpty()) return;
    QJsonObject root;
    for (const auto& [k, list] : page_overlays_) {
        QJsonArray arr;
        for (const auto& item : list) {
            arr.append(QJsonObject::fromVariantMap(item.toMap()));
        }
        root[QString::fromStdString(k)] = arr;
    }
    QDir().mkpath(QFileInfo(overlays_path_).absolutePath());
    QFile f(overlays_path_);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    }
}

QVariantList TranslationBridge::pageOverlays(qint64 item_id, int page_index) const {
    if (item_id <= 0 || page_index < 0) return {};
    const auto it = page_overlays_.find(overlayKey(item_id, page_index));
    if (it == page_overlays_.end()) return {};
    return it->second;
}

void TranslationBridge::inspectOverlayBubble(const QString& original,
                                             const QString& translation,
                                             const QString& explanation) {
    card_visible_ = true;
    card_busy_ = false;
    card_error_.clear();
    card_original_ = original;
    card_translation_ = translation;
    card_explanation_ = explanation;
    emit cardChanged();
}

void TranslationBridge::clearPageOverlays(qint64 item_id, int page_index) {
    if (item_id <= 0 || page_index < 0) return;
    if (page_overlays_.erase(overlayKey(item_id, page_index)) > 0) {
        ++overlay_revision_;
        saveOverlays();
        emit overlaysChanged();
    }
}

void TranslationBridge::translateChapterPages(qint64 item_id, const QString& series_key) {
    if (item_id <= 0) return;
    if (!hasApiConfigured()) {
        card_visible_ = true;
        card_busy_ = false;
        card_error_ = QStringLiteral("Configure an API key in Settings to translate");
        emit cardChanged();
        return;
    }

    int total_pages = 0;
    if (manga_reader_ && manga_reader_->isOpen() && manga_reader_->itemId() == item_id) {
        total_pages = manga_reader_->pageCount();
    } else if (library_repo_ && archive_factory_) {
        if (auto found = library_repo_->find_by_id(item_id);
            found.is_ok() && found.value().has_value()) {
            const std::string p =
                !found.value()->managed_path.empty() &&
                        std::filesystem::exists(found.value()->managed_path)
                    ? found.value()->managed_path
                    : found.value()->source_path;
            if (auto arch = archive_factory_->open(p); arch.is_ok()) {
                if (auto entries = arch.value()->list_image_entries(); entries.is_ok()) {
                    total_pages = static_cast<int>(entries.value().size());
                }
            }
        }
    }

    if (total_pages <= 0) {
        setLastStatus(QStringLiteral("No readable pages found for chapter translation"));
        return;
    }

    chapter_translate_active_ = true;
    chapter_translate_cancelled_ = false;
    chapter_translate_item_id_ = item_id;
    chapter_translate_series_key_ = series_key;
    chapter_translate_done_ = 0;
    chapter_translate_total_ = total_pages;
    emit chapterTranslateChanged();
    setLastStatus(QStringLiteral("Translating chapter (0 / %1)...").arg(total_pages));

    advanceChapterTranslation();
}

void TranslationBridge::cancelChapterTranslation() {
    if (!chapter_translate_active_) return;
    chapter_translate_cancelled_ = true;
    chapter_translate_active_ = false;
    emit chapterTranslateChanged();
    setLastStatus(QStringLiteral("Chapter translation cancelled (%1 / %2)")
                      .arg(chapter_translate_done_)
                      .arg(chapter_translate_total_));
}

void TranslationBridge::advanceChapterTranslation() {
    if (!chapter_translate_active_ || chapter_translate_cancelled_) {
        return;
    }
    if (chapter_translate_done_ >= chapter_translate_total_) {
        chapter_translate_active_ = false;
        emit chapterTranslateChanged();
        setLastStatus(QStringLiteral("Chapter translation finished (%1 pages)")
                          .arg(chapter_translate_total_));
        return;
    }

    const int page_idx = chapter_translate_done_;
    translateMangaRegionForCard(chapter_translate_item_id_, page_idx, 0.0, 0.0, 0.0, 0.0,
                                chapter_translate_series_key_, false);
}

bool TranslationBridge::exportTranslatedPageImage(qint64 item_id,
                                                  int page_index,
                                                  const QUrl& dest_url) {
    QString dest = urlToLocalFile(dest_url).trimmed();
    if (dest.isEmpty() || item_id <= 0 || page_index < 0) {
        setLastStatus(QStringLiteral("Invalid destination path for translated page export"));
        return false;
    }
    const QFileInfo fi(dest);
    const QString ext = fi.suffix().toLower();
    if (ext != QStringLiteral("png") && ext != QStringLiteral("jpg") &&
        ext != QStringLiteral("jpeg") && ext != QStringLiteral("webp")) {
        dest += QStringLiteral(".png");
    }

    QImage page_img;
    if (manga_reader_ && manga_reader_->isOpen() && manga_reader_->itemId() == item_id) {
        page_img = manga_reader_->renderPageImage(manga_reader_->sessionId(), page_index);
    } else if (library_repo_ && archive_factory_) {
        if (auto found = library_repo_->find_by_id(item_id);
            found.is_ok() && found.value().has_value()) {
            const std::string p =
                !found.value()->managed_path.empty() &&
                        std::filesystem::exists(found.value()->managed_path)
                    ? found.value()->managed_path
                    : found.value()->source_path;
            if (auto arch = archive_factory_->open(p); arch.is_ok()) {
                if (auto entries = arch.value()->list_image_entries();
                    entries.is_ok() &&
                    static_cast<std::size_t>(page_index) < entries.value().size()) {
                    if (auto bytes = arch.value()->read_entry(
                            entries.value()[static_cast<std::size_t>(page_index)].path);
                        bytes.is_ok()) {
                        page_img = decode_image_bytes(bytes.value());
                    }
                }
            }
        }
    }

    if (page_img.isNull()) {
        setLastStatus(QStringLiteral("Could not load page image for export"));
        return false;
    }

    const QImage baked = bake_overlays_onto_image(page_img, pageOverlays(item_id, page_index));
    const bool is_content_uri = dest.startsWith(QStringLiteral("content://"), Qt::CaseInsensitive);
    bool saved = false;
    if (is_content_uri) {
        QFile out_file(dest);
        if (out_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            const char* fmt = dest.endsWith(QStringLiteral(".jpg"), Qt::CaseInsensitive) ||
                                      dest.endsWith(QStringLiteral(".jpeg"), Qt::CaseInsensitive)
                                  ? "JPEG"
                                  : "PNG";
            saved = baked.save(&out_file, fmt);
            out_file.close();
        }
    } else {
        QDir().mkpath(QFileInfo(dest).absolutePath());
        saved = baked.save(dest);
    }
    if (!saved) {
        setLastStatus(QStringLiteral("Failed to save translated page: ") + dest);
        return false;
    }

    setLastStatus(QStringLiteral("Saved translated page: ") + QFileInfo(dest).fileName());
    return true;
}

void TranslationBridge::exportTranslatedChapterCbz(qint64 item_id, const QUrl& dest_url) {
    QString dest = urlToLocalFile(dest_url).trimmed();
    if (dest.isEmpty() || item_id <= 0 || !library_repo_ || !archive_factory_) {
        const QString msg = QStringLiteral("Invalid destination path for chapter export");
        setLastStatus(msg);
        emit chapterExportFinished(false, msg);
        return;
    }
    const bool is_content_uri = dest.startsWith(QStringLiteral("content://"), Qt::CaseInsensitive);
    if (!is_content_uri && !dest.endsWith(QStringLiteral(".cbz"), Qt::CaseInsensitive)) {
        dest += QStringLiteral(".cbz");
    }

    auto found = library_repo_->find_by_id(item_id);
    if (!found || !found.value().has_value()) {
        const QString msg = QStringLiteral("Chapter not found in library");
        setLastStatus(msg);
        emit chapterExportFinished(false, msg);
        return;
    }
    const std::string src_path =
        !found.value()->managed_path.empty() && std::filesystem::exists(found.value()->managed_path)
            ? found.value()->managed_path
            : found.value()->source_path;

    std::unordered_map<int, QVariantList> overlays_snapshot;
    const std::string prefix = std::to_string(item_id) + ":";
    for (const auto& [k, list] : page_overlays_) {
        if (k.rfind(prefix, 0) == 0 && !list.isEmpty()) {
            try {
                const int p_idx = std::stoi(k.substr(prefix.size()));
                overlays_snapshot[p_idx] = list;
            } catch (...) {
            }
        }
    }

    active_tasks_.fetch_add(1);
    emit busyChanged();
    setLastStatus(QStringLiteral("Exporting translated chapter CBZ..."));

    QPointer<TranslationBridge> self(this);
    auto* arch_factory = archive_factory_;

    QThreadPool::globalInstance()->start(
        [self, arch_factory, src_path, dest, is_content_uri, overlays_snapshot = std::move(overlays_snapshot)]() {
            bool ok = false;
            QString status_msg;

            auto arch = arch_factory->open(src_path);
            if (!arch) {
                status_msg = QString::fromStdString(arch.error().message);
            } else {
                auto entries_res = arch.value()->list_image_entries();
                if (!entries_res || entries_res.value().empty()) {
                    status_msg = QStringLiteral("No image pages found in chapter");
                } else {
                    const std::filesystem::path write_path =
                        is_content_uri
                            ? (std::filesystem::path(QDir::tempPath().toStdString()) /
                               "wakaru_chapter_export.cbz")
                            : std::filesystem::path(dest.toStdString());
                    if (!is_content_uri) {
                        QDir().mkpath(QFileInfo(dest).absolutePath());
                    }
                    struct archive* out = archive_write_new();
                    if (out && archive_write_set_format_zip(out) == ARCHIVE_OK &&
                        archive_write_open_filename(out, write_path.string().c_str()) == ARCHIVE_OK) {
                        const auto& entries = entries_res.value();
                        int baked_count = 0;
                        bool write_ok = true;

                        for (std::size_t i = 0; i < entries.size(); ++i) {
                            auto raw = arch.value()->read_entry(entries[i].path);
                            if (!raw || raw.value().empty()) continue;

                            QByteArray page_bytes;
                            QString ext = QFileInfo(QString::fromStdString(entries[i].path))
                                              .suffix()
                                              .toLower();
                            if (ext.isEmpty()) ext = QStringLiteral("png");

                            const auto ov_it = overlays_snapshot.find(static_cast<int>(i));
                            if (ov_it != overlays_snapshot.end() && !ov_it->second.isEmpty()) {
                                const QImage decoded = decode_image_bytes(raw.value());
                                if (!decoded.isNull()) {
                                    const QImage baked =
                                        bake_overlays_onto_image(decoded, ov_it->second);
                                    QBuffer buf(&page_bytes);
                                    if (buf.open(QIODevice::WriteOnly) && baked.save(&buf, "PNG")) {
                                        ext = QStringLiteral("png");
                                        ++baked_count;
                                    }
                                }
                            }

                            if (page_bytes.isEmpty()) {
                                page_bytes = QByteArray(
                                    reinterpret_cast<const char*>(raw.value().data()),
                                    static_cast<int>(raw.value().size()));
                            }

                            const std::string entry_name =
                                QStringLiteral("%1.%2")
                                    .arg(static_cast<int>(i + 1), 4, 10, QLatin1Char('0'))
                                    .arg(ext)
                                    .toStdString();

                            struct archive_entry* ae = archive_entry_new();
                            archive_entry_set_pathname(ae, entry_name.c_str());
                            archive_entry_set_size(ae, page_bytes.size());
                            archive_entry_set_filetype(ae, AE_IFREG);
                            archive_entry_set_perm(ae, 0644);
                            if (archive_write_header(out, ae) != ARCHIVE_OK ||
                                archive_write_data(out, page_bytes.constData(),
                                                   static_cast<std::size_t>(page_bytes.size())) < 0) {
                                write_ok = false;
                            }
                            archive_entry_free(ae);
                            if (!write_ok) break;
                        }

                        archive_write_close(out);
                        archive_write_free(out);
                        if (write_ok && is_content_uri) {
                            write_ok = copyLocalFileToTarget(write_path, dest);
                            std::error_code rm_ec;
                            std::filesystem::remove(write_path, rm_ec);
                        }
                        ok = write_ok;
                        status_msg =
                            ok ? QStringLiteral("Exported chapter CBZ (%1 pages, %2 translated): %3")
                                     .arg(entries.size())
                                     .arg(baked_count)
                                     .arg(QFileInfo(dest).fileName())
                               : QStringLiteral("Failed to write translated CBZ archive");
                    } else {
                        if (out) archive_write_free(out);
                        status_msg = QStringLiteral("Failed to create output CBZ file");
                    }
                }
            }

            QMetaObject::invokeMethod(
                self,
                [self, ok, status_msg]() {
                    if (!self) return;
                    const int rem = self->active_tasks_.fetch_sub(1) - 1;
                    if (rem <= 0) self->active_tasks_.store(0);
                    emit self->busyChanged();
                    self->setLastStatus(status_msg);
                    emit self->chapterExportFinished(ok, status_msg);
                },
                Qt::QueuedConnection);
        });
}

void TranslationBridge::storePageOverlays(
    qint64 item_id,
    int page_index,
    const std::vector<translation::TranslatedRegion>& regions,
    const QString& fallback_original,
    const QString& fallback_translation,
    const QString& fallback_explanation,
    const std::optional<std::array<double, 4>>& crop_region) {
    if (item_id <= 0 || page_index < 0) return;

    const std::string key = overlayKey(item_id, page_index);
    QVariantList updated = crop_region.has_value() ? page_overlays_[key] : QVariantList{};

    auto add_bubble = [&](const QString& orig, const QString& trans, const QString& exp, double x,
                          double y, double w, double h) {
        if (trans.trimmed().isEmpty()) return;
        QVariantMap m;
        m[QStringLiteral("original")] = orig;
        m[QStringLiteral("translation")] = trans;
        m[QStringLiteral("explanation")] = exp;
        m[QStringLiteral("x")] = std::clamp(x, 0.0, 0.96);
        m[QStringLiteral("y")] = std::clamp(y, 0.0, 0.96);
        m[QStringLiteral("w")] = std::clamp(w, 0.04, 1.0 - std::clamp(x, 0.0, 0.96));
        m[QStringLiteral("h")] = std::clamp(h, 0.03, 1.0 - std::clamp(y, 0.0, 0.96));
        updated.append(m);
    };

    bool added_any = false;
    for (const auto& reg : regions) {
        if (reg.translated_text.empty()) continue;
        if (reg.has_box) {
            double bx = reg.box_norm[0];
            double by = reg.box_norm[1];
            double bw = reg.box_norm[2];
            double bh = reg.box_norm[3];
            if (crop_region.has_value()) {
                const auto& c = *crop_region;
                bx = c[0] + bx * c[2];
                by = c[1] + by * c[3];
                bw = bw * c[2];
                bh = bh * c[3];
            }
            add_bubble(QString::fromStdString(reg.original_text),
                       QString::fromStdString(reg.translated_text),
                       QString::fromStdString(reg.explanation), bx, by, bw, bh);
            added_any = true;
        } else if (crop_region.has_value()) {
            const auto& c = *crop_region;
            add_bubble(QString::fromStdString(reg.original_text),
                       QString::fromStdString(reg.translated_text),
                       QString::fromStdString(reg.explanation), c[0], c[1], c[2], c[3]);
            added_any = true;
        }
    }

    // If user dragged a specific region and the model returned plain text without box_2d, place it right on the selected box!
    if (!added_any && crop_region.has_value() && !fallback_translation.trimmed().isEmpty()) {
        const auto& c = *crop_region;
        add_bubble(fallback_original, fallback_translation, fallback_explanation, c[0], c[1], c[2],
                   c[3]);
        added_any = true;
    }

    if (added_any || !crop_region.has_value()) {
        page_overlays_[key] = std::move(updated);
        ++overlay_revision_;
        saveOverlays();
        emit overlaysChanged();
    }
}

void TranslationBridge::rebuildFilteredModels() {
    filtered_models_.clear();
    const QString q = model_search_filter_.trimmed().toLower();
    for (const auto& entry : models_) {
        const QVariantMap m = entry.toMap();
        if (q.isEmpty() || m[QStringLiteral("id")].toString().toLower().contains(q) ||
            m[QStringLiteral("displayName")].toString().toLower().contains(q)) {
            filtered_models_.append(entry);
        }
    }
}

void TranslationBridge::refresh() {
    if (auto c = cache_repo_.count(); c.is_ok()) {
        cache_count_ = c.value();
    } else {
        cache_count_ = 0;
    }

    series_contexts_.clear();
    if (auto ctxs = context_repo_.list_all(); ctxs.is_ok()) {
        for (const auto& ctx : ctxs.value()) {
            QVariantMap row;
            row[QStringLiteral("seriesKey")] = QString::fromStdString(ctx.series_key);
            row[QStringLiteral("title")] = QString::fromStdString(ctx.title);
            row[QStringLiteral("synopsis")] = QString::fromStdString(ctx.synopsis);
            row[QStringLiteral("characters")] = QString::fromStdString(ctx.characters);
            row[QStringLiteral("tone")] = QString::fromStdString(ctx.tone);
            series_contexts_.append(row);
        }
    }

    emit dataChanged();
}

void TranslationBridge::fetchModels() {
    (void)cache_repo_.clear();
    refresh();

    if (provider_ == QStringLiteral("local")) {
        setLastStatus(QStringLiteral("Local model configuration active"));
        return;
    }

    translation::ApiProviderConfig cfg;
    cfg.api_key = api_key_.trimmed().toStdString();
    cfg.base_url = (provider_ == QStringLiteral("other")) ? base_url_.trimmed().toStdString() : std::string{};
    cfg.default_model = selected_model_.trimmed().toStdString();
    cfg.provider_name = provider_.toStdString();

    if (cfg.api_key.empty()) {
        setLastStatus(QStringLiteral("Enter an API key to load available models"));
        return;
    }

    active_tasks_.fetch_add(1);
    emit busyChanged();
    setLastStatus(QStringLiteral("Loading models..."));

    QPointer<TranslationBridge> self(this);
    auto client = http_client_;
    const QString prov = provider_;

    QThreadPool::globalInstance()->start([self, client, cfg, prov]() {
        std::unique_ptr<translation::ITranslator> translator;
        if (prov == QStringLiteral("gemini")) {
            translator = std::make_unique<translation::GeminiTranslator>(*client, cfg);
        } else {
            translator = std::make_unique<translation::OpenAiCompatibleTranslator>(*client, cfg);
        }

        auto res = translator->list_models();

        QMetaObject::invokeMethod(
            self,
            [self, res = std::move(res)]() mutable {
                if (!self) return;
                const int rem = self->active_tasks_.fetch_sub(1) - 1;
                if (rem <= 0) self->active_tasks_.store(0);
                emit self->busyChanged();

                if (!res) {
                    self->setLastStatus(QString::fromStdString(res.error().message));
                    return;
                }

                self->models_.clear();
                for (const auto& m : res.value()) {
                    QVariantMap row;
                    row[QStringLiteral("id")] = QString::fromStdString(m.id);
                    row[QStringLiteral("displayName")] = QString::fromStdString(m.display_name);
                    row[QStringLiteral("supportsVision")] = m.supports_vision;
                    self->models_.append(row);
                }

                if (!self->models_.isEmpty() && self->selected_model_.isEmpty()) {
                    self->selected_model_ =
                        self->models_.first().toMap()[QStringLiteral("id")].toString();
                    self->saveConfig();
                    emit self->configChanged();
                }

                self->rebuildFilteredModels();
                emit self->modelsChanged();
                self->setLastStatus(
                    QStringLiteral("Loaded %1 model(s)").arg(self->models_.size()));
            },
            Qt::QueuedConnection);
    });
}

void TranslationBridge::waitForIdle(int timeout_ms) {
    QElapsedTimer timer;
    timer.start();
    while (active_tasks_.load() > 0 && timer.elapsed() < timeout_ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

bool TranslationBridge::clearCache() {
    auto res = cache_repo_.clear();
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    refresh();
    setLastStatus(QStringLiteral("Translation cache cleared"));
    return true;
}

QVariantMap TranslationBridge::getSeriesContext(const QString& series_key) const {
    QVariantMap out;
    out[QStringLiteral("seriesKey")] = series_key.trimmed();
    out[QStringLiteral("title")] = QString{};
    out[QStringLiteral("synopsis")] = QString{};
    out[QStringLiteral("characters")] = QString{};
    out[QStringLiteral("tone")] = QString{};

    if (series_key.trimmed().isEmpty()) return out;
    if (auto found = context_repo_.find(series_key.trimmed().toStdString());
        found.is_ok() && found.value().has_value()) {
        const auto& c = *found.value();
        out[QStringLiteral("title")] = QString::fromStdString(c.title);
        out[QStringLiteral("synopsis")] = QString::fromStdString(c.synopsis);
        out[QStringLiteral("characters")] = QString::fromStdString(c.characters);
        out[QStringLiteral("tone")] = QString::fromStdString(c.tone);
    }
    return out;
}

bool TranslationBridge::upsertSeriesContext(const QString& series_key,
                                            const QString& title,
                                            const QString& synopsis,
                                            const QString& characters,
                                            const QString& tone) {
    SeriesContext ctx;
    ctx.series_key = series_key.trimmed().toStdString();
    ctx.title = title.trimmed().toStdString();
    ctx.synopsis = synopsis.trimmed().toStdString();
    ctx.characters = characters.trimmed().toStdString();
    ctx.tone = tone.trimmed().toStdString();
    auto res = context_repo_.upsert(std::move(ctx));
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    refresh();
    setLastStatus(QStringLiteral("Series context saved: ") + series_key.trimmed());
    return true;
}

bool TranslationBridge::removeSeriesContext(const QString& series_key) {
    auto res = context_repo_.remove(series_key.trimmed().toStdString());
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    refresh();
    setLastStatus(QStringLiteral("Series context removed"));
    return res.value();
}

QString TranslationBridge::urlToLocalFile(const QUrl& url) const {
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

std::optional<SeriesContext> TranslationBridge::resolveCombinedContext(const QString& series_key,
                                                                       qint64 item_id) const {
    std::optional<SeriesContext> combined;
    if (!series_key.trimmed().isEmpty()) {
        if (auto found = context_repo_.find(series_key.trimmed().toStdString());
            found.is_ok() && found.value().has_value()) {
            combined = *found.value();
        }
    }
    if (item_id > 0) {
        const std::string ch_key = "chapter_" + std::to_string(item_id);
        if (auto ch_found = context_repo_.find(ch_key);
            ch_found.is_ok() && ch_found.value().has_value()) {
            if (!combined.has_value()) {
                combined = *ch_found.value();
            } else if (!ch_found.value()->synopsis.empty()) {
                if (!combined->synopsis.empty()) combined->synopsis += "\nChapter context: ";
                combined->synopsis += ch_found.value()->synopsis;
            }
        }
    }
    return combined;
}

void TranslationBridge::translateTextForCard(const QString& text,
                                             const QString& series_key,
                                             qint64 item_id,
                                             bool bypass_cache) {
    const QString cleaned = text.trimmed();
    if (cleaned.isEmpty()) return;

    translation::TranslationRequest req;
    req.text = cleaned.toStdString();
    req.source_lang = "auto";
    req.target_lang = target_language_.toStdString();
    req.model = selected_model_.trimmed().toStdString();
    req.series_key = series_key.trimmed().toStdString();
    req.series_context = resolveCombinedContext(series_key, item_id);
    req.include_explanation = explain_enabled_;
    req.bypass_cache = bypass_cache;

    last_card_series_key_ = series_key;
    last_card_item_id_ = item_id;
    last_card_page_index_ = -1;
    last_card_crop_region_.reset();
    last_card_request_ = req;

    card_original_ = cleaned;
    dispatchCardTranslation(std::move(req), bypass_cache, 0, -1, std::nullopt);
}

void TranslationBridge::translateMangaRegionForCard(qint64 item_id,
                                                    int page_index,
                                                    double x_norm,
                                                    double y_norm,
                                                    double w_norm,
                                                    double h_norm,
                                                    const QString& series_key,
                                                    bool bypass_cache) {
    std::vector<std::uint8_t> png_bytes;
    if (manga_reader_ && manga_reader_->isOpen() && manga_reader_->itemId() == item_id) {
        png_bytes = manga_reader_->extractRegionPngBytes(page_index, x_norm, y_norm, w_norm, h_norm);
    } else if (library_repo_ && archive_factory_) {
        if (auto found = library_repo_->find_by_id(item_id);
            found.is_ok() && found.value().has_value()) {
            if (auto arch = archive_factory_->open(found.value()->source_path); arch.is_ok()) {
                if (auto entries = arch.value()->list_image_entries();
                    entries.is_ok() && page_index >= 0 &&
                    static_cast<std::size_t>(page_index) < entries.value().size()) {
                    if (auto bytes = arch.value()->read_entry(
                            entries.value()[static_cast<std::size_t>(page_index)].path);
                        bytes.is_ok()) {
                        png_bytes = std::move(bytes.value());
                    }
                }
            }
        }
    }

    if (png_bytes.empty()) {
        card_visible_ = true;
        card_busy_ = false;
        card_error_ = QStringLiteral("Could not capture manga page region for translation");
        emit cardChanged();
        return;
    }

    translation::ImagePayload img;
    img.bytes = std::move(png_bytes);
    img.mime_type = "image/png";
    std::optional<std::array<double, 4>> crop_region;
    if (w_norm > 0.01 && h_norm > 0.01) {
        crop_region = std::array<double, 4>{x_norm, y_norm, w_norm, h_norm};
        img.region_norm = crop_region;
    }

    translation::TranslationRequest req;
    req.image = std::move(img);
    req.source_lang = "auto";
    req.target_lang = target_language_.toStdString();
    req.model = selected_model_.trimmed().toStdString();
    req.series_key = series_key.trimmed().toStdString();
    req.series_context = resolveCombinedContext(series_key, item_id);
    req.include_explanation = explain_enabled_;
    req.bypass_cache = bypass_cache;

    last_card_series_key_ = series_key;
    last_card_item_id_ = item_id;
    last_card_page_index_ = page_index;
    last_card_crop_region_ = crop_region;
    last_card_request_ = req;

    card_original_ = crop_region.has_value()
                         ? QStringLiteral("Page %1 (Selected Region)").arg(page_index + 1)
                         : QStringLiteral("Page %1 (Full Page)").arg(page_index + 1);
    dispatchCardTranslation(std::move(req), bypass_cache, item_id, page_index, crop_region);
}

void TranslationBridge::retranslateCard() {
    if (!last_card_request_.has_value()) return;
    translation::TranslationRequest req = *last_card_request_;
    req.target_lang = target_language_.toStdString();
    req.model = selected_model_.trimmed().toStdString();
    req.series_context = resolveCombinedContext(last_card_series_key_, last_card_item_id_);
    req.include_explanation = explain_enabled_;
    req.bypass_cache = true;
    last_card_request_ = req;
    dispatchCardTranslation(std::move(req), true, last_card_item_id_, last_card_page_index_,
                            last_card_crop_region_);
}

void TranslationBridge::dispatchCardTranslation(translation::TranslationRequest req,
                                                bool bypass_cache,
                                                qint64 overlay_item_id,
                                                int overlay_page_index,
                                                std::optional<std::array<double, 4>> crop_region) {
    card_visible_ = true;
    card_error_.clear();

    const std::string content_hash = req.compute_content_hash();
    const std::string ctx_hash =
        translation::compute_context_hash(req.series_context, req.include_explanation);

    // 1. Check SQLite translation_cache first on main thread — zero API calls on cache hit!
    if (!bypass_cache) {
        if (auto cached = cache_repo_.find(content_hash, req.source_lang, req.target_lang, ctx_hash);
            cached.is_ok() && cached.value().has_value()) {
            const auto& entry = *cached.value();
            card_busy_ = false;

            // Self-heal any previously cached raw JSON array/object response cleanly!
            QString orig_q = QString::fromStdString(entry.source_text);
            QString trans_q = QString::fromStdString(entry.translated_text);
            QString exp_q = QString::fromStdString(entry.explanation);
            const QString trimmed_t = trans_q.trimmed();
            if (trimmed_t.startsWith('[') || trimmed_t.startsWith('{')) {
                const auto parsed = translation::parse_llm_translation_output(
                    entry.translated_text, entry.source_text, entry.provider, entry.model);
                if (!parsed.original_text.empty()) orig_q = QString::fromStdString(parsed.original_text);
                trans_q = QString::fromStdString(parsed.translated_text);
                if (!parsed.explanation.empty()) exp_q = QString::fromStdString(parsed.explanation);
                if (!parsed.regions.empty() && overlay_item_id > 0 && overlay_page_index >= 0) {
                    storePageOverlays(overlay_item_id, overlay_page_index, parsed.regions, orig_q,
                                      trans_q, exp_q, crop_region);
                }
            } else if (crop_region.has_value() && overlay_item_id > 0 && overlay_page_index >= 0 &&
                       pageOverlays(overlay_item_id, overlay_page_index).isEmpty()) {
                storePageOverlays(overlay_item_id, overlay_page_index, {}, orig_q, trans_q, exp_q,
                                  crop_region);
            }

            if (!orig_q.isEmpty()) card_original_ = orig_q;
            card_translation_ = trans_q;
            card_explanation_ = exp_q;
            card_provider_ = QString::fromStdString(entry.provider);
            card_model_ = QString::fromStdString(entry.model);
            card_from_cache_ = true;
            emit cardChanged();

            if (chapter_translate_active_ && overlay_item_id == chapter_translate_item_id_) {
                ++chapter_translate_done_;
                emit chapterTranslateChanged();
                setLastStatus(QStringLiteral("Translating chapter (%1 / %2)...")
                                  .arg(chapter_translate_done_)
                                  .arg(chapter_translate_total_));
                QMetaObject::invokeMethod(this, &TranslationBridge::advanceChapterTranslation,
                                          Qt::QueuedConnection);
            }
            return;
        }
    }

    if (!hasApiConfigured()) {
        card_busy_ = false;
        card_translation_.clear();
        card_explanation_.clear();
        card_from_cache_ = false;
        card_error_ = QStringLiteral("Configure an API key in Settings to translate");
        emit cardChanged();
        return;
    }

    translation::ApiProviderConfig cfg;
    cfg.api_key = api_key_.trimmed().toStdString();
    cfg.base_url =
        (provider_ == QStringLiteral("other")) ? base_url_.trimmed().toStdString() : std::string{};
    cfg.default_model = selected_model_.trimmed().toStdString();
    cfg.provider_name = provider_.toStdString();

    card_busy_ = true;
    card_translation_.clear();
    card_explanation_.clear();
    card_from_cache_ = false;
    emit cardChanged();

    active_tasks_.fetch_add(1);
    emit busyChanged();

    QPointer<TranslationBridge> self(this);
    auto client = http_client_;
    const QString prov = provider_;

    QThreadPool::globalInstance()->start([self, client, cfg, prov, req = std::move(req),
                                          content_hash, ctx_hash, overlay_item_id,
                                          overlay_page_index, crop_region]() {
        std::unique_ptr<translation::ITranslator> translator;
        if (prov == QStringLiteral("gemini")) {
            translator = std::make_unique<translation::GeminiTranslator>(*client, cfg);
        } else {
            translator = std::make_unique<translation::OpenAiCompatibleTranslator>(*client, cfg);
        }

        auto res = translator->translate(req);

        QMetaObject::invokeMethod(
            self,
            [self, res = std::move(res), req, content_hash, ctx_hash, overlay_item_id,
             overlay_page_index, crop_region]() mutable {
                if (!self) return;
                const int rem = self->active_tasks_.fetch_sub(1) - 1;
                if (rem <= 0) self->active_tasks_.store(0);
                emit self->busyChanged();

                self->card_busy_ = false;
                if (!res) {
                    self->card_error_ = QString::fromStdString(res.error().message);
                    emit self->cardChanged();
                    if (self->chapter_translate_active_ &&
                        overlay_item_id == self->chapter_translate_item_id_) {
                        self->chapter_translate_active_ = false;
                        emit self->chapterTranslateChanged();
                        self->setLastStatus(self->card_error_);
                    }
                    return;
                }

                const auto& tr = res.value();
                if (!tr.original_text.empty()) {
                    self->card_original_ = QString::fromStdString(tr.original_text);
                }
                self->card_translation_ = QString::fromStdString(tr.translated_text);
                self->card_explanation_ = QString::fromStdString(tr.explanation);
                self->card_provider_ = QString::fromStdString(tr.provider);
                self->card_model_ = QString::fromStdString(tr.model);
                self->card_from_cache_ = false;
                self->card_error_.clear();

                // Paint coordinate-mapped speech bubbles directly onto the manga page!
                if (overlay_item_id > 0 && overlay_page_index >= 0) {
                    self->storePageOverlays(overlay_item_id, overlay_page_index, tr.regions,
                                            self->card_original_, self->card_translation_,
                                            self->card_explanation_, crop_region);
                }

                // Store into SQLite translation_cache on main thread
                TranslationCacheEntry cache_entry;
                cache_entry.source_hash = content_hash;
                cache_entry.source_text = tr.original_text.empty() ? req.text : tr.original_text;
                cache_entry.translated_text = tr.translated_text;
                cache_entry.explanation = tr.explanation;
                cache_entry.source_lang = req.source_lang;
                cache_entry.target_lang = req.target_lang;
                cache_entry.provider = tr.provider;
                cache_entry.model = tr.model;
                cache_entry.context_hash = ctx_hash;
                (void)self->cache_repo_.put(std::move(cache_entry));

                if (self->stats_tracker_ && self->stats_tracker_->has_active_session()) {
                    const int words = std::max(
                        1, static_cast<int>(
                               self->card_translation_.split(QLatin1Char(' '), Qt::SkipEmptyParts)
                                   .size()));
                    self->stats_tracker_->record_words_translated(words);
                }

                self->refresh();
                emit self->cardChanged();

                if (self->chapter_translate_active_ &&
                    overlay_item_id == self->chapter_translate_item_id_) {
                    ++self->chapter_translate_done_;
                    emit self->chapterTranslateChanged();
                    self->setLastStatus(QStringLiteral("Translating chapter (%1 / %2)...")
                                            .arg(self->chapter_translate_done_)
                                            .arg(self->chapter_translate_total_));
                    self->advanceChapterTranslation();
                }
            },
            Qt::QueuedConnection);
    });
}

void TranslationBridge::closeTranslationCard() {
    if (!card_visible_) return;
    card_visible_ = false;
    emit cardChanged();
}

void TranslationBridge::copyTranslationToClipboard() {
    if (card_translation_.isEmpty()) return;
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setText(card_translation_);
        setLastStatus(QStringLiteral("Translation copied to clipboard"));
    }
}

void TranslationBridge::summarizeSeriesWithAi(const QString& series_key,
                                              const QString& series_title) {
    if (!hasApiConfigured()) {
        setLastStatus(QStringLiteral("Configure an API key in Settings to use Summary with AI"));
        return;
    }

    translation::ApiProviderConfig cfg;
    cfg.api_key = api_key_.trimmed().toStdString();
    cfg.base_url = (provider_ == QStringLiteral("other")) ? base_url_.trimmed().toStdString() : std::string{};
    cfg.default_model = selected_model_.trimmed().toStdString();
    cfg.provider_name = provider_.toStdString();

    active_tasks_.fetch_add(1);
    emit busyChanged();
    setLastStatus(QStringLiteral("Generating series context with AI..."));

    QPointer<TranslationBridge> self(this);
    auto client = http_client_;
    const QString prov = provider_;

    QThreadPool::globalInstance()->start([self, client, cfg, prov, series_key, series_title]() {
        std::unique_ptr<translation::ITranslator> translator;
        if (prov == QStringLiteral("gemini")) {
            translator = std::make_unique<translation::GeminiTranslator>(*client, cfg);
        } else {
            translator = std::make_unique<translation::OpenAiCompatibleTranslator>(*client, cfg);
        }

        translation::TranslationRequest req;
        req.model = cfg.default_model;
        req.source_lang = "auto";
        req.target_lang = "en";
        req.bypass_cache = true;
        req.text =
            "You are a concise manga/book translation context assistant. "
            "Respond ONLY with a valid JSON object containing three short string keys: "
            "\"synopsis\", \"characters\", and \"tone\".\n"
            "Provide translation context for the series titled: \"" +
            series_title.trimmed().toStdString() +
            "\". Keep synopsis under 2 sentences, list key character names/honorifics in characters, "
            "and summarize style/mood in tone.";

        auto res = translator->translate(req);

        QMetaObject::invokeMethod(
            self,
            [self, res = std::move(res), series_key]() mutable {
                if (!self) return;
                const int rem = self->active_tasks_.fetch_sub(1) - 1;
                if (rem <= 0) self->active_tasks_.store(0);
                emit self->busyChanged();

                if (!res) {
                    self->setLastStatus(QString::fromStdString(res.error().message));
                    return;
                }

                QString raw = QString::fromStdString(res.value().translated_text).trimmed();
                QString synopsis = raw;
                QString characters;
                QString tone;

                const int first_brace = raw.indexOf('{');
                const int last_brace = raw.lastIndexOf('}');
                if (first_brace >= 0 && last_brace > first_brace) {
                    try {
                        const auto j = nlohmann::json::parse(
                            raw.mid(first_brace, last_brace - first_brace + 1).toStdString());
                        if (j.is_object()) {
                            if (j.contains("synopsis") && j["synopsis"].is_string()) {
                                synopsis = QString::fromStdString(j["synopsis"].get<std::string>());
                            }
                            if (j.contains("characters") && j["characters"].is_string()) {
                                characters = QString::fromStdString(j["characters"].get<std::string>());
                            }
                            if (j.contains("tone") && j["tone"].is_string()) {
                                tone = QString::fromStdString(j["tone"].get<std::string>());
                            }
                        }
                    } catch (...) {
                    }
                }

                self->setLastStatus(QStringLiteral("Series summary generated with AI"));
                emit self->aiSeriesSummaryReady(series_key, synopsis, characters, tone);
            },
            Qt::QueuedConnection);
    });
}

void TranslationBridge::summarizeChapterWithAi(const QString& series_title,
                                               const QString& chapter_title,
                                               qint64 item_id,
                                               bool send_full_chapter) {
    if (!hasApiConfigured()) {
        setLastStatus(QStringLiteral("Configure an API key in Settings to use Summary with AI"));
        return;
    }

    translation::ApiProviderConfig cfg;
    cfg.api_key = api_key_.trimmed().toStdString();
    cfg.base_url = (provider_ == QStringLiteral("other")) ? base_url_.trimmed().toStdString() : std::string{};
    cfg.default_model = selected_model_.trimmed().toStdString();
    cfg.provider_name = provider_.toStdString();

    std::string source_path;
    if (send_full_chapter && library_repo_) {
        if (auto found = library_repo_->find_by_id(item_id);
            found.is_ok() && found.value().has_value()) {
            source_path = found.value()->source_path;
        }
    }

    active_tasks_.fetch_add(1);
    emit busyChanged();
    setLastStatus(send_full_chapter ? QStringLiteral("Sending chapter content to AI...")
                                    : QStringLiteral("Summarizing chapter with AI..."));

    QPointer<TranslationBridge> self(this);
    auto client = http_client_;
    const QString prov = provider_;
    auto* arch_factory = archive_factory_;

    QThreadPool::globalInstance()->start([self, client, cfg, prov, series_title, chapter_title,
                                          item_id, send_full_chapter, source_path, arch_factory]() {
        std::unique_ptr<translation::ITranslator> translator;
        if (prov == QStringLiteral("gemini")) {
            translator = std::make_unique<translation::GeminiTranslator>(*client, cfg);
        } else {
            translator = std::make_unique<translation::OpenAiCompatibleTranslator>(*client, cfg);
        }

        translation::TranslationRequest req;
        req.model = cfg.default_model;
        req.source_lang = "auto";
        req.target_lang = "en";
        req.bypass_cache = true;

        if (send_full_chapter && !source_path.empty() && arch_factory) {
            if (auto arch = arch_factory->open(source_path); arch.is_ok()) {
                if (auto entries_res = arch.value()->list_image_entries(); entries_res.is_ok()) {
                    const auto& entries = entries_res.value();
                    if (!entries.empty()) {
                        const std::size_t sample_idx = entries.size() / 2;
                        if (auto data = arch.value()->read_entry(entries[sample_idx].path);
                            data.is_ok() && !data.value().empty()) {
                            const std::string ext = to_lower_ascii(
                                std::filesystem::path(entries[sample_idx].path).extension().string());
                            translation::ImagePayload payload;
                            payload.bytes = std::move(data.value());
                            if (ext == ".png") payload.mime_type = "image/png";
                            else if (ext == ".webp") payload.mime_type = "image/webp";
                            else payload.mime_type = "image/jpeg";
                            req.image = std::move(payload);
                        }
                    }
                    req.text = "Inspect the attached chapter content (" +
                               std::to_string(entries.size()) + " pages) from series \"" +
                               series_title.trimmed().toStdString() + "\", chapter \"" +
                               chapter_title.trimmed().toStdString() +
                               "\" and summarize the key events, characters, and mood in 2-4 concise sentences.";
                }
            }
        }

        if (req.text.empty()) {
            req.text = "Summarize what happens in chapter \"" +
                       chapter_title.trimmed().toStdString() + "\" of the series \"" +
                       series_title.trimmed().toStdString() +
                       "\" in 2-4 concise sentences to provide translation context.";
        }

        auto res = translator->translate(req);

        QMetaObject::invokeMethod(
            self,
            [self, res = std::move(res), item_id]() mutable {
                if (!self) return;
                const int rem = self->active_tasks_.fetch_sub(1) - 1;
                if (rem <= 0) self->active_tasks_.store(0);
                emit self->busyChanged();

                if (!res) {
                    self->setLastStatus(QString::fromStdString(res.error().message));
                    return;
                }
                self->setLastStatus(QStringLiteral("Chapter summary generated with AI"));
                emit self->aiChapterSummaryReady(
                    item_id, QString::fromStdString(res.value().translated_text).trimmed());
            },
            Qt::QueuedConnection);
    });
}

}  // namespace wakaru::desktop
