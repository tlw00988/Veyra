cmake_minimum_required(VERSION 3.21)

project(Veyra VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Network
    Concurrent
    Qml
    Quick
    QuickControls2
    Test
)

# Fail fast on a compiler/Qt mismatch (MSVC consuming a MinGW Qt or the
# other way round) instead of dying inside Qt's headers or at the link
# step: the MinGW and MSVC builds of Qt are not interchangeable.
if((MSVC AND Qt6_DIR MATCHES "mingw") OR (MINGW AND Qt6_DIR MATCHES "msvc"))
    message(FATAL_ERROR
        "The Qt installation (${Qt6_DIR}) does not match the compiler. "
        "For a MinGW Qt start the build from the 'Qt <version> (MinGW)' "
        "command prompt (Start menu, installed with Qt); for MSVC install "
        "the msvc_64 build of Qt and use a Visual Studio prompt.")
endif()

if(MSVC)
    # Qt requires a truthful __cplusplus; its own CMake targets pass these
    # flags, but keep them on unconditionally so no consumer of veyra_core
    # can end up without them.
    add_compile_options(
        "$<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>"
        "$<$<COMPILE_LANGUAGE:CXX>:/permissive->")
endif()
find_package(ZLIB QUIET)
if(NOT ZLIB_FOUND)
    # No system zlib — the normal case on Windows. Build the bundled
    # upstream release (see third_party/README.md) instead of downloading
    # one at configure time; a zlib from vcpkg or the system is picked up
    # first when present. zlibstatic is linked so no zlib DLL has to be
    # deployed next to the executable.
    set(VEYRA_ZLIB_SRC "${CMAKE_BINARY_DIR}/third-party/zlib-1.3.1")
    if(NOT EXISTS "${VEYRA_ZLIB_SRC}/CMakeLists.txt")
        file(ARCHIVE_EXTRACT
            INPUT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/zlib-1.3.1.tar.gz"
            DESTINATION "${CMAKE_BINARY_DIR}/third-party")
    endif()
    set(SKIP_INSTALL_ALL ON)
    # No example binaries: they link the shared zlib target and register
    # CTest entries that would never run under EXCLUDE_FROM_ALL.
    set(ZLIB_BUILD_EXAMPLES OFF)
    add_subdirectory("${VEYRA_ZLIB_SRC}" "${CMAKE_BINARY_DIR}/third-party/zlib-build"
        EXCLUDE_FROM_ALL)
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
endif()

# The linguist tools compile the translation files. They are part of the
# "qt6-tools" package on Arch.
find_package(Qt6 QUIET COMPONENTS LinguistTools)

qt_standard_project_setup(REQUIRES 6.5)

add_library(veyra_core STATIC
    src/core/Paths.h
    src/core/Paths.cpp
    src/core/JsonUtil.h
    src/core/JsonUtil.cpp
    src/core/Format.h
    src/core/Format.cpp
    src/core/Proxy.h
    src/core/Proxy.cpp
    src/core/Settings.h
    src/core/Settings.cpp
    src/core/Instance.h
    src/core/Instance.cpp
    src/core/InstanceContent.h
    src/core/InstanceContent.cpp
    src/core/InstanceManager.h
    src/core/InstanceManager.cpp
    src/core/JavaDetector.h
    src/core/JavaDetector.cpp
    src/core/minecraft/VersionManifest.h
    src/core/minecraft/VersionManifest.cpp
    src/core/minecraft/VersionMeta.h
    src/core/minecraft/VersionMeta.cpp
    src/core/minecraft/VersionCatalog.h
    src/core/minecraft/VersionCatalog.cpp
    src/core/minecraft/DownloadManager.h
    src/core/minecraft/DownloadManager.cpp
    src/core/minecraft/VersionInstaller.h
    src/core/minecraft/VersionInstaller.cpp
    src/core/minecraft/ZipExtractor.h
    src/core/minecraft/ZipExtractor.cpp
    src/core/minecraft/ZipWriter.h
    src/core/minecraft/ZipWriter.cpp
    src/core/modrinth/ModrinthTypes.h
    src/core/modrinth/ModrinthApi.h
    src/core/modrinth/ModrinthApi.cpp
    src/core/mods/ModManager.h
    src/core/mods/ModManager.cpp
    src/core/mods/LoaderProfile.h
    src/core/mods/LoaderProfile.cpp
    src/core/mods/LoaderManager.h
    src/core/mods/LoaderManager.cpp
    src/core/mods/ModpackInstaller.h
    src/core/mods/ModpackInstaller.cpp
    src/core/mods/MrpackExport.h
    src/core/mods/MrpackExport.cpp
    src/core/mods/InstanceTransfer.h
    src/core/mods/InstanceTransfer.cpp
    src/core/mods/AuthlibInjector.h
    src/core/mods/AuthlibInjector.cpp
    src/core/auth/AuthEndpoints.h
    src/core/auth/OfflineSession.h
    src/core/auth/OfflineSession.cpp
    src/core/auth/YggdrasilAuth.h
    src/core/auth/YggdrasilAuth.cpp
    src/core/auth/MicrosoftAuth.h
    src/core/auth/MicrosoftAuth.cpp
    src/core/auth/AccountManager.h
    src/core/auth/AccountManager.cpp
    src/core/launch/LaunchBuilder.h
    src/core/launch/LaunchBuilder.cpp
    src/core/launch/GameLog.h
    src/core/launch/GameLog.cpp
    src/core/launch/GameLauncher.h
    src/core/launch/GameLauncher.cpp
)

