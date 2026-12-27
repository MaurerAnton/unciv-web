# Core library
add_library(unciv_core
    core/Version.hpp
    core/GameConfig.hpp
    core/GameConfig.cpp
)

target_include_directories(unciv_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Models library
add_library(unciv_models
    models/TechColumn.hpp
    models/TechColumn.cpp
    models/Technology.hpp
    models/Technology.cpp
    models/Terrain.hpp
    models/Terrain.cpp
    models/TileImprovement.hpp
    models/TileImprovement.cpp
    models/TileResource.hpp
    models/TileResource.cpp
    models/CivStats.hpp
    models/CivStats.cpp
    models/Enums.hpp
    models/Vector2.hpp
    models/FullStats.hpp
    models/FullStats.cpp
    models/NamedStats.hpp
    models/NamedStats.cpp
    models/StringUtils.hpp
    models/StringUtils.cpp
    models/LinqCollection.hpp
    models/LinqCollection.cpp
    models/LinqHashMap.hpp
    models/LinqHashMap.cpp
    models/ICivilopedia.hpp
    models/GameBasics.hpp
    models/GameBasics.cpp
    models/BasicHelp.hpp
    models/BasicHelp.cpp
    models/Building.hpp
    models/Building.cpp
    models/HexMath.hpp
    models/HexMath.cpp
    models/GameSettings.hpp
    models/GameSettings.cpp
    models/Unit.hpp
    models/Unit.cpp
    models/UnitInfo.hpp
    models/UnitInfo.cpp
    models/CityInfo.hpp
    models/CityInfo.cpp
    models/CityBuildings.hpp
    models/CityBuildings.cpp
    models/CityPopulation.hpp
    models/CityPopulation.cpp
    models/CivilizationInfo.hpp
    models/CivilizationInfo.cpp
    models/CivilizationTech.hpp
    models/CivilizationTech.cpp
    models/TileInfo.hpp
    models/TileInfo.cpp
    models/TileMap.hpp
    models/TileMap.cpp
    models/Promotion.hpp
    models/Diplomacy.hpp
    models/Diplomacy.cpp
    models/GameInfo.hpp
    models/GameInfo.cpp
)

target_link_libraries(unciv_models PUBLIC unciv_core ${JSON_LIBRARIES})
target_include_directories(unciv_models PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Data/JSON loading
add_library(unciv_data
    data/JsonLoader.hpp
    data/Database.hpp
    data/Database.cpp
)

target_link_libraries(unciv_data PUBLIC unciv_models ${JSON_LIBRARIES})
target_include_directories(unciv_data PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Game logic library
add_library(unciv_game
    game/Tile.hpp
    game/Tile.cpp
    game/Map.hpp
    game/Map.cpp
    game/Unit.hpp
    game/Unit.cpp
    game/City.hpp
    game/City.cpp
    game/Building.hpp
    game/Building.cpp
    game/Technology.hpp
    game/Technology.cpp
    game/Player.hpp
    game/Player.cpp
    game/GameState.hpp
    game/GameState.cpp
    game/CameraStageBaseScreen.hpp
    game/CameraStageBaseScreen.cpp
    game/UnCivGame.hpp
    game/UnCivGame.cpp
    game/WorldScreen.hpp
    game/WorldScreen.cpp
    game/CityScreen.hpp
    game/CityScreen.cpp
    game/CivilopediaScreen.hpp
    game/CivilopediaScreen.cpp
    game/ImageGetter.hpp
    game/ImageGetter.cpp
    game/TileGroup.hpp
    game/TileGroup.cpp
    game/WorldTileGroup.hpp
    game/WorldTileGroup.cpp
)

target_link_libraries(unciv_game PUBLIC unciv_core unciv_models unciv_data)
target_include_directories(unciv_game PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Picker screens
add_library(unciv_pickers
    game/pickerscreens/PickerScreen.hpp
    game/pickerscreens/PickerScreen.cpp
    game/pickerscreens/BuildingPickerScreen.hpp
    game/pickerscreens/BuildingPickerScreen.cpp
    game/pickerscreens/ImprovementPickerScreen.hpp
    game/pickerscreens/ImprovementPickerScreen.cpp
    game/pickerscreens/TechPickerScreen.hpp
    game/pickerscreens/TechPickerScreen.cpp
    game/pickerscreens/GameSaver.hpp
    game/pickerscreens/GameSaver.cpp
)

target_link_libraries(unciv_pickers PUBLIC unciv_core unciv_models unciv_game unciv_data)
target_include_directories(unciv_pickers PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Rendering (placeholder - to be implemented with SDL2)
add_library(unciv_render
    render/Renderer.hpp
    render/Renderer.cpp
    render/TileRenderer.hpp
    render/TileRenderer.cpp
    render/UnitRenderer.hpp
    render/UnitRenderer.cpp
    render/UIView.hpp
    render/UIView.cpp
)

if(USE_SDL2)
    target_link_libraries(unciv_render PUBLIC ${SDL2_LIBRARIES} ${SDL2_IMAGE_LIBRARIES} ${SDL2_TTF_LIBRARIES})
endif()
target_link_libraries(unciv_render PUBLIC unciv_core unciv_models unciv_game unciv_data unciv_pickers)
target_include_directories(unciv_render PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Main executable
add_executable(unciv main.cpp)
target_link_libraries(unciv PRIVATE unciv_core unciv_models unciv_data unciv_game unciv_pickers unciv_render)