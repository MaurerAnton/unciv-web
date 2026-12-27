#include "unciv/ui/components/tilegroups/layers/TileLayerTerrain.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"
#include "unciv/ui/components/tilegroups/layers/TileMapLayer.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>

namespace unciv::ui::components::tilegroups::layers {

namespace {

const models::tilesets::TileSetConfig& resolveTileSetConfig(const TileLayer::RuntimeHooks& hooks,
                                                            const TileSetStrings* strings) {
    if (strings != nullptr && hooks.getTileSetConfig) {
        if (const auto* cfg = hooks.getTileSetConfig(*strings)) {
            return *cfg;
        }
    }
    static const models::tilesets::TileSetConfig defaultConfig{};
    return defaultConfig;
}

bool showPixelImprovementsSetting() {
    if (UncivGame::isCurrentInitialized()) {
        return UncivGame::current().settings.showPixelImprovements;
    }
    return true;
}

std::string getStringsTileOrEmpty(const TileLayer::RuntimeHooks& hooks,
                                  const TileSetStrings* strings,
                                  const std::string& name) {
    if (strings != nullptr && hooks.getStringsTile) {
        return hooks.getStringsTile(*strings, name);
    }
    return name;
}

std::string takeAfterLastSlash(const std::string& path) {
    const std::size_t pos = path.rfind('/');
    return (pos == std::string::npos) ? path : path.substr(pos + 1U);
}

gdx::Color resolveBaseScreenClearColor(const TileLayer::RuntimeHooks& hooks) {
    if (hooks.getBaseScreenClearColor) {
        return hooks.getBaseScreenClearColor();
    }
    // Mirrors BaseScreen.clearColor default: Color(0f, 0f, 0.2f, 1f).
    return gdx::Color(0.0f, 0.0f, 0.2f, 1.0f);
}

bool matchesFilterMinimal(const TileLayer::RuntimeHooks& hooks,
                          const view::TileView& originTileView,
                          const std::string& filter) {
    if (hooks.getTileViewCachedTerrainNameSet) {
        const auto nameSet = hooks.getTileViewCachedTerrainNameSet(originTileView);
        if (nameSet.find(filter) != nameSet.end()) {
            return true;
        }
    }
    if (hooks.getTileViewBaseTerrainObject) {
        if (const auto* baseTerrainObj = hooks.getTileViewBaseTerrainObject(originTileView)) {
            if (models::ruleset::tile::TerrainTypeUtil::name(baseTerrainObj->type) == filter) {
                return true;
            }
        }
    } else if (hooks.getTileViewRuleset && hooks.getTileViewBaseTerrain) {
        if (const auto* ruleset = hooks.getTileViewRuleset(originTileView)) {
            const std::string baseName = hooks.getTileViewBaseTerrain(originTileView);
            if (const auto* baseTerrainObj = ruleset->terrains.getPtr(baseName)) {
                if (models::ruleset::tile::TerrainTypeUtil::name(baseTerrainObj->type) == filter) {
                    return true;
                }
            }
        }
    }
    return false;
}

const models::ruleset::tile::Terrain* resolveBaseTerrainObject(
    const TileLayer::RuntimeHooks& hooks,
    const view::TileView& tileView) {
    if (hooks.getTileViewBaseTerrainObject) {
        if (const auto* terrain = hooks.getTileViewBaseTerrainObject(tileView)) {
            return terrain;
        }
    }
    if (hooks.getTileViewRuleset && hooks.getTileViewBaseTerrain) {
        if (const auto* ruleset = hooks.getTileViewRuleset(tileView)) {
            return ruleset->terrains.getPtr(hooks.getTileViewBaseTerrain(tileView));
        }
    }
    return nullptr;
}

} // namespace

TileLayerTerrain::TileLayerTerrain(TileGroup& tileGroupRef, float layerSize)
    : TileLayer(tileGroupRef, layerSize) {}

std::vector<std::string> TileLayerTerrain::getTerrainImageLocations(
    const std::vector<std::string>& terrainSequence) const {
    const auto hooks = getRuntimeHooks();
    const auto& config = resolveTileSetConfig(hooks, strings);
    const std::string allTerrains = gdx::str::join(terrainSequence, "+");

    if (const auto* variantList = config.ruleVariants.getPtr(allTerrains)) {
        std::vector<std::string> result;
        result.reserve(variantList->size());
        for (const auto& entry : *variantList) {
            result.push_back(getStringsTileOrEmpty(hooks, strings, entry));
        }
        return result;
    }

    const std::string allTerrainTile = getStringsTileOrEmpty(hooks, strings, allTerrains);
    if (detail::imageExistsHooked(allTerrainTile)) {
        return {allTerrainTile};
    }

    std::vector<std::string> result;
    result.reserve(terrainSequence.size());
    for (const auto& terrain : terrainSequence) {
        result.push_back(detail::orFallbackHooked(
            strings, [&hooks, &terrain](const TileSetStrings& s) -> std::string {
                return hooks.getStringsTile ? hooks.getStringsTile(s, terrain) : terrain;
            }));
    }
    return result;
}

std::vector<std::string> TileLayerTerrain::getImprovementAndResourceImages(
    const std::vector<std::string>& resourceAndImprovementSequence) const {
    const auto hooks = getRuntimeHooks();
    const std::string joined = gdx::str::join(resourceAndImprovementSequence, "+");
    const std::string altogether = getStringsTileOrEmpty(hooks, strings, joined);
    if (detail::imageExistsHooked(altogether)) {
        return {altogether};
    }

    std::vector<std::string> result;
    result.reserve(resourceAndImprovementSequence.size());
    for (const auto& entry : resourceAndImprovementSequence) {
        result.push_back(detail::orFallbackHooked(
            strings, [&hooks, &entry](const TileSetStrings& s) -> std::string {
                return hooks.getStringsTile ? hooks.getStringsTile(s, entry) : entry;
            }));
    }
    return result;
}

bool TileLayerTerrain::usePillagedImprovementImage(const view::TileView& tileView) const {
    const auto hooks = getRuntimeHooks();
    const bool improvementIsPillaged =
        hooks.isTileViewImprovementPillaged ? hooks.isTileViewImprovementPillaged(tileView) : false;
    if (!improvementIsPillaged || !showPixelImprovementsSetting()) {
        return false;
    }
    const std::optional<std::string> shownImprovement =
        hooks.getTileViewShownImprovement ? hooks.getTileViewShownImprovement(tileView)
                                          : std::nullopt;
    if (!shownImprovement.has_value()) {
        return false;
    }
    return detail::imageExistsHooked(
        getStringsTileOrEmpty(hooks, strings, *shownImprovement + "-Pillaged"));
}

std::vector<std::string> TileLayerTerrain::getTileBaseImageLocations(
    const view::CivView* viewingCiv) {
    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView) {
        return {};
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return {};
    }