target_include_directories(veyra_core PUBLIC src)
target_link_libraries(veyra_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::Concurrent ZLIB::ZLIB)
target_compile_definitions(veyra_core PUBLIC VEYRA_VERSION="${PROJECT_VERSION}")

set(VEYRA_QML_FILES
    qml/Main.qml
    qml/components/ActivityBar.qml
    qml/components/AppButton.qml
    qml/components/AppCard.qml
    qml/components/DownloadProgress.qml
    qml/components/EmptyState.qml
    qml/components/Icon.qml
    qml/components/MessageBanner.qml
    qml/components/NavButton.qml
    qml/components/PageHeader.qml
    qml/components/SettingRow.qml
    qml/components/StatusPill.qml
    qml/pages/OverviewPage.qml
    qml/pages/InstancesPage.qml
    qml/pages/ModsPage.qml
    qml/pages/ResourcePacksPage.qml
    qml/pages/DatapacksPage.qml
    qml/pages/ShaderPacksPage.qml
    qml/pages/AccountsPage.qml
    qml/pages/SettingsPage.qml
)

add_executable(veyra
    src/main.cpp
    src/ui/AppController.h
    src/ui/AppController.cpp
    src/ui/Theme.h
    src/ui/Theme.cpp
    src/ui/IconImageProvider.h
    src/ui/IconImageProvider.cpp
    src/ui/StartMenuShortcut.h
    src/ui/StartMenuShortcut.cpp
)

target_link_libraries(veyra PRIVATE
    veyra_core
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

if(WIN32)
    # The Windows executable carries its icon and version information in a
    # compiled resource. GUI subsystem in release (no extra console window),
    # console subsystem in debug builds; the launcher additionally attaches
    # to the console it was started from (see main.cpp).
    enable_language(RC)
    set(VEYRA_ICO_PATH "${CMAKE_CURRENT_SOURCE_DIR}/data/veyra.ico")
    configure_file(src/veyra.rc.in ${CMAKE_CURRENT_BINARY_DIR}/veyra.rc @ONLY)
    target_sources(veyra PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/veyra.rc)
    set_target_properties(veyra PROPERTIES WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>)
    target_link_libraries(veyra PRIVATE ole32 uuid)
endif()

if(Qt6LinguistTools_FOUND)
    # One translation for Chinese is maintained by lupdate: the QML sources
    # have to be passed explicitly, target sources alone are not enough.
    add_custom_target(translations
        COMMAND Qt6::lupdate src ${VEYRA_QML_FILES}
                -ts translations/veyra_zh_CN.ts -locations none -no-obsolete
        COMMAND Qt6::lrelease translations/veyra_zh_CN.ts
                -qm ${CMAKE_SOURCE_DIR}/translations/veyra_zh_CN.qm
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        VERBATIM
        BYPRODUCTS ${CMAKE_CURRENT_SOURCE_DIR}/translations/veyra_zh_CN.qm)
    add_dependencies(veyra translations)
    qt_add_resources(veyra "i18n"
        PREFIX "/i18n"
        BASE "translations"
        FILES translations/veyra_zh_CN.qm)
else()
    message(WARNING "Qt Linguist tools were not found: the interface will stay in English.")
endif()

# The embedded Breeze icons fill the gaps of the desktop theme (all of them
# on Windows, where no icon theme exists).
file(GLOB VEYRA_ICON_FILES CONFIGURE_DEPENDS
     LIST_DIRECTORIES false
     ${CMAKE_CURRENT_SOURCE_DIR}/data/icons/breeze/*.svg)

qt_add_resources(veyra "data"
    PREFIX "/"
    BASE "data"
    FILES
        data/veyra.desktop
        ${VEYRA_ICON_FILES}
)

# The QML files double as the sources for the translation scanning.
qt_add_resources(veyra "qml"
    PREFIX "/"
    BASE "qml"
    FILES ${VEYRA_QML_FILES}
)

install(TARGETS veyra RUNTIME DESTINATION bin)
install(FILES data/veyra.desktop DESTINATION share/applications)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
