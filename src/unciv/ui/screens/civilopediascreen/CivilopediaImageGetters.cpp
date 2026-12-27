#include "unciv/ui/screens/civilopediascreen/CivilopediaImageGetters.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unit/UnitNameGroup.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/tilegroups/TileGroup.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"
#include "unciv/ui/components/widgets/IconCircleGroup.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaCategories.hpp"
#include "unciv/view/TileView.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace unciv::ui::screens::civilopediascreen {

namespace {

/** Cached `TileSetStrings` fallback for `terrainImage` when the caller does not supply one. */
std::shared_ptr<components::tilegroups::TileSetStrings> defaultTileSetStrings(
    const models::ruleset::Ruleset& ruleset) {
    const models::metadata::GameSettings settings =
        UncivGame::isCurrentInitialized() ? UncivGame::current().settings
                                          : models::metadata::GameSettings();
    return std::make_shared<components::tilegroups::TileSetStrings>(ruleset, settings);
}

} // namespace

// --- terrainImage ---

std::shared_ptr<gdx::Group> CivilopediaImageGetters::terrainImage(
    const models::ruleset::tile::Terrain& terrain,
    const models::ruleset::Ruleset& ruleset,
    float imageSize,
    std::shared_ptr<components::tilegroups::TileSetStrings> tileSetStrings) {
    using models::ruleset::tile::TerrainType;
    using models::ruleset::tile::TerrainTypeUtil;

    logic::map::tile::Tile tile;
    tile.ruleset = &ruleset;

    // baseTerrainFromOccursOn = terrain.occursOn.mapNotNull { ruleset.terrains[it] }
    //     .lastOrNull { it.type.isBaseTerrain }?.name
    //   ?: ruleset.terrains.values.firstOrNull { it.type == TerrainType.Land }?.name
    //   ?: ruleset.terrains.keys.first()
    std::string baseTerrainFromOccursOn;
    for (const std::string& occursOnName : terrain.occursOn) {
        const auto* candidate = ruleset.terrains.getPtr(occursOnName);
        if (candidate == nullptr) continue;
        if (TerrainTypeUtil::isBaseTerrain(candidate->type)) {
            baseTerrainFromOccursOn = candidate->name;
        }
    }
    if (baseTerrainFromOccursOn.empty()) {
        for (const auto& entry : ruleset.terrains) {
            if (entry.second.type == TerrainType::Land) {
                baseTerrainFromOccursOn = entry.second.name;
                break;
            }
        }
    }
    if (baseTerrainFromOccursOn.empty() && !ruleset.terrains.empty()) {
        baseTerrainFromOccursOn = ruleset.terrains.begin()->first;
    }

    switch (terrain.type) {
        case TerrainType::NaturalWonder: {
            tile.naturalWonder = terrain.name;
            if (terrain.turnsInto.has_value() &&
                ruleset.terrains.contains(*terrain.turnsInto)) {
                tile.baseTerrain = *terrain.turnsInto;
            } else {
                tile.baseTerrain = baseTerrainFromOccursOn;
            }
            break;
        }
        case TerrainType::TerrainFeature: {
            tile.baseTerrain = baseTerrainFromOccursOn;
            tile.setTerrainTransients();
            tile.addTerrainFeature(terrain.name);
            break;
        }
        default:
            tile.baseTerrain = terrain.name;
            break;
    }
    tile.setTerrainTransients();

    // TileGroup normally spills out of its bounding box
    const float groupSize = imageSize * 36.0f / 54.0f;
    if (!tileSetStrings) {
        tileSetStrings = defaultTileSetStrings(ruleset);
    }
    // `TileView::forSingleTile` owns its backing TileMap/TileMapView through the returned view,
    // so the view is anchored in the group's user object to keep it alive.
    auto tileView = std::make_shared<view::TileView>(view::TileView::forSingleTile(tile));
    auto group = std::make_shared<components::tilegroups::TileGroup>(
        tileView.get(), std::move(tileSetStrings), groupSize);
    group->setUserObject(tileView);
    group->isForMapEditorIcon = true;
    group->update();
    return group;
}

// --- Lambda factories ---

CivilopediaImageGetter CivilopediaImageGetters::construction() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        return images::ImageGetter::getConstructionPortrait(name, size);
    };
}

CivilopediaImageGetter CivilopediaImageGetters::improvement() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        return images::ImageGetter::getImprovementPortrait(name, size);
    };
}

CivilopediaImageGetter CivilopediaImageGetters::nation() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        const auto& ruleset = images::ImageGetter::ruleset();
        const auto* nation = ruleset.nations.getPtr(name);
        if (nation == nullptr) return nullptr;
        return images::ImageGetter::getNationPortrait(*nation, size);
    };
}

