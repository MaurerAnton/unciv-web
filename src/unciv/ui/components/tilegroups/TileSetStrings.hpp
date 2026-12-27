#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/NeighborDirection.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/tilesets/TileSetConfig.hpp"

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace unciv::view {
class ForeignCivView;
class ForeignMapUnitView;
} // namespace unciv::view

namespace unciv::ui::components::tilegroups::layers {

/**
 * Edge overlay image descriptor matching `com.unciv.ui.components.tilegroups.layers.EdgeTileImage`.
 */
struct EdgeTileImage {
    std::string imagePath;
    std::string originTileFilter;
    std::string destinationTileFilter;
    logic::map::NeighborDirection edgeType = logic::map::NeighborDirection::Bottom;

    bool operator==(const EdgeTileImage& other) const = default;
};

} // namespace unciv::ui::components::tilegroups::layers

namespace unciv::ui::components::tilegroups {

/**
 * Runtime hooks decoupling `TileSetStrings` from `ImageGetter` and `unciv::view` wrappers
 * that live in other translation batches.
 */
struct TileSetStringsHooks {
    /** Mirrors `ImageGetter.imageExists(fileName)`. */
    std::function<bool(const std::string& fileName)> imageExists;

    /** Mirrors `ImageGetter.getAllImageNames()`. */
    std::function<std::vector<std::string>()> getAllImageNames;

    /** Mirrors `unit.name`. */
    std::function<std::string(const view::ForeignMapUnitView&)> unitName;

    /** Mirrors `unit.isEmbarked()`. */
    std::function<bool(const view::ForeignMapUnitView&)> unitIsEmbarked;

    /** Mirrors `unit.isCivilian()`. */
    std::function<bool(const view::ForeignMapUnitView&)> unitIsCivilian;

    /** Mirrors `unit.isMilitary()`. */
    std::function<bool(const view::ForeignMapUnitView&)> unitIsMilitary;

    /** Mirrors `unit.getBaseUnit().replaces`. */
    std::function<std::optional<std::string>(const view::ForeignMapUnitView&)> unitReplaces;

    /** Mirrors `unit.civ()`. */
    std::function<const view::ForeignCivView*(const view::ForeignMapUnitView&)> unitCiv;

    /** Mirrors `civView.civName`. */
    std::function<std::string(const view::ForeignCivView&)> civName;

    /** Mirrors `civView.getStyle()`. */
    std::function<std::string(const view::ForeignCivView&)> civStyle;

    /** Mirrors `civView.getStyleOrCivName()`. */
    std::function<std::string(const view::ForeignCivView&)> civStyleOrCivName;

    /** Mirrors `civView.getEra().name`. */
    std::function<std::string(const view::ForeignCivView&)> civEraName;

    /** Mirrors `civView.getEra().eraNumber`. */
    std::function<int(const view::ForeignCivView&)> civEraNumber;

    /** Mirrors `civView.ruleset`. */
    std::function<const models::ruleset::Ruleset*(const view::ForeignCivView&)> civRuleset;
};

/**
 * Resolver translating abstract tile/unit data to paint on a map into actual texture names.
 *
 * Deals with variants (nation style, era, fallback tileset) and interns concatenated strings
 * to minimize memory footprint across hundreds of TileGroups.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.TileSetStrings` 1:1.
 */
class TileSetStrings {
public:
    /** Separator used to mark variants, e.g. nation style or era specific. */
    std::string tag = "-";

    std::string tileSetName;
    std::optional<std::string> unitSetName;
    std::string tileSetLocation;
    std::string unitSetLocation;
    models::tilesets::TileSetConfig tileSetConfig;

    std::map<logic::map::tile::RoadStatus, std::string> roadsMap;
    std::string naturalWonder;
    std::string tilesLocation;
    std::map<logic::map::NeighborDirection, std::vector<layers::EdgeTileImage>>
        edgeImagesByPosition;
    std::string unitsLocation;
    std::string bordersLocation;

    std::string embarkedMilitaryUnitLocation;
    bool hasEmbarkedMilitaryUnitImage = false;
    std::string embarkedCivilianUnitLocation;
    bool hasEmbarkedCivilianUnitImage = false;

    /** Constructs using active `UncivGame::current().settings` defaults. */
    TileSetStrings();

    /** Primary constructor mirroring Kotlin's `(tileSet, unitSet, fallbackDepth = 1)`. */
    explicit TileSetStrings(std::string tileSet,
                            std::optional<std::string> unitSet = std::nullopt,
                            int fallbackDepth = 1);

    /** Secondary constructor mirroring `TileSetStrings(ruleset, settings)`. */
    TileSetStrings(const models::ruleset::Ruleset& ruleset,
                   const models::metadata::GameSettings& settings);

    TileSetStrings(const TileSetStrings& other);
    TileSetStrings& operator=(const TileSetStrings& other);
    TileSetStrings(TileSetStrings&& other) noexcept = default;
    TileSetStrings& operator=(TileSetStrings&& other) noexcept = default;
    ~TileSetStrings() = default;