    const bool isForceVisible =
        hooks.isTileViewForceVisible ? hooks.isTileViewForceVisible(*tileView) : false;

    if (viewingCiv == nullptr && !isForceVisible) {
        if (strings != nullptr && hooks.getStringsHexagonList) {
            return hooks.getStringsHexagonList(*strings);
        }
        if (strings != nullptr && hooks.getStringsHexagon) {
            return {hooks.getStringsHexagon(*strings)};
        }
        return {};
    }

    const bool showPixelImprovements = showPixelImprovementsSetting();

    const std::optional<std::string> shownImprovement =
        (!showPixelImprovements || !hooks.getTileViewShownImprovement)
            ? std::nullopt
            : hooks.getTileViewShownImprovement(*tileView);

    const models::ruleset::tile::TileResource* viewableResource =
        (!showPixelImprovements || !hooks.getTileViewViewableResource)
            ? nullptr
            : hooks.getTileViewViewableResource(*tileView, isForceVisible ? nullptr : viewingCiv);

    std::vector<std::string> resourceAndImprovementSequence;
    if (viewableResource != nullptr || shownImprovement.has_value()) {
        if (viewableResource != nullptr) {
            resourceAndImprovementSequence.push_back(viewableResource->name);
        }
        if (shownImprovement.has_value()) {
            if (usePillagedImprovementImage(*tileView)) {
                resourceAndImprovementSequence.push_back(*shownImprovement + "-Pillaged");
            } else {
                resourceAndImprovementSequence.push_back(*shownImprovement);
            }
        }
    }