CivilopediaImageGetter CivilopediaImageGetters::policy() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        const std::string suffix = models::ruleset::Policy::branchCompleteSuffix;
        const bool complete = gdx::str::endsWith(name, suffix);
        const std::string policyName =
            complete ? gdx::str::replaceAll(name, suffix, std::string()) : name;

        // result is nullable: policy branch complete have no icons but are linked ->
        // nonexistence must be passed down
        auto tryImage = [size](const std::string& path,
                               const gdx::Color& color) -> std::shared_ptr<gdx::Actor> {
            if (!images::ImageGetter::imageExists(path)) return nullptr;
            auto image = images::ImageGetter::getImage(path);
            if (!image) return nullptr;
            components::extensions::setSize(*image, size * policyInnerSize);
            image->setColor(color);
            return components::extensions::surroundWithCircle(image, size);
        };

        const gdx::Color branchColor =
            complete ? gdx::Color::BROWN : components::extensions::charcoalColor();
        if (auto branchImage = tryImage(policyBranchIconFolder + std::string("/") + policyName,
                                        branchColor)) {
            return branchImage;
        }
        return tryImage(policyIconFolder + std::string("/") + name, gdx::Color::BROWN);
    };
}

CivilopediaImageGetter CivilopediaImageGetters::resource() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        return images::ImageGetter::getResourcePortrait(name, size);
    };
}

CivilopediaImageGetter CivilopediaImageGetters::technology() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        return images::ImageGetter::getTechIconPortrait(name, size);
    };
}

CivilopediaImageGetter CivilopediaImageGetters::promotion() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        return images::ImageGetter::getPromotionPortrait(name, size);
    };
}

CivilopediaImageGetter CivilopediaImageGetters::unitNameGroup() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        // Use the first applicable unit's portrait
        const auto& ruleset = images::ImageGetter::ruleset();
        const auto* group = ruleset.unitNameGroups.getPtr(name);
        if (group != nullptr) {
            const auto units = group->getUnits(ruleset);
            if (!units.empty() && units.front() != nullptr) {
                return images::ImageGetter::getConstructionPortrait(units.front()->name, size);
            }
        }
        auto image = images::ImageGetter::getImage("OtherIcons/UnitNameGroups");
        if (image) {
            components::extensions::setSize(*image, size);
        }
        return image;
    };
}

CivilopediaImageGetter CivilopediaImageGetters::terrain() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        const auto& ruleset = images::ImageGetter::ruleset();
        const auto* terrain = ruleset.terrains.getPtr(name);
        if (terrain == nullptr) return nullptr;
        return terrainImage(*terrain, ruleset, size);
    };
}

CivilopediaImageGetter CivilopediaImageGetters::belief() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        return images::ImageGetter::getReligionPortrait(name, size);
    };
}

CivilopediaImageGetter CivilopediaImageGetters::victoryType() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        return images::ImageGetter::getVictoryTypeIcon(name, size);
    };
}

CivilopediaImageGetter CivilopediaImageGetters::unitType() {
    return [](const std::string& name, float size) -> std::shared_ptr<gdx::Actor> {
        // UnitMovementType.entries.firstOrNull { "Domain: [${it.name}]" == name }
        //     ?.let { "UnitTypeIcons/Domain${it.name}" } ?: "UnitTypeIcons/$name"
        std::string path = "UnitTypeIcons/" + name;
        for (models::ruleset::unit::UnitMovementType movementType :
             models::ruleset::unit::UnitMovementTypeUtil::entries()) {
            const std::string& movementName =
                models::ruleset::unit::UnitMovementTypeUtil::name(movementType);
            if ("Domain: [" + movementName + "]" == name) {
                path = "UnitTypeIcons/Domain" + movementName;
                break;
            }
        }
        if (!images::ImageGetter::imageExists(path)) return nullptr;
        auto image = images::ImageGetter::getImage(path);
        if (image) {
            components::extensions::setSize(*image, size);
        }
        return image;
    };
}

CivilopediaImageGetter CivilopediaImageGetters::forCategory(CivilopediaCategories category) {
    switch (category) {
        case CivilopediaCategories::Building:
        case CivilopediaCategories::Wonder:
        case CivilopediaCategories::Unit:
            return construction();
        case CivilopediaCategories::Resource:
            return resource();
        case CivilopediaCategories::Terrain:
            return terrain();
        case CivilopediaCategories::Improvement:
            return improvement();
        case CivilopediaCategories::UnitType:
            return unitType();
        case CivilopediaCategories::Nation:
            return nation();
        case CivilopediaCategories::Technology:
            return technology();
        case CivilopediaCategories::Promotion:
            return promotion();
        case CivilopediaCategories::Policy:
            return policy();
        case CivilopediaCategories::Belief:
            return belief();
        case CivilopediaCategories::Victory:
            return victoryType();
        case CivilopediaCategories::UnitNameGroup:
            return unitNameGroup();
        case CivilopediaCategories::Personality:
        case CivilopediaCategories::Tutorial:
        case CivilopediaCategories::Difficulty:
        case CivilopediaCategories::Era:
        case CivilopediaCategories::Speed:
            return CivilopediaImageGetter{};
    }
    return CivilopediaImageGetter{};
}

} // namespace unciv::ui::screens::civilopediascreen
