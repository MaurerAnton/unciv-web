cmake_minimum_required(VERSION 3.16)
project(UnCiv VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_BUILD_TYPE STREQUAL "")
    set(CMAKE_BUILD_TYPE Release)
endif()

option(BUILD_TESTS "Build tests" OFF)
option(USE_SDL2 "Use SDL2 for rendering" ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(JSON nlohmann_json REQUIRED)

if(USE_SDL2)
    pkg_check_modules(SDL2 sdl2 REQUIRED)
    pkg_check_modules(SDL2_IMAGE SDL2_image REQUIRED)
    pkg_check_modules(SDL2_TTF SDL2_ttf REQUIRED)
endif()

add_subdirectory(src)