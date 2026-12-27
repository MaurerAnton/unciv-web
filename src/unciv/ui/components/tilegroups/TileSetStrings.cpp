#include "unciv/ui/components/tilegroups/TileSetStrings.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/tilesets/TileSetCache.hpp"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::components::tilegroups {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileSetStringsHooks& hooksSlot() {
    static TileSetStringsHooks hooks;
    return hooks;
}

TileSetStringsHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

bool imageExistsCheck(const std::string& path) {
    const auto hooks = currentHooks();
    if (hooks.imageExists) {
        return hooks.imageExists(path);
    }
    return false;
}

std::vector<std::string> allImageNamesCheck() {
    const auto hooks = currentHooks();
    if (hooks.getAllImageNames) {
        return hooks.getAllImageNames();
    }
    return {};
}

std::size_t combineHash(std::size_t seed, std::size_t h) noexcept {
    return seed ^ (h + 0x9e3779b9u + (seed << 6) + (seed >> 2));
}

} // namespace

std::size_t TileSetStrings::UnitImageKeyHash::operator()(const UnitImageKey& k) const noexcept {
    std::size_t h = std::hash<std::string>{}(k.unitName);
    h = combineHash(h, std::hash<std::string>{}(k.era));
    h = combineHash(h, std::hash<std::string>{}(k.civName));
    h = combineHash(h, std::hash<std::string>{}(k.style));
    h = combineHash(h, std::hash<bool>{}(k.embarked));
    return h;
}

std::size_t TileSetStrings::OwnedTileImageKeyHash::operator()(
    const OwnedTileImageKey& k) const noexcept {
    std::size_t h = std::hash<std::string>{}(k.baseLocation);
    h = combineHash(h, std::hash<std::string>{}(k.era));
    h = combineHash(h, std::hash<std::string>{}(k.style));
    return h;
}

void TileSetStrings::setHooks(TileSetStringsHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

TileSetStringsHooks TileSetStrings::getHooks() {
    return currentHooks();
}

void TileSetStrings::resetHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = TileSetStringsHooks{};
}

TileSetStrings::TileSetStrings()
    : TileSetStrings(UncivGame::isCurrentInitialized()
                         ? UncivGame::current().settings.tileSet
                         : std::string(models::tilesets::TileSetCache::DEFAULT_TILESET),
                     UncivGame::isCurrentInitialized()
                         ? UncivGame::current().settings.unitSet
                         : std::optional<std::string>(
                               std::string(models::metadata::GameSettings::kDefaultUnitset)),
                     1) {}

TileSetStrings::TileSetStrings(std::string tileSet,
                               std::optional<std::string> unitSet,
                               int fallbackDepth)
    : tileSetName(std::move(tileSet)),
      unitSetName(std::move(unitSet)),
      fallbackDepth_(fallbackDepth) {
    initCommon();
}

TileSetStrings::TileSetStrings(const models::ruleset::Ruleset& ruleset,
                               const models::metadata::GameSettings& settings)
    : TileSetStrings(ruleset.modOptions.tileset.value_or(settings.tileSet),
                     ruleset.modOptions.unitset.has_value() ? ruleset.modOptions.unitset
                                                            : settings.unitSet,
                     1) {}

TileSetStrings::TileSetStrings(const TileSetStrings& other)
    : tag(other.tag),
      tileSetName(other.tileSetName),
      unitSetName(other.unitSetName),
      tileSetLocation(other.tileSetLocation),
      unitSetLocation(other.unitSetLocation),
      tileSetConfig(other.tileSetConfig),
      roadsMap(other.roadsMap),
      naturalWonder(other.naturalWonder),
      tilesLocation(other.tilesLocation),
      edgeImagesByPosition(other.edgeImagesByPosition),
      unitsLocation(other.unitsLocation),
      bordersLocation(other.bordersLocation),
      embarkedMilitaryUnitLocation(other.embarkedMilitaryUnitLocation),
      hasEmbarkedMilitaryUnitImage(other.hasEmbarkedMilitaryUnitImage),
      embarkedCivilianUnitLocation(other.embarkedCivilianUnitLocation),
      hasEmbarkedCivilianUnitImage(other.hasEmbarkedCivilianUnitImage),
      fallbackDepth_(other.fallbackDepth_),
      fallbackInitialized_(other.fallbackInitialized_),
      fallback_(other.fallback_ ? std::make_unique<TileSetStrings>(*other.fallback_) : nullptr),
      hexagon_(other.hexagon_),
      hexagonList_(other.hexagonList_),
      crosshatchHexagon_(other.crosshatchHexagon_),
      unexploredTile_(other.unexploredTile_),
      crosshair_(other.crosshair_),
      highlight_(other.highlight_),
      bottomRightRiver_(other.bottomRightRiver_),
      bottomRiver_(other.bottomRiver_),
      bottomLeftRiver_(other.bottomLeftRiver_),
      stringConcatHashmap_(other.stringConcatHashmap_),
      unitImageCache_(other.unitImageCache_),
      ownedTileImageCache_(other.ownedTileImageCache_) {}

