#include "unciv/models/ruleset/validation/RulesetValidator.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Event.hpp"
#include "unciv/models/ruleset/GlobalUniques.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/PolicyBranch.hpp"
#include "unciv/models/ruleset/RuinReward.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/RulesetName.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/TechColumn.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/ruleset/unit/UnitNameGroup.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/models/ruleset/validation/BaseRulesetValidator.hpp"
#include "unciv/models/ruleset/validation/ModCompatibility.hpp"
#include "unciv/models/ruleset/validation/Suppression.hpp"
#include "unciv/models/ruleset/validation/TextSimilarity.hpp"
#include "unciv/models/ruleset/validation/UniqueAutoUpdater.hpp"
#include "unciv/models/stats/INamed.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/tilesets/TileSetCache.hpp"
#include "unciv/models/tilesets/TileSetConfig.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/Log.hpp"
#include "unciv/utils/StringExtensions.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <limits>
#include <map>
#include <mutex>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <typeinfo>
#include <utility>

namespace unciv::models::ruleset::validation {

namespace {

// Constants mirrored from com.unciv.Constants, ImageGetter, Portrait, and RoadStatus.
constexpr std::string_view kRemovePrefix = "Remove ";
constexpr std::string_view kCancelImprovementOrder = "Cancel improvement order";
constexpr std::string_view kRemoveRoad = "Remove Road";
constexpr std::string_view kRemoveRailroad = "Remove Railroad";
constexpr const char* kDefaultTileset = "HexaRealm";
constexpr const char* kDefaultFallbackTileset = "FantasyHex";
constexpr std::uint32_t kCharcoalRgba = 0x111111FFu;

// Default promotion badge colors mirroring PortraitPromotion.Companion.
gdx::Color defaultPromotionInnerColor() {
    return gdx::Color::fromRGB(255, 226, 0, 255);
}

gdx::Color defaultPromotionOuterColor() {
    return gdx::Color::fromRGB(0, 12, 49, 255);
}

// RuntimeHooks storage
std::mutex& validatorHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

RulesetValidator::RuntimeHooks& validatorHooksSlot() {
    static RulesetValidator::RuntimeHooks hooks;
    return hooks;
}

RulesetValidator::RuntimeHooks currentValidatorHooks() {
    std::lock_guard<std::mutex> lock(validatorHooksMutex());
    return validatorHooksSlot();
}

// Adapter exposing GlobalUniques.unitUniques as an IHasUniques container with UniqueTarget::Unit.
class FakeGlobalUnitUniqueContainer final : public unique::IHasUniques {
public:
    FakeGlobalUnitUniqueContainer() { name = "Global unit uniques"; }

    const std::vector<unique::Unique>& uniqueObjects() const override {
        static const std::vector<unique::Unique> kEmpty;
        return kEmpty;
    }

    const unique::UniqueMap& uniqueMap() const override {
        return unique::UniqueMap::emptyMap();
    }

    unique::UniqueTarget getUniqueTarget() const override {
        return unique::UniqueTarget::Unit;
    }
};

// Lightweight IRulesetObject adapter for UnitType / CityStateType which inherit stats::INamed.
class RawRulesetUniqueAdapter final : public RulesetObject {
public:
    RawRulesetUniqueAdapter(std::string objectName,
                            std::string origin,
                            std::vector<std::string> rawUniques,
                            unique::UniqueTarget target,
                            std::string link)
        : target_(target), link_(std::move(link)) {
        name = std::move(objectName);
        originRuleset = std::move(origin);
        uniques = std::move(rawUniques);
    }

    unique::UniqueTarget getUniqueTarget() const override { return target_; }
    std::string makeLink() const override { return link_; }

private:
    unique::UniqueTarget target_;
    std::string link_;
};

std::string formatIntList(const std::vector<int>& values) {
    std::string out = "[";
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        out += std::to_string(values[i]);
    }
    out += "]";
    return out;
}

std::string formatKotlinFloat(float value) {
    std::ostringstream oss;
    oss << value;
    std::string s = oss.str();
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
        s.find('E') == std::string::npos && std::isfinite(value)) {
        s += ".0";
    }
    return s;
}

bool isColorFaulty(const std::vector<int>& rgb) noexcept {
    if (rgb.size() != 3) {
        return true;
    }
    for (const int component : rgb) {
        if (component < 0 || component > 255) {
            return true;
        }
    }
    return false;
}

bool isOptionalColorFaulty(const std::optional<std::vector<int>>& rgb) noexcept {
    if (!rgb.has_value()) {
        return false;
    }
    return isColorFaulty(*rgb);
}

gdx::FileHandle getRulesetFolderOrInternal(const Ruleset& targetRuleset) {
    if (targetRuleset.folderLocation.has_value()) {
        return *targetRuleset.folderLocation;
    }
    return gdx::Gdx::files().internal("");
}

std::string relativePathWithinRuleset(const std::filesystem::path& filePath,
                                      const Ruleset& targetRuleset) {
    const std::string basePath = getRulesetFolderOrInternal(targetRuleset).resolvedPath().generic_string();
    std::string fullPath = filePath.generic_string();
    if (!basePath.empty() && gdx::str::startsWith(fullPath, basePath)) {
        fullPath = fullPath.substr(basePath.size());
    }
    if (!fullPath.empty() && fullPath.front() == '/') {
        fullPath.erase(fullPath.begin());
    }
    return fullPath;
}

// Basic image magic validation for AtlasPreview::logMissingAtlas PNG integrity check.
bool hasValidImageHeader(const std::vector<std::uint8_t>& bytes, std::string& errorOut) {
    if (bytes.size() < 8) {
        errorOut = "Image file is truncated or empty";
        return false;
    }
    // PNG signature: 89 50 4E 47 0D 0A 1A 0A
    const bool isPng =
        bytes[0] == 0x89 && bytes[1] == 0x50 && bytes[2] == 0x4E && bytes[3] == 0x47 &&
        bytes[4] == 0x0D && bytes[5] == 0x0A && bytes[6] == 0x1A && bytes[7] == 0x0A;
    if (isPng) {
        if (bytes.size() < 24) {
            errorOut = "Invalid PNG header";
            return false;
        }
        return true;
    }
    // JPEG signature: FF D8 FF
    const bool isJpeg = bytes[0] == 0xFF && bytes[1] == 0xD8 && bytes[2] == 0xFF;
    if (isJpeg) {
        return true;
    }
    // BMP signature: 42 4D ("BM")
    const bool isBmp = bytes[0] == 0x42 && bytes[1] == 0x4D;
    if (isBmp) {
        return true;
    }
    errorOut = "Couldn't load Pixmap from image data (unsupported or corrupted header)";
    return false;
}

// Named LibGDX Colors map matching com.badlogic.gdx.graphics.Colors defaults.
bool isKnownGdxNamedColor(std::string_view upperColorName) {
    static const std::unordered_set<std::string_view> kColors = {
        "CLEAR",      "BLACK",    "WHITE",      "LIGHT_GRAY", "GRAY",      "DARK_GRAY",
        "BLUE",       "NAVY",     "ROYAL",      "SLATE",      "SKY",       "CYAN",
        "TEAL",       "GREEN",    "CHARTREUSE", "LIME",       "FOREST",    "OLIVE",
        "YELLOW",     "GOLD",     "GOLDENROD",  "ORANGE",     "BROWN",     "TAN",
        "FIREBRICK",  "RED",      "SCARLET",    "CORAL",      "SALMON",    "PINK",
        "MAGENTA",    "PURPLE",   "VIOLET",     "MAROON"
    };
    return kColors.contains(upperColorName);
}

bool isHexSection(std::string_view text, std::size_t start, std::size_t length) noexcept {
    if (length == 0 || start + length > text.size()) {
        return false;
    }
    for (std::size_t i = start; i < start + length; ++i) {
        const char ch = text[i];
        const bool isHex = (ch >= '0' && ch <= '9') ||
                           (ch >= 'a' && ch <= 'f') ||
                           (ch >= 'A' && ch <= 'F');
        if (!isHex) {
            return false;
        }
    }
    return true;
}

bool isFormattedLineColorValid(std::string_view color) {
    if (color.empty()) {
        return false;
    }
    if (color[0] == '#' && isHexSection(color, 1, 3)) {
        return true; // Both #RGB and #RRGGBB are accepted by FormattedLine.parseColor().
    }
    return isKnownGdxNamedColor(gdx::str::toUpper(color));
}

bool hasUrlProtocol(std::string_view link) noexcept {
    return gdx::str::startsWith(link, "http://") ||
           gdx::str::startsWith(link, "https://") ||
           gdx::str::startsWith(link, "mailto:");
}

bool isValidInternalCivilopediaLink(std::string_view link) noexcept {
    const std::size_t slash = link.find('/');
    if (slash == std::string_view::npos || slash == 0 || slash + 1 >= link.size()) {
        return false;
    }
    return link.find('/', slash + 1) == std::string_view::npos;
}

std::string jsonStringField(const nlohmann::json& obj, const char* key) {
    const auto it = obj.find(key);
    if (it != obj.end() && it->is_string()) {
        return it->get<std::string>();
    }
    return {};
}

bool jsonBoolField(const nlohmann::json& obj, const char* key, bool fallback = false) {
    const auto it = obj.find(key);
    if (it != obj.end() && it->is_boolean()) {
        return it->get<bool>();
    }
    return fallback;
}

int jsonIntField(const nlohmann::json& obj, const char* key, int fallback) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return fallback;
    }
    if (it->is_number_integer()) {
        return it->get<int>();
    }
    if (it->is_number_float()) {
        return static_cast<int>(it->get<double>());
    }
    return fallback;
}

float jsonFloatField(const nlohmann::json& obj, const char* key, float fallback) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return fallback;
    }
    if (it->is_number()) {
        return static_cast<float>(it->get<double>());
    }
    return fallback;
}

Ruleset::ErrorSeverity toRulesetErrorSeverity(RulesetErrorSeverity severity) noexcept {
    switch (severity) {
        case RulesetErrorSeverity::OK:
            return Ruleset::ErrorSeverity::OK;
        case RulesetErrorSeverity::WarningOptionsOnly:
            return Ruleset::ErrorSeverity::WarningOptionsOnly;
        case RulesetErrorSeverity::Warning:
            return Ruleset::ErrorSeverity::Warning;
        case RulesetErrorSeverity::ErrorOptionsOnly:
            return Ruleset::ErrorSeverity::ErrorOptionsOnly;
        case RulesetErrorSeverity::Error:
            return Ruleset::ErrorSeverity::Error;
    }
    return Ruleset::ErrorSeverity::Error;
}

