#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/NeighborDirection.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/models/ImmutableColor.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/tilesets/TileSetConfig.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

// Forward declarations for untranslated view and UI types in their exact upstream namespaces.
namespace unciv::view {
class CivView;
class ForeignCivView;
class TileView;
class TileMapView;
class CityView;
class ForeignCityView;
class ForeignMapUnitView;
} // namespace unciv::view

namespace unciv::ui::components {
class MapArrowType;
class NonTransformGroup;
namespace widgets {
class UnitIconGroup;
} // namespace widgets
namespace tilegroups {
class TileGroup;
class TileSetStrings;
class WorldTileGroup;
class CityTileGroup;
class YieldGroup;
namespace citybutton {
class CityButton;
} // namespace citybutton
} // namespace tilegroups
} // namespace unciv::ui::components

namespace unciv::ui::components::tilegroups::layers {

class TileMapLayerBase;
template <typename T>
class TileMapLayer;
struct EdgeTileImage;
class TileLayerMisc;

/**
 * Abstract base class for every per-tile visual/interaction layer managed by a [TileGroup]
 * and batched into a [TileMapLayer] container.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayer` 1:1.
 *
 * Because the sibling `unciv::view::*`, `unciv::ui::images::ImageGetter`,
 * `unciv::ui::components::tilegroups::TileGroup`, `TileSetStrings`, `YieldGroup`,
 * `UnitIconGroup`, and `CityButton` modules are translated in separate batches,
 * all cross-module operations route through `TileLayer::RuntimeHooks` so every
 * layer in `ui::components::tilegroups::layers` compiles cleanly across platforms
 * and links directly once the higher-layer UI/view modules register their hooks.
 */
class TileLayer {
public:
    /**
     * Descriptor of a resolved map arrow texture name and optional tint color,
     * decoupling `TileLayerMisc` from the concrete `MapArrowType` hierarchy.
     */
    struct ResolvedMapArrow {
        std::string imageName = "Generic";
        std::optional<gdx::Color> tintColor = std::nullopt;
    };

    /**
     * Runtime callbacks bridging `ui::components::tilegroups::layers` to the sibling
     * `unciv::view::*`, `unciv::ui::images::ImageGetter`, `TileGroup`, `TileSetStrings`,
     * `YieldGroup`, `UnitIconGroup`, `CityButton`, and `BaseScreen` modules.
     */
    struct RuntimeHooks {
        // --- TileGroup accessors ---
        std::function<TileSetStrings*(const TileGroup&)> getTileGroupStrings;
        std::function<view::TileView*(const TileGroup&)> getTileGroupTileView;
        std::function<std::vector<view::TileView*>(const TileGroup&)> getTileGroupNeighbors;
        std::function<float(const TileGroup&)> getTileGroupWidth;
        std::function<float(const TileGroup&)> getTileGroupHeight;
        std::function<float(const TileGroup&)> getTileGroupHexagonImageWidth;
        std::function<float(const TileGroup&)> getTileGroupHexagonImageOriginX;
        std::function<float(const TileGroup&)> getTileGroupHexagonImageOriginY;
        std::function<std::pair<float, float>(const TileGroup&)> getTileGroupHexagonImagePosition;
        std::function<bool(const TileGroup&)> isTileGroupForMapEditorIcon;
        std::function<bool(const TileGroup&, const view::CivView&)> isTileGroupViewable;
        std::function<bool(const TileGroup&)> isWorldTileGroup;
        std::function<bool(const TileGroup&)> isCityTileGroup;
        std::function<view::CityView*(const TileGroup&)> getCityTileGroupCityView;
        std::function<void(TileGroup&, std::shared_ptr<gdx::Actor>)> addActorToTileGroup;
        std::function<TileLayerMisc*(TileGroup&)> getTileGroupLayerMisc;