TileSetStrings& TileSetStrings::operator=(const TileSetStrings& other) {
    if (this == &other) return *this;
    TileSetStrings copy(other);
    *this = std::move(copy);
    return *this;
}

void TileSetStrings::initCommon() {
    tileSetLocation = "TileSets/" + tileSetName + "/";
    // Kotlin `"TileSets/$unitSet/"` interpolates null as `"null"`.
    unitSetLocation = "TileSets/" + unitSetName.value_or("null") + "/";

    auto& cache = models::tilesets::TileSetCache::instance();
    if (const auto* ts = cache.get(tileSetName)) {
        tileSetConfig = ts->config;
    } else {
        tileSetConfig = models::tilesets::TileSetConfig();
    }

    roadsMap.clear();
    for (logic::map::tile::RoadStatus status : logic::map::tile::RoadStatusUtil::entries()) {
        if (status == logic::map::tile::RoadStatus::None) continue;
        roadsMap[status] = tileSetLocation + logic::map::tile::RoadStatusUtil::name(status);
    }

    naturalWonder = tileSetLocation + "Tiles/NaturalWonder";
    tilesLocation = tileSetLocation + "Tiles/";

    edgeImagesByPosition.clear();
    const std::string edgesPrefix = tileSetLocation + "Edges/";
    for (const std::string& imagePath : allImageNamesCheck()) {
        if (!gdx::str::startsWith(imagePath, edgesPrefix)) continue;
        const auto slashParts = gdx::str::split(imagePath, '/');
        if (slashParts.empty()) continue;
        const auto dashParts = gdx::str::split(slashParts.back(), '-');
        // Comprised of 4 parts: unused name, origin tile filter, destination tile filter,
        // and edge type (Bottom, BottomLeft or BottomRight).
        if (dashParts.size() != 4) continue;

        const std::string& originTileFilter = dashParts[1];
        const std::string& destinationTileFilter = dashParts[2];
        const std::string& neighborDirection = dashParts[3];

        std::optional<logic::map::NeighborDirection> matchedDir;
        for (logic::map::NeighborDirection dir : logic::map::NeighborDirectionUtil::entries()) {
            if (logic::map::NeighborDirectionUtil::name(dir) == neighborDirection) {
                matchedDir = dir;
                break;
            }
        }
        if (!matchedDir.has_value()) continue;

        layers::EdgeTileImage edge{
            imagePath, originTileFilter, destinationTileFilter, *matchedDir};
        edgeImagesByPosition[*matchedDir].push_back(std::move(edge));
    }

    unitsLocation = unitSetLocation + "Units/";
    bordersLocation = tileSetLocation + "Borders/";

    embarkedMilitaryUnitLocation = getString(unitsLocation, "EmbarkedUnit-Military");
    hasEmbarkedMilitaryUnitImage = imageExistsCheck(embarkedMilitaryUnitLocation);

    embarkedCivilianUnitLocation = getString(unitsLocation, "EmbarkedUnit-Civilian");
    hasEmbarkedCivilianUnitImage = imageExistsCheck(embarkedCivilianUnitLocation);
}

const std::string& TileSetStrings::hexagon() {
    if (!hexagon_.has_value()) {
        hexagon_ = orFallback([](TileSetStrings& ts) { return ts.tileSetLocation + "Hexagon"; });
    }
    return *hexagon_;
}

const std::vector<std::string>& TileSetStrings::hexagonList() {
    if (!hexagonList_.has_value()) {
        hexagonList_ = std::vector<std::string>{hexagon()};
    }
    return *hexagonList_;
}

const std::string& TileSetStrings::crosshatchHexagon() {
    if (!crosshatchHexagon_.has_value()) {
        crosshatchHexagon_ = orFallback(
            [](TileSetStrings& ts) { return ts.tileSetLocation + "CrosshatchHexagon"; });
    }
    return *crosshatchHexagon_;
}