    const std::string baseTerrain =
        hooks.getTileViewBaseTerrain ? hooks.getTileViewBaseTerrain(*tileView) : std::string{};
    const std::optional<std::string> naturalWonder =
        hooks.getTileViewNaturalWonder ? hooks.getTileViewNaturalWonder(*tileView) : std::nullopt;
    const std::vector<std::string> terrainFeatures =
        hooks.getTileViewTerrainFeatures ? hooks.getTileViewTerrainFeatures(*tileView)
                                         : std::vector<std::string>{};

    std::vector<std::string> terrainImages;
    if (naturalWonder.has_value()) {
        terrainImages.push_back(baseTerrain);
        terrainImages.push_back(*naturalWonder);
    } else if (terrainFeatures.empty()) {
        // Very common case, most oceans have nothing else going on.
        terrainImages.push_back(baseTerrain);
    } else {
        terrainImages.reserve(1U + terrainFeatures.size());
        terrainImages.push_back(baseTerrain);
        terrainImages.insert(terrainImages.end(), terrainFeatures.begin(), terrainFeatures.end());
    }

    const std::vector<std::string> edgeImages = getEdgeTileLocations();

    std::string allTogether;
    if (!resourceAndImprovementSequence.empty()) {
        std::vector<std::string> combined = terrainImages;
        combined.insert(combined.end(),
                        resourceAndImprovementSequence.begin(),
                        resourceAndImprovementSequence.end());
        allTogether = gdx::str::join(combined, "+");
    } else if (!naturalWonder.has_value() && terrainFeatures.empty()) {
        allTogether = baseTerrain; // single string
    } else {
        allTogether = gdx::str::join(terrainImages, "+");
    }

    const std::string allTogetherLocation = getStringsTileOrEmpty(hooks, strings, allTogether);
    const auto& config = resolveTileSetConfig(hooks, strings);

    std::vector<std::string> baseHexagon;
    if (config.useColorAsBaseTerrain && strings != nullptr && hooks.getStringsHexagon) {
        baseHexagon.push_back(hooks.getStringsHexagon(*strings));
    }

    // If the tilesetconfig *explicitly* lists the terrains+improvements etc, we can't know where
    // in that list to place the edges - so we default to placing them over everything else.
    // If there is no explicit list, then we can know to place them between the terrain and the
    // improvement.
    if (const auto* ruleVariantList = config.ruleVariants.getPtr(allTogether)) {
        for (const auto& entry : *ruleVariantList) {
            baseHexagon.push_back(getStringsTileOrEmpty(hooks, strings, entry));
        }
        baseHexagon.insert(baseHexagon.end(), edgeImages.begin(), edgeImages.end());
        return baseHexagon;
    }

    if (detail::imageExistsHooked(allTogetherLocation)) {
        baseHexagon.push_back(allTogetherLocation);
        baseHexagon.insert(baseHexagon.end(), edgeImages.begin(), edgeImages.end());
        return baseHexagon;
    }

    if (naturalWonder.has_value()) {
        std::vector<std::string> result = getNaturalWonderBackupImage(std::move(baseHexagon));
        result.insert(result.end(), edgeImages.begin(), edgeImages.end());
        return result;
    }

    const std::vector<std::string> terrainLocations = getTerrainImageLocations(terrainImages);
    baseHexagon.insert(baseHexagon.end(), terrainLocations.begin(), terrainLocations.end());
    baseHexagon.insert(baseHexagon.end(), edgeImages.begin(), edgeImages.end());
    if (!resourceAndImprovementSequence.empty()) {
        const std::vector<std::string> impResLocations =
            getImprovementAndResourceImages(resourceAndImprovementSequence);
        baseHexagon.insert(baseHexagon.end(), impResLocations.begin(), impResLocations.end());
    }
    return baseHexagon;
}

