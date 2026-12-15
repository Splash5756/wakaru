find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Svg Multimedia)
find_package(OpenSSL REQUIRED)

qt_standard_project_setup(REQUIRES 6.5)
qt_policy(SET QTP0004 NEW)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Static library holding all C++ QML bridges & bundled QML module (reused by desktop app + tests)
qt_add_library(wakaru_desktop_lib STATIC
    src/bridge/android_uri_helper.hpp
    src/bridge/android_uri_helper.cpp
    src/bridge/svg_icon_provider.hpp
    src/bridge/svg_icon_provider.cpp
    src/bridge/web_image_provider.hpp
    src/bridge/web_image_provider.cpp
    src/bridge/chapter_page_provider.hpp
    src/bridge/chapter_page_provider.cpp
    src/bridge/secret_store.hpp
    src/bridge/secret_store.cpp
    src/bridge/theme_manager.hpp
    src/bridge/theme_manager.cpp
    src/bridge/i18n_manager.hpp
    src/bridge/i18n_manager.cpp
    src/bridge/shortcut_manager.hpp
    src/bridge/shortcut_manager.cpp
    src/bridge/navigation_model.hpp
    src/bridge/navigation_model.cpp
    src/bridge/library_bridge.hpp
    src/bridge/library_bridge.cpp
    src/bridge/stats_backup_bridge.hpp
    src/bridge/stats_backup_bridge.cpp
    src/bridge/web_source_bridge.hpp
    src/bridge/web_source_bridge.cpp
    src/bridge/translation_bridge.hpp
    src/bridge/translation_bridge.cpp
    src/bridge/manga_reader_bridge.hpp
    src/bridge/manga_reader_bridge.cpp
    src/bridge/document_reader_bridge.hpp
    src/bridge/document_reader_bridge.cpp
    src/bridge/audiobook_player_bridge.hpp
    src/bridge/audiobook_player_bridge.cpp
    src/bridge/app_controller.hpp
    src/bridge/app_controller.cpp
    src/bridge/qml_bootstrap.hpp
    src/bridge/qml_bootstrap.cpp
    assets/resources.qrc
)

add_library(wakaru::desktop_lib ALIAS wakaru_desktop_lib)

set_source_files_properties(qml/theme/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(qml/theme/L10n.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(wakaru_desktop_lib
    URI Wakaru.Desktop
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Wakaru/Desktop"
    QML_FILES
        qml/Main.qml
        qml/theme/Theme.qml
        qml/theme/L10n.qml
        qml/components/WakaruIcon.qml
        qml/components/WakaruButton.qml
        qml/components/WakaruCard.qml
        qml/components/WakaruSwitch.qml
        qml/components/WakaruSpinner.qml
        qml/components/WakaruTextField.qml
        qml/components/SectionHeader.qml
        qml/components/SegmentedControl.qml
        qml/components/FloatingMenuFab.qml
        qml/components/MobileBottomNav.qml
        qml/components/DownloadProgressPanel.qml
        qml/components/QuickImportModal.qml
        qml/components/AddMediaWizardModal.qml
        qml/components/SeriesEditModal.qml
        qml/components/ChapterEditModal.qml
        qml/components/TranslationSideCard.qml
        qml/components/MangaBubbleOverlay.qml
        qml/components/MiniAudioBar.qml
        qml/components/MediaGridCard.qml
        qml/components/SidebarNav.qml
        qml/components/ThemeEditorPanel.qml
        qml/components/TranslationSettingsPanel.qml
        qml/components/LibraryBackupSettingsPanel.qml
        qml/components/NavShortcutsSettingsPanel.qml
        qml/components/GeneralSettingsPanel.qml
        qml/views/HomeView.qml
        qml/views/LibraryView.qml
        qml/views/SeriesDetailView.qml
        qml/views/RecentlyReadView.qml
        qml/views/BookmarksView.qml
        qml/views/WebView.qml
        qml/views/StatisticsView.qml
        qml/views/SettingsView.qml
        qml/views/MangaReaderView.qml
        qml/views/DocumentReaderView.qml
        qml/views/AudiobookPlayerView.qml
)

target_include_directories(wakaru_desktop_lib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(wakaru_desktop_lib
    PUBLIC
        wakaru::core
        OpenSSL::Crypto
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Svg
        Qt6::Multimedia
)

target_compile_features(wakaru_desktop_lib PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(wakaru_desktop_lib PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(wakaru_desktop_lib PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(wakaru_desktop_lib PRIVATE -Wall -Wextra -Wpedantic)
endif()

qt_add_executable(wakaru
    src/main.cpp
)

if(WIN32)
    set_target_properties(wakaru PROPERTIES WIN32_EXECUTABLE TRUE)
elseif(ANDROID)
    set_target_properties(wakaru PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_SOURCE_DIR}/mobile/android"
        QT_ANDROID_PACKAGE_NAME "com.wakaru.reader"
        QT_ANDROID_TARGET_SDK_VERSION 34
        QT_ANDROID_MIN_SDK_VERSION 28
    )
endif()

target_link_libraries(wakaru
    PRIVATE
        wakaru::desktop_lib
        wakaru_desktop_libplugin
)

if(MSVC)
    target_compile_options(wakaru PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(wakaru PRIVATE -Wall -Wextra -Wpedantic)
endif()