const std::string& TileSetStrings::unexploredTile() {
    if (!unexploredTile_.has_value()) {
        unexploredTile_ =
            orFallback([](TileSetStrings& ts) { return ts.tileSetLocation + "UnexploredTile"; });
    }
    return *unexploredTile_;
}

const std::string& TileSetStrings::crosshair() {
    if (!crosshair_.has_value()) {
        crosshair_ = orFallback(
            [](TileSetStrings& ts) { return ts.getString(ts.tileSetLocation, "Crosshair"); });
    }
    return *crosshair_;
}

const std::string& TileSetStrings::highlight() {
    if (!highlight_.has_value()) {
        highlight_ = orFallback(
            [](TileSetStrings& ts) { return ts.getString(ts.tileSetLocation, "Highlight"); });
    }
    return *highlight_;
}

const std::string& TileSetStrings::bottomRightRiver() {
    if (!bottomRightRiver_.has_value()) {
        bottomRightRiver_ = orFallback(
            [](TileSetStrings& ts) { return ts.tilesLocation + "River-BottomRight"; });
    }
    return *bottomRightRiver_;
}

const std::string& TileSetStrings::bottomRiver() {
    if (!bottomRiver_.has_value()) {
        bottomRiver_ =
            orFallback([](TileSetStrings& ts) { return ts.tilesLocation + "River-Bottom"; });
    }
    return *bottomRiver_;
}

const std::string& TileSetStrings::bottomLeftRiver() {
    if (!bottomLeftRiver_.has_value()) {
        bottomLeftRiver_ = orFallback(
            [](TileSetStrings& ts) { return ts.tilesLocation + "River-BottomLeft"; });
    }
    return *bottomLeftRiver_;
}

TileSetStrings* TileSetStrings::fallback() {
    if (!fallbackInitialized_) {
        fallbackInitialized_ = true;
        if (fallbackDepth_ > 0 && tileSetConfig.fallbackTileSet.has_value()) {
            const std::string& fbName = *tileSetConfig.fallbackTileSet;
            fallback_ = std::make_unique<TileSetStrings>(
                fbName, std::optional<std::string>(fbName), fallbackDepth_ - 1);
        }
    }
    return fallback_.get();
}

std::string TileSetStrings::getString(const std::string& first, const std::string& second) {
    if (first.empty()) return second;
    auto& inner = stringConcatHashmap_[first];
    auto it = inner.find(second);
    if (it != inner.end()) {
        return it->second;
    }
    std::string result = first + second;
    inner.emplace(second, result);
    return result;
}

std::string TileSetStrings::getString(const std::vector<std::string>& strings) {
    std::string currentString;
    for (const std::string& s : strings) {
        currentString = getString(currentString, s);
    }
    return currentString;
}

std::string TileSetStrings::getTile(const std::string& baseTerrain) {
    return getString(tilesLocation, baseTerrain);
}

std::string TileSetStrings::getBorder(const std::string& borderShapeString,
                                      const std::string& innerOrOuter) {
    return getString(bordersLocation, borderShapeString, innerOrOuter);
}

std::string TileSetStrings::orFallback(
    const std::string& image,
    const std::function<std::string(TileSetStrings&)>& fallbackImage) {
    TileSetStrings* fb = fallback();
    if (fb == nullptr || imageExistsCheck(image)) {
        return image;
    }
    return fallbackImage(*fb);
}

std::string TileSetStrings::orFallback(
    const std::function<std::string(TileSetStrings&)>& image) {
    return orFallback(image(*this), image);
}

std::optional<std::string> TileSetStrings::tryEraImage(const models::ruleset::Ruleset* ruleset,
                                                       int currentEraNumber,
                                                       const std::string& locationToCheck,
                                                       const std::optional<std::string>& style) {
    if (ruleset == nullptr) return std::nullopt;
    std::vector<const models::ruleset::tech::Era*> erasToCheck;
    for (const auto& [eraKey, eraObj] : ruleset->eras) {
        (void)eraKey;
        if (eraObj.eraNumber <= currentEraNumber) {
            erasToCheck.push_back(&eraObj);
        }
    }
    std::sort(erasToCheck.begin(), erasToCheck.end(),
              [](const models::ruleset::tech::Era* a, const models::ruleset::tech::Era* b) {
                  return a->eraNumber > b->eraNumber;
              });

    for (const models::ruleset::tech::Era* era : erasToCheck) {
        std::string candidate = style.has_value()
            ? getString(locationToCheck, tag, *style, tag, era->name)
            : getString(locationToCheck, tag, era->name);
        if (imageExistsCheck(candidate)) {
            return candidate;
        }
    }
    return std::nullopt;
}

