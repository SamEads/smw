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

add_custom_target(link_target ALL COMMAND ${CMAKE_COMMAND} -E create_symlink ${ASSETS_DIR} ${CMAKE_BINARY_DIR}/bin/assets)