        // --- TileSetStrings accessors ---
        std::function<const models::tilesets::TileSetConfig*(const TileSetStrings&)>
            getTileSetConfig;
        std::function<std::string(const TileSetStrings&)> getStringsTileSetLocation;
        std::function<std::string(const TileSetStrings&)> getStringsHexagon;
        std::function<std::vector<std::string>(const TileSetStrings&)> getStringsHexagonList;
        std::function<std::string(const TileSetStrings&)> getStringsCrosshatchHexagon;
        std::function<std::string(const TileSetStrings&)> getStringsUnexploredTile;
        std::function<std::string(const TileSetStrings&)> getStringsCrosshair;
        std::function<std::string(const TileSetStrings&)> getStringsHighlight;
        std::function<std::string(const TileSetStrings&)> getStringsNaturalWonder;
        std::function<std::string(const TileSetStrings&)> getStringsBottomRightRiver;
        std::function<std::string(const TileSetStrings&)> getStringsBottomRiver;
        std::function<std::string(const TileSetStrings&)> getStringsBottomLeftRiver;
        std::function<std::optional<std::string>(const TileSetStrings&, logic::map::tile::RoadStatus)>
            getStringsRoadImage;
        std::function<std::string(const TileSetStrings&, const std::string&)> getStringsTile;
        std::function<std::string(const TileSetStrings&, const std::string&, const std::string&)>
            getStringsBorder;
        std::function<std::string(const TileSetStrings&, const std::vector<std::string>&)>
            getStringsConcat;
        std::function<std::string(const TileSetStrings&,
                                  const std::function<std::string(const TileSetStrings&)>&)>
            stringsOrFallback;
        std::function<std::vector<EdgeTileImage>(const TileSetStrings&,
                                                 logic::map::NeighborDirection)>
            getStringsEdgeImagesForDirection;
        std::function<std::string(const TileSetStrings&, const view::ForeignMapUnitView&)>
            getStringsUnitImageLocation;
        std::function<std::string(const TileSetStrings&,
                                  const std::string&,
                                  const view::ForeignCivView&)>
            getStringsOwnedTileImageLocation;

        // --- TileView & TileMapView accessors ---
        std::function<logic::map::HexCoord(const view::TileView&)> getTileViewPosition;
        std::function<view::TileMapView*(const view::TileView&)> getTileViewTileMap;
        std::function<view::ForeignCivView*(const view::TileView&)> getTileViewOwner;
        std::function<view::ForeignCityView*(const view::TileView&)> getTileViewOwningCity;
        std::function<bool(const view::TileView&)> isTileViewCityCenter;
        std::function<bool(const view::TileView&)> isTileViewForceVisible;
        std::function<const models::ruleset::Ruleset*(const view::TileView&)> getTileViewRuleset;
        std::function<std::string(const view::TileView&)> getTileViewBaseTerrain;
        std::function<const models::ruleset::tile::Terrain*(const view::TileView&)>
            getTileViewBaseTerrainObject;
        std::function<std::optional<std::string>(const view::TileView&)> getTileViewNaturalWonder;
        std::function<std::vector<std::string>(const view::TileView&)> getTileViewTerrainFeatures;
        std::function<std::optional<std::string>(const view::TileView&)>
            getTileViewShownImprovement;
        std::function<bool(const view::TileView&)> isTileViewImprovementPillaged;
        std::function<bool(const view::TileView&)> isTileViewRoadPillaged;
        std::function<logic::map::tile::RoadStatus(const view::TileView&)> getTileViewRoadStatus;
        std::function<bool(const view::TileView&)> tileViewHasBottomRightRiver;
        std::function<bool(const view::TileView&)> tileViewHasBottomRiver;
        std::function<bool(const view::TileView&)> tileViewHasBottomLeftRiver;
        std::function<std::optional<std::string>(const view::TileView&)> getTileViewResource;
        std::function<int(const view::TileView&)> getTileViewResourceAmount;
        std::function<const models::ruleset::tile::TileResource*(
            const view::TileView&, const view::CivView*)>
            getTileViewViewableResource;
        std::function<bool(const view::TileView&, const view::CivView&)> tileViewProvidesResources;
        std::function<models::stats::Stats(
            const view::TileView&, const view::CivView*, const view::CityView*)>
            getTileViewStats;
        std::function<int(const view::TileView&, const view::TileView&)>
            getTileViewNeighborClockPosition;
        std::function<std::unordered_set<std::string>(const view::TileView&)>
            getTileViewCachedTerrainNameSet;
        std::function<std::size_t(const view::TileView&)> getTileViewIdentityHash;
        std::function<bool(const view::TileView&, const view::TileView&)> tileViewsEqual;
        std::function<view::ForeignMapUnitView*(const view::TileView&)> getTileViewCivilianUnit;
        std::function<view::ForeignMapUnitView*(const view::TileView&)> getTileViewMilitaryUnit;
        std::function<std::vector<view::ForeignMapUnitView*>(const view::TileView&)>
            getTileViewVisibleUnits;

