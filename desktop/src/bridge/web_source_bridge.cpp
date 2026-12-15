#include "bridge/web_source_bridge.hpp"

#include "wakaru/archive/archive_interface.hpp"
#include "wakaru/core/natural_sort.hpp"

#include <archive.h>
#include <archive_entry.h>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QThreadPool>
#include <QUrl>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <thread>
#include <utility>
#include <vector>

namespace wakaru::desktop {

namespace {

std::string sanitize_filename(std::string_view raw, std::string_view fallback) {
    std::string out;
    out.reserve(raw.size());
    for (char c : raw) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u) || c == '-' || c == '_' || c == '.' || c == ' ') {
            out.push_back(c);
        } else {
            out.push_back('_');
        }
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    while (!out.empty() && (out.front() == ' ' || out.front() == '.')) out.erase(out.begin());
    if (out.empty()) {
        return std::string(fallback);
    }
    if (out.size() > 80) {
        out.resize(80);
    }
    return out;
}

std::string infer_image_ext(std::string_view url, const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 0x50 && bytes[2] == 0x4E &&
        bytes[3] == 0x47) {
        return ".png";
    }
    if (bytes.size() >= 3 && bytes[0] == 0xFF && bytes[1] == 0xD8 && bytes[2] == 0xFF) {
        return ".jpg";
    }
    if (bytes.size() >= 12 && bytes[0] == 'R' && bytes[1] == 'I' && bytes[2] == 'F' &&
        bytes[3] == 'F' && bytes[8] == 'W' && bytes[9] == 'E') {
        return ".webp";
    }

    const std::size_t qf = url.find_first_of("?#");
    const std::string_view clean = (qf == std::string_view::npos) ? url : url.substr(0, qf);
    const std::string ext = extension_lower(std::filesystem::path(clean));
    if (archive::is_supported_image_extension(ext)) {
        return ext;
    }
    return ".jpg";
}

Result<void> pack_pages_to_cbz(
    const std::filesystem::path& output_path,
    const std::vector<std::pair<std::string, std::vector<std::uint8_t>>>& pages) {
    if (pages.empty()) {
        return Result<void>::err(ErrorCode::NotFound, "No downloaded pages to archive");
    }

    std::error_code ec;
    if (output_path.has_parent_path()) {
        std::filesystem::create_directories(output_path.parent_path(), ec);
        if (ec) {
            return Result<void>::err(ErrorCode::IoError,
                                     "Failed to create download folder: " + ec.message());
        }
    }

    auto tmp_path = output_path;
    tmp_path += ".tmp";

    struct archive* a = archive_write_new();
    if (a == nullptr) {
        return Result<void>::err(ErrorCode::ArchiveError, "Failed to create libarchive writer");
    }
    archive_write_set_format_zip(a);

    if (archive_write_open_filename(a, tmp_path.string().c_str()) != ARCHIVE_OK) {
        std::string msg = archive_error_string(a) ? archive_error_string(a) : "open failed";
        archive_write_free(a);
        return Result<void>::err(ErrorCode::ArchiveError, "Failed to open CBZ for write: " + msg);
    }

    for (const auto& [name, data] : pages) {
        struct archive_entry* entry = archive_entry_new();
        archive_entry_set_pathname(entry, name.c_str());
        archive_entry_set_size(entry, static_cast<la_int64_t>(data.size()));
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        if (archive_write_header(a, entry) != ARCHIVE_OK ||
            (!data.empty() && archive_write_data(a, data.data(), data.size()) < 0)) {
            std::string msg = archive_error_string(a) ? archive_error_string(a) : "write failed";
            archive_entry_free(entry);
            archive_write_close(a);
            archive_write_free(a);
            std::filesystem::remove(tmp_path, ec);
            return Result<void>::err(ErrorCode::ArchiveError, "CBZ write error: " + msg);
        }
        archive_entry_free(entry);
    }

    archive_write_close(a);
    archive_write_free(a);

    std::filesystem::rename(tmp_path, output_path, ec);
    if (ec) {
        std::filesystem::remove(tmp_path, ec);
        return Result<void>::err(ErrorCode::IoError, "Failed to finalize CBZ: " + ec.message());
    }
    return Result<void>::ok();
}

}  // namespace

WebSourceBridge::WebSourceBridge(std::shared_ptr<net::IHttpClient> http_client,
                                 library::ILibraryScanner& scanner,
                                 std::filesystem::path downloads_dir,
                                 SecretStore* secret_store,
                                 QString legacy_accounts_path,
                                 QObject* parent)
    : QObject(parent),
      http_client_(std::move(http_client)),
      scanner_(scanner),
      downloads_dir_(std::move(downloads_dir)),
      secret_store_(secret_store),
      accounts_path_(std::move(legacy_accounts_path)) {
    loadAccounts();
}

