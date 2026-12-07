cmake_minimum_required(VERSION 3.28)
project(CMakeSFMLProject LANGUAGES CXX)

set(BINARY_NAME smw)
set (CMAKE_CXX_STANDARD 17)
set(ASSETS_DIR ${PROJECT_SOURCE_DIR}/assets)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

include(FetchContent)
# The game uses SFML's graphics and audio only; skipping the network module
# also skips its dependencies.
set(SFML_BUILD_NETWORK OFF)
FetchContent_Declare(SFML
    GIT_REPOSITORY https://github.com/SFML/SFML.git
    GIT_TAG 3.1.0
    GIT_SHALLOW ON
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(SFML)

file(GLOB_RECURSE MAIN_SOURCES CONFIGURE_DEPENDS "src/*.cpp" "src/*.c")
list(REMOVE_ITEM MAIN_SOURCES ${PROJECT_SOURCE_DIR}/src/main.cpp)

# shared by the game and the tests
add_library(smw_core STATIC ${MAIN_SOURCES})
target_compile_features(smw_core PUBLIC cxx_std_17)
target_link_libraries(smw_core PUBLIC SFML::Graphics SFML::Audio)
# target_link_libraries(smw_core PUBLIC sfml-graphics sfml-audio)
target_include_directories(smw_core PUBLIC
"vendor"
"src/core"
"src/actors"
"src/world"
"src/render"
"src/audio"
"src/particles"
)
target_compile_definitions(smw_core PUBLIC SFML3)

add_executable(${BINARY_NAME} src/main.cpp)
target_link_libraries(${BINARY_NAME} PRIVATE smw_core)

enable_testing()
add_executable(smw_tests tests/main.cpp tests/render_tests.cpp tests/slope_tests.cpp tests/camera_tests.cpp tests/level_tests.cpp)
target_link_libraries(smw_tests PRIVATE smw_core)
add_test(NAME render_tests COMMAND smw_tests WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# The level editor as an application: editor/'s web page, served by a small
# local server built on the game's own code (editor/app), in its own window.
find_package(Threads REQUIRED)
add_executable(smw_editor editor/app/main.cpp)
target_link_libraries(smw_editor PRIVATE smw_core Threads::Threads)

# The window is the system's web view. On Linux that's WebKitGTK; without its
# development files the editor still builds, and opens in the browser instead.
#   Fedora: sudo dnf install gtk4-devel webkitgtk6.0-devel
#   Ubuntu: sudo apt install libgtk-4-dev libwebkitgtk-6.0-dev
set(SMW_EDITOR_WINDOW ON)
if(UNIX AND NOT APPLE)
    # Which WebKitGTK there is, newest first, each with the GTK it goes with.
    # (Said outright to the webview library: left to choose, it picks the
    # wrong GTK when CMake configures a second time.)
    set(WEBVIEW_WEBKITGTK_API "")
    find_package(PkgConfig)
    if(PkgConfig_FOUND)
        pkg_check_modules(SMW_WEBKITGTK_60 QUIET webkitgtk-6.0 gtk4)
        pkg_check_modules(SMW_WEBKITGTK_41 QUIET webkit2gtk-4.1 gtk+-3.0)
        pkg_check_modules(SMW_WEBKITGTK_40 QUIET webkit2gtk-4.0 gtk+-3.0)
        if(SMW_WEBKITGTK_60_FOUND)
            set(WEBVIEW_WEBKITGTK_API 6.0)
        elseif(SMW_WEBKITGTK_41_FOUND)
            set(WEBVIEW_WEBKITGTK_API 4.1)
        elseif(SMW_WEBKITGTK_40_FOUND)
            set(WEBVIEW_WEBKITGTK_API 4.0)
        endif()
    endif()
    if(WEBVIEW_WEBKITGTK_API STREQUAL "")
        set(SMW_EDITOR_WINDOW OFF)
        message(STATUS "WebKitGTK not found: smw_editor will open in the web browser instead of its own window")
    else()
        message(STATUS "smw_editor: window with WebKitGTK ${WEBVIEW_WEBKITGTK_API}")
    endif()
endif()
if(SMW_EDITOR_WINDOW)
    FetchContent_Declare(webview
        GIT_REPOSITORY https://github.com/webview/webview.git
        GIT_TAG 0.12.0
        GIT_SHALLOW ON
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(webview)
    target_link_libraries(smw_editor PRIVATE webview::core)
    target_compile_definitions(smw_editor PRIVATE SMW_EDITOR_WINDOW)
endif()

add_custom_target(link_target ALL
    COMMAND ${CMAKE_COMMAND} -E create_symlink ${ASSETS_DIR} ${CMAKE_BINARY_DIR}/bin/assets
    COMMAND ${CMAKE_COMMAND} -E create_symlink ${PROJECT_SOURCE_DIR}/editor ${CMAKE_BINARY_DIR}/bin/editor)