        // --- TileMapView accessors ---
        std::function<view::TileView*(const view::TileMapView&,
                                      const view::TileView&,
                                      const view::TileView&)>
            getLeftSharedNeighbor;
        std::function<view::TileView*(const view::TileMapView&,
                                      const view::TileView&,
                                      const view::TileView&)>
            getRightSharedNeighbor;
        std::function<gdx::Vector2(const view::TileMapView&,
                                   const view::TileView&,
                                   const view::TileView&)>
            getNeighborTilePositionAsWorldCoords;
        std::function<gdx::Vector2(const view::TileMapView&,
                                   const view::TileView&,
                                   const view::TileView&)>
            getRelativeWorldPosition;
        std::function<std::vector<std::string>(const view::TileMapView&, const view::TileView&)>
            getStartingLocationNationNames;

        // --- CivView & ForeignCivView accessors ---
        std::function<std::string(const view::ForeignCivView&)> getForeignCivName;
        std::function<models::ImmutableColor(const view::ForeignCivView&)> getForeignCivOuterColor;
        std::function<models::ImmutableColor(const view::ForeignCivView&)> getForeignCivInnerColor;
        std::function<const models::ruleset::tech::Era*(const view::ForeignCivView&)>
            getForeignCivEra;
        std::function<std::string(const view::ForeignCivView&)> getForeignCivStyleOrCivName;
        std::function<bool(const view::ForeignCivView&, const view::ForeignCivView&)>
            foreignCivsEqual;
        std::function<bool(const view::ForeignCivView&, const view::CivView&)>
            foreignCivEqualsCivView;
        std::function<bool(const view::ForeignCivView&, const view::CivView&)>
            isForeignCivAtWarWith;
        std::function<std::string(const view::CivView&)> getCivViewName;
        std::function<bool(const view::CivView&, const view::TileView&)> civViewCanSeeTile;
        std::function<bool(const view::CivView&, const view::TileView&)> civViewHasExplored;

        // --- ForeignMapUnitView accessors ---
        std::function<std::string(const view::ForeignMapUnitView&)> getUnitCivName;
        std::function<view::ForeignCivView*(const view::ForeignMapUnitView&)> getUnitCiv;
        std::function<view::TileView*(const view::ForeignMapUnitView&)> getUnitTile;
        std::function<bool(const view::ForeignMapUnitView&)> isUnitAirUnit;
        std::function<bool(const view::ForeignMapUnitView&)> isUnitCivilian;
        std::function<bool(const view::ForeignMapUnitView&)> isUnitIdle;
        std::function<bool(const view::ForeignMapUnitView&)> unitHasMovement;
        std::function<bool(const view::ForeignMapUnitView&, const view::ForeignMapUnitView&)>
            isUnitTransportTypeOf;
        std::function<bool(const view::ForeignMapUnitView&, const view::ForeignMapUnitView&)>
            unitViewsEqual;