    static void setHooks(TileSetStringsHooks hooks);
    static TileSetStringsHooks getHooks();
    static void resetHooks();

    // --- Lazy resolved paths (resolved on first access with fallback tileset support) ---

    const std::string& hexagon();
    const std::vector<std::string>& hexagonList();
    const std::string& crosshatchHexagon();
    const std::string& unexploredTile();
    const std::string& crosshair();
    const std::string& highlight();
    const std::string& bottomRightRiver();
    const std::string& bottomRiver();
    const std::string& bottomLeftRiver();

    /** Fallback `TileSetStrings` when the chosen tileset is missing an image, or `nullptr`. */
    TileSetStrings* fallback();

    // --- Interned string concatenation ---

    /** Two-string concat cached in `stringConcatHashmap`. */
    std::string getString(const std::string& first, const std::string& second);

    /** Multi-string concat chaining `getString(first, second)`. */
    std::string getString(const std::vector<std::string>& strings);

    template <typename... Args>
        requires (sizeof...(Args) >= 3)
    std::string getString(const std::string& first,
                          const std::string& second,
                          const Args&... rest) {
        std::string current = getString(first, second);
        ((current = getString(current, rest)), ...);
        return current;
    }

    std::string getTile(const std::string& baseTerrain);
    std::string getBorder(const std::string& borderShapeString, const std::string& innerOrOuter);

    /**
     * Returns [image] if `fallback()` is null or `ImageGetter.imageExists(image)` is true,
     * otherwise invokes [fallbackImage] on `*fallback()`.
     */
    std::string orFallback(const std::string& image,
                           const std::function<std::string(TileSetStrings&)>& fallbackImage);

    /** Convenience overload invoking [image] on `*this` first, then falling back. */
    std::string orFallback(const std::function<std::string(TileSetStrings&)>& image);

    /** Resolves and caches the texture location for [unit] (view wrapper). */
    std::string getUnitImageLocation(const view::ForeignMapUnitView& unit);

    /** Direct engine-object overload mirroring `getUnitImageLocation(unit)`. */
    std::string getUnitImageLocation(const logic::map::mapunit::MapUnit& unit);

    /** Resolves and caches the texture location for a tile sprite owned by [owner] (view wrapper). */
    std::string getOwnedTileImageLocation(const std::string& baseLocation,
                                          const view::ForeignCivView& owner);

    /** Direct engine-object overload mirroring `getOwnedTileImageLocation(baseLocation, owner)`. */
    std::string getOwnedTileImageLocation(const std::string& baseLocation,
                                          const logic::civilization::Civilization& owner);

private:
    struct UnitImageKey {
        std::string unitName;
        std::string era;
        std::string civName;
        std::string style;
        bool embarked = false;

        bool operator==(const UnitImageKey& other) const = default;
    };

    struct UnitImageKeyHash {
        std::size_t operator()(const UnitImageKey& k) const noexcept;
    };

    struct OwnedTileImageKey {
        std::string baseLocation;
        std::string era;
        std::string style;

        bool operator==(const OwnedTileImageKey& other) const = default;
    };

    struct OwnedTileImageKeyHash {
        std::size_t operator()(const OwnedTileImageKey& k) const noexcept;
    };

    void initCommon();
    std::optional<std::string> tryEraImage(const models::ruleset::Ruleset* ruleset,
                                           int currentEraNumber,
                                           const std::string& locationToCheck,
                                           const std::optional<std::string>& style);
    std::optional<std::string> tryGetUnitImageLocationImpl(
        const std::string& unitName,
        bool embarked,
        bool civilian,
        bool military,
        const std::optional<std::string>& replaces,
        const std::string& civName,
        const std::string& style,
        const models::ruleset::Ruleset* ruleset,
        int eraNumber);
    std::optional<std::string> tryGetOwnedTileImageLocationImpl(
        const std::string& baseLocation,
        const std::string& ownersStyle,
        const models::ruleset::Ruleset* ruleset,
        int eraNumber);

    int fallbackDepth_ = 1;
    bool fallbackInitialized_ = false;
    std::unique_ptr<TileSetStrings> fallback_;

    std::optional<std::string> hexagon_;
    std::optional<std::vector<std::string>> hexagonList_;
    std::optional<std::string> crosshatchHexagon_;
    std::optional<std::string> unexploredTile_;
    std::optional<std::string> crosshair_;
    std::optional<std::string> highlight_;
    std::optional<std::string> bottomRightRiver_;
    std::optional<std::string> bottomRiver_;
    std::optional<std::string> bottomLeftRiver_;

    std::unordered_map<std::string, std::unordered_map<std::string, std::string>>
        stringConcatHashmap_;
    std::unordered_map<UnitImageKey, std::string, UnitImageKeyHash> unitImageCache_;
    std::unordered_map<OwnedTileImageKey, std::string, OwnedTileImageKeyHash> ownedTileImageCache_;
};

} // namespace unciv::ui::components::tilegroups
