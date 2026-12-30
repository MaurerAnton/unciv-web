# Full cross-platform C++20 Unciv build configuration.
#
# Builds the 1:1 Kotlin -> C++20 translation of Unciv (src/gdx, src/unciv,
# src/desktop) across Linux, Windows, macOS, and Emscripten WebAssembly.

set(UNCIV_FULL_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(UNCIV_REPO_ROOT ${CMAKE_SOURCE_DIR})

option(UNCIV_FULL_HEADLESS "Build without SDL2 windowing/rendering backend" OFF)

# Common interface library carrying includes, C++20 flags, and cross-platform defines.
add_library(unciv_full_common INTERFACE)
target_compile_features(unciv_full_common INTERFACE cxx_std_20)
target_include_directories(unciv_full_common INTERFACE
    ${UNCIV_REPO_ROOT}/src
    ${UNCIV_REPO_ROOT}/third_party
)

if(MSVC)
    target_compile_options(unciv_full_common INTERFACE
        /MP /utf-8 /bigobj /W3 /wd4244 /wd4250 /wd4267 /wd4305 /wd4996
    )
    target_compile_definitions(unciv_full_common INTERFACE
        NOMINMAX _CRT_SECURE_NO_WARNINGS
    )
else()
    target_compile_options(unciv_full_common INTERFACE
        -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare
    )
endif()

if(NOT EMSCRIPTEN)
    find_package(Threads REQUIRED)
    target_link_libraries(unciv_full_common INTERFACE Threads::Threads)
endif()

if(UNCIV_FULL_HEADLESS OR NOT USE_SDL2)
    target_compile_definitions(unciv_full_common INTERFACE UNCIV_HEADLESS=1)
elseif(EMSCRIPTEN)
    target_compile_options(unciv_full_common INTERFACE -sUSE_SDL=2)
    target_link_options(unciv_full_common INTERFACE -sUSE_SDL=2)
    target_compile_definitions(unciv_full_common INTERFACE UNCIV_USE_SDL2=1)
else()
    find_package(SDL2 QUIET)
    if(SDL2_FOUND)
        target_link_libraries(unciv_full_common INTERFACE SDL2::SDL2)
        target_compile_definitions(unciv_full_common INTERFACE UNCIV_USE_SDL2=1)
    elseif(SDL2_LIBRARIES)
        target_include_directories(unciv_full_common INTERFACE ${SDL2_INCLUDE_DIRS})
        target_link_libraries(unciv_full_common INTERFACE ${SDL2_LIBRARIES})
        target_compile_definitions(unciv_full_common INTERFACE UNCIV_USE_SDL2=1)
    else()
        target_compile_definitions(unciv_full_common INTERFACE UNCIV_HEADLESS=1)
    endif()
endif()

# Cross-platform Kotlin/LibGDX C++20 runtime layer (src/gdx).
file(GLOB_RECURSE UNCIV_GDX_SOURCES CONFIGURE_DEPENDS
    ${UNCIV_REPO_ROOT}/src/gdx/*.cpp
)
if(UNCIV_GDX_SOURCES)
    add_library(unciv_gdx STATIC ${UNCIV_GDX_SOURCES})
    target_link_libraries(unciv_gdx PUBLIC unciv_full_common)
    target_precompile_headers(unciv_gdx PRIVATE
        <algorithm> <cmath> <cstdint> <functional> <map> <memory>
        <optional> <set> <sstream> <string> <unordered_map>
        <unordered_set> <variant> <vector>
        <nlohmann/json.hpp>
    )
endif()

# Full 1:1 Unciv core engine + UI library (src/unciv).
file(GLOB_RECURSE UNCIV_CORE_FULL_SOURCES CONFIGURE_DEPENDS
    ${UNCIV_REPO_ROOT}/src/unciv/*.cpp
)
if(UNCIV_CORE_FULL_SOURCES)
    add_library(unciv_core_full STATIC ${UNCIV_CORE_FULL_SOURCES})
    target_link_libraries(unciv_core_full PUBLIC unciv_full_common)
    if(TARGET unciv_gdx)
        target_link_libraries(unciv_core_full PUBLIC unciv_gdx)
        target_precompile_headers(unciv_core_full REUSE_FROM unciv_gdx)
    endif()
endif()

# Desktop launcher library / executable (src/desktop).
file(GLOB_RECURSE UNCIV_DESKTOP_SOURCES CONFIGURE_DEPENDS
    ${UNCIV_REPO_ROOT}/src/desktop/*.cpp
)
if(UNCIV_DESKTOP_SOURCES AND TARGET unciv_core_full)
    add_executable(unciv_desktop ${UNCIV_DESKTOP_SOURCES})
    target_link_libraries(unciv_desktop PRIVATE unciv_core_full)
    if(MSVC)
        target_link_options(unciv_desktop PRIVATE /STACK:16777216)
    endif()
    if(EMSCRIPTEN)
        set_target_properties(unciv_desktop PROPERTIES SUFFIX ".html")
    endif()
endif()

# Full C++20 test suite (tests/unciv).
file(GLOB_RECURSE UNCIV_FULL_TEST_SOURCES CONFIGURE_DEPENDS
    ${UNCIV_REPO_ROOT}/tests/unciv/*.cpp
)
if(UNCIV_FULL_TEST_SOURCES AND TARGET unciv_core_full)
    add_executable(unciv_full_tests ${UNCIV_FULL_TEST_SOURCES})
    target_link_libraries(unciv_full_tests PRIVATE unciv_core_full)
    if(MSVC)
        target_link_options(unciv_full_tests PRIVATE /STACK:16777216)
    elseif(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
        target_link_options(unciv_full_tests PRIVATE -rdynamic)
    endif()
    enable_testing()
    add_test(NAME unciv_full_tests COMMAND unciv_full_tests WORKING_DIRECTORY ${UNCIV_REPO_ROOT})
endif()
