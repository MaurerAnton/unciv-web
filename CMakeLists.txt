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
# The browser target: set by emcmake (or by hand), see the end of this file.
option(UNCIV_WASM "Build the browser target (Emscripten)" ${EMSCRIPTEN})
option(BUILD_UNCIV_FULL "Build full cross-platform C++20 Unciv translation" OFF)
option(UNCIV_FULL_ONLY "Build only the full C++20 Unciv translation targets" OFF)

if(BUILD_UNCIV_FULL)
    add_subdirectory(src/unciv)
endif()

if(UNCIV_FULL_ONLY)
    return()
endif()

if(NOT UNCIV_WASM)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(JSON nlohmann_json REQUIRED)

    if(USE_SDL2)
        pkg_check_modules(SDL2 sdl2 REQUIRED)
        pkg_check_modules(SDL2_IMAGE SDL2_image REQUIRED)
        pkg_check_modules(SDL2_TTF SDL2_ttf REQUIRED)
        # src/CMakeLists.txt links the SDL2 libraries to unciv_render but leaves
        # the headers to be found another way; say here where they are, since
        # src/ is not to be edited.
        include_directories(${SDL2_INCLUDE_DIRS} ${SDL2_IMAGE_INCLUDE_DIRS} ${SDL2_TTF_INCLUDE_DIRS})
        link_directories(${SDL2_LIBRARY_DIRS} ${SDL2_IMAGE_LIBRARY_DIRS} ${SDL2_TTF_LIBRARY_DIRS})
    endif()

    add_subdirectory(src)
else()
    #
    # The game in a browser.
    #
    #   emcmake cmake -S . -B build-web -DUNCIV_WASM=ON
    #   cmake --build build-web
    #
    # Everything the port has is taken except src/render (which draws with SDL2
    # and is not ported far enough to draw anything yet anyway); src/web/WebApi.cpp
    # drives the model layer instead and hands json to the page in web/. Where the
    # port's own build keeps a list of its files, this one asks for them, so
    # whatever is added to the port lands in the browser build as well.
    #
    # nlohmann/json comes with the repository (third_party/), since there is
    # nothing to look it up with where emscripten keeps its own headers.
    include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src)
    include_directories(${CMAKE_CURRENT_SOURCE_DIR}/third_party)

    file(GLOB UNCIV_WEB_SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/data/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/models/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/web/*.cpp)

    add_executable(unciv_web ${UNCIV_WEB_SOURCES})
    target_compile_options(unciv_web PRIVATE -O2)
    set_target_properties(unciv_web PROPERTIES OUTPUT_NAME unciv SUFFIX ".js")

    # What the page may call, and how the game's own json data reaches it.
    target_link_options(unciv_web PRIVATE
        "SHELL:-sEXPORTED_FUNCTIONS=_unciv_new_game,_unciv_new_game_ex,_unciv_state,_unciv_next_turn,_unciv_constructions,_unciv_set_production,_unciv_buy,_unciv_move_unit,_unciv_reachable_tiles,_unciv_do_action,_unciv_worker_improvements,_unciv_build_improvement,_unciv_unit_promotions,_unciv_promote_unit,_unciv_attack_targets,_unciv_attack,_unciv_attack_city,_unciv_city_bombard_targets,_unciv_city_bombard,_unciv_buy_tile,_unciv_toggle_tile_work,_unciv_assign_specialist,_unciv_toggle_raze,_unciv_techs,_unciv_choose_tech,_unciv_policies,_unciv_adopt_policy,_unciv_pick_great_person,_unciv_diplomacy,_unciv_diplomacy_action,_unciv_civilizations,_unciv_difficulties,_unciv_set_difficulty,_unciv_city,_unciv_save,_unciv_load,_unciv_continue_game,_malloc,_free"
        "SHELL:-sEXPORTED_RUNTIME_METHODS=cwrap,ccall,UTF8ToString,lengthBytesUTF8,stringToUTF8"
        "SHELL:--preload-file ${CMAKE_CURRENT_SOURCE_DIR}/data/jsons@data/jsons"
        "SHELL:-sALLOW_MEMORY_GROWTH=1"
        "SHELL:-sMODULARIZE=1"
        "SHELL:-sEXPORT_NAME=UncivModule"
        "SHELL:-sENVIRONMENT=web"
        "SHELL:-sEXIT_RUNTIME=0")
endif()