        // --- ImageGetter & BaseScreen accessors ---
        std::function<std::shared_ptr<gdx::Image>(const std::string&)> getImage;
        std::function<bool(const std::string&)> imageExists;
        std::function<std::vector<std::shared_ptr<gdx::Image>>(
            const std::string&, const std::vector<std::optional<gdx::Color>>&)>
            getLayeredImageColored;
        std::function<std::shared_ptr<gdx::Actor>(const std::string&, float, int)>
            getResourcePortrait;
        std::function<std::shared_ptr<gdx::Actor>(const std::string&, float, bool)>
            getImprovementPortrait;
        std::function<std::shared_ptr<gdx::Actor>(const models::ruleset::nation::Nation&, float)>
            getNationPortrait;
        std::function<gdx::Color()> getBaseScreenClearColor;
        std::function<std::shared_ptr<gdx::Drawable>(
            const std::string&, const std::string&, const std::optional<gdx::Color>&)>
            getSkinUiBackground;

        // --- UI widget factories & adapters ---
        std::function<std::shared_ptr<gdx::Group>()> createNonTransformGroup;
        std::function<std::shared_ptr<gdx::Actor>(
            const std::string&, int, const gdx::Color&, const gdx::Color&, float)>
            createShadowedLabel;
        std::function<std::shared_ptr<gdx::Label>(
            const std::string&, const gdx::Color&, int, int)>
            createLabel;
        std::function<void(gdx::Actor&, std::function<void()>)> attachOnClick;
        std::function<void(gdx::Actor&, std::function<void()>)> attachOnDoubleClick;
        std::function<ResolvedMapArrow(const MapArrowType&)> resolveMapArrow;

        // --- YieldGroup hooks ---
        std::function<std::shared_ptr<YieldGroup>()> createYieldGroup;
        std::function<gdx::Actor*(YieldGroup&)> yieldGroupAsActor;
        std::function<std::shared_ptr<gdx::Actor>(const std::shared_ptr<YieldGroup>&)>
            yieldGroupAsActorShared;
        std::function<void(YieldGroup&, const models::stats::Stats&)> setYieldGroupStats;

        // --- CityButton hooks ---
        std::function<std::shared_ptr<citybutton::CityButton>(view::ForeignCityView&, TileGroup&)>
            createCityButton;
        std::function<std::shared_ptr<gdx::Actor>(const std::shared_ptr<citybutton::CityButton>&)>
            cityButtonAsActorShared;
        std::function<void(citybutton::CityButton&)> moveCityButtonUp;
        std::function<void(citybutton::CityButton&)> moveCityButtonDown;
        std::function<void(citybutton::CityButton&, bool)> updateCityButton;

        // --- UnitIconGroup hooks ---
        std::function<std::shared_ptr<widgets::UnitIconGroup>(view::ForeignMapUnitView&, float)>
            createUnitIconGroup;
        std::function<std::shared_ptr<gdx::Group>(const std::shared_ptr<widgets::UnitIconGroup>&)>
            unitIconGroupAsGroupShared;
        std::function<gdx::Group*(widgets::UnitIconGroup&)> getUnitIconActionGroup;
        std::function<view::ForeignMapUnitView*(const widgets::UnitIconGroup&)>
            getUnitIconUnitView;
        std::function<void(widgets::UnitIconGroup&)> selectUnitIcon;
        std::function<void(widgets::UnitIconGroup&)> highlightUnitIconRed;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /** Mirrors `val tileGroup: TileGroup`. */
    TileGroup& tileGroup;

    /** Mirrors `val size: Float`. */
    const float size;

    /** Mirrors `val strings: TileSetStrings = tileGroup.tileSetStrings`. */
    TileSetStrings* strings = nullptr;

    /** Absolute X of the tile origin in the parent TileMapLayer. 0 until attachTo() is called. */
    float tileX = 0.0f;

    /** Absolute Y of the tile origin in the parent TileMapLayer. 0 until attachTo() is called. */
    float tileY = 0.0f;