std::optional<std::string> TileSetStrings::tryGetUnitImageLocationImpl(
    const std::string& unitName,
    bool embarked,
    bool civilian,
    bool military,
    const std::optional<std::string>& replaces,
    const std::string& civName,
    const std::string& style,
    const models::ruleset::Ruleset* ruleset,
    int eraNumber) {
    std::string baseUnitIconLocation = getString(unitsLocation, unitName);
    if (embarked) {
        const std::string unitSpecificEmbarkedUnitLocation =
            getString(unitsLocation, "EmbarkedUnit-" + unitName);
        if (imageExistsCheck(unitSpecificEmbarkedUnitLocation)) {
            baseUnitIconLocation = unitSpecificEmbarkedUnitLocation;
        } else if (civilian && hasEmbarkedCivilianUnitImage) {
            baseUnitIconLocation = embarkedCivilianUnitLocation;
        } else if (military && hasEmbarkedMilitaryUnitImage) {
            baseUnitIconLocation = embarkedMilitaryUnitLocation;
        }
    }

    // Precedence mirrors ImageAttempter chain:
    // 1) Era + civ: "pikeman-France-Medieval era"
    if (auto found = tryEraImage(ruleset, eraNumber, baseUnitIconLocation, civName)) {
        return found;
    }
    // 2) Era + style: "pikeman-European-Medieval era"
    if (!style.empty()) {
        if (auto found = tryEraImage(ruleset, eraNumber, baseUnitIconLocation, style)) {
            return found;
        }
    }
    // 3) Era only: "pikeman-Medieval era"
    if (auto found = tryEraImage(ruleset, eraNumber, baseUnitIconLocation, std::nullopt)) {
        return found;
    }
    // 4) Civ only: "pikeman-France"
    {
        std::string candidate = getString(baseUnitIconLocation, tag, civName);
        if (imageExistsCheck(candidate)) return candidate;
    }
    // 5) Style only: "pikeman-European"
    if (!style.empty()) {
        std::string candidate = getString(baseUnitIconLocation, tag, style);
        if (imageExistsCheck(candidate)) return candidate;
    }
    // 6) Base unit image
    if (imageExistsCheck(baseUnitIconLocation)) {
        return baseUnitIconLocation;
    }
    // 7) Replaced base unit image
    if (replaces.has_value()) {
        std::string candidate = getString(unitsLocation, *replaces);
        if (imageExistsCheck(candidate)) return candidate;
    }
    return std::nullopt;
}

std::optional<std::string> TileSetStrings::tryGetOwnedTileImageLocationImpl(
    const std::string& baseLocation,
    const std::string& ownersStyle,
    const models::ruleset::Ruleset* ruleset,
    int eraNumber) {
    // 1) Era + owner style
    if (auto found = tryEraImage(ruleset, eraNumber, baseLocation, ownersStyle)) {
        return found;
    }
    // 2) Era only
    if (auto found = tryEraImage(ruleset, eraNumber, baseLocation, std::nullopt)) {
        return found;
    }
    // 3) Owner style only
    std::string candidate = getString(baseLocation, tag, ownersStyle);
    if (imageExistsCheck(candidate)) {
        return candidate;
    }
    return std::nullopt;
}

std::string TileSetStrings::getUnitImageLocation(const view::ForeignMapUnitView& unit) {
    const auto hooks = currentHooks();
    if (!hooks.unitName || !hooks.unitCiv || !hooks.civName || !hooks.civEraName) {
        throw std::logic_error(
            "TileSetStringsHooks view callbacks are not registered");
    }
    const view::ForeignCivView* civ = hooks.unitCiv(unit);
    if (civ == nullptr) {
        throw std::logic_error("TileSetStringsHooks::unitCiv returned null");
    }

    const std::string uName = hooks.unitName(unit);
    const std::string cName = hooks.civName(*civ);
    const std::string style = hooks.civStyle ? hooks.civStyle(*civ) : std::string();
    const std::string eraName = hooks.civEraName(*civ);
    const bool embarked = hooks.unitIsEmbarked ? hooks.unitIsEmbarked(unit) : false;

    const UnitImageKey key{uName, eraName, cName, style, embarked};
    auto it = unitImageCache_.find(key);
    if (it != unitImageCache_.end()) {
        return it->second;
    }

    const bool civilian = hooks.unitIsCivilian ? hooks.unitIsCivilian(unit) : false;
    const bool military = hooks.unitIsMilitary ? hooks.unitIsMilitary(unit) : false;
    const std::optional<std::string> replaces =
        hooks.unitReplaces ? hooks.unitReplaces(unit) : std::nullopt;
    const models::ruleset::Ruleset* ruleset =
        hooks.civRuleset ? hooks.civRuleset(*civ) : nullptr;
    const int eraNumber = hooks.civEraNumber ? hooks.civEraNumber(*civ) : 0;

    auto loc = tryGetUnitImageLocationImpl(
        uName, embarked, civilian, military, replaces, cName, style, ruleset, eraNumber);
    if (!loc.has_value()) {
        if (TileSetStrings* fb = fallback()) {
            loc = fb->tryGetUnitImageLocationImpl(
                uName, embarked, civilian, military, replaces, cName, style, ruleset, eraNumber);
        }
    }
    std::string resolved = loc.value_or("");
    unitImageCache_.emplace(key, resolved);
    return resolved;
}

