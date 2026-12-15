#include "bridge/qml_bootstrap.hpp"

#include "bridge/chapter_page_provider.hpp"
#include "bridge/document_reader_bridge.hpp"
#include "bridge/manga_reader_bridge.hpp"
#include "bridge/svg_icon_provider.hpp"
#include "bridge/web_image_provider.hpp"

#include <QQmlEngine>

namespace wakaru::desktop {

void registerQmlEnvironment(QQmlApplicationEngine& engine, AppController& controller) {
    engine.addImageProvider(QStringLiteral("icon"), new SvgIconProvider());
    engine.addImageProvider(QStringLiteral("webimg"),
                            new WebImageProvider(controller.httpClient()));
    engine.addImageProvider(
        QStringLiteral("chapterpage"),
        new ChapterPageProvider(controller.libraryRepository(), controller.archiveFactory()));
    engine.addImageProvider(QStringLiteral("mangapage"),
                            new MangaPageImageProvider(*controller.mangaReaderBridge()));
    engine.addImageProvider(QStringLiteral("docpage"),
                            new DocumentPageImageProvider(*controller.documentReaderBridge()));

    qmlRegisterSingletonInstance("Wakaru.Core", 1, 0, "ThemeEngine", controller.themeManager());
    qmlRegisterSingletonInstance("Wakaru.Core", 1, 0, "I18nEngine", controller.i18nManager());
    qmlRegisterSingletonInstance("Wakaru.Core", 1, 0, "ShortcutEngine",
                                 controller.shortcutManager());
    qmlRegisterSingletonInstance("Wakaru.Core", 1, 0, "NavModel", controller.navigationModel());
    qmlRegisterSingletonInstance("Wakaru.Core", 1, 0, "LibraryBridge",
                                 controller.libraryBridge());
    qmlRegisterSingletonInstance("Wakaru.Core", 1, 0, "StatsBridge",
                                 controller.statsBackupBridge());
    qmlRegisterSingletonInstance("Wakaru.Core", 1, 0, "WebSourceBridge",
                                 controller.webSourceBridge());
    qmlRegisterSingletonInstance("Wakaru.Core", 1, 0, "TranslationBridge",
                                 controller.translationBridge());
    qmlRegisterSingletonInstance("Wakaru.Core", 1, 0, "MangaReader",
                                 controller.mangaReaderBridge());
    qmlRegisterSingletonInstance("Wakaru.Core", 1, 0, "DocumentReader",
                                 controller.documentReaderBridge());
    qmlRegisterSingletonInstance("Wakaru.Core", 1, 0, "AudioPlayer",
                                 controller.audiobookPlayerBridge());
}

}  // namespace wakaru::desktop