    /** Parent map container layer once attached via `TileMapLayer::add`. */
    TileMapLayerBase* parentMapLayer = nullptr;

    TileLayer(TileGroup& tileGroupRef, float layerSize);
    virtual ~TileLayer() = default;

    TileLayer(const TileLayer&) = delete;
    TileLayer& operator=(const TileLayer&) = delete;
    TileLayer(TileLayer&&) = delete;
    TileLayer& operator=(TileLayer&&) = delete;

    // --- Visibility property (mirrors `var isVisible: Boolean`) ---

    bool isVisible() const noexcept { return isVisible_; }
    void setVisible(bool value);

    // --- Scene-graph helpers ---

    /**
     * All Actor children currently owned by this tile-slot.
     * Lazily initialized - most layers never have actors added during TileGroup construction.
     */
    std::vector<std::shared_ptr<gdx::Actor>>& ownedActors();

    /** Iterates owned actors without triggering lazy initialization when the list is empty. */
    template <typename ActionFn>
    void forEachOwnedActor(ActionFn&& action) {
        if (!ownedActors_) {
            return;
        }
        for (const auto& actor : *ownedActors_) {
            if (actor) {
                action(*actor);
            }
        }
    }

    /** Const overload iterating owned actors without lazy initialization. */
    template <typename ActionFn>
    void forEachOwnedActor(ActionFn&& action) const {
        if (!ownedActors_) {
            return;
        }
        for (const auto& actor : *ownedActors_) {
            if (actor) {
                action(*actor);
            }
        }
    }

    // --- Positioning helpers ---

    /**
     * Sets hexagon image size/origin/position/scale.
     *
     * By default the position is absolute (`tileX` + local offset) so the image can sit
     * directly in a [TileMapLayer]. Pass `tileLocal = true` when the image lives inside a
     * sub-Group that is already positioned at the tile origin.
     *
     * Mirrors `Image.setHexagonSize(scale: Float? = null, tileLocal: Boolean = false): Image`.
     */
    gdx::Image& setHexagonSize(gdx::Image& image,
                               std::optional<float> scale = std::nullopt,
                               bool tileLocal = false) const;

    /** Shared-pointer convenience overload preserving chained usage. */
    std::shared_ptr<gdx::Image> setHexagonSize(std::shared_ptr<gdx::Image> image,
                                               std::optional<float> scale = std::nullopt,
                                               bool tileLocal = false) const;

    /** Mirrors `fun isViewable(viewingCiv: CivView?) = viewingCiv == null || tileGroup.isViewable(viewingCiv)`. */
    bool isViewable(const view::CivView* viewingCiv) const;

    /** Forces the next [update] to run [doUpdate], e.g. after mutating actors outside [doUpdate]. */
    void invalidate() noexcept { lastUpdateKey_.reset(); }

    /** Runs [doUpdate] when [getUpdateKey] changes (or returns `std::nullopt`), then [determineVisibility]. */
    void update(const view::CivView* viewingCiv);

    /** Called by `TileMapLayer::add` - offsets pre-buffered images from local to absolute coords. */
    void attachTo(TileMapLayerBase& mapLayer, float x, float y);

protected:
    void addOwnedActor(std::shared_ptr<gdx::Actor> actor);
    void removeOwnedActor(gdx::Actor* actor);
    void removeOwnedActor(const std::shared_ptr<gdx::Actor>& actor);

    bool hasOwnedActors() const noexcept {
        return ownedActors_ && !ownedActors_->empty();
    }

    /**
     * Hash of everything [doUpdate] reads. If unchanged since the last update, [doUpdate] is skipped.
     * `std::nullopt` means "unknown" - always update.
     */
    virtual std::optional<std::int64_t> getUpdateKey(const view::CivView* viewingCiv) const {
        (void)viewingCiv;
        return std::nullopt;
    }

    virtual void determineVisibility();

