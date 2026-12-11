# RepoLift — upload, sync and release GitHub projects with SSH keys.
# Author: Kowolik Krzysztof (Z3r[0x30])
#
# Local test build:   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
# Arch Linux package: makepkg -si   (see PKGBUILD)

cmake_minimum_required(VERSION 3.25)

# The single place where the version is defined. Bump it here, in PKGBUILD (pkgver) and nowhere else:
# the executable, the window title, the status bar and the About tab all read it from here.
project(RepoLift VERSION 1.0.0 DESCRIPTION "Upload, sync and release GitHub projects with SSH keys" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Arch Linux packages live in /usr (not /usr/local), so that is the default for "cmake --install".
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "/usr" CACHE PATH "Install prefix" FORCE)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network Concurrent Svg LinguistTools)
find_package(Qt6Keychain REQUIRED)   # Arch: qtkeychain-qt6

qt_standard_project_setup()          # AUTOMOC / AUTOUIC / AUTORCC

# The code lives in source/ (not src/): makepkg uses ./src for its own work files when PKGBUILD is in the project root.
# AUTOMOC only looks at the headers that are listed as sources, so the headers are listed too.
file(GLOB_RECURSE REPOLIFT_SOURCES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/source/*.cpp"
     "${CMAKE_CURRENT_SOURCE_DIR}/source/*.hpp")

qt_add_executable(repolift ${REPOLIFT_SOURCES})

target_include_directories(repolift PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/source")

target_compile_definitions(repolift PRIVATE
    PROJECT_VERSION="${PROJECT_VERSION}"
    # Strict Qt: no deprecated Qt 5 APIs, no implicit string conversions, no foreach macro.
    QT_DISABLE_DEPRECATED_BEFORE=0x060000
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_CAST_FROM_BYTEARRAY
    QT_NO_FOREACH
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(repolift PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(repolift PRIVATE
    Qt6::Widgets
    Qt6::Network
    Qt6::Concurrent
    Qt6::Svg
    Qt6Keychain::Qt6Keychain
)

# --- embedded assets: the executable is completely self-contained --------------------------------------------------
file(GLOB_RECURSE REPOLIFT_ICON_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/*.svg")
qt_add_resources(repolift "repolift_icons"
    PREFIX "/icons"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons"
    FILES ${REPOLIFT_ICON_FILES})

file(GLOB REPOLIFT_LICENSE_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/licenses/*.txt")
qt_add_resources(repolift "repolift_licenses"
    PREFIX "/licenses"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources/licenses"
    FILES ${REPOLIFT_LICENSE_FILES})

# --- translations: Polish (default) and English, compiled into the executable (":/i18n/app_xx.qm") ------------------
qt_add_translations(repolift
    TS_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/translations/app_pl.ts"
        "${CMAKE_CURRENT_SOURCE_DIR}/translations/app_en.ts"
    RESOURCE_PREFIX "/i18n")

# --- installation (paths are relative to the prefix: /usr for the package) -----------------------------------------
include(GNUInstallDirs)
install(TARGETS repolift RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES data/repolift.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES resources/icons/repolift.svg
        DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/repolift")