std::string TileSetStrings::getUnitImageLocation(const logic::map::mapunit::MapUnit& unit) {
    if (unit.civ == nullptr) {
        return "";
    }
    const auto& civ = *unit.civ;
    const auto& era = civ.getEra();
    const std::string style = civ.nation().style;
    const bool embarked = unit.isEmbarked();

    const UnitImageKey key{unit.name, era.name, civ.civName, style, embarked};
    auto it = unitImageCache_.find(key);
    if (it != unitImageCache_.end()) {
        return it->second;
    }

    const models::ruleset::Ruleset* ruleset =
        civ.gameInfo ? &civ.gameInfo->ruleset : nullptr;
    const std::optional<std::string> replaces =
        unit.baseUnit ? unit.baseUnit->replaces : std::nullopt;

    auto loc = tryGetUnitImageLocationImpl(unit.name, embarked, unit.isCivilian(),
                                           unit.isMilitary(), replaces, civ.civName, style,
                                           ruleset, era.eraNumber);
    if (!loc.has_value()) {
        if (TileSetStrings* fb = fallback()) {
            loc = fb->tryGetUnitImageLocationImpl(unit.name, embarked, unit.isCivilian(),
                                                  unit.isMilitary(), replaces, civ.civName, style,
                                                  ruleset, era.eraNumber);
        }
    }
    std::string resolved = loc.value_or("");
    unitImageCache_.emplace(key, resolved);
    return resolved;
}

std::string TileSetStrings::getOwnedTileImageLocation(const std::string& baseLocation,
                                                      const view::ForeignCivView& owner) {
    const auto hooks = currentHooks();
    if (!hooks.civEraName || !hooks.civStyleOrCivName) {
        throw std::logic_error(
            "TileSetStringsHooks civ callbacks are not registered");
    }
    const std::string eraName = hooks.civEraName(owner);
    const std::string ownersStyle = hooks.civStyleOrCivName(owner);

    const OwnedTileImageKey key{baseLocation, eraName, ownersStyle};
    auto it = ownedTileImageCache_.find(key);
    if (it != ownedTileImageCache_.end()) {
        return it->second;
    }

    const models::ruleset::Ruleset* ruleset =
        hooks.civRuleset ? hooks.civRuleset(owner) : nullptr;
    const int eraNumber = hooks.civEraNumber ? hooks.civEraNumber(owner) : 0;

    std::string resolved =
        tryGetOwnedTileImageLocationImpl(baseLocation, ownersStyle, ruleset, eraNumber)
            .value_or(baseLocation);
    ownedTileImageCache_.emplace(key, resolved);
    return resolved;
}

std::string TileSetStrings::getOwnedTileImageLocation(
    const std::string& baseLocation,
    const logic::civilization::Civilization& owner) {
    const auto& era = owner.getEra();
    const std::string ownersStyle = owner.nation().getStyleOrCivName();

    const OwnedTileImageKey key{baseLocation, era.name, ownersStyle};
    auto it = ownedTileImageCache_.find(key);
    if (it != ownedTileImageCache_.end()) {
        return it->second;
    }

    const models::ruleset::Ruleset* ruleset =
        owner.gameInfo ? &owner.gameInfo->ruleset : nullptr;

    std::string resolved =
        tryGetOwnedTileImageLocationImpl(baseLocation, ownersStyle, ruleset, era.eraNumber)
            .value_or(baseLocation);
    ownedTileImageCache_.emplace(key, resolved);
    return resolved;
}

} // namespace unciv::ui::components::tilegroups