    virtual void doUpdate(const view::CivView* viewingCiv) = 0;

private:
    std::unique_ptr<std::vector<std::shared_ptr<gdx::Actor>>> ownedActors_;
    bool isVisible_ = true;
    std::optional<std::int64_t> lastUpdateKey_ = std::nullopt;
};

// Shared internal hash-mixing and view/UI helper utilities for layer implementations.
namespace detail {

/** Mirrors `Long.mix(value: Int): Long = this * 31 + value` using wraparound two's-complement math. */
inline std::int64_t mixInt(std::int64_t key, std::int32_t value) noexcept {
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(key) * 31ULL +
                                     static_cast<std::uint64_t>(static_cast<std::int64_t>(value)));
}

/** Mirrors `Long.mix(value: Boolean): Long = mix(if (value) 1 else 0)`. */
inline std::int64_t mixBool(std::int64_t key, bool value) noexcept {
    return mixInt(key, value ? 1 : 0);
}

/** Java/Kotlin-compatible `String.hashCode()`: `s[0]*31^(n-1) + s[1]*31^(n-2) + ...`. */
std::int32_t javaStringHash(const std::string& text) noexcept;

inline std::int64_t mixString(std::int64_t key, const std::string& value) noexcept {
    return mixInt(key, javaStringHash(value));
}

inline std::int64_t mixOptionalString(std::int64_t key,
                                      const std::optional<std::string>& value) noexcept {
    return mixInt(key, value.has_value() ? javaStringHash(*value) : 0);
}

inline std::int64_t mixHexCoord(std::int64_t key, const logic::map::HexCoord& coord) noexcept {
    return mixInt(key, coord.hashCode());
}

inline std::int64_t mixStringVector(std::int64_t key,
                                    const std::vector<std::string>& values) noexcept {
    // Mirrors java.util.AbstractList.hashCode(): fold (h = 31 * h + elem.hashCode()) from 1.
    std::uint32_t listHash = 1U;
    for (const auto& s : values) {
        listHash = listHash * 31U + static_cast<std::uint32_t>(javaStringHash(s));
    }
    return mixInt(key, static_cast<std::int32_t>(listHash));
}

inline std::int64_t mixStringSetHash(std::int64_t key,
                                     const std::unordered_set<std::string>& values) noexcept {
    // Mirrors java.util.AbstractSet.hashCode(): sum of element hashCodes (order-independent).
    std::uint32_t setHash = 0U;
    for (const auto& s : values) {
        setHash += static_cast<std::uint32_t>(javaStringHash(s));
    }
    return mixInt(key, static_cast<std::int32_t>(setHash));
}

/** Mirrors `ImageGetter.CHARCOAL = Color(0x111111FF)`. */
inline gdx::Color charcoalColor() {
    return gdx::Color(0x111111FFu);
}

/** Mirrors `Color.brighten(t: Float)` from `Scene2dExtensions.kt`. */
gdx::Color brightenColor(const gdx::Color& color, float t);

/** Mirrors `ImageGetter.getImage(fileName)` via RuntimeHooks (safe empty Image fallback). */
std::shared_ptr<gdx::Image> getImageOrFallback(const std::string& fileName);

/** Mirrors `ImageGetter.imageExists(fileName)` via RuntimeHooks. */
bool imageExistsHooked(const std::string& fileName);

/** Mirrors `TileSetStrings.orFallback { ... }` via RuntimeHooks. */
std::string orFallbackHooked(const TileSetStrings* strings,
                             const std::function<std::string(const TileSetStrings&)>& selector);

/** Mirrors `TileView` identity key for per-neighbor hash maps (handles view wrappers cleanly). */
struct TileViewPtrHash {
    std::size_t operator()(const view::TileView* tileView) const noexcept;
};

struct TileViewPtrEqual {
    bool operator()(const view::TileView* lhs, const view::TileView* rhs) const noexcept;
};

} // namespace detail

} // namespace unciv::ui::components::tilegroups::layers