std::vector<std::string> TileLayerTerrain::getEdgeTileLocations() {
    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView || !hooks.getTileGroupNeighbors) {
        return {};
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return {};
    }

    std::vector<std::string> result;
    const std::vector<view::TileView*> neighbors = hooks.getTileGroupNeighbors(tileGroup);
    for (view::TileView* neighbor : neighbors) {
        if (neighbor == nullptr) {
            continue;
        }
        auto it = neighborEdgeDataByNeighbor_.find(neighbor);
        if (it == neighborEdgeDataByNeighbor_.end()) {
            const int clockPosition =
                hooks.getTileViewNeighborClockPosition
                    ? hooks.getTileViewNeighborClockPosition(*tileView, *neighbor)
                    : -1;
            const std::optional<logic::map::NeighborDirection> direction =
                logic::map::NeighborDirectionUtil::fromClockPosition(clockPosition);
            auto inserted =
                neighborEdgeDataByNeighbor_.emplace(neighbor, NeighborEdgeData(neighbor, direction));
            it = inserted.first;
        }
        const std::vector<std::string> matched = getMatchingEdges(it->second);
        result.insert(result.end(), matched.begin(), matched.end());
    }
    return result;
}

std::vector<std::string> TileLayerTerrain::getMatchingEdges(NeighborEdgeData& neighborEdgeData) {
    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView || neighborEdgeData.neighbor == nullptr) {
        return {};
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return {};
    }

    const std::unordered_set<std::string> currentOurTerrains =
        hooks.getTileViewCachedTerrainNameSet ? hooks.getTileViewCachedTerrainNameSet(*tileView)
                                              : std::unordered_set<std::string>{};
    const std::unordered_set<std::string> currentNeighborTerrains =
        hooks.getTileViewCachedTerrainNameSet
            ? hooks.getTileViewCachedTerrainNameSet(*neighborEdgeData.neighbor)
            : std::unordered_set<std::string>{};

    // If the terrain data is still up to date, use the cached filenames
    if (neighborEdgeData.ourTerrains == currentOurTerrains &&
        neighborEdgeData.neighborTerrains == currentNeighborTerrains) {
        return neighborEdgeData.edgeFileNames;
    }

    if (!neighborEdgeData.direction.has_value()) {
        return {};
    }
    if (strings == nullptr || !hooks.getStringsEdgeImagesForDirection) {
        return {};
    }

    const std::vector<EdgeTileImage> possibleEdgeImages =
        hooks.getStringsEdgeImagesForDirection(*strings, *neighborEdgeData.direction);
    if (possibleEdgeImages.empty()) {
        return {};
    }

    std::vector<std::string> cachedFileNames;
    for (const auto& edgeImage : possibleEdgeImages) {
        if (!matchesFilterMinimal(hooks, *tileView, edgeImage.originTileFilter)) {
            continue;
        }
        if (!matchesFilterMinimal(hooks, *neighborEdgeData.neighbor, edgeImage.destinationTileFilter)) {
            continue;
        }
        cachedFileNames.push_back(edgeImage.imagePath);
    }

    neighborEdgeData.ourTerrains = currentOurTerrains;
    neighborEdgeData.neighborTerrains = currentNeighborTerrains;
    neighborEdgeData.edgeFileNames = cachedFileNames;
    return cachedFileNames;
}