std::vector<std::string> computeBuiltInFormattedLineUnsupportedReasons(
    const nlohmann::json& line,
    const RulesetValidator& validator,
    const RulesetValidator::RuntimeHooks& hooks) {
    if (!line.is_object()) {
        return {};
    }

    constexpr int kDefaultSizeSentinel = std::numeric_limits<int>::min();
    constexpr int kHeaderSizesCount = 9;

    const std::string text = jsonStringField(line, "text");
    const std::string link = jsonStringField(line, "link");
    const std::string icon = jsonStringField(line, "icon");
    const std::string extraImage = jsonStringField(line, "extraImage");
    const float imageSize =
        jsonFloatField(line, "imageSize", std::numeric_limits<float>::quiet_NaN());
    const int size = jsonIntField(line, "size", kDefaultSizeSentinel);
    const int header = jsonIntField(line, "header", 0);
    const int indent = jsonIntField(line, "indent", 0);
    const std::string color = jsonStringField(line, "color");
    const bool separator = jsonBoolField(line, "separator", false);
    const bool starred = jsonBoolField(line, "starred", false);
    const bool iconCrossed = jsonBoolField(line, "iconCrossed", false);

    const bool hasNormalContent = !text.empty() || !link.empty() || !icon.empty() ||
                                  !color.empty() || size != kDefaultSizeSentinel ||
                                  header != 0 || starred;
    const bool isExternalLink = hasUrlProtocol(link);
    const std::string& textToDisplay = (text.empty() && isExternalLink) ? link : text;

    std::vector<std::string> reasons;
    if (hasNormalContent && separator) {
        reasons.emplace_back("separator and other options are incompatible");
    }
    if (!link.empty() && !(isValidInternalCivilopediaLink(link) || isExternalLink)) {
        reasons.emplace_back(
            "link is invalid - use internal category/name format or a https:// URL");
    }
    if (!icon.empty() && !isValidInternalCivilopediaLink(link)) {
        reasons.emplace_back("icon is invalid - use internal category/name format");
    }
    if (header != 0 && size != kDefaultSizeSentinel) {
        reasons.emplace_back("use either size or header but not both");
    }
    if (header < 0 || header >= kHeaderSizesCount) {
        reasons.emplace_back("header should be in the range 1.." +
                             std::to_string(kHeaderSizesCount - 1));
    }
    if (size != kDefaultSizeSentinel && (size < 1 || size > 100)) {
        reasons.emplace_back("size is out of sensible range");
    }
    if (indent < 0 || indent > 100) {
        reasons.emplace_back("indent is out of sensible range");
    }
    if (!color.empty()) {
        if (!isFormattedLineColorValid(color)) {
            reasons.emplace_back("unknown color \"" + color + "\"");
        } else if (text.empty() && textToDisplay.empty() && !starred && !separator) {
            reasons.emplace_back("color set but nothing to apply it to");
        }
    }
    if (iconCrossed && link.empty() && icon.empty()) {
        reasons.emplace_back("iconCrossed set without icon or link");
    }
    if (!extraImage.empty()) {
        if (hasNormalContent || separator) {
            reasons.emplace_back("extraImage and other options except imageSize are incompatible");
        }
        const bool existsInImageGetter =
            (hooks.imageExists && hooks.imageExists(extraImage)) ||
            (hooks.findExternalImage && hooks.findExternalImage(extraImage));
        const bool existsInExtraImages = [&]() {
            const gdx::FileHandle folder =
                getRulesetFolderOrInternal(validator.getRuleset()).child("ExtraImages");
            return folder.child(extraImage + ".png").exists() ||
                   folder.child(extraImage + ".jpg").exists();
        }();
        if (!existsInImageGetter && !existsInExtraImages &&
            !validator.uncachedImageExists(extraImage)) {
            reasons.emplace_back(
                "extraImage not found as either atlas texture or in ExtraImages folder");
        }
    }
    if (!std::isnan(imageSize) && extraImage.empty()) {
        reasons.emplace_back("imageSize is only valid for an extraImage");
    }
    return reasons;
}

} // namespace

// ============================================================================
// Companion factory & runtime hook management
// ============================================================================

std::unique_ptr<RulesetValidator> RulesetValidator::create(const Ruleset& ruleset,
                                                           bool tryFixUnknownUniques) {
    if (ruleset.modOptions.isBaseRuleset) {
        return std::make_unique<BaseRulesetValidator>(ruleset, tryFixUnknownUniques);
    }
    return std::unique_ptr<RulesetValidator>(new RulesetValidator(ruleset, tryFixUnknownUniques));
}

void RulesetValidator::registerRuntimeHooks() {
    UniqueValidator::registerRuntimeHooks();

    auto suppressionHooks = Suppression::getRuntimeHooks();
    suppressionHooks.getRulesetFolderLocation =
        [](const Ruleset& targetRuleset) -> std::optional<gdx::FileHandle> {
        return targetRuleset.folderLocation;
    };
    suppressionHooks.validateRuleset = [](const Ruleset& targetRuleset) -> RulesetErrorList {
        return RulesetValidator::create(targetRuleset)->getErrorList();
    };
    Suppression::setRuntimeHooks(std::move(suppressionHooks));
    Suppression::registerUniqueParameterHooks();

    auto modCompatHooks = ModCompatibility::getRuntimeHooks();
    modCompatHooks.getRulesetName = [](const Ruleset& targetRuleset) -> std::string {
        return targetRuleset.name;
    };
    modCompatHooks.getRulesetModOptions = [](const Ruleset& targetRuleset) -> const ModOptions* {
        return &targetRuleset.modOptions;
    };
    modCompatHooks.getRulesetFolderLocation =
        [](const Ruleset& targetRuleset) -> std::optional<gdx::FileHandle> {
        return targetRuleset.folderLocation;
    };
    modCompatHooks.getCachedRulesets = []() -> std::vector<const Ruleset*> {
        std::vector<const Ruleset*> result;
        const auto& cache = RulesetCache::instance();
        result.reserve(cache.size());
        for (const auto& [modName, cachedRuleset] : cache) {
            (void)modName;
            result.push_back(&cachedRuleset);
        }
        return result;
    };
    ModCompatibility::setRuntimeHooks(std::move(modCompatHooks));
    ModCompatibility::registerConditionalsHooks();

    auto updaterHooks = UniqueAutoUpdater::getRuntimeHooks();
    updaterHooks.getRulesetFolderLocation =
        [](const Ruleset& targetRuleset) -> std::optional<gdx::FileHandle> {
        return targetRuleset.folderLocation;
    };
    updaterHooks.getRulesetModOptions = [](const Ruleset& targetRuleset) -> const ModOptions* {
        return &targetRuleset.modOptions;
    };
    updaterHooks.getAllUniques = [](const Ruleset& targetRuleset) -> std::vector<unique::Unique> {
        return targetRuleset.allUniques();
    };
    updaterHooks.getRulesetFilenames = []() -> std::vector<std::string> {
        std::vector<std::string> filenames;
        filenames.reserve(RULESET_FILE_COUNT);
        for (const RulesetFile rf : RulesetFileUtil::entries()) {
            filenames.push_back(RulesetFileUtil::filename(rf));
        }
        return filenames;
    };
    UniqueAutoUpdater::setRuntimeHooks(std::move(updaterHooks));

    auto rulesetHooks = Ruleset::getRuntimeHooks();
    rulesetHooks.validateRuleset = [](const Ruleset& targetRuleset,
                                      bool tryFixUnknownUniques) -> Ruleset::ErrorList {
        const RulesetErrorList rawErrors =
            RulesetValidator::create(targetRuleset, tryFixUnknownUniques)->getErrorList();
        Ruleset::ErrorList converted;
        for (const RulesetError& err : rawErrors) {
            converted.add(err.text, toRulesetErrorSeverity(err.errorSeverityToReport));
        }
        return converted;
    };
    Ruleset::setRuntimeHooks(std::move(rulesetHooks));

    auto validatorHooks = RulesetValidator::getRuntimeHooks();
    if (!validatorHooks.getModFolder) {
        validatorHooks.getModFolder = [](std::string_view modName) -> std::optional<gdx::FileHandle> {
            if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
                return UncivGame::current().files->getModFolder(std::string(modName));
            }
            return std::nullopt;
        };
    }
    if (!validatorHooks.formattedLineUnsupportedReasons) {
        validatorHooks.formattedLineUnsupportedReasons =
            [](const nlohmann::json& line, const RulesetValidator& validator) {
                const auto currentHooks = RulesetValidator::getRuntimeHooks();
                return computeBuiltInFormattedLineUnsupportedReasons(line, validator, currentHooks);
            };
    }
    RulesetValidator::setRuntimeHooks(std::move(validatorHooks));
}

void RulesetValidator::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(validatorHooksMutex());
    validatorHooksSlot() = std::move(hooks);
}

RulesetValidator::RuntimeHooks RulesetValidator::getRuntimeHooks() {
    return currentValidatorHooks();
}

void RulesetValidator::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(validatorHooksMutex());
    validatorHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// Construction & top-level entry point
// ============================================================================

RulesetValidator::RulesetValidator(const Ruleset& rulesetRef, bool tryFixUnknownUniques)
    : ruleset(rulesetRef),
      uniqueValidator(rulesetRef, tryFixUnknownUniques),
      tryFixUnknownUniques_(tryFixUnknownUniques),
      reportRulesetSpecificErrors_(rulesetRef.modOptions.isBaseRuleset) {}

RulesetValidator::~RulesetValidator() = default;

RulesetErrorList RulesetValidator::getErrorList() const {
    try {
        return getErrorListInternal();
    } catch (const std::exception& e) {
        RulesetErrorList errors(&ruleset);
        errors.add("Error while validating ruleset " + ruleset.name + ": " + e.what());
        return errors;
    }
}

RulesetErrorList RulesetValidator::getErrorListInternal() const {
    RulesetErrorList lines(&ruleset);

    addModOptionsErrors(lines);
    addGlobalUniqueErrors(lines);

    addUnitErrors(lines);
    addBuildingErrors(lines);
    addSpecialistErrors(lines);
    addResourceErrors(lines);
    addImprovementErrors(lines);
    addTerrainErrors(lines);
    addTechErrors(lines);
    addTechColumnErrors(lines);
    addEraErrors(lines);
    addSpeedErrors(lines);
    addPersonalityErrors(lines);
    addBeliefErrors(lines);
    addNationErrors(lines);
    addPolicyErrors(lines);
    addRuinsErrors(lines);
    addPromotionErrors(lines);
    addUnitTypeErrors(lines);
    addUnitNameGroupsErrors(lines);
    addVictoryTypeErrors(lines);
    addDifficultyErrors(lines);
    addEventErrors(lines);
    addCityStateTypeErrors(lines);

    checkFreeBuildingPossibleRecursions(lines);
    addTranslationNameCollisionWarnings(lines);
    addEmptyNamesErrors(lines);

    initTextureNamesCache(lines);

    // Tileset tests - e.g. json configs complete and parseable
    checkTilesetSanity(lines);  // relies on textureNamesCache
    checkCivilopediaText(lines); // relies on textureNamesCache
    checkFileNames(lines);

    return lines;
}