void WebSourceBridge::loadAccounts() {
    if (secret_store_) {
        mal_client_id_ = secret_store_->get(QStringLiteral("tracker.mal.client_id"));
        mal_access_token_ = secret_store_->get(QStringLiteral("tracker.mal.access_token"));
        anilist_token_ = secret_store_->get(QStringLiteral("tracker.anilist.token"));
    }

    // One-time migration from legacy plaintext tracker_accounts.json into encrypted SecretStore
    if (!accounts_path_.isEmpty() && QFileInfo::exists(accounts_path_)) {
        QFile file(accounts_path_);
        if (file.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
            if (doc.isObject()) {
                const QJsonObject obj = doc.object();
                if (mal_client_id_.isEmpty()) mal_client_id_ = obj[QStringLiteral("malClientId")].toString();
                if (mal_access_token_.isEmpty()) mal_access_token_ = obj[QStringLiteral("malAccessToken")].toString();
                if (anilist_token_.isEmpty()) anilist_token_ = obj[QStringLiteral("anilistToken")].toString();
                if (secret_store_) {
                    saveAccounts();
                }
            }
            file.close();
            if (secret_store_) {
                QFile::remove(accounts_path_);
            }
        }
    }
}

void WebSourceBridge::saveAccounts() const {
    if (secret_store_) {
        (void)secret_store_->set(QStringLiteral("tracker.mal.client_id"), mal_client_id_);
        (void)secret_store_->set(QStringLiteral("tracker.mal.access_token"), mal_access_token_);
        (void)secret_store_->set(QStringLiteral("tracker.anilist.token"), anilist_token_);
        return;
    }
    if (accounts_path_.isEmpty()) return;
    QJsonObject obj;
    obj[QStringLiteral("malClientId")] = mal_client_id_;
    obj[QStringLiteral("malAccessToken")] = mal_access_token_;
    obj[QStringLiteral("anilistToken")] = anilist_token_;
    QDir().mkpath(QFileInfo(accounts_path_).absolutePath());
    QFile file(accounts_path_);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    }
}

void WebSourceBridge::setMalClientId(const QString& v) {
    if (mal_client_id_ == v) return;
    mal_client_id_ = v.trimmed();
    saveAccounts();
    emit accountsChanged();
}

void WebSourceBridge::setMalAccessToken(const QString& v) {
    if (mal_access_token_ == v) return;
    mal_access_token_ = v.trimmed();
    saveAccounts();
    emit accountsChanged();
}

void WebSourceBridge::setAnilistToken(const QString& v) {
    if (anilist_token_ == v) return;
    anilist_token_ = v.trimmed();
    saveAccounts();
    emit accountsChanged();
}

WebSourceBridge::~WebSourceBridge() {
    QThreadPool::globalInstance()->waitForDone(2000);
}

void WebSourceBridge::beginTask(const QString& message) {
    const int prev = active_tasks_.fetch_add(1);
    busy_message_ = message;
    if (prev == 0 || !message.isEmpty()) {
        emit busyChanged();
    }
}

void WebSourceBridge::endTask() {
    const int rem = active_tasks_.fetch_sub(1) - 1;
    if (rem <= 0) {
        active_tasks_.store(0);
        busy_message_.clear();
    }
    emit busyChanged();
}

int WebSourceBridge::startDownloadEntry(const QString& title, int total_pages) {
    const int id = next_download_id_++;
    active_downloads_.fetch_add(1);
    QVariantMap row;
    row[QStringLiteral("id")] = id;
    row[QStringLiteral("title")] = title;
    row[QStringLiteral("completedPages")] = 0;
    row[QStringLiteral("totalPages")] = total_pages;
    row[QStringLiteral("percent")] = 0;
    row[QStringLiteral("status")] = QStringLiteral("downloading");
    row[QStringLiteral("message")] = QStringLiteral("Starting...");
    downloads_.prepend(row);
    while (downloads_.size() > 8) {
        downloads_.removeLast();
    }
    emit downloadsChanged();
    return id;
}

void WebSourceBridge::updateDownloadEntry(int id,
                                          int completed,
                                          int total,
                                          const QString& status,
                                          const QString& message) {
    bool finished_now = false;
    for (int i = 0; i < downloads_.size(); ++i) {
        QVariantMap row = downloads_[i].toMap();
        if (row[QStringLiteral("id")].toInt() != id) continue;
        const QString prev_status = row[QStringLiteral("status")].toString();
        row[QStringLiteral("completedPages")] = completed;
        row[QStringLiteral("totalPages")] = total;
        const int pct = (total > 0) ? std::clamp((completed * 100) / total, 0, 100)
                                    : (status == QStringLiteral("done") ? 100 : 0);
        row[QStringLiteral("percent")] = pct;
        row[QStringLiteral("status")] = status;
        if (!message.isEmpty()) row[QStringLiteral("message")] = message;
        downloads_[i] = row;
        if (prev_status == QStringLiteral("downloading") && status != QStringLiteral("downloading")) {
            finished_now = true;
        }
        break;
    }
    if (finished_now) {
        const int rem = active_downloads_.fetch_sub(1) - 1;
        if (rem <= 0) active_downloads_.store(0);
    }
    emit downloadsChanged();
}