void TileLayerTerrain::updateTileImage(const view::CivView* viewingCiv) {
    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView) {
        return;
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return;
    }

    const std::vector<std::string> tileBaseImageLocations = getTileBaseImageLocations(viewingCiv);

    // Owned tiles can use an era or style specific image, so a new owner can change the images
    // even when the base locations don't.
    std::optional<std::string> ownerKey = std::nullopt;
    const view::ForeignCityView* owningCity =
        hooks.getTileViewOwningCity ? hooks.getTileViewOwningCity(*tileView) : nullptr;
    if (owningCity != nullptr && hooks.getTileViewOwner) {
        if (const view::ForeignCivView* owner = hooks.getTileViewOwner(*tileView)) {
            const models::ruleset::tech::Era* era =
                hooks.getForeignCivEra ? hooks.getForeignCivEra(*owner) : nullptr;
            const std::string eraName = (era != nullptr) ? era->name : std::string{};
            const std::string styleOrCivName =
                hooks.getForeignCivStyleOrCivName ? hooks.getForeignCivStyleOrCivName(*owner)
                                                  : std::string{};
            ownerKey = eraName + "/" + styleOrCivName;
        }
    }

    if (ownerKey == tileImageOwnerKey_ &&
        tileBaseImageLocations.size() == tileImageIdentifiers_.size()) {
        bool allSame = true;
        for (std::size_t i = 0; i < tileBaseImageLocations.size(); ++i) {
            if (tileImageIdentifiers_[i] != tileBaseImageLocations[i]) {
                allSame = false;
                break;
            }
        }
        if (allSame) {
            // All image identifiers are the same as the current ones, no need to change anything.
            return;
        }
    }

    tileImageIdentifiers_ = tileBaseImageLocations;
    tileImageOwnerKey_ = ownerKey;

    // Record where old terrain images sit in TileMapLayer so new ones can be inserted at
    // the same position, preserving the isometric Z-order established at map construction.
    int mapInsertIdx = -1;
    if (parentMapLayer != nullptr && !tileBaseImages.empty()) {
        const auto& mapChildren = parentMapLayer->getChildren();
        const auto it = std::find_if(
            mapChildren.begin(), mapChildren.end(),
            [target = tileBaseImages.front().get()](const std::shared_ptr<gdx::Actor>& child) {
                return child.get() == target;
            });
        if (it != mapChildren.end()) {
            mapInsertIdx = static_cast<int>(std::distance(mapChildren.begin(), it));
        }
    }
    // In ownedActors, terrain images precede river images; new terrain replaces from index 0.
    int ownedInsertIdx = (mapInsertIdx >= 0) ? 0 : -1;

    for (std::size_t i = 0; i < tileBaseImages.size(); ++i) {
        removeOwnedActor(tileBaseImages[i]);
    }
    tileBaseImages.clear();

    int nextMapIdx = mapInsertIdx;
    int nextOwnedIdx = ownedInsertIdx;

    const auto& config = resolveTileSetConfig(hooks, strings);
    const logic::map::HexCoord tilePos =
        hooks.getTileViewPosition ? hooks.getTileViewPosition(*tileView)
                                  : logic::map::HexCoord::Zero;
    const std::int32_t posHash = tilePos.hashCode();

    for (std::size_t locationIndex = 0; locationIndex < tileBaseImageLocations.size();
         ++locationIndex) {
        const std::string& baseLocation = tileBaseImageLocations[locationIndex];
        // Check what actual tiles exist, and pick one - not at random, but based on the tile
        // location, so it stays consistent throughout the game.
        if (!detail::imageExistsHooked(baseLocation)) {
            continue;
        }

        std::string locationToCheck = baseLocation;
        if (owningCity != nullptr && strings != nullptr && hooks.getStringsOwnedTileImageLocation &&
            hooks.getTileViewOwner) {
            if (const view::ForeignCivView* owner = hooks.getTileViewOwner(*tileView)) {
                locationToCheck =
                    hooks.getStringsOwnedTileImageLocation(*strings, baseLocation, *owner);
            }
        }

        std::vector<std::string> existingImages;
        existingImages.push_back(locationToCheck);
        int variantIndex = 2;
        while (true) {
            const std::string tileVariant = locationToCheck + std::to_string(variantIndex);
            if (detail::imageExistsHooked(tileVariant)) {
                existingImages.push_back(tileVariant);
            } else {
                break;
            }
            variantIndex += 1;
        }

        const std::int32_t seed32 = static_cast<std::int32_t>(
            static_cast<std::uint32_t>(posHash) +
            static_cast<std::uint32_t>(detail::javaStringHash(locationToCheck)));
        gdx::Random rng(static_cast<std::int64_t>(seed32));
        const std::string& finalLocation = rng.random(existingImages);

        auto image = detail::getImageOrFallback(finalLocation);
        image->setName(finalLocation); // for debug mode reveal

        tileBaseImages.push_back(image);
        if (nextMapIdx >= 0 && parentMapLayer != nullptr) {
            // Insert at the recorded position to keep isometric Z-order intact.
            auto& actors = ownedActors();
            const std::size_t clampedOwned =
                std::min(static_cast<std::size_t>(nextOwnedIdx), actors.size());
            actors.insert(actors.begin() + static_cast<std::ptrdiff_t>(clampedOwned), image);
            ++nextOwnedIdx;
            parentMapLayer->addActorAt(nextMapIdx++, image);
        } else {
            addOwnedActor(image);
        }

        if (!config.tileScales.empty()) {
            const std::string tileName = takeAfterLastSlash(baseLocation);
            const float* scalePtr = config.tileScales.getPtr(tileName);
            std::optional<float> scaleOpt =
                (scalePtr != nullptr) ? std::optional<float>(*scalePtr) : std::nullopt;
            setHexagonSize(*image, scaleOpt);
        } else {
            setHexagonSize(*image);
        }
    }
}