// ============================================================================
// RulesetObject-specific handlers
// ============================================================================

void RulesetValidator::addBeliefErrors(RulesetErrorList& lines) const {
    for (const auto& [name, belief] : ruleset.beliefs) {
        (void)name;
        if (belief.type == BeliefType::Any || belief.type == BeliefType::None) {
            lines.add(belief.name + " type is " + BeliefTypeUtil::name(belief.type) +
                          ", which is not allowed!",
                      RulesetErrorSeverity::Error, &belief);
        }
        uniqueValidator.checkUniques(belief, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addBuildingErrors(RulesetErrorList& lines) const {
    for (const auto& [name, building] : ruleset.buildings) {
        (void)name;
        checkBuilding(building, lines);
        uniqueValidator.checkUniques(building, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::checkBuilding(const Building& building, RulesetErrorList& lines) const {
    if (building.requiredTechs().empty() && building.cost == -1 &&
        !building.hasUnique(unique::UniqueType::Unbuildable)) {
        lines.add(
            building.name +
                " is buildable and therefore should either have an explicit cost or reference an existing tech!",
            RulesetErrorSeverity::Warning, &building);
    }

    if (building.replaces.has_value() && !building.uniqueTo.has_value()) {
        lines.add(building.name + " should replace " + *building.replaces +
                  " but does not have uniqueTo assigned!");
    }
    if (building.replaces.has_value() && *building.replaces == building.name) {
        lines.add(building.name + " replaces itself!");
    }

    if (building.buildingType.has_value() && !Building::isValidBuildingType(*building.buildingType)) {
        lines.add(building.name + " has unknown buildingType '" + *building.buildingType +
                      "'! Valid values: " +
                      gdx::str::join(Building::buildingTypeNames().toVector(), ", "),
                  RulesetErrorSeverity::Error, &building);
    }
}

void RulesetValidator::addCityStateTypeErrors(RulesetErrorList& lines) const {
    const UniqueValidator::SeveritySet& severities =
        reportRulesetSpecificErrors_ ? UniqueValidator::getAllParameterSeverities()
                                     : UniqueValidator::getExtensionModParameterSeverities();

    for (const auto& [name, cityStateType] : ruleset.cityStateTypes) {
        (void)name;

        if (const auto allyMap = cityStateType.getAllyBonusUniqueMap()) {
            for (const unique::Unique* unique : allyMap->getAllUniques()) {
                if (unique != nullptr) {
                    lines.addAll(uniqueValidator.checkUnique(*unique, nullptr, severities));
                }
            }
        } else {
            for (const std::string& rawUnique : cityStateType.allyBonusUniques) {
                const unique::Unique parsed(rawUnique, unique::UniqueTarget::CityState,
                                            cityStateType.name);
                lines.addAll(uniqueValidator.checkUnique(parsed, nullptr, severities));
            }
        }

        if (const auto friendMap = cityStateType.getFriendBonusUniqueMap()) {
            for (const unique::Unique* unique : friendMap->getAllUniques()) {
                if (unique != nullptr) {
                    lines.addAll(uniqueValidator.checkUnique(*unique, nullptr, severities));
                }
            }
        } else {
            for (const std::string& rawUnique : cityStateType.friendBonusUniques) {
                const unique::Unique parsed(rawUnique, unique::UniqueTarget::CityState,
                                            cityStateType.name);
                lines.addAll(uniqueValidator.checkUnique(parsed, nullptr, severities));
            }
        }

        const RawRulesetUniqueAdapter adapter(cityStateType.name, cityStateType.originRuleset,
                                              cityStateType.uniques,
                                              unique::UniqueTarget::CityState,
                                              cityStateType.makeLink());
        uniqueValidator.checkUniques(adapter, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addDifficultyErrors(RulesetErrorList& lines) const {
    for (const auto& [name, difficulty] : ruleset.difficulties) {
        (void)name;
        if (difficulty.aiBuildingCostModifier < 0.0f ||
            difficulty.aiBuildingMaintenanceModifier < 0.0f ||
            difficulty.aiCityGrowthModifier < 0.0f ||
            difficulty.aiUnhappinessModifier < 0.0f ||
            difficulty.aiUnitCostModifier < 0.0f ||
            difficulty.aiUnitMaintenanceModifier < 0.0f ||
            difficulty.aiUnitSupplyModifier < 0.0f ||
            difficulty.aiWonderCostModifier < 0.0f ||
            difficulty.buildingCostModifier < 0.0f ||
            difficulty.policyCostModifier < 0.0f ||
            difficulty.researchCostModifier < 0.0f ||
            difficulty.unhappinessModifier < 0.0f ||
            difficulty.unitCostModifier < 0.0f) {
            lines.add("Difficulty " + difficulty.name +
                          " contains one or more negative modifier(s)!",
                      RulesetErrorSeverity::Error, nullptr);
        }
        if (difficulty.turnBarbariansCanEnterPlayerTiles < 0) {
            lines.add("Difficulty " + difficulty.name +
                          " has a negative turnBarbariansCanEnterPlayerTiles!",
                      RulesetErrorSeverity::Warning, nullptr);
        }
        uniqueValidator.checkUniques(difficulty, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addEraErrors(RulesetErrorList& lines) const {
    for (const auto& [name, era] : ruleset.eras) {
        (void)name;
        if (era.researchAgreementCost < 0 || era.startingSettlerCount < 0 ||
            era.startingWorkerCount < 0 || era.startingMilitaryUnitCount < 0 ||
            era.startingGold < 0 || era.startingCulture < 0) {
            lines.add("Unexpected negative number found while parsing era " + era.name,
                      RulesetErrorSeverity::Error, &era);
        }
        if (era.settlerPopulation <= 0) {
            lines.add("Population in cities from settlers must be strictly positive! Found value " +
                          std::to_string(era.settlerPopulation) + " for era " + era.name,
                      RulesetErrorSeverity::Error, &era);
        }

        if (!era.allyBonus.empty() || !era.friendBonus.empty()) {
            lines.add("Era " + era.name +
                          " contains city-state bonuses. City-state bonuses are now defined in CityStateType.json",
                      RulesetErrorSeverity::WarningOptionsOnly, &era);
        }

        uniqueValidator.checkUniques(era, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addEventErrors(RulesetErrorList& lines) const {
    for (const auto& [name, event] : ruleset.events) {
        (void)name;
        for (const EventChoice& choice : event.choices) {
            uniqueValidator.checkUniques(choice, lines, reportRulesetSpecificErrors_);
        }
        uniqueValidator.checkUniques(event, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addGlobalUniqueErrors(RulesetErrorList& lines) const {
    uniqueValidator.checkUniques(ruleset.globalUniques, lines, reportRulesetSpecificErrors_);

    const FakeGlobalUnitUniqueContainer fakeUniqueContainer;
    const UniqueValidator::SeveritySet& severities =
        reportRulesetSpecificErrors_ ? UniqueValidator::getAllParameterSeverities()
                                     : UniqueValidator::getExtensionModParameterSeverities();

    for (const std::string& uniqueText : ruleset.globalUniques.unitUniques) {
        const unique::Unique unique(uniqueText);
        const RulesetErrorList errors =
            uniqueValidator.checkUnique(unique, &fakeUniqueContainer, severities);
        lines.addAll(errors);
    }
}

void RulesetValidator::addImprovementErrors(RulesetErrorList& lines) const {
    for (const auto& [name, improvement] : ruleset.tileImprovements) {
        (void)name;
        if (improvement.replaces.has_value() && !improvement.uniqueTo.has_value()) {
            lines.add(improvement.name + " should replace " + *improvement.replaces +
                      " but does not have uniqueTo assigned!");
        }
        if (improvement.replaces.has_value() && *improvement.replaces == improvement.name) {
            lines.add(improvement.name + " replaces itself!");
        }
        if (improvement.terrainsCanBeBuiltOn.empty() &&
            !improvement.hasUnique(unique::UniqueType::CanOnlyImproveResource) &&
            !improvement.hasUnique(unique::UniqueType::Unbuildable) &&
            !gdx::str::startsWith(improvement.name, kRemovePrefix) &&
            improvement.name != kRemoveRoad && improvement.name != kRemoveRailroad &&
            improvement.name != kCancelImprovementOrder) {
            lines.add(
                improvement.name +
                    " has an empty `terrainsCanBeBuiltOn`, isn't allowed to only improve resources. As such it isn't buildable! Either give this the unique \"Unbuildable\", \"Can only be built to improve a resource\", or add \"Land\", \"Water\" or any other value to `terrainsCanBeBuiltOn`.",
                RulesetErrorSeverity::Warning, &improvement);
        }

        for (const unique::Unique& unique : improvement.uniqueObjects()) {
            if (unique.type != unique::UniqueType::PillageYieldRandom &&
                unique.type != unique::UniqueType::PillageYieldFixed) {
                continue;
            }
            if (unique.params.empty() || !stats::Stats::isStats(unique.params[0])) {
                continue;
            }
            const stats::Stats parsedStats = stats::Stats::parse(unique.params[0]);
            if (parsedStats.min() < 0.0f) {
                lines.add(improvement.name + " cannot have a negative value for a pillage yield!",
                          RulesetErrorSeverity::Error, &improvement);
            }
        }

        const bool hasPillageUnique =
            improvement.hasUnique(unique::UniqueType::PillageYieldRandom,
                                  unique::GameContext::ignoreConditionalsContext()) ||
            improvement.hasUnique(unique::UniqueType::PillageYieldFixed,
                                  unique::GameContext::ignoreConditionalsContext());
        if (hasPillageUnique &&
            improvement.hasUnique(unique::UniqueType::Unpillagable,
                                  unique::GameContext::ignoreConditionalsContext())) {
            lines.add(
                improvement.name +
                    " has both an `Unpillagable` unique type and a `PillageYieldRandom` or `PillageYieldFixed` unique type!",
                RulesetErrorSeverity::Warning, &improvement);
        }

        uniqueValidator.checkUniques(improvement, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addModOptionsErrors(RulesetErrorList& lines) const {
    // Basic Unique validation (type, target, parameters) should always run.
    // Using reportRulesetSpecificErrors=true as ModOptions should never depend on base ruleset objects.
    uniqueValidator.checkUniques(ruleset.modOptions, lines, true);

    auto checkConstant = [&](int value, int minVal, int maxVal, const char* propertyName) {
        if (value >= minVal && value <= maxVal) {
            return;
        }
        std::string criteria;
        if (minVal == std::numeric_limits<int>::min()) {
            criteria = "Maximum " + std::to_string(maxVal);
        } else if (maxVal == std::numeric_limits<int>::max()) {
            criteria = "Minimum " + std::to_string(minVal);
        } else {
            criteria = "Minimum " + std::to_string(minVal) + ", Maximum " + std::to_string(maxVal);
        }
        // Preserve upstream diagnostic format verbatim.
        lines.add("ModConstant '" + std::string(propertyName) + "}' does not meet criteria '" +
                  criteria + "'.");
    };

    const ModConstants& constants = ruleset.modOptions.constants;
    checkConstant(constants.cityExpandRange, 1, 100, "cityExpandRange");
    checkConstant(constants.cityWorkRange, 1, 100, "cityWorkRange");
    // Crashed with 10 in upstream.
    checkConstant(constants.minimalCityDistance, 0, 9, "minimalCityDistance");
    checkConstant(constants.minimalCityDistanceOnDifferentContinents, 0, 9,
                  "minimalCityDistanceOnDifferentContinents");
    // Game hangs with very high values.
    checkConstant(constants.baseCityBombardRange, 0, 1000, "baseCityBombardRange");

    if (gdx::str::isBlank(ruleset.name)) {
        return; // The rest of these tests do not make sense for combined rulesets.
    }

    int audioVisualCount = 0;
    for (const unique::Unique& unique : ruleset.modOptions.uniqueObjects()) {
        if (unique.type == unique::UniqueType::ModIsAudioVisual ||
            unique.type == unique::UniqueType::ModIsAudioVisualOnly ||
            unique.type == unique::UniqueType::ModIsNotAudioVisual) {
            ++audioVisualCount;
        }
    }
    if (audioVisualCount > 1) {
        lines.add(
            "A mod should only specify one of the 'can/should/cannot be used as permanent audiovisual mod' options.",
            RulesetErrorSeverity::Error, nullptr);
    }

    const std::vector<const unique::Unique*> mapSelectUniques =
        ruleset.modOptions.getMatchingUniques(unique::UniqueType::ModMapPreselection);
    if (mapSelectUniques.size() > 1) {
        lines.add("Specifying more than one map as preselection makes no sense",
                  RulesetErrorSeverity::WarningOptionsOnly, nullptr);
    }
    if (!mapSelectUniques.empty()) {
        const auto hooks = currentValidatorHooks();
        std::optional<gdx::FileHandle> modFolder;
        if (hooks.getModFolder) {
            modFolder = hooks.getModFolder(ruleset.name);
        } else if (ruleset.folderLocation.has_value()) {
            modFolder = ruleset.folderLocation;
        } else {
            modFolder = gdx::Gdx::files().local("mods").child(ruleset.name);
        }

        const gdx::FileHandle mapsFolder =
            modFolder.has_value() ? modFolder->child("maps") : gdx::FileHandle();
        if (modFolder.has_value() && mapsFolder.exists()) {
            std::unordered_set<std::string> maps;
            for (const gdx::FileHandle& mapFile : mapsFolder.list()) {
                maps.insert(gdx::str::toLower(mapFile.name()));
            }
            for (const unique::Unique* unique : mapSelectUniques) {
                if (unique == nullptr || unique->params.empty()) {
                    continue;
                }
                if (maps.contains(gdx::str::toLower(unique->params[0]))) {
                    continue;
                }
                lines.add("Mod names map '" + unique->params[0] +
                              "' as preselection, which does not exist.",
                          RulesetErrorSeverity::WarningOptionsOnly, nullptr);
            }
        } else {
            lines.add("Mod option for map preselection exists but Mod has no 'maps' folder.",
                      RulesetErrorSeverity::WarningOptionsOnly, nullptr);
        }
    }
}

void RulesetValidator::addNationErrors(RulesetErrorList& lines) const {
    for (const auto& [name, nation] : ruleset.nations) {
        (void)name;
        checkNation(nation, lines);
        uniqueValidator.checkUniques(nation, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::checkNation(const nation::Nation& nation, RulesetErrorList& lines) const {
    if (nation.cities.empty() && !nation.isSpectator() && !nation.isBarbarian()) {
        lines.add(nation.name + " can settle cities, but has no city names!",
                  RulesetErrorSeverity::Error, &nation);
    }

    const bool badInner = isOptionalColorFaulty(nation.innerColor);
    const bool badOuter = isColorFaulty(nation.outerColor);
    if (badInner) {
        lines.add(nation.name +
                      "'s innerColor is not an array of three integers in the 0..255 range",
                  RulesetErrorSeverity::Error, &nation);
    }
    if (badOuter) {
        lines.add(nation.name +
                      "'s outerColor is not an array of three integers in the 0..255 range",
                  RulesetErrorSeverity::Error, &nation);
    }

    if (!badInner && !badOuter) {
        checkContrasts(nation.getInnerColor(), nation.getOuterColor(), nation, lines);
    }
}

void RulesetValidator::addPersonalityErrors(RulesetErrorList& lines) const {
    for (const auto& [name, personality] : ruleset.personalities) {
        (void)name;
        uniqueValidator.checkUniques(personality, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addPolicyErrors(RulesetErrorList& lines) const {
    for (const auto& [name, policyPtr] : ruleset.policies) {
        (void)name;
        if (policyPtr != nullptr) {
            uniqueValidator.checkUniques(*policyPtr, lines, reportRulesetSpecificErrors_);
        }
    }
}

void RulesetValidator::addPromotionErrors(RulesetErrorList& lines) const {
    const gdx::Color defaultInner = defaultPromotionInnerColor();
    const gdx::Color defaultOuter = defaultPromotionOuterColor();
    for (const auto& [name, promotion] : ruleset.unitPromotions) {
        (void)name;
        uniqueValidator.checkUniques(promotion, lines, reportRulesetSpecificErrors_);
        const gdx::Color inner = promotion.innerColorObject().value_or(defaultInner);
        const gdx::Color outer = promotion.outerColorObject().value_or(defaultOuter);
        checkContrasts(inner, outer, promotion, lines);
        checkPromotion(promotion, lines);
    }
}

void RulesetValidator::checkPromotion(const unit::Promotion& promotion,
                                      RulesetErrorList& lines) const {
    if (promotion.row < -1) {
        lines.add("Promotion " + promotion.name + " has invalid row value: " +
                      std::to_string(promotion.row),
                  RulesetErrorSeverity::Error, &promotion);
    }
    if (promotion.column < 0) {
        lines.add("Promotion " + promotion.name + " has invalid column value: " +
                      std::to_string(promotion.column),
                  RulesetErrorSeverity::Error, &promotion);
    }
    if (promotion.row == -1) {
        return;
    }
    for (const auto& [otherName, otherPromotion] : ruleset.unitPromotions) {
        (void)otherName;
        if (&promotion != &otherPromotion && promotion.column == otherPromotion.column &&
            promotion.row == otherPromotion.row) {
            lines.add("Promotions " + promotion.name + " and " + otherPromotion.name +
                          " have the same position: " + std::to_string(promotion.row) + "/" +
                          std::to_string(promotion.column),
                      RulesetErrorSeverity::Error, &promotion);
        }
    }
}

void RulesetValidator::addResourceErrors(RulesetErrorList& lines) const {
    for (const auto& [name, resource] : ruleset.tileResources) {
        (void)name;
        uniqueValidator.checkUniques(resource, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addRuinsErrors(RulesetErrorList& lines) const {
    for (const auto& [name, reward] : ruleset.ruinRewards) {
        (void)name;
        if (reward.weight < 0) {
            lines.add(reward.name + " has a negative weight, which is not allowed!",
                      RulesetErrorSeverity::Error, &reward);
        }
        uniqueValidator.checkUniques(reward, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addSpecialistErrors(RulesetErrorList& lines) const {
    (void)lines;
}

void RulesetValidator::addSpeedErrors(RulesetErrorList& lines) const {
    for (const auto& [name, speed] : ruleset.speeds) {
        (void)name;
        if (speed.modifier < 0.0f || speed.barbarianModifier < 0.0f ||
            speed.cultureCostModifier < 0.0f || speed.faithCostModifier < 0.0f ||
            speed.goldCostModifier < 0.0f || speed.goldGiftModifier < 0.0f ||
            speed.goldenAgeLengthModifier < 0.0f ||
            speed.improvementBuildLengthModifier < 0.0f ||
            speed.productionCostModifier < 0.0f || speed.scienceCostModifier < 0.0f) {
            lines.add("One or more negative speed modifier(s) for game speed " + speed.name,
                      RulesetErrorSeverity::Error, &speed);
        }
        if (speed.dealDuration < 1 || speed.peaceDealDuration < 1) {
            lines.add("Deal durations must be positive", RulesetErrorSeverity::Error, &speed);
        }
        if (speed.religiousPressureAdjacentCity < 0) {
            lines.add("'religiousPressureAdjacentCity' must not be negative",
                      RulesetErrorSeverity::Error, &speed);
        }
        const auto& yptList = speed.yearsPerTurn();
        if (yptList.empty()) {
            lines.add("Empty turn increment list for game speed " + speed.name,
                      RulesetErrorSeverity::Error, &speed);
        }
        int lastTurn = 0;
        for (const Speed::YearsPerTurn& entry : yptList) {
            if (entry.yearInterval <= 0.0f) {
                lines.add("Negative year interval " + formatKotlinFloat(entry.yearInterval) +
                              " in turn increment list",
                          RulesetErrorSeverity::Error, &speed);
            }
            if (entry.untilTurn <= lastTurn) {
                lines.add(
                    "The 'untilTurn' field in the turn increment list must be monotonously increasing, but " +
                        std::to_string(entry.untilTurn) + " is <= " + std::to_string(lastTurn),
                    RulesetErrorSeverity::Error, &speed);
            }
            lastTurn = entry.untilTurn;
        }
        uniqueValidator.checkUniques(speed, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addTechErrors(RulesetErrorList& lines) const {
    gdx::OrderedMap<int, int> columnCounts;
    for (const auto& columnPtr : ruleset.techColumns) {
        if (columnPtr == nullptr) {
            continue;
        }
        columnCounts[columnPtr->columnNumber] += 1;
    }
    std::vector<int> duplicateColumnNumbers;
    for (const auto& [colNum, count] : columnCounts) {
        if (count > 1) {
            duplicateColumnNumbers.push_back(colNum);
        }
    }
    if (!duplicateColumnNumbers.empty()) {
        lines.add("Tech column numbers " + formatIntList(duplicateColumnNumbers) +
                      " have multiple TechColumn entries",
                  RulesetErrorSeverity::ErrorOptionsOnly);
    }

    for (const auto& [name, techPtr] : ruleset.technologies) {
        (void)name;
        if (techPtr == nullptr) {
            continue;
        }
        if (techPtr->row < 1) {
            lines.add("Tech " + techPtr->name + " has a row value below 1: " +
                          std::to_string(techPtr->row),
                      RulesetErrorSeverity::Error, techPtr.get());
        }
        uniqueValidator.checkUniques(*techPtr, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addTechColumnErrors(RulesetErrorList& lines) const {
    // TechColumn is not an IHasUniques and unsuitable as sourceObject.
    for (const auto& techColumnPtr : ruleset.techColumns) {
        if (techColumnPtr == nullptr) {
            continue;
        }
        const tech::TechColumn& techColumn = *techColumnPtr;
        if (techColumn.columnNumber < 0) {
            lines.add("Tech Column number " + std::to_string(techColumn.columnNumber) +
                          " is negative",
                      RulesetErrorSeverity::Error, nullptr);
        }

        std::unordered_set<std::string> columnTechNames;
        columnTechNames.reserve(techColumn.techs.size());
        for (const auto& techPtr : techColumn.techs) {
            if (techPtr != nullptr) {
                columnTechNames.insert(techPtr->name);
            }
        }

        std::vector<std::string> nonWondersWithoutAssignedCost;
        std::vector<std::string> wondersWithoutAssignedCost;
        for (const auto& [name, building] : ruleset.buildings) {
            (void)name;
            if (building.cost != -1 || !building.requiredTech.has_value() ||
                !columnTechNames.contains(*building.requiredTech)) {
                continue;
            }
            if (building.type() == Building::BuildingType::Building) {
                nonWondersWithoutAssignedCost.push_back(building.toString());
            } else {
                wondersWithoutAssignedCost.push_back(building.toString());
            }
        }

        if (techColumn.buildingCost == -1 && !nonWondersWithoutAssignedCost.empty()) {
            lines.add("Tech Column number " + std::to_string(techColumn.columnNumber) +
                          " has no explicit building cost leaving " +
                          gdx::str::join(nonWondersWithoutAssignedCost, ", ") + " unassigned",
                      RulesetErrorSeverity::Warning, nullptr);
        }

        if (techColumn.wonderCost == -1 && !wondersWithoutAssignedCost.empty()) {
            lines.add("Tech Column number " + std::to_string(techColumn.columnNumber) +
                          " has no explicit wonder cost leaving " +
                          gdx::str::join(wondersWithoutAssignedCost, ", ") + " unassigned",
                      RulesetErrorSeverity::Warning, nullptr);
        }
    }
}

void RulesetValidator::addTerrainErrors(RulesetErrorList& lines) const {
    for (const auto& [name, terrain] : ruleset.terrains) {
        (void)name;
        uniqueValidator.checkUniques(terrain, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addUnitErrors(RulesetErrorList& lines) const {
    for (const auto& [name, unit] : ruleset.units) {
        (void)name;
        checkUnit(unit, lines);
        uniqueValidator.checkUniques(unit, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::checkUnit(const unit::BaseUnit& unit, RulesetErrorList& lines) const {
    for (const std::string& upgradesTo :
         unit.getUpgradeUnits(unique::GameContext::ignoreConditionalsContext())) {
        if (upgradesTo == unit.name ||
            (unit.replaces.has_value() && upgradesTo == *unit.replaces)) {
            lines.add(unit.name + " upgrades to itself!", RulesetErrorSeverity::Error, &unit);
        }
    }

    if (unit.replaces.has_value() && !unit.uniqueTo.has_value()) {
        lines.add(unit.name + " should replace " + *unit.replaces +
                  " but does not have uniqueTo assigned!");
    }
    if (unit.replaces.has_value() && *unit.replaces == unit.name) {
        lines.add(unit.name + " replaces itself!");
    }

    if (unit.isMilitary() && unit.strength == 0) { // Should only match ranged units with 0 strength
        lines.add(unit.name + " is a military unit but has no assigned strength!",
                  RulesetErrorSeverity::Error, &unit);
    }

    bool hasSupersededUnitSetArt = false;
    try {
        const std::regex pixelUnitTexturePattern("TileSets/[^/]+/Units/" + unit.name);
        for (const nlohmann::json& line : unit.civilopediaText) {
            if (!line.is_object()) {
                continue;
            }
            const std::string extraImage = jsonStringField(line, "extraImage");
            if (!extraImage.empty() && std::regex_match(extraImage, pixelUnitTexturePattern)) {
                hasSupersededUnitSetArt = true;
                break;
            }
        }
    } catch (const std::regex_error&) {
        // Fallback literal check if unit.name contains regex metacharacters.
        const std::string suffix = "/Units/" + unit.name;
        for (const nlohmann::json& line : unit.civilopediaText) {
            if (!line.is_object()) {
                continue;
            }
            const std::string extraImage = jsonStringField(line, "extraImage");
            if (gdx::str::startsWith(extraImage, "TileSets/") &&
                gdx::str::endsWith(extraImage, suffix)) {
                const std::string_view middle = std::string_view(extraImage).substr(
                    9, extraImage.size() - 9 - suffix.size());
                if (!middle.empty() && middle.find('/') == std::string_view::npos) {
                    hasSupersededUnitSetArt = true;
                    break;
                }
            }
        }
    }

    if (hasSupersededUnitSetArt) {
        lines.add(
            "Unit " + unit.name +
                " includes the unit's UnitSet art in civilopediaText, which is superseded by the \"Size of Unitset art in Civilopedia\" option",
            RulesetErrorSeverity::WarningOptionsOnly, &unit);
    }
}

void RulesetValidator::addUnitTypeErrors(RulesetErrorList& lines) const {
    for (const auto& [name, unitType] : ruleset.unitTypes) {
        (void)name;
        const RawRulesetUniqueAdapter adapter(unitType.name, unitType.originRuleset,
                                              unitType.uniques, unique::UniqueTarget::UnitType,
                                              unitType.makeLink());
        if (!unitType.movementType.has_value() ||
            !unit::UnitMovementTypeUtil::isValid(*unitType.movementType)) {
            lines.add("Unit type " + unitType.name + " has an invalid movement type " +
                          unitType.movementType.value_or("null"),
                      RulesetErrorSeverity::Error, &adapter);
        }
        uniqueValidator.checkUniques(adapter, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addUnitNameGroupsErrors(RulesetErrorList& lines) const {
    for (const auto& [name, unitNameGroup] : ruleset.unitNameGroups) {
        (void)name;
        uniqueValidator.checkUniques(unitNameGroup, lines, reportRulesetSpecificErrors_);
    }
}

void RulesetValidator::addVictoryTypeErrors(RulesetErrorList& lines) const {
    for (const auto& [name, victoryType] : ruleset.victories) {
        (void)name;
        uniqueValidator.checkUniques(victoryType, lines, reportRulesetSpecificErrors_);

        for (const Milestone& milestone : victoryType.milestoneObjects()) {
            if (!milestone.type.has_value()) {
                lines.add("Victory type " + victoryType.name + " has milestone \"" +
                              milestone.uniqueDescription + "\" that is of an unknown type!",
                          RulesetErrorSeverity::Error, &victoryType);
            }
        }

        for (const auto& [otherName, otherVictory] : ruleset.victories) {
            (void)otherName;
            if (otherVictory.name > victoryType.name &&
                otherVictory.milestones == victoryType.milestones) {
                lines.add("Victory types " + victoryType.name + " and " + otherVictory.name +
                              " have the same requirements!",
                          RulesetErrorSeverity::Warning, &victoryType);
            }
        }
    }
}

void RulesetValidator::addTranslationNameCollisionWarnings(RulesetErrorList& lines) const {
    const std::vector<RulesetName> translatableNames = ruleset.allNames();

    std::unordered_set<std::string> builtInRulesetNames;
    for (const metadata::BaseRuleset br : metadata::allBaseRulesets()) {
        builtInRulesetNames.insert(metadata::fullName(br));
    }

    // Base rulesets intentionally reuse a few display names in different source types:
    // "Scout" is both a BaseUnit and UnitType, "Settler" is a BaseUnit and Difficulty,
    // and some great person names appear in both UnitNameGroups and generated unit names.
    static const std::vector<std::set<std::string>> kKnownBenignSourceCollisions = {
        {"BaseUnit", "UnitType"},
        {"BaseUnit", "Difficulty"},
        {"BaseUnit", "Difficulty", "Tutorial"},
        {"BaseUnit", "UnitNameGroup"},
        {"Personality", "UnitNameGroup.unitNames"},
        {"Personality", "Nation.leaderName"},
        {"Specialist", "UnitNameGroup"}
    };

    std::map<std::string, std::vector<RulesetName>> groupedByName;
    for (const RulesetName& entry : translatableNames) {
        groupedByName[entry.name].push_back(entry);
    }

    for (const auto& [entryName, names] : groupedByName) {
        if (!shouldReportTranslationNameCollision(names, builtInRulesetNames,
                                                  kKnownBenignSourceCollisions)) {
            continue;
        }
        std::set<std::string> distinctSources;
        for (const RulesetName& item : names) {
            distinctSources.insert(item.source);
        }
        const std::vector<std::string> sortedSources(distinctSources.begin(),
                                                     distinctSources.end());
        lines.add("The name \"" + entryName + "\" is used by several ruleset entries (" +
                      gdx::str::join(sortedSources, ", ") + ") and may cause translation problems.",
                  RulesetErrorSeverity::OK, nullptr);
    }
}

bool RulesetValidator::shouldReportTranslationNameCollision(
    const std::vector<RulesetName>& names,
    const std::unordered_set<std::string>& builtInRulesetNames,
    const std::vector<std::set<std::string>>& knownBenignSourceCollisions) const {
    std::set<std::string> sourceTypes;
    std::vector<std::string> origins;
    origins.reserve(names.size());
    for (const RulesetName& item : names) {
        sourceTypes.insert(item.source);
        origins.push_back(item.originRuleset);
    }
    if (sourceTypes.size() < 2) {
        return false;
    }

    if (isCollisionWithinSingleBuiltInRuleset(origins, builtInRulesetNames)) {
        return false;
    }
    if (isKnownBenignBuiltInSourceCollision(sourceTypes, origins, builtInRulesetNames,
                                            knownBenignSourceCollisions)) {
        return false;
    }

    return true;
}

bool RulesetValidator::isCollisionWithinSingleBuiltInRuleset(
    const std::vector<std::string>& origins,
    const std::unordered_set<std::string>& builtInRulesetNames) const {
    std::unordered_set<std::string> distinctOrigins;
    for (const std::string& origin : origins) {
        if (origin.empty()) {
            return false;
        }
        distinctOrigins.insert(origin);
    }
    return distinctOrigins.size() == 1 && builtInRulesetNames.contains(*distinctOrigins.begin());
}

bool RulesetValidator::isKnownBenignBuiltInSourceCollision(
    const std::set<std::string>& sourceTypes,
    const std::vector<std::string>& origins,
    const std::unordered_set<std::string>& builtInRulesetNames,
    const std::vector<std::set<std::string>>& knownBenignSourceCollisions) const {
    const bool isBenign = std::any_of(
        knownBenignSourceCollisions.begin(), knownBenignSourceCollisions.end(),
        [&](const std::set<std::string>& allowed) { return allowed == sourceTypes; });
    if (!isBenign) {
        return false;
    }
    return std::all_of(origins.begin(), origins.end(),
                       [&](const std::string& origin) {
                           return builtInRulesetNames.contains(origin);
                       });
}

void RulesetValidator::addEmptyNamesErrors(RulesetErrorList& lines) const {
    for (const IRulesetObject* obj : ruleset.allRulesetObjects()) {
        if (obj == nullptr || !obj->name.empty()) {
            continue;
        }
        if (dynamic_cast<const EventChoice*>(obj) != nullptr) {
            continue;
        }
        lines.add("There's a " + extractSimpleClassName(typeid(*obj)) + " with an empty name in " +
                      obj->originRuleset,
                  RulesetErrorSeverity::Error, obj);
    }

    for (const auto& [key, unitType] : ruleset.unitTypes) {
        (void)key;
        if (unitType.name.empty()) {
            const RawRulesetUniqueAdapter adapter(unitType.name, unitType.originRuleset,
                                                  unitType.uniques, unique::UniqueTarget::UnitType,
                                                  unitType.makeLink());
            lines.add("There's a UnitType with an empty name in " + unitType.originRuleset,
                      RulesetErrorSeverity::Error, &adapter);
        }
    }

    for (const auto& [key, csType] : ruleset.cityStateTypes) {
        (void)key;
        if (csType.name.empty()) {
            const RawRulesetUniqueAdapter adapter(csType.name, csType.originRuleset,
                                                  csType.uniques, unique::UniqueTarget::CityState,
                                                  csType.makeLink());
            lines.add("There's a CityStateType with an empty name in " + csType.originRuleset,
                      RulesetErrorSeverity::Error, &adapter);
        }
    }
}

// ============================================================================
// General helpers (misspellings & WCAG 2.0 contrast checks)
// ============================================================================

std::vector<std::string> RulesetValidator::getPossibleMisspellings(
    std::string_view originalText,
    const std::vector<std::string>& possibleMisspellings) const {
    const double threshold = RulesetCache::instance().uniqueMisspellingThreshold;
    std::vector<std::string> matches;
    for (const std::string& candidate : possibleMisspellings) {
        if (getRelativeTextDistance(candidate, originalText) <= threshold) {
            matches.push_back(candidate);
        }
    }
    return matches;
}

double RulesetValidator::getRelativeLuminance(const gdx::Color& color) {
    auto channelLuminance = [](float channel) -> double {
        const double c = static_cast<double>(channel);
        if (c < 0.03928) {
            return c / 12.92;
        }
        return std::pow((c + 0.055) / 1.055, 2.4);
    };

    const double r = channelLuminance(color.r);
    const double g = channelLuminance(color.g);
    const double b = channelLuminance(color.b);
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

double RulesetValidator::getContrastRatio(const gdx::Color& color1, const gdx::Color& color2) {
    const double lum1 = getRelativeLuminance(color1);
    const double lum2 = getRelativeLuminance(color2);
    if (lum1 > lum2) {
        return (lum1 + 0.05) / (lum2 + 0.05);
    }
    return (lum2 + 0.05) / (lum1 + 0.05);
}

void RulesetValidator::checkContrasts(const gdx::Color& innerColor,
                                      const gdx::Color& outerColor,
                                      const RulesetObject& obj,
                                      RulesetErrorList& lines) const {
    const double contrastRatio = getContrastRatio(innerColor, outerColor);
    if (contrastRatio < 3.0) { // https://www.w3.org/TR/WCAG20/#visual-audio-contrast-contrast
        const SuggestedColors suggested = getSuggestedColors(innerColor, outerColor);

        std::string text = obj.name + "'s colors do not contrast enough - it is unreadable!";
        text += "\nSuggested colors: ";
        text += "\n\t\t\"outerColor\": [" +
                std::to_string(static_cast<int>(suggested.outerColor.r * 255.0f)) + ", " +
                std::to_string(static_cast<int>(suggested.outerColor.g * 255.0f)) + ", " +
                std::to_string(static_cast<int>(suggested.outerColor.b * 255.0f)) + "],";
        text += "\n\t\t\"innerColor\": [" +
                std::to_string(static_cast<int>(suggested.innerColor.r * 255.0f)) + ", " +
                std::to_string(static_cast<int>(suggested.innerColor.g * 255.0f)) + ", " +
                std::to_string(static_cast<int>(suggested.innerColor.b * 255.0f)) + "],";

        lines.add(text, RulesetErrorSeverity::WarningOptionsOnly, &obj);
    }
}

RulesetValidator::SuggestedColors RulesetValidator::getSuggestedColors(
    const gdx::Color& innerColor,
    const gdx::Color& outerColor) const {
    const double innerLuminance = getRelativeLuminance(innerColor);
    const double outerLuminance = getRelativeLuminance(outerColor);

    const gdx::Color charcoal(kCharcoalRgba);
    gdx::Color innerLerpColor;
    gdx::Color outerLerpColor;
    if (innerLuminance > outerLuminance) { // inner is brighter
        innerLerpColor = gdx::Color::WHITE;
        outerLerpColor = charcoal;
    } else {
        innerLerpColor = charcoal;
        outerLerpColor = gdx::Color::WHITE;
    }

    for (int i = 1; i <= 10; ++i) {
        gdx::Color newInnerColor = innerColor.cpy();
        newInnerColor.lerp(innerLerpColor, 0.05f * static_cast<float>(i));
        gdx::Color newOuterColor = outerColor.cpy();
        newOuterColor.lerp(outerLerpColor, 0.05f * static_cast<float>(i));

        if (getContrastRatio(newInnerColor, newOuterColor) > 3.0) {
            return SuggestedColors{newInnerColor, newOuterColor};
        }
    }
    throw std::runtime_error("Error getting suggested colors");
}

// ============================================================================
// File and Texture related checks (including integrated AtlasPreview)
// ============================================================================

void RulesetValidator::initTextureNamesCache(RulesetErrorList& lines) const {
    if (textureNamesCache_.has_value()) {
        return;
    }
    AtlasPreviewCache cache;
    if (!ruleset.name.empty()) {
        loadAtlasPreviewSingleRuleset(ruleset, lines, cache);
    } else {
        loadAtlasPreviewComplexRuleset(ruleset, lines, cache);
    }
    utils::Log::debug("Atlas preview for %s: %d entries.", ruleset.toString(),
                      static_cast<int>(cache.regionNames.size()));
    textureNamesCache_ = std::move(cache);
}

void RulesetValidator::loadAtlasPreviewComplexRuleset(const Ruleset& targetRuleset,
                                                      RulesetErrorList& lines,
                                                      AtlasPreviewCache& out) const {
    for (const std::string& modName : targetRuleset.mods) {
        const Ruleset* componentRuleset = RulesetCache::instance().get(modName);
        if (componentRuleset == nullptr) {
            continue;
        }
        loadAtlasPreviewSingleRuleset(*componentRuleset, lines, out);
    }
}

void RulesetValidator::loadAtlasPreviewSingleRuleset(const Ruleset& targetRuleset,
                                                     RulesetErrorList& lines,
                                                     AtlasPreviewCache& out) const {
    // For builtin rulesets, Atlases.json is right in internal root.
    const gdx::FileHandle folder = getRulesetFolderOrInternal(targetRuleset);
    const gdx::FileHandle controlFile = folder.child("Atlases.json");
    const bool controlFileExists = controlFile.exists();

    gdx::OrderedSet<std::string> fileNames;
    if (controlFileExists) {
        std::vector<std::string> parsedNames;
        try {
            parsedNames = json::json().fromJson<std::vector<std::string>>(controlFile);
        } catch (const std::exception&) {
            parsedNames.clear();
        }
        if (parsedNames.empty()) {
            lines.add("Atlases.json is empty", RulesetErrorSeverity::Warning);
        }
        for (const std::string& atlasName : parsedNames) {
            fileNames.insert(atlasName);
        }
    }

    const bool backwardsCompatibility = !targetRuleset.name.empty() && !fileNames.contains("game");
    if (backwardsCompatibility) {
        // Backwards compatibility - when packed by 4.9.15+ this is already in the control file.
        fileNames.insert("game");
    }

    for (const std::string& fileName : fileNames) {
        const gdx::FileHandle file = folder.child(fileName + ".atlas");
        if (!file.exists()) {
            if (controlFileExists && (fileName != "game" || !backwardsCompatibility)) {
                logMissingAtlas(fileName, targetRuleset, lines);
            }
            continue;
        }

        gdx::TextureAtlas atlas;
        atlas.loadFromString(file.readString(), file.parent().resolvedPath().string());
        const auto& regions = atlas.getRegions();
        if (regions.empty()) {
            lines.add(file.name() + " contains no textures");
        }
        for (const auto& region : regions) {
            if (region != nullptr) {
                out.regionNames.insert(region->name);
            }
        }
    }
}

void RulesetValidator::logMissingAtlas(const std::string& atlasName,
                                       const Ruleset& targetRuleset,
                                       RulesetErrorList& lines) const {
    lines.add("Atlases.json contains \"" + atlasName +
              "\" but there is no corresponding atlas file.");
    const gdx::FileHandle imagesFolder = getRulesetFolderOrInternal(targetRuleset)
                                             .child(atlasName == "game" ? "Images"
                                                                        : "Images." + atlasName);
    if (!imagesFolder.exists() || !imagesFolder.isDirectory()) {
        return;
    }

    std::error_code ec;
    const std::filesystem::path rootPath = imagesFolder.resolvedPath();
    std::filesystem::recursive_directory_iterator it(rootPath, ec);
    std::filesystem::recursive_directory_iterator end;
    for (; !ec && it != end; it.increment(ec)) {
        const auto& entry = *it;
        if (entry.is_directory(ec)) {
            continue;
        }
        const std::string filename = entry.path().filename().string();
        if (!filename.empty() && filename.front() == '.') {
            continue; // Skip hidden files.
        }
        std::string ext = entry.path().extension().string();
        if (!ext.empty() && ext.front() == '.') {
            ext.erase(ext.begin());
        }
        const std::string relPath = relativePathWithinRuleset(entry.path(), targetRuleset);
        if (ext != "png") {
            lines.add(imagesFolder.name() + " contains " + relPath +
                          " which does not have the png extension",
                      RulesetErrorSeverity::WarningOptionsOnly);
            continue;
        }
        try {
            const gdx::FileHandle handle(entry.path().string(), gdx::FileType::Absolute);
            const std::vector<std::uint8_t> bytes = handle.readBytes();
            std::string decodeError;
            if (!hasValidImageHeader(bytes, decodeError)) {
                lines.add("Cannot load " + relPath + ": " + decodeError);
            }
        } catch (const std::exception& ex) {
            lines.add("Cannot load " + relPath + ": " + ex.what());
        }
    }
}

void RulesetValidator::checkFileNames(RulesetErrorList& lines) const {
    if (!ruleset.folderLocation.has_value()) {
        return;
    }
    const gdx::FileHandle& folder = *ruleset.folderLocation;

    checkMisplacedJsonFiles(folder, lines);
    checkMisspelledFolders(folder, lines);
    checkImagesFolders(folder, lines);
    checkUnknownJsonFilenames(folder, lines);
    warnSplitAtlasesPerformanceDegradation(folder, lines);
}

void RulesetValidator::checkMisspelledFolders(const gdx::FileHandle& folder,
                                              RulesetErrorList& lines) const {
    static const std::vector<std::string> kKnownFolderNames = {
        "jsons", "maps", "sounds", "Images", "fonts"};

    for (const gdx::FileHandle& child : folder.list()) {
        if (!child.isDirectory() || gdx::contains(kKnownFolderNames, child.name())) {
            continue;
        }
        const std::vector<std::string> possibleMisspellings =
            getPossibleMisspellings(child.name(), kKnownFolderNames);
        if (!possibleMisspellings.empty()) {
            lines.add("Folder \"" + child.name() + "\" is probably a misspelling of " +
                          gdx::str::join(possibleMisspellings, "/"),
                      RulesetErrorSeverity::OK);
        }
    }
}

void RulesetValidator::checkMisplacedJsonFiles(const gdx::FileHandle& folder,
                                               RulesetErrorList& lines) const {
    for (const gdx::FileHandle& child : folder.list()) {
        const std::string childName = child.name();
        if (gdx::str::endsWith(childName, "json") && !gdx::str::startsWith(childName, "Atlas")) {
            lines.add("File " + childName +
                      " is located in the root folder - it should be moved to a 'jsons' folder");
        }
    }
}

void RulesetValidator::checkImagesFolders(const gdx::FileHandle& folder,
                                          RulesetErrorList& lines) const {
    // Mirrors Portrait.Type.entries directories + extra non-portrait image folders.
    static const std::vector<std::string> kKnownImageFolders = []() {
        static constexpr std::array<const char*, 10> kPortraitDirs = {
            "Unit", "Building", "Tech", "Resource", "Improvement",
            "UnitPromotion", "Unique", "Nation", "Religion", "UnitAction"};
        std::vector<std::string> folders;
        folders.reserve(kPortraitDirs.size() * 2 + 8);
        for (const char* dir : kPortraitDirs) {
            folders.push_back(std::string(dir) + "Icons");
            folders.push_back(std::string(dir) + "Portraits");
        }
        folders.emplace_back("CityStateIcons");
        folders.emplace_back("PolicyBranchIcons");
        folders.emplace_back("PolicyIcons");
        folders.emplace_back("OtherIcons");
        folders.emplace_back("EmojiIcons");
        folders.emplace_back("StatIcons");
        folders.emplace_back("TileIcons");
        folders.emplace_back("TileSets");
        return folders;
    }();

    for (const gdx::FileHandle& imageFolder : folder.list()) {
        if (!gdx::str::startsWith(imageFolder.name(), "Images")) {
            continue;
        }
        for (const gdx::FileHandle& child : imageFolder.list()) {
            const std::string childName = child.name();
            if (!child.isDirectory()) {
                lines.add("File \"" + imageFolder.path() + "/" + childName +
                              "\" is misplaced - Images folders should not contain any files directly - only subfolders",
                          RulesetErrorSeverity::OK);
            } else if (!gdx::contains(kKnownImageFolders, childName)) {
                const std::vector<std::string> possibleMisspellings =
                    getPossibleMisspellings(childName, kKnownImageFolders);
                if (!possibleMisspellings.empty()) {
                    lines.add("Folder \"" + imageFolder.path() + "/" + childName +
                                  "\" is probably a misspelling of " +
                                  gdx::str::join(possibleMisspellings, "/"),
                              RulesetErrorSeverity::OK);
                }
            }
        }
    }
}

void RulesetValidator::checkUnknownJsonFilenames(const gdx::FileHandle& folder,
                                                 RulesetErrorList& lines) const {
    const gdx::FileHandle jsonFolder = folder.child("jsons");
    if (!jsonFolder.exists()) {
        return;
    }

    std::vector<std::string> knownFilenames;
    knownFilenames.reserve(RULESET_FILE_COUNT);
    for (const RulesetFile rf : RulesetFileUtil::entries()) {
        knownFilenames.push_back(RulesetFileUtil::filename(rf));
    }

    for (const gdx::FileHandle& file : jsonFolder.list("json")) {
        const std::string fileName = file.name();
        if (gdx::contains(knownFilenames, fileName)) {
            continue;
        }

        std::string text =
            "File " + fileName + " is in the jsons folder but is not a recognized ruleset file";
        const std::vector<std::string> possibleMisspellings =
            getPossibleMisspellings(fileName, knownFilenames);
        if (!possibleMisspellings.empty()) {
            text += "\nPossible misspelling of: " + gdx::str::join(possibleMisspellings, "/");
        }
        lines.add(text, RulesetErrorSeverity::OK);
    }
}

void RulesetValidator::warnSplitAtlasesPerformanceDegradation(const gdx::FileHandle& folder,
                                                              RulesetErrorList& lines) const {
    if (folder.child("game2.png").exists()) {
        lines.add(
            "Your images are being generated into multiple atlas files - this can cause lag for players. "
            "Please consult https://yairm210.github.io/Unciv/Modders/Images-and-Audio/#rendering-performance on how to improve rendering performance.",
            RulesetErrorSeverity::WarningOptionsOnly, nullptr);
    }
}

void RulesetValidator::checkTilesetSanity(RulesetErrorList& lines) const {
    // If running from a jar/dist package and checking a builtin ruleset, skip this check.
    if (!ruleset.folderLocation.has_value() && utils::isRunFromJar(*this)) {
        return;
    }

    const gdx::FileHandle tilesetConfigFolder =
        getRulesetFolderOrInternal(ruleset).child("jsons/TileSets");
    if (!tilesetConfigFolder.exists()) {
        return;
    }

    gdx::OrderedSet<std::string> configTilesets;
    gdx::OrderedSet<std::string> allFallbacks;
    const std::vector<gdx::FileHandle> folderContent = tilesetConfigFolder.list();
    bool folderContentBad = false;

    for (const gdx::FileHandle& file : folderContent) {
        if (file.isDirectory() || file.extension() != "json") {
            folderContentBad = true;
            continue;
        }
        // All json files should be parseable.
        try {
            const tilesets::TileSetConfig config =
                json::json().fromJsonFile<tilesets::TileSetConfig>(file);
            configTilesets.insert(gdx::str::removeSuffix(file.nameWithoutExtension(), "Config"));
            if (config.fallbackTileSet.has_value() && !config.fallbackTileSet->empty()) {
                allFallbacks.insert(*config.fallbackTileSet);
            }
        } catch (const std::exception& ex) {
            lines.add("Tileset config '" + file.name() + "' cannot be loaded (" + ex.what() + ")",
                      RulesetErrorSeverity::Warning, nullptr);
        }
    }

    // Folder should not contain subdirectories, non-json files, or be empty.
    if (folderContentBad) {
        lines.add("The Mod tileset config folder contains non-json files or subdirectories",
                  RulesetErrorSeverity::Warning, nullptr);
    }
    if (configTilesets.empty()) {
        lines.add("The Mod tileset config folder contains no json files",
                  RulesetErrorSeverity::Warning, nullptr);
    }

    // There should be atlas images corresponding to each json name.
    const gdx::OrderedSet<std::string> atlasTilesets = getTilesetNamesFromAtlases();

    // Fallback to Vanilla is active for Tileset configs, but not for Tileset graphics loaded by
    // AtlasPreview when seeing a non-vanilla base ruleset (upstream #13537).
    gdx::OrderedSet<std::string> vanillaTilesets;
    if (isBaseRulesetValidator() && !ruleset.mods.empty()) {
        vanillaTilesets.insert("Minimal");
        vanillaTilesets.insert(kDefaultTileset);
        vanillaTilesets.insert(kDefaultFallbackTileset);
    }

    std::vector<std::string> configOnlyTilesets;
    for (const std::string& name : configTilesets) {
        if (!atlasTilesets.contains(name) && !vanillaTilesets.contains(name)) {
            configOnlyTilesets.push_back(name);
        }
    }
    if (!configOnlyTilesets.empty()) {
        lines.add("Mod has no graphics for configured tilesets: " +
                      gdx::str::join(configOnlyTilesets, ", "),
                  RulesetErrorSeverity::Warning, nullptr);
    }

    // For all atlas images matching "TileSets/*" there should be a json.
    std::vector<std::string> atlasOnlyTilesets;
    for (const std::string& name : atlasTilesets) {
        if (!configTilesets.contains(name)) {
            atlasOnlyTilesets.push_back(name);
        }
    }
    if (!atlasOnlyTilesets.empty()) {
        lines.add("Mod has no configuration for tileset graphics: " +
                      gdx::str::join(atlasOnlyTilesets, ", "),
                  RulesetErrorSeverity::Warning, nullptr);
    }

    // All fallbacks should exist (default added because TileSetCache may not be loaded in unit tests).
    std::vector<std::string> unknownFallbacks;
    const auto& tileSetCache = tilesets::TileSetCache::instance();
    for (const std::string& fallback : allFallbacks) {
        if (!tileSetCache.containsKey(fallback) && fallback != kDefaultFallbackTileset) {
            unknownFallbacks.push_back(fallback);
        }
    }
    if (!unknownFallbacks.empty()) {
        lines.add("Fallback tileset invalid: " + gdx::str::join(unknownFallbacks, ", "),
                  RulesetErrorSeverity::Warning, nullptr);
    }
}

gdx::OrderedSet<std::string> RulesetValidator::getTilesetNamesFromAtlases() const {
    gdx::OrderedSet<std::string> result;
    if (!textureNamesCache_.has_value()) {
        return result;
    }
    for (const std::string& regionName : textureNamesCache_->regionNames) {
        if (!gdx::str::startsWith(regionName, "TileSets/") ||
            gdx::str::contains(regionName, "/Units/")) {
            continue;
        }
        const std::vector<std::string> parts = gdx::str::split(regionName, '/');
        if (parts.size() > 1) {
            result.insert(parts[1]);
        }
    }
    return result;
}

bool RulesetValidator::uncachedImageExists(std::string_view name) const {
    if (!textureNamesCache_.has_value()) {
        return false;
    }
    return textureNamesCache_->imageExists(name);
}

// ============================================================================
// Civilopedia text validation
// ============================================================================

std::vector<std::string> RulesetValidator::getFormattedLineUnsupportedReasons(
    const nlohmann::json& line) const {
    const auto hooks = currentValidatorHooks();
    if (hooks.formattedLineUnsupportedReasons) {
        return hooks.formattedLineUnsupportedReasons(line, *this);
    }

    // Built-in 1:1 translation of FormattedLine.unsupportedReasons(validator).
    if (!line.is_object()) {
        return {};
    }

    constexpr int kDefaultSizeSentinel = std::numeric_limits<int>::min();
    constexpr int kHeaderSizesCount = 9; // indices 0..8

    const std::string text = jsonStringField(line, "text");
    const std::string link = jsonStringField(line, "link");
    const std::string icon = jsonStringField(line, "icon");
    const std::string extraImage = jsonStringField(line, "extraImage");
    const float imageSize =
        jsonFloatField(line, "imageSize", std::numeric_limits<float>::quiet_NaN());
    const int size = jsonIntField(line, "size", kDefaultSizeSentinel);
    const int header = jsonIntField(line, "header", 0);
    const int indent = jsonIntField(line, "indent", 0);
    const std::string color = jsonStringField(line, "color");
    const bool separator = jsonBoolField(line, "separator", false);
    const bool starred = jsonBoolField(line, "starred", false);
    const bool iconCrossed = jsonBoolField(line, "iconCrossed", false);

    const bool hasNormalContent = !text.empty() || !link.empty() || !icon.empty() ||
                                  !color.empty() || size != kDefaultSizeSentinel ||
                                  header != 0 || starred;
    const bool isExternalLink = hasUrlProtocol(link);
    const std::string& textToDisplay = (text.empty() && isExternalLink) ? link : text;

    std::vector<std::string> reasons;
    if (hasNormalContent && separator) {
        reasons.emplace_back("separator and other options are incompatible");
    }
    if (!link.empty() && !(isValidInternalCivilopediaLink(link) || isExternalLink)) {
        reasons.emplace_back(
            "link is invalid - use internal category/name format or a https:// URL");
    }
    // Preserves upstream FormattedLine.kt line 133 verbatim.
    if (!icon.empty() && !isValidInternalCivilopediaLink(link)) {
        reasons.emplace_back("icon is invalid - use internal category/name format");
    }
    if (header != 0 && size != kDefaultSizeSentinel) {
        reasons.emplace_back("use either size or header but not both");
    }
    if (header < 0 || header >= kHeaderSizesCount) {
        reasons.emplace_back("header should be in the range 1.." +
                             std::to_string(kHeaderSizesCount - 1));
    }
    if (size != kDefaultSizeSentinel && (size < 1 || size > 100)) {
        reasons.emplace_back("size is out of sensible range");
    }
    if (indent < 0 || indent > 100) {
        reasons.emplace_back("indent is out of sensible range");
    }
    if (!color.empty()) {
        if (!isFormattedLineColorValid(color)) {
            reasons.emplace_back("unknown color \"" + color + "\"");
        } else if (text.empty() && textToDisplay.empty() && !starred && !separator) {
            reasons.emplace_back("color set but nothing to apply it to");
        }
    }
    if (iconCrossed && link.empty() && icon.empty()) {
        reasons.emplace_back("iconCrossed set without icon or link");
    }
    if (!extraImage.empty()) {
        if (hasNormalContent || separator) {
            reasons.emplace_back("extraImage and other options except imageSize are incompatible");
        }
        const bool existsInImageGetter =
            (hooks.imageExists && hooks.imageExists(extraImage)) ||
            (hooks.findExternalImage && hooks.findExternalImage(extraImage));
        const bool existsInExtraImages = [&]() {
            const gdx::FileHandle folder = getRulesetFolderOrInternal(ruleset).child("ExtraImages");
            return folder.child(extraImage + ".png").exists() ||
                   folder.child(extraImage + ".jpg").exists();
        }();
        if (!existsInImageGetter && !existsInExtraImages && !uncachedImageExists(extraImage)) {
            reasons.emplace_back(
                "extraImage not found as either atlas texture or in ExtraImages folder");
        }
    }
    if (!std::isnan(imageSize) && extraImage.empty()) {
        reasons.emplace_back("imageSize is only valid for an extraImage");
    }
    return reasons;
}

void RulesetValidator::checkCivilopediaText(RulesetErrorList& lines) const {
    for (const IRulesetObject* sourceObject : ruleset.allICivilopediaText()) {
        if (sourceObject == nullptr) {
            continue;
        }
        const std::string simpleName = extractSimpleClassName(typeid(*sourceObject));
        const std::string nameText = sourceObject->name + "'s ";
        for (std::size_t index = 0; index < sourceObject->civilopediaText.size(); ++index) {
            const nlohmann::json& line = sourceObject->civilopediaText[index];
            for (const std::string& error : getFormattedLineUnsupportedReasons(line)) {
                const std::string text = "(" + simpleName + ") " + nameText +
                                         "civilopediaText line " + std::to_string(index + 1) +
                                         ": " + error;
                lines.add(text, RulesetErrorSeverity::WarningOptionsOnly, sourceObject, nullptr);
            }
        }
    }

    // Also validate civilopediaText on UnitType and CityStateType (which inherit INamed directly).
    for (const auto& [key, unitType] : ruleset.unitTypes) {
        (void)key;
        if (unitType.civilopediaText.empty()) {
            continue;
        }
        const RawRulesetUniqueAdapter adapter(unitType.name, unitType.originRuleset,
                                              unitType.uniques, unique::UniqueTarget::UnitType,
                                              unitType.makeLink());
        const std::string nameText = unitType.name + "'s ";
        for (std::size_t index = 0; index < unitType.civilopediaText.size(); ++index) {
            for (const std::string& error :
                 getFormattedLineUnsupportedReasons(unitType.civilopediaText[index])) {
                const std::string text = "(UnitType) " + nameText + "civilopediaText line " +
                                         std::to_string(index + 1) + ": " + error;
                lines.add(text, RulesetErrorSeverity::WarningOptionsOnly, &adapter, nullptr);
            }
        }
    }

    for (const auto& [key, csType] : ruleset.cityStateTypes) {
        (void)key;
        if (csType.civilopediaText.empty()) {
            continue;
        }
        const RawRulesetUniqueAdapter adapter(csType.name, csType.originRuleset, csType.uniques,
                                              unique::UniqueTarget::CityState, csType.makeLink());
        const std::string nameText = csType.name + "'s ";
        for (std::size_t index = 0; index < csType.civilopediaText.size(); ++index) {
            for (const std::string& error :
                 getFormattedLineUnsupportedReasons(csType.civilopediaText[index])) {
                const std::string text = "(CityStateType) " + nameText + "civilopediaText line " +
                                         std::to_string(index + 1) + ": " + error;
                lines.add(text, RulesetErrorSeverity::WarningOptionsOnly, &adapter, nullptr);
            }
        }
    }
}

// ============================================================================
// Free building recursion detection
// ============================================================================

void RulesetValidator::checkFreeBuildingPossibleRecursions(RulesetErrorList& lines) const {
    const std::vector<unique::Unique> allRulesetUniques = ruleset.allUniques();

    auto getBuildingIndex = [&](unique::UniqueType type) {
        gdx::OrderedMap<std::string, std::vector<unique::Unique>> index;
        for (const unique::Unique& unique : allRulesetUniques) {
            if (unique.type == type && !unique.params.empty()) {
                index[unique.params[0]].push_back(unique);
            }
        }
        return index;
    };

    auto displayUniques = [](const std::vector<unique::Unique>& list) -> std::string {
        std::vector<std::string> parts;
        parts.reserve(list.size());
        for (const unique::Unique& u : list) {
            std::string entry = "\"" + u.text + "\"";
            if (u.sourceObjectType.has_value()) {
                entry += " on " + u.getSourceNameForUser() + " \"" +
                         u.sourceObjectName.value_or("null") + "\"";
            }
            parts.push_back(std::move(entry));
        }
        return gdx::str::join(parts, ", ");
    };

    static constexpr const char* kSuppressorKey =
        "is both granted free and could possibly be removed by triggers";
    auto getSuppressor = []() {
        return translations::fillPlaceholders(
            unique::UniqueTypeUtil::placeholderText(unique::UniqueType::SuppressWarnings),
            kSuppressorKey);
    };

    // Map of building names granted free via triggerable anywhere to a list of source uniques.
    const auto allFreeBuildings = getBuildingIndex(unique::UniqueType::GainFreeBuildings);
    // Map of building filters removed via triggerable anywhere to a list of source uniques.
    const auto allRemovals = getBuildingIndex(unique::UniqueType::RemoveBuilding);

    // Possible sources of infinite recursion: map of buildingName to all possibly removing uniques.
    gdx::OrderedMap<std::string, std::vector<unique::Unique>> possibleRecursions;
    for (const auto& [buildingName, grants] : allFreeBuildings) {
        (void)grants;
        const Building* building = ruleset.buildings.getPtr(buildingName);
        if (building == nullptr) {
            continue; // Non-existing names are checked elsewhere.
        }
        for (const auto& [filter, removalUniques] : allRemovals) {
            if (!building->matchesFilter(filter)) {
                continue;
            }
            auto& target = possibleRecursions[buildingName];
            target.insert(target.end(), removalUniques.begin(), removalUniques.end());
        }
    }

    for (const auto& [buildingName, removals] : possibleRecursions) {
        const auto* grantsPtr = allFreeBuildings.getPtr(buildingName);
        if (grantsPtr == nullptr) {
            continue;
        }
        const std::string text =
            "Building \"" + buildingName + "\" " + kSuppressorKey +
            ".\n"
            "This can lead to infinite recursion if care is not taken that conditionals are mutually exclusive.\n"
            "Grants: " +
            displayUniques(*grantsPtr) +
            ",\n"
            "Possible removals: " +
            displayUniques(removals) +
            "\n"
            "If you're *SURE* this is safe, add the unique \"" +
            getSuppressor() + "\" to the building.";

        const Building* buildingPtr = ruleset.buildings.getPtr(buildingName);
        const unique::Unique* firstGrant = grantsPtr->empty() ? nullptr : &grantsPtr->front();
        lines.add(text, RulesetErrorSeverity::WarningOptionsOnly, buildingPtr, firstGrant);
    }
}

} // namespace unciv::models::ruleset::validation