void WebSourceBridge::dismissDownload(int download_id) {
    for (int i = 0; i < downloads_.size(); ++i) {
        if (downloads_[i].toMap()[QStringLiteral("id")].toInt() == download_id) {
            downloads_.removeAt(i);
            emit downloadsChanged();
            return;
        }
    }
}

void WebSourceBridge::clearFinishedDownloads() {
    QVariantList kept;
    for (const auto& entry : downloads_) {
        if (entry.toMap()[QStringLiteral("status")].toString() == QStringLiteral("downloading")) {
            kept.append(entry);
        }
    }
    downloads_ = std::move(kept);
    emit downloadsChanged();
}

void WebSourceBridge::setBusyMessage(const QString& message) {
    if (busy_message_ != message) {
        busy_message_ = message;
        emit busyChanged();
    }
}

void WebSourceBridge::setLastStatus(const QString& status) {
    if (last_status_ != status) {
        last_status_ = status;
        emit lastStatusChanged();
    }
}

void WebSourceBridge::waitForIdle(int timeout_ms) {
    QElapsedTimer timer;
    timer.start();
    while ((active_tasks_.load() > 0 || active_downloads_.load() > 0) && timer.elapsed() < timeout_ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

QString WebSourceBridge::previewImageUrl(const QString& image_url) const {
    if (image_url.trimmed().isEmpty()) return {};
    const QByteArray b64_url =
        image_url.trimmed().toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    const QByteArray b64_ref =
        web_page_url_.trimmed().toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    return QStringLiteral("image://webimg/") + QString::fromLatin1(b64_url) + QStringLiteral(".") +
           QString::fromLatin1(b64_ref);
}

void WebSourceBridge::fetchWebImages(const QString& url) {
    const QString cleaned = url.trimmed();
    if (cleaned.isEmpty()) {
        setLastStatus(QStringLiteral("URL cannot be empty"));
        return;
    }

    beginTask(QStringLiteral("Fetching web page..."));
    QPointer<WebSourceBridge> self(this);
    auto client = http_client_;

    QThreadPool::globalInstance()->start([self, client, url_str = cleaned.toStdString()]() {
        source::WebImageExtractor extractor(*client);
        auto res = extractor.fetch_page_images(url_str);

        QMetaObject::invokeMethod(
            self,
            [self, res = std::move(res)]() mutable {
                if (!self) return;
                if (!res) {
                    self->setLastStatus(QString::fromStdString(res.error().message));
                    self->endTask();
                    return;
                }

                self->web_page_url_ = QString::fromStdString(res.value().page_url);
                self->web_page_title_ = QString::fromStdString(res.value().page_title);
                self->web_images_.clear();
                for (const auto& img : res.value().images) {
                    QVariantMap row;
                    row[QStringLiteral("url")] = QString::fromStdString(img.url);
                    row[QStringLiteral("alt")] = QString::fromStdString(img.alt);
                    row[QStringLiteral("width")] = img.width_hint;
                    row[QStringLiteral("height")] = img.height_hint;
                    self->web_images_.append(row);
                }

                emit self->webImagesChanged();
                self->setLastStatus(
                    QStringLiteral("Extracted %1 image(s)").arg(self->web_images_.size()));
                self->endTask();
            },
            Qt::QueuedConnection);
    });
}

void WebSourceBridge::downloadWebImagesToLibrary(const QString& title,
                                                 const QString& target_series_key) {
    QStringList all_urls;
    all_urls.reserve(web_images_.size());
    for (const auto& v : web_images_) {
        const QString u = v.toMap()[QStringLiteral("url")].toString();
        if (!u.isEmpty()) all_urls.append(u);
    }
    downloadSelectedWebImagesToLibrary(all_urls, title, target_series_key);
}

void WebSourceBridge::downloadSelectedWebImagesToLibrary(const QStringList& selected_urls,
                                                         const QString& title,
                                                         const QString& target_series_key) {
    if (selected_urls.isEmpty()) {
        setLastStatus(QStringLiteral("No images selected to download"));
        return;
    }

    std::vector<std::string> urls;
    urls.reserve(static_cast<std::size_t>(selected_urls.size()));
    for (const auto& u : selected_urls) {
        if (!u.trimmed().isEmpty()) urls.push_back(u.trimmed().toStdString());
    }
    if (urls.empty()) {
        setLastStatus(QStringLiteral("No valid image URLs selected"));
        return;
    }

    const std::string referer = web_page_url_.toStdString();
    const std::string base_title =
        !title.trimmed().isEmpty()
            ? title.trimmed().toStdString()
            : (!web_page_title_.isEmpty() ? web_page_title_.toStdString() : "web_gallery");
    const std::filesystem::path out_cbz =
        downloads_dir_ / "web" / (sanitize_filename(base_title, "web_gallery") + ".cbz");

    const QString display_title = QString::fromStdString(base_title);
    const int dl_id = startDownloadEntry(display_title, static_cast<int>(urls.size()));
    QPointer<WebSourceBridge> self(this);
    auto client = http_client_;

    const QString custom_title = title.trimmed();
    QThreadPool::globalInstance()->start([self, client, urls = std::move(urls), referer, out_cbz,
                                          target_series_key, custom_title, dl_id]() {
        source::WebImageExtractor extractor(*client);
        std::vector<std::pair<std::string, std::vector<std::uint8_t>>> downloaded;
        downloaded.reserve(urls.size());
        const int total_urls = static_cast<int>(urls.size());

        for (std::size_t i = 0; i < urls.size(); ++i) {
            auto img_res = extractor.download_image(urls[i], referer);
            if (img_res) {
                char name_buf[32];
                const std::string ext = infer_image_ext(urls[i], img_res.value());
                std::snprintf(name_buf, sizeof(name_buf), "%04zu%s", i + 1, ext.c_str());
                downloaded.emplace_back(name_buf, std::move(img_res.value()));
            }
            const int done_so_far = static_cast<int>(i + 1);
            QMetaObject::invokeMethod(
                self,
                [self, dl_id, done_so_far, total_urls]() {
                    if (!self) return;
                    self->updateDownloadEntry(
                        dl_id, done_so_far, total_urls, QStringLiteral("downloading"),
                        QStringLiteral("%1 / %2").arg(done_so_far).arg(total_urls));
                },
                Qt::QueuedConnection);
        }

        auto pack_res = pack_pages_to_cbz(out_cbz, downloaded);
        const std::size_t saved_count = downloaded.size();

        QMetaObject::invokeMethod(
            self,
            [self, pack_res = std::move(pack_res), out_cbz, saved_count, total_urls,
             target_series_key, custom_title, dl_id]() mutable {
                if (!self) return;
                if (!pack_res) {
                    const QString err = QString::fromStdString(pack_res.error().message);
                    self->setLastStatus(err);
                    self->updateDownloadEntry(dl_id, static_cast<int>(saved_count), total_urls,
                                              QStringLiteral("error"), err);
                    return;
                }

                auto import_res = self->scanner_.import_manual_item(out_cbz);
                if (!import_res) {
                    const QString err = QString::fromStdString(import_res.error().message);
                    self->setLastStatus(err);
                    self->updateDownloadEntry(dl_id, static_cast<int>(saved_count), total_urls,
                                              QStringLiteral("error"), err);
                } else {
                    const QString ok_msg =
                        QStringLiteral("Saved %1 page(s): %2")
                            .arg(saved_count)
                            .arg(QString::fromStdString(import_res.value().title));
                    self->setLastStatus(ok_msg);
                    self->updateDownloadEntry(dl_id, static_cast<int>(saved_count), total_urls,
                                              QStringLiteral("done"), ok_msg);
                    if (!target_series_key.trimmed().isEmpty() || !custom_title.isEmpty()) {
                        emit self->itemImported(static_cast<qint64>(import_res.value().id),
                                                target_series_key, custom_title);
                    } else {
                        emit self->libraryUpdated();
                    }
                }
            },
            Qt::QueuedConnection);
    });
}

void WebSourceBridge::searchMangaDex(const QString& query, int limit) {
    const QString cleaned = query.trimmed();
    if (cleaned.isEmpty()) {
        setLastStatus(QStringLiteral("Search query cannot be empty"));
        return;
    }

    beginTask(QStringLiteral("Searching MangaDex..."));
    QPointer<WebSourceBridge> self(this);
    auto client = http_client_;

    QThreadPool::globalInstance()->start([self, client, q = cleaned.toStdString(), limit]() {
        source::MangaDexSource md(*client);
        auto res = md.search(q, limit, 0);

        QMetaObject::invokeMethod(
            self,
            [self, res = std::move(res)]() mutable {
                if (!self) return;
                if (!res) {
                    self->setLastStatus(QString::fromStdString(res.error().message));
                    self->endTask();
                    return;
                }

                self->mangadex_results_.clear();
                for (const auto& m : res.value()) {
                    QVariantMap row;
                    row[QStringLiteral("id")] = QString::fromStdString(m.id);
                    row[QStringLiteral("title")] = QString::fromStdString(m.title);
                    row[QStringLiteral("status")] = QString::fromStdString(m.status);
                    row[QStringLiteral("coverUrl")] = QString::fromStdString(m.cover_url);
                    row[QStringLiteral("malId")] = QString::fromStdString(m.mal_id);
                    row[QStringLiteral("anilistId")] = QString::fromStdString(m.anilist_id);
                    self->mangadex_results_.append(row);
                }

                emit self->mangaDexChanged();
                self->setLastStatus(
                    QStringLiteral("MangaDex found %1 result(s)").arg(self->mangadex_results_.size()));
                self->endTask();
            },
            Qt::QueuedConnection);
    });
}

void WebSourceBridge::loadMangaDexChapters(const QString& manga_id,
                                           const QString& manga_title,
                                           const QString& language) {
    if (manga_id.trimmed().isEmpty()) return;

    beginTask(QStringLiteral("Loading MangaDex chapters..."));
    QPointer<WebSourceBridge> self(this);
    auto client = http_client_;

    QThreadPool::globalInstance()->start([self, client, id = manga_id.toStdString(), manga_title,
                                          lang = language.toStdString()]() {
        source::MangaDexSource md(*client);
        auto res = md.list_chapters(id, lang, 50, 0);

        QMetaObject::invokeMethod(
            self,
            [self, res = std::move(res), manga_title]() mutable {
                if (!self) return;
                if (!res) {
                    self->setLastStatus(QString::fromStdString(res.error().message));
                    self->endTask();
                    return;
                }

                self->selected_manga_title_ = manga_title;
                self->mangadex_chapters_.clear();
                for (const auto& ch : res.value()) {
                    QVariantMap row;
                    row[QStringLiteral("id")] = QString::fromStdString(ch.id);
                    row[QStringLiteral("chapter")] = QString::fromStdString(ch.chapter_number);
                    row[QStringLiteral("title")] = QString::fromStdString(ch.title);
                    row[QStringLiteral("group")] = QString::fromStdString(ch.scanlation_group);
                    row[QStringLiteral("pages")] = ch.page_count;
                    self->mangadex_chapters_.append(row);
                }

                emit self->mangaDexChaptersChanged();
                self->setLastStatus(
                    QStringLiteral("Loaded %1 chapter(s)").arg(self->mangadex_chapters_.size()));
                self->endTask();
            },
            Qt::QueuedConnection);
    });
}

void WebSourceBridge::downloadMangaDexChapter(const QString& manga_title,
                                              const QString& chapter_id,
                                              const QString& chapter_number,
                                              const QString& target_series_key,
                                              const QString& custom_chapter_title) {
    if (chapter_id.trimmed().isEmpty()) return;

    const std::string title_base = manga_title.trimmed().isEmpty()
                                       ? (selected_manga_title_.isEmpty()
                                              ? "MangaDex"
                                              : selected_manga_title_.toStdString())
                                       : manga_title.trimmed().toStdString();
    const std::string ch_num =
        chapter_number.trimmed().isEmpty() ? chapter_id.toStdString() : chapter_number.trimmed().toStdString();
    const std::string filename =
        sanitize_filename(title_base + " - Ch " + ch_num, "mangadex_chapter") + ".cbz";
    const std::filesystem::path out_cbz = downloads_dir_ / "mangadex" / filename;

    const QString dl_label = QString::fromStdString(title_base + " · Ch. " + ch_num);
    const int dl_id = startDownloadEntry(dl_label, 0);
    QPointer<WebSourceBridge> self(this);
    auto client = http_client_;

    QThreadPool::globalInstance()->start(
        [self, client, ch_id = chapter_id.toStdString(), ch_num, out_cbz, target_series_key,
         custom_chapter_title, dl_id]() {
            source::MangaDexSource md(*client);
            auto pages_res = md.get_chapter_pages(ch_id, false);
            if (!pages_res) {
                QMetaObject::invokeMethod(
                    self,
                    [self, err = pages_res.error().message, dl_id]() {
                        if (!self) return;
                        const QString qerr = QString::fromStdString(err);
                        self->setLastStatus(qerr);
                        self->updateDownloadEntry(dl_id, 0, 0, QStringLiteral("error"), qerr);
                    },
                    Qt::QueuedConnection);
                return;
            }

            const auto& pages = pages_res.value();
            const int total_pages = static_cast<int>(pages.size());
            std::vector<std::pair<std::string, std::vector<std::uint8_t>>> downloaded;
            downloaded.reserve(pages.size());

            for (std::size_t i = 0; i < pages.size(); ++i) {
                auto resp = client->get(pages[i].image_url, pages[i].headers);
                if (resp && resp.value().is_success() && !resp.value().body.empty()) {
                    char name_buf[32];
                    const std::string ext = infer_image_ext(pages[i].image_url, resp.value().body);
                    std::snprintf(name_buf, sizeof(name_buf), "%04zu%s", i + 1, ext.c_str());
                    downloaded.emplace_back(name_buf, std::move(resp.value().body));
                }
                const int done_so_far = static_cast<int>(i + 1);
                QMetaObject::invokeMethod(
                    self,
                    [self, dl_id, done_so_far, total_pages]() {
                        if (!self) return;
                        self->updateDownloadEntry(
                            dl_id, done_so_far, total_pages, QStringLiteral("downloading"),
                            QStringLiteral("%1 / %2").arg(done_so_far).arg(total_pages));
                    },
                    Qt::QueuedConnection);
            }

            auto pack_res = pack_pages_to_cbz(out_cbz, downloaded);
            const std::size_t saved_count = downloaded.size();

            QMetaObject::invokeMethod(
                self,
                [self, pack_res = std::move(pack_res), out_cbz, saved_count, total_pages,
                 target_series_key, custom_chapter_title, dl_id]() mutable {
                    if (!self) return;
                    if (!pack_res) {
                        const QString err = QString::fromStdString(pack_res.error().message);
                        self->setLastStatus(err);
                        self->updateDownloadEntry(dl_id, static_cast<int>(saved_count), total_pages,
                                                  QStringLiteral("error"), err);
                        return;
                    }

                    auto import_res = self->scanner_.import_manual_item(out_cbz);
                    if (!import_res) {
                        const QString err = QString::fromStdString(import_res.error().message);
                        self->setLastStatus(err);
                        self->updateDownloadEntry(dl_id, static_cast<int>(saved_count), total_pages,
                                                  QStringLiteral("error"), err);
                    } else {
                        const QString ok_msg =
                            QStringLiteral("Downloaded (%1 pages): %2")
                                .arg(saved_count)
                                .arg(QString::fromStdString(import_res.value().title));
                        self->setLastStatus(ok_msg);
                        self->updateDownloadEntry(dl_id, static_cast<int>(saved_count), total_pages,
                                                  QStringLiteral("done"), ok_msg);
                        if (!target_series_key.trimmed().isEmpty() ||
                            !custom_chapter_title.trimmed().isEmpty()) {
                            emit self->itemImported(static_cast<qint64>(import_res.value().id),
                                                    target_series_key,
                                                    custom_chapter_title.trimmed());
                        } else {
                            emit self->libraryUpdated();
                        }
                    }
                },
                Qt::QueuedConnection);
        });
}

void WebSourceBridge::searchTracker(const QString& provider, const QString& query, int limit) {
    const QString cleaned = query.trimmed();
    if (cleaned.isEmpty()) {
        setLastStatus(QStringLiteral("Tracker query cannot be empty"));
        return;
    }

    const QString prov_lower = provider.trimmed().toLower();
    beginTask(QStringLiteral("Searching %1...").arg(prov_lower.toUpper()));
    QPointer<WebSourceBridge> self(this);
    auto client = http_client_;

    const std::string mal_cid = mal_client_id_.toStdString();
    const std::string mal_tok = mal_access_token_.toStdString();
    const std::string al_tok = anilist_token_.toStdString();

    QThreadPool::globalInstance()->start(
        [self, client, prov_lower, q = cleaned.toStdString(), limit, mal_cid, mal_tok, al_tok]() {
            Result<std::vector<source::TrackerMediaInfo>> res =
                Result<std::vector<source::TrackerMediaInfo>>::err(ErrorCode::InternalError, "");
            if (prov_lower == QStringLiteral("mal")) {
                source::MalTrackerConfig cfg;
                cfg.client_id = mal_cid;
                cfg.access_token = mal_tok;
                source::MalTracker mal(*client, cfg);
                res = mal.search_manga(q, limit);
            } else {
                source::AniListTracker al(*client, "https://graphql.anilist.co", 20000, al_tok);
                res = al.search_manga(q, limit);
            }

            QMetaObject::invokeMethod(
                self,
                [self, res = std::move(res), prov_lower]() mutable {
                    if (!self) return;
                    if (!res) {
                        self->setLastStatus(QString::fromStdString(res.error().message));
                        self->endTask();
                        return;
                    }

                    self->tracker_results_.clear();
                    for (const auto& item : res.value()) {
                        QVariantMap row;
                        row[QStringLiteral("trackerId")] = QString::fromStdString(item.tracker_id);
                        row[QStringLiteral("mediaId")] = QString::fromStdString(item.media_id);
                        row[QStringLiteral("title")] = QString::fromStdString(item.title);
                        row[QStringLiteral("status")] = QString::fromStdString(item.status);
                        row[QStringLiteral("coverUrl")] = QString::fromStdString(item.cover_url);
                        row[QStringLiteral("chapters")] = item.chapters.value_or(0);
                        row[QStringLiteral("score")] = item.score;
                        self->tracker_results_.append(row);
                    }

                    emit self->trackerResultsChanged();
                    self->setLastStatus(QStringLiteral("%1 found %2 entries")
                                            .arg(prov_lower.toUpper())
                                            .arg(self->tracker_results_.size()));
                    self->endTask();
                },
                Qt::QueuedConnection);
        });
}

void WebSourceBridge::checkTrackerUpdates(const QString& provider,
                                          const QString& media_id,
                                          int local_chapter) {
    if (media_id.trimmed().isEmpty()) return;

    const QString prov_lower = provider.trimmed().toLower();
    beginTask(QStringLiteral("Checking %1 chapters...").arg(prov_lower.toUpper()));
    QPointer<WebSourceBridge> self(this);
    auto client = http_client_;

    const std::string mal_cid = mal_client_id_.toStdString();
    const std::string mal_tok = mal_access_token_.toStdString();
    const std::string al_tok = anilist_token_.toStdString();

    QThreadPool::globalInstance()->start(
        [self, client, prov_lower, id = media_id.toStdString(), local_chapter, mal_cid, mal_tok, al_tok]() {
            Result<source::ChapterUpdateStatus> res =
                Result<source::ChapterUpdateStatus>::err(ErrorCode::InternalError, "");
            if (prov_lower == QStringLiteral("mal")) {
                source::MalTrackerConfig cfg;
                cfg.client_id = mal_cid;
                cfg.access_token = mal_tok;
                source::MalTracker mal(*client, cfg);
                res = mal.check_new_chapters(id, local_chapter);
            } else {
                source::AniListTracker al(*client, "https://graphql.anilist.co", 20000, al_tok);
                res = al.check_new_chapters(id, local_chapter);
            }

            QMetaObject::invokeMethod(
                self,
                [self, res = std::move(res)]() mutable {
                    if (!self) return;
                    if (!res) {
                        self->setLastStatus(QString::fromStdString(res.error().message));
                        self->endTask();
                        return;
                    }

                    self->last_update_check_.clear();
                    self->last_update_check_[QStringLiteral("title")] =
                        QString::fromStdString(res.value().title);
                    self->last_update_check_[QStringLiteral("localChapter")] =
                        res.value().local_chapter;
                    self->last_update_check_[QStringLiteral("latestChapter")] =
                        res.value().latest_chapter.value_or(0);
                    self->last_update_check_[QStringLiteral("hasNew")] =
                        res.value().has_new_chapters;
                    self->last_update_check_[QStringLiteral("newCount")] =
                        res.value().new_chapter_count;

                    emit self->updateCheckChanged();
                    if (res.value().has_new_chapters) {
                        self->setLastStatus(QStringLiteral("%1 new chapter(s) available (latest: %2)")
                                                .arg(res.value().new_chapter_count)
                                                .arg(res.value().latest_chapter.value_or(0)));
                    } else {
                        self->setLastStatus(QStringLiteral("Up to date"));
                    }
                    self->endTask();
                },
                Qt::QueuedConnection);
        });
}

void WebSourceBridge::refreshHomeFeed() {
    beginTask(QStringLiteral("Loading AniList / MAL feed..."));
    QPointer<WebSourceBridge> self(this);
    auto client = http_client_;
    const std::string al_tok = anilist_token_.toStdString();

    QThreadPool::globalInstance()->start([self, client, al_tok]() {
        const nlohmann::json body = {
            {"query",
             "query { Page(page: 1, perPage: 8) { media(type: MANGA, sort: TRENDING_DESC) { "
             "id title { english romaji } status chapters averageScore coverImage { large } siteUrl } } }"},
        };
        std::map<std::string, std::string> headers = {{"Accept", "application/json"}};
        if (!al_tok.empty()) headers["Authorization"] = "Bearer " + al_tok;

        auto resp = client->post_json("https://graphql.anilist.co", body.dump(), std::move(headers), 15000);
        QVariantList items;
        QString err_msg;

        if (!resp) {
            err_msg = QString::fromStdString(resp.error().message);
        } else if (!resp.value().is_success()) {
            err_msg = QStringLiteral("Feed request failed (HTTP %1)").arg(resp.value().status_code);
        } else {
            try {
                const auto j = nlohmann::json::parse(resp.value().body_string());
                if (j.contains("data") && j["data"].contains("Page") &&
                    j["data"]["Page"].contains("media") && j["data"]["Page"]["media"].is_array()) {
                    for (const auto& m : j["data"]["Page"]["media"]) {
                        if (!m.is_object()) continue;
                        QVariantMap row;
                        row[QStringLiteral("source")] = QStringLiteral("AniList");
                        row[QStringLiteral("mediaId")] =
                            QString::number(m.value("id", 0));
                        QString title;
                        if (m.contains("title") && m["title"].is_object()) {
                            const auto& t = m["title"];
                            if (t.contains("english") && t["english"].is_string() &&
                                !t["english"].get<std::string>().empty()) {
                                title = QString::fromStdString(t["english"].get<std::string>());
                            } else if (t.contains("romaji") && t["romaji"].is_string()) {
                                title = QString::fromStdString(t["romaji"].get<std::string>());
                            }
                        }
                        row[QStringLiteral("title")] = title;
                        row[QStringLiteral("status")] =
                            QString::fromStdString(m.value("status", std::string{}));
                        row[QStringLiteral("chapters")] =
                            (m.contains("chapters") && m["chapters"].is_number_integer())
                                ? m["chapters"].get<int>()
                                : 0;
                        row[QStringLiteral("score")] =
                            (m.contains("averageScore") && m["averageScore"].is_number())
                                ? (m["averageScore"].get<double>() / 10.0)
                                : 0.0;
                        QString cover;
                        if (m.contains("coverImage") && m["coverImage"].is_object() &&
                            m["coverImage"].contains("large") &&
                            m["coverImage"]["large"].is_string()) {
                            cover = QString::fromStdString(m["coverImage"]["large"].get<std::string>());
                        }
                        row[QStringLiteral("coverUrl")] = cover;
                        items.append(row);
                    }
                }
            } catch (const std::exception& ex) {
                err_msg = QString::fromStdString(ex.what());
            }
        }

        QMetaObject::invokeMethod(
            self,
            [self, items = std::move(items), err_msg]() mutable {
                if (!self) return;
                if (!err_msg.isEmpty()) {
                    self->setLastStatus(err_msg);
                } else {
                    self->home_news_ = std::move(items);
                    emit self->homeFeedChanged();
                }
                self->endTask();
            },
            Qt::QueuedConnection);
    });
}

void WebSourceBridge::checkTrackedSeriesList(const QVariantList& series_list) {
    struct Target {
        QString series_key;
        QString title;
        QString provider;
        QString media_id;
        int local_count = 0;
    };
    std::vector<Target> targets;
    for (const auto& entry : series_list) {
        const QVariantMap m = entry.toMap();
        const QString prov = m[QStringLiteral("trackerProvider")].toString().trimmed().toLower();
        const QString mid = m[QStringLiteral("trackerMediaId")].toString().trimmed();
        if (prov.isEmpty() || mid.isEmpty()) continue;
        targets.push_back({m[QStringLiteral("seriesKey")].toString(),
                           m[QStringLiteral("title")].toString(), prov, mid,
                           m[QStringLiteral("itemCount")].toInt()});
    }
    if (targets.empty()) {
        tracked_updates_.clear();
        emit trackedUpdatesChanged();
        return;
    }

    beginTask(QStringLiteral("Checking tracked series..."));
    QPointer<WebSourceBridge> self(this);
    auto client = http_client_;
    const std::string mal_cid = mal_client_id_.toStdString();
    const std::string mal_tok = mal_access_token_.toStdString();
    const std::string al_tok = anilist_token_.toStdString();

    QThreadPool::globalInstance()->start([self, client, targets = std::move(targets), mal_cid,
                                          mal_tok, al_tok]() {
        QVariantList results;
        for (const auto& t : targets) {
            Result<source::ChapterUpdateStatus> res =
                Result<source::ChapterUpdateStatus>::err(ErrorCode::InternalError, "");
            if (t.provider == QStringLiteral("mal")) {
                source::MalTrackerConfig cfg;
                cfg.client_id = mal_cid;
                cfg.access_token = mal_tok;
                source::MalTracker mal(*client, cfg);
                res = mal.check_new_chapters(t.media_id.toStdString(), t.local_count);
            } else {
                source::AniListTracker al(*client, "https://graphql.anilist.co", 15000, al_tok);
                res = al.check_new_chapters(t.media_id.toStdString(), t.local_count);
            }
            if (!res) continue;
            QVariantMap row;
            row[QStringLiteral("seriesKey")] = t.series_key;
            row[QStringLiteral("title")] = t.title;
            row[QStringLiteral("provider")] = t.provider.toUpper();
            row[QStringLiteral("localChapter")] = res.value().local_chapter;
            row[QStringLiteral("latestChapter")] = res.value().latest_chapter.value_or(0);
            row[QStringLiteral("hasNew")] = res.value().has_new_chapters;
            row[QStringLiteral("newCount")] = res.value().new_chapter_count;
            results.append(row);
        }

        QMetaObject::invokeMethod(
            self,
            [self, results = std::move(results)]() mutable {
                if (!self) return;
                self->tracked_updates_ = std::move(results);
                emit self->trackedUpdatesChanged();
                self->endTask();
            },
            Qt::QueuedConnection);
    });
}

}  // namespace wakaru::desktop