void TileLayerTerrain::updateTileColor(const view::CivView* viewingCiv) {
    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView) {
        return;
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return;
    }

    const bool viewable = isViewable(viewingCiv);
    const bool improvementIsPillaged =
        hooks.isTileViewImprovementPillaged ? hooks.isTileViewImprovementPillaged(*tileView) : false;
    const bool roadIsPillaged =
        hooks.isTileViewRoadPillaged ? hooks.isTileViewRoadPillaged(*tileView) : false;
    const bool colorPillagedTile =
        viewable && (improvementIsPillaged || roadIsPillaged) &&
        !usePillagedImprovementImage(*tileView);

    const auto& config = resolveTileSetConfig(hooks, strings);
    const models::ruleset::tile::Terrain* baseTerrainObj =
        resolveBaseTerrainObject(hooks, *tileView);
    const auto getBaseColor = [baseTerrainObj]() -> gdx::Color {
        return baseTerrainObj != nullptr ? baseTerrainObj->getColor() : gdx::Color::GOLD;
    };

    gdx::Color baseTerrainColor;
    if (colorPillagedTile && config.useColorAsBaseTerrain) {
        baseTerrainColor = getBaseColor();
        baseTerrainColor.lerp(gdx::Color::BROWN, 0.6f);
    } else if (colorPillagedTile) {
        baseTerrainColor = gdx::Color::WHITE.cpy();
        baseTerrainColor.lerp(gdx::Color::BROWN, 0.6f);
    } else if (config.useColorAsBaseTerrain && !viewable) {
        baseTerrainColor = getBaseColor();
        baseTerrainColor.lerp(config.fogOfWarColor, 0.6f);
    } else if (config.useColorAsBaseTerrain) {
        baseTerrainColor = getBaseColor();
    } else if (!viewable) {
        baseTerrainColor = gdx::Color::WHITE.cpy();
        baseTerrainColor.lerp(config.fogOfWarColor, 0.6f);
    } else {
        baseTerrainColor = gdx::Color::WHITE.cpy();
    }

    gdx::Color color;
    if (colorPillagedTile) {
        color = gdx::Color::WHITE.cpy();
        color.lerp(gdx::Color::RED.cpy(), 0.5f);
    } else if (!viewable) {
        color = gdx::Color::WHITE.cpy();
        color.lerp(config.fogOfWarColor, 0.6f);
    } else {
        color = gdx::Color::WHITE.cpy();
    }

    for (std::size_t index = 0; index < tileBaseImages.size(); ++index) {
        if (tileBaseImages[index]) {
            tileBaseImages[index]->setColor(index == 0U ? baseTerrainColor : color);
        }
    }
}

void TileLayerTerrain::updateRivers(bool displayBottomRight,
                                    bool displayBottom,
                                    bool displayBottomLeft) {
    const auto hooks = getRuntimeHooks();
    const std::string bottomRightPath =
        (strings != nullptr && hooks.getStringsBottomRightRiver)
            ? hooks.getStringsBottomRightRiver(*strings)
            : std::string{};
    const std::string bottomPath =
        (strings != nullptr && hooks.getStringsBottomRiver)
            ? hooks.getStringsBottomRiver(*strings)
            : std::string{};
    const std::string bottomLeftPath =
        (strings != nullptr && hooks.getStringsBottomLeftRiver)
            ? hooks.getStringsBottomLeftRiver(*strings)
            : std::string{};

    bottomRightRiverImage_ = updateRiver(bottomRightRiverImage_, displayBottomRight, bottomRightPath);
    bottomRiverImage_ = updateRiver(bottomRiverImage_, displayBottom, bottomPath);
    bottomLeftRiverImage_ = updateRiver(bottomLeftRiverImage_, displayBottomLeft, bottomLeftPath);
}

std::shared_ptr<gdx::Image> TileLayerTerrain::updateRiver(std::shared_ptr<gdx::Image> currentImage,
                                                          bool shouldDisplay,
                                                          const std::string& imageName) {
    if (!shouldDisplay) {
        if (currentImage != nullptr) {
            removeOwnedActor(currentImage);
        }
        return nullptr;
    }
    if (currentImage != nullptr) {
        return currentImage; // already in place, no movement needed
    }
    if (!detail::imageExistsHooked(imageName)) {
        return nullptr; // Old "Default" tileset gets no rivers.
    }
    auto newImage = detail::getImageOrFallback(imageName);
    setHexagonSize(*newImage);
    addOwnedActor(newImage); // rivers always append after terrain images
    return newImage;
}

void TileLayerTerrain::dim(float brightness) {
    invalidate(); // we mutate colors in place; the next update() must reset them
    // Dimming with alpha looks weird with overlapping tiles - can't just set group alpha.
    // Directly setting child actor colors breaks Default tileset terrain colours - interpolate
    // between existing and background clear colour.
    const auto hooks = getRuntimeHooks();
    const gdx::Color clearColor = resolveBaseScreenClearColor(hooks);
    const float amount = 1.0f - brightness;
    for (std::size_t i = 0; i < tileBaseImages.size(); ++i) {
        if (tileBaseImages[i]) {
            tileBaseImages[i]->getColor().lerp(clearColor, amount);
        }
    }
}

// Everything doUpdate reads: own terrain/improvement/resource/owner/rivers, viewer-dependent
// visibility, and the exploration state + terrain of neighbors (edge images).
std::optional<std::int64_t> TileLayerTerrain::getUpdateKey(const view::CivView* viewingCiv) const {
    const auto hooks = getRuntimeHooks();
    if (!hooks.getTileGroupTileView) {
        return std::int64_t{1};
    }
    const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup);
    if (tileView == nullptr) {
        return std::int64_t{1};
    }

    const std::optional<std::string> viewerName =
        (viewingCiv != nullptr && hooks.getCivViewName)
            ? std::optional<std::string>(hooks.getCivViewName(*viewingCiv))
            : std::nullopt;
    const bool isForceVisible =
        hooks.isTileViewForceVisible ? hooks.isTileViewForceVisible(*tileView) : false;
    const std::string baseTerrain =
        hooks.getTileViewBaseTerrain ? hooks.getTileViewBaseTerrain(*tileView) : std::string{};
    const std::optional<std::string> naturalWonder =
        hooks.getTileViewNaturalWonder ? hooks.getTileViewNaturalWonder(*tileView) : std::nullopt;
    const std::vector<std::string> terrainFeatures =
        hooks.getTileViewTerrainFeatures ? hooks.getTileViewTerrainFeatures(*tileView)
                                         : std::vector<std::string>{};
    const std::optional<std::string> shownImprovement =
        hooks.getTileViewShownImprovement ? hooks.getTileViewShownImprovement(*tileView)
                                          : std::nullopt;
    const models::ruleset::tile::TileResource* viewableResource =
        hooks.getTileViewViewableResource
            ? hooks.getTileViewViewableResource(*tileView, isForceVisible ? nullptr : viewingCiv)
            : nullptr;
    const std::optional<std::string> viewableResourceName =
        (viewableResource != nullptr) ? std::optional<std::string>(viewableResource->name)
                                      : std::nullopt;
    const bool improvementIsPillaged =
        hooks.isTileViewImprovementPillaged ? hooks.isTileViewImprovementPillaged(*tileView)
                                            : false;
    const bool roadIsPillaged =
        hooks.isTileViewRoadPillaged ? hooks.isTileViewRoadPillaged(*tileView) : false;
    const view::ForeignCivView* owner =
        hooks.getTileViewOwner ? hooks.getTileViewOwner(*tileView) : nullptr;
    const std::optional<std::string> ownerName =
        (owner != nullptr && hooks.getForeignCivName)
            ? std::optional<std::string>(hooks.getForeignCivName(*owner))
            : std::nullopt;
    const bool hasOwningCity =
        hooks.getTileViewOwningCity ? (hooks.getTileViewOwningCity(*tileView) != nullptr) : false;
    const bool hasBottomRightRiver =
        hooks.tileViewHasBottomRightRiver ? hooks.tileViewHasBottomRightRiver(*tileView) : false;
    const bool hasBottomRiver =
        hooks.tileViewHasBottomRiver ? hooks.tileViewHasBottomRiver(*tileView) : false;
    const bool hasBottomLeftRiver =
        hooks.tileViewHasBottomLeftRiver ? hooks.tileViewHasBottomLeftRiver(*tileView) : false;

    std::int64_t key = 1LL;
    key = detail::mixOptionalString(key, viewerName);
    key = detail::mixBool(key, isForceVisible);
    key = detail::mixBool(key, isViewable(viewingCiv));
    key = detail::mixBool(key, showPixelImprovementsSetting());
    key = detail::mixString(key, baseTerrain);
    key = detail::mixOptionalString(key, naturalWonder);
    key = detail::mixStringVector(key, terrainFeatures);
    key = detail::mixOptionalString(key, shownImprovement);
    key = detail::mixOptionalString(key, viewableResourceName);
    key = detail::mixBool(key, improvementIsPillaged);
    key = detail::mixBool(key, roadIsPillaged);
    key = detail::mixOptionalString(key, ownerName);
    key = detail::mixBool(key, hasOwningCity);
    key = detail::mixBool(key, hasBottomRightRiver);
    key = detail::mixBool(key, hasBottomRiver);
    key = detail::mixBool(key, hasBottomLeftRiver);

    const std::vector<view::TileView*> neighbors =
        hooks.getTileGroupNeighbors ? hooks.getTileGroupNeighbors(tileGroup)
                                    : std::vector<view::TileView*>{};
    for (std::size_t i = 0; i < neighbors.size(); ++i) {
        if (neighbors[i] != nullptr && hooks.getTileViewCachedTerrainNameSet) {
            key = detail::mixStringSetHash(key, hooks.getTileViewCachedTerrainNameSet(*neighbors[i]));
        } else {
            key = detail::mixInt(key, 0);
        }
    }
    return key;
}

void TileLayerTerrain::doUpdate(const view::CivView* viewingCiv) {
    updateTileImage(viewingCiv);

    const auto hooks = getRuntimeHooks();
    bool hasBottomRight = false;
    bool hasBottom = false;
    bool hasBottomLeft = false;
    if (hooks.getTileGroupTileView) {
        if (const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup)) {
            hasBottomRight =
                hooks.tileViewHasBottomRightRiver ? hooks.tileViewHasBottomRightRiver(*tileView) : false;
            hasBottom =
                hooks.tileViewHasBottomRiver ? hooks.tileViewHasBottomRiver(*tileView) : false;
            hasBottomLeft =
                hooks.tileViewHasBottomLeftRiver ? hooks.tileViewHasBottomLeftRiver(*tileView) : false;
        }
    }
    updateRivers(hasBottomRight, hasBottom, hasBottomLeft);
    updateTileColor(viewingCiv);
}

void TileLayerTerrain::reset() {
    setVisible(false);
    updateRivers(false, false, false);
}

std::vector<std::string> TileLayerTerrain::getNaturalWonderBackupImage(
    std::vector<std::string> baseHexagon) const {
    const auto hooks = getRuntimeHooks();
    const auto& config = resolveTileSetConfig(hooks, strings);
    if (config.useSummaryImages) {
        if (strings != nullptr && hooks.getStringsNaturalWonder) {
            baseHexagon.push_back(hooks.getStringsNaturalWonder(*strings));
        }
        return baseHexagon;
    }

    std::string naturalWonderName;
    if (hooks.getTileGroupTileView && hooks.getTileViewNaturalWonder) {
        if (const view::TileView* tileView = hooks.getTileGroupTileView(tileGroup)) {
            if (auto nw = hooks.getTileViewNaturalWonder(*tileView)) {
                naturalWonderName = *nw;
            }
        }
    }
    baseHexagon.push_back(detail::orFallbackHooked(
        strings, [&hooks, &naturalWonderName](const TileSetStrings& s) -> std::string {
            return hooks.getStringsTile ? hooks.getStringsTile(s, naturalWonderName)
                                        : naturalWonderName;
        }));
    return baseHexagon;
}

} // namespace unciv::ui::components::tilegroups::layers
