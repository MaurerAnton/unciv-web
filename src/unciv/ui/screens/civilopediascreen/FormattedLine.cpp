#include "unciv/ui/screens/civilopediascreen/FormattedLine.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/ruleset/unit/UnitNameGroup.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/models/ruleset/validation/RulesetValidator.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaCategories.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaImageGetters.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaScreen.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace unciv::ui::screens::civilopediascreen {

namespace {

// --- String helpers mirroring the private Kotlin extension functions ---

/** `String.hasProtocol()` - determines if a string looks like a link understood by the OS. */
bool hasProtocol(const std::string& value) {
    return gdx::str::startsWith(value, "http://") || gdx::str::startsWith(value, "https://") ||
           gdx::str::startsWith(value, "mailto:");
}

/**
 * `String.isHex(start, length)` - determines if a section is composed entirely of hex digits.
 * A length of 0 returns `false`; a too-short receiver returns `false`.
 */
bool isHexSection(const std::string& value, int start, int length) {
    if (length == 0) return false;
    if (start < 0) return false;
    if (static_cast<std::size_t>(start) + static_cast<std::size_t>(length) > value.size()) {
        return false;
    }
    for (int i = 0; i < length; ++i) {
        const char c = value[static_cast<std::size_t>(start + i)];
        const bool isDigit = c >= '0' && c <= '9';
        const bool isLowerHex = c >= 'a' && c <= 'f';
        const bool isUpperHex = c >= 'A' && c <= 'F';
        if (!isDigit && !isLowerHex && !isUpperHex) return false;
    }
    return true;
}

/** UTF-8 encoded guillemet `\xC2\xAB` (U+00AB), the color-markup opener used by Unciv. */
constexpr const char* kGuillemetLeft = "\xC2\xAB";

// --- Runtime hook storage ---

std::mutex& formattedLineHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

FormattedLine::RuntimeHooks& formattedLineHooksSlot() {
    static FormattedLine::RuntimeHooks hooks;
    return hooks;
}

FormattedLine::RuntimeHooks currentFormattedLineHooks() {
    std::lock_guard<std::mutex> lock(formattedLineHooksMutex());
    return formattedLineHooksSlot();
}

// --- `getUniqueLink` cache, mirroring the companion object's two static fields ---

std::mutex& uniqueLinkCacheMutex() {
    static std::mutex mtx;
    return mtx;
}

/** Mirrors `allObjectNamesCategoryMap == null` in the Kotlin companion. */
bool& uniqueLinkCacheInitialized() {
    static bool initialized = false;
    return initialized;
}

const models::ruleset::Ruleset*& rulesetCachedInNameMap() {
    static const models::ruleset::Ruleset* cached = nullptr;
    return cached;
}

std::unordered_map<std::string, CivilopediaCategories>& allObjectNamesCategoryMap() {
    static std::unordered_map<std::string, CivilopediaCategories> map;
    return map;
}

/** Shared, lazily built empty ruleset used when nothing else is available. */
const models::ruleset::Ruleset& fallbackEmptyRuleset() {
    static const models::ruleset::Ruleset ruleset;
    return ruleset;
}

/**
 * `FormattedLine.Companion.getCurrentRuleset()` - picks the ruleset the Civilopedia should use.
 * Returns a stable pointer (never `nullptr`: the fallback ruleset is used when nothing else
 * exists, matching the Kotlin `Ruleset()` branch).
 */
const models::ruleset::Ruleset* getCurrentRulesetPtr() {
    if (!UncivGame::isCurrentInitialized()) {
        return &fallbackEmptyRuleset();
    }
    UncivGame& game = UncivGame::current();
    if (game.gameInfo == nullptr) {
        // Best bet when we're running this without a gameInfo
        if (auto screen = game.getScreen()) {
            if (auto* pedia = dynamic_cast<CivilopediaScreen*>(screen.get())) {
                return &pedia->ruleset;
            }
        }
        const std::string& vanillaName =
            models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_Vanilla);
        if (const auto* vanilla = models::ruleset::RulesetCache::instance().get(vanillaName)) {
            return vanilla;
        }
        return &fallbackEmptyRuleset();
    }
    return &game.gameInfo->ruleset;
}

/** `FormattedLine.Companion.initNamesCategoryMap(ruleSet)`. */
std::unordered_map<std::string, CivilopediaCategories> initNamesCategoryMap(
    const models::ruleset::Ruleset& ruleSet) {
    // Order these with the categories that should take precedence in case of name conflicts
    // (e.g. Railroad) _last_.
    std::unordered_map<std::string, CivilopediaCategories> result;

    auto addValueMap = [&](const auto& orderedMap, CivilopediaCategories category) {
        for (const auto& entry : orderedMap) {
            const auto& value = entry.second;
            if (!value.isHiddenFromCivilopedia(ruleSet)) {
                result[entry.first] = category;
            }
        }
    };
    auto addSharedPtrMap = [&](const auto& orderedMap, CivilopediaCategories category) {
        for (const auto& entry : orderedMap) {
            const auto& ptr = entry.second;
            if (ptr != nullptr && !ptr->isHiddenFromCivilopedia(ruleSet)) {
                result[entry.first] = category;
            }
        }
    };

    addValueMap(ruleSet.tutorials, CivilopediaCategories::Tutorial);
    addValueMap(ruleSet.beliefs, CivilopediaCategories::Belief);
    addValueMap(ruleSet.difficulties, CivilopediaCategories::Difficulty);
    addValueMap(ruleSet.unitPromotions, CivilopediaCategories::Promotion);
    addSharedPtrMap(ruleSet.policies, CivilopediaCategories::Policy);
    addValueMap(ruleSet.terrains, CivilopediaCategories::Terrain);
    addValueMap(ruleSet.tileImprovements, CivilopediaCategories::Improvement);
    addValueMap(ruleSet.tileResources, CivilopediaCategories::Resource);
    addValueMap(ruleSet.nations, CivilopediaCategories::Nation);

    for (const auto& entry : ruleSet.unitTypes) {
        const auto& unitType = entry.second;
        // `UnitType` exposes its raw uniques rather than a full `IHasUniques` view, so the
        // `HiddenFromCivilopedia` check is performed directly against the parsed uniques.
        bool hidden = false;
        for (const std::string& raw : unitType.uniques) {
            const models::ruleset::unique::Unique unique(
                raw, models::ruleset::unique::UniqueTarget::UnitType, unitType.name);
            if (unique.type.has_value() &&
                *unique.type == models::ruleset::unique::UniqueType::HiddenFromCivilopedia) {
                hidden = true;
                break;
            }
        }
        if (!hidden) {
            result[entry.first] = CivilopediaCategories::UnitType;
        }
    }

    addValueMap(ruleSet.units, CivilopediaCategories::Unit);
    addSharedPtrMap(ruleSet.technologies, CivilopediaCategories::Technology);

    for (const auto& entry : ruleSet.buildings) {
        const auto& building = entry.second;
        if (building.type() == models::ruleset::Building::BuildingType::Building &&
            !building.isHiddenFromCivilopedia(ruleSet)) {
            result[entry.first] = CivilopediaCategories::Building;
        }
    }
    for (const auto& entry : ruleSet.buildings) {
        const auto& building = entry.second;
        const auto buildingType = building.type();
        if ((buildingType == models::ruleset::Building::BuildingType::Wonder ||
             buildingType == models::ruleset::Building::BuildingType::NationalWonder) &&
            !building.isHiddenFromCivilopedia(ruleSet)) {
            result[entry.first] = CivilopediaCategories::Wonder;
        }
    }

    addValueMap(ruleSet.unitNameGroups, CivilopediaCategories::UnitNameGroup);

    return result;
}

} // namespace

// --- Companion constants ---

const std::array<int, 9>& FormattedLine::headerSizes() {
    static const std::array<int, 9> sizes = {
        Constants::defaultFontSize, 36, 32, 27, 24, 21, 15, 12, 9};
    return sizes;
}

const gdx::Color& FormattedLine::defaultColor() { return gdx::Color::WHITE; }

// --- Constructors ---

FormattedLine::FormattedLine(const Params& params)
    : text(params.text),
      link(params.link),
      icon(params.icon),
      extraImage(params.extraImage),
      imageSize(params.imageSize),
      size(params.size),
      header(params.header),
      indent(params.indent),
      padding(params.padding),
      color(params.color),
      separator(params.separator),
      starred(params.starred),
      centered(params.centered),
      iconCrossed(params.iconCrossed) {}

FormattedLine::FormattedLine(std::string textValue) : text(std::move(textValue)) {}

FormattedLine::FormattedLine(std::string textValue, std::string linkValue)
    : text(std::move(textValue)), link(std::move(linkValue)) {}

FormattedLine::FormattedLine(const models::ruleset::unique::Unique& unique, int indentValue)
    : text(unique.getDisplayText()), link(getUniqueLink(unique)), indent(indentValue) {}

// --- JSON round-trip (mirrors direct Gdx Json deserialization upstream) ---

FormattedLine FormattedLine::fromJson(const nlohmann::json& j) {
    FormattedLine line;
    if (j.is_string()) {
        line.text = j.get<std::string>();
        return line;
    }
    if (!j.is_object()) {
        return line;
    }

    auto readString = [&](const char* key, std::string& out) {
        const auto it = j.find(key);
        if (it != j.end() && it->is_string()) {
            out = it->get<std::string>();
        }
    };
    auto readInt = [&](const char* key, int& out) {
        const auto it = j.find(key);
        if (it != j.end() && it->is_number()) {
            out = it->get<int>();
        }
    };
    auto readFloat = [&](const char* key, float& out) {
        const auto it = j.find(key);
        if (it != j.end() && it->is_number()) {
            out = it->get<float>();
        }
    };
    auto readBool = [&](const char* key, bool& out) {
        const auto it = j.find(key);
        if (it != j.end() && it->is_boolean()) {
            out = it->get<bool>();
        }
    };

    readString("text", line.text);
    readString("link", line.link);
    readString("icon", line.icon);
    readString("extraImage", line.extraImage);
    readFloat("imageSize", line.imageSize);
    readInt("size", line.size);
    readInt("header", line.header);
    readInt("indent", line.indent);
    readFloat("padding", line.padding);
    readString("color", line.color);
    readBool("separator", line.separator);
    readBool("starred", line.starred);
    readBool("centered", line.centered);
    readBool("iconCrossed", line.iconCrossed);
    return line;
}

nlohmann::json FormattedLine::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!text.empty()) j["text"] = text;
    if (!link.empty()) j["link"] = link;
    if (!icon.empty()) j["icon"] = icon;
    if (!extraImage.empty()) j["extraImage"] = extraImage;
    if (!std::isnan(imageSize)) j["imageSize"] = imageSize;
    if (size != (std::numeric_limits<int>::min)()) j["size"] = size;
    if (header != 0) j["header"] = header;
    if (indent != 0) j["indent"] = indent;
    if (!std::isnan(padding)) j["padding"] = padding;
    if (!color.empty()) j["color"] = color;
    if (separator) j["separator"] = true;
    if (starred) j["starred"] = true;
    if (centered) j["centered"] = true;
    if (iconCrossed) j["iconCrossed"] = true;
    return j;
}

// --- Lazy derived properties ---

FormattedLine::LinkType FormattedLine::linkType() const {
    if (hasProtocol(link)) return LinkType::External;
    if (!link.empty()) return LinkType::Internal;
    return LinkType::None;
}

int FormattedLine::align() const { return centered ? gdx::Align::center : gdx::Align::left; }

std::optional<gdx::Color> FormattedLine::namedColor(const std::string& upperName) {
    // Mirrors `Colors.get(name.uppercase())` for the LibGDX color names used by Unciv JSON.
    static const std::unordered_map<std::string, gdx::Color> kColors = {
        {"CLEAR", gdx::Color::CLEAR},
        {"WHITE", gdx::Color::WHITE},
        {"BLACK", gdx::Color::BLACK},
        {"LIGHT_GRAY", gdx::Color::LIGHT_GRAY},
        {"GRAY", gdx::Color::GRAY},
        {"DARK_GRAY", gdx::Color::DARK_GRAY},
        {"BLUE", gdx::Color::BLUE},
        {"NAVY", gdx::Color::NAVY},
        {"ROYAL", gdx::Color::ROYAL},
        {"SLATE", gdx::Color::SLATE},
        {"SKY", gdx::Color::SKY},
        {"CYAN", gdx::Color::CYAN},
        {"TEAL", gdx::Color::TEAL},
        {"GREEN", gdx::Color::GREEN},
        {"CHARTREUSE", gdx::Color::CHARTREUSE},
        {"LIME", gdx::Color::LIME},
        {"FOREST", gdx::Color::FOREST},
        {"OLIVE", gdx::Color::OLIVE},
        {"YELLOW", gdx::Color::YELLOW},
        {"GOLD", gdx::Color::GOLD},
        {"GOLDENROD", gdx::Color::GOLDENROD},
        {"ORANGE", gdx::Color::ORANGE},
        {"BROWN", gdx::Color::BROWN},
        {"TAN", gdx::Color::TAN},
        {"FIREBRICK", gdx::Color::FIREBRICK},
        {"RED", gdx::Color::RED},
        {"SCARLET", gdx::Color::SCARLET},
        {"CORAL", gdx::Color::CORAL},
        {"SALMON", gdx::Color::SALMON},
        {"PINK", gdx::Color::PINK},
        {"MAGENTA", gdx::Color::MAGENTA},
        {"PURPLE", gdx::Color::PURPLE},
        {"VIOLET", gdx::Color::VIOLET},
        {"MAROON", gdx::Color::MAROON},
        {"GREY", gdx::Color::GRAY},
        {"LIGHT_GREY", gdx::Color::LIGHT_GRAY},
        {"DARK_GREY", gdx::Color::DARK_GRAY},
    };
    const auto it = kColors.find(upperName);
    if (it == kColors.end()) return std::nullopt;
    return it->second;
}

std::optional<gdx::Color> FormattedLine::parseColor() const {
    if (color.empty()) return std::nullopt;
    if (color[0] == '#' && isHexSection(color, 1, 3)) {
        if (isHexSection(color, 1, 6)) return gdx::Color::valueOf(color);
        // 3-digit shorthand: repeat each digit to obtain the equivalent 6-digit form.
        std::string hex6;
        hex6.reserve(6);
        for (int i = 1; i <= 3; ++i) {
            hex6.push_back(color[static_cast<std::size_t>(i)]);
            hex6.push_back(color[static_cast<std::size_t>(i)]);
        }
        return gdx::Color::valueOf(hex6);
    }
    return namedColor(gdx::str::toUpper(color));
}

const gdx::Color& FormattedLine::displayColor() const {
    if (!displayColorCache_.has_value()) {
        const auto parsed = parseColor();
        displayColorCache_ = parsed.has_value() ? *parsed : defaultColor();
    }
    return *displayColorCache_;
}

const std::string& FormattedLine::iconToDisplay() const {
    if (!iconToDisplayCache_.has_value()) {
        if (!icon.empty()) {
            iconToDisplayCache_ = icon;
        } else if (linkType() == LinkType::Internal) {
            iconToDisplayCache_ = link;
        } else {
            iconToDisplayCache_ = std::string();
        }
    }
    return *iconToDisplayCache_;
}

const std::string& FormattedLine::textToDisplay() const {
    if (!textToDisplayCache_.has_value()) {
        if (text.empty() && linkType() == LinkType::External) {
            textToDisplayCache_ = link;
        } else {
            textToDisplayCache_ = text;
        }
    }
    return *textToDisplayCache_;
}

// --- Validation ---

bool FormattedLine::isEmpty() const {
    return text.empty() && extraImage.empty() && !starred && icon.empty() && link.empty() &&
           !separator;
}

bool FormattedLine::hasNormalContent() const {
    return !text.empty() || !link.empty() || !icon.empty() || !color.empty() ||
           size != (std::numeric_limits<int>::min)() || header != 0 || starred;
}

bool FormattedLine::isValidInternalLink(const std::string& linkValue) {
    // link.matches(Regex("""^[^/]+/[^/]+$"""))
    const std::size_t slash = linkValue.find('/');
    if (slash == std::string::npos) return false;
    if (slash == 0) return false;                    // leading empty segment
    if (slash + 1 >= linkValue.size()) return false; // trailing empty segment
    if (linkValue.find('/', slash + 1) != std::string::npos) return false;
    return true;
}

void FormattedLine::checkExtraImage(
    const models::ruleset::validation::RulesetValidator& validator,
    std::vector<std::string>& out) const {
    if (hasNormalContent() || separator) {
        // not checking centered or padding - these may be implementable
        out.push_back("extraImage and other options except imageSize are incompatible");
    }
    // check image exists - but for textures from atlases we can't rely on ImageGetter having
    // cached the appropriate combo
    if (images::ImageGetter::imageExists(extraImage)) return;
    if (images::ImageGetter::findExternalImage(extraImage).has_value()) return;
    if (validator.uncachedImageExists(extraImage)) return;
    out.push_back("extraImage not found as either atlas texture or in ExtraImages folder");
}

std::vector<std::string> FormattedLine::unsupportedReasons(
    const models::ruleset::validation::RulesetValidator& validator) const {
    std::vector<std::string> reasons;

    if (hasNormalContent() && separator) {
        reasons.push_back("separator and other options are incompatible");
    }
    if (!link.empty() && !(isValidInternalLink(link) || hasProtocol(link))) {
        reasons.push_back(
            "link is invalid - use internal category/name format or a https:// URL");
    }
    if (!icon.empty() && !isValidInternalLink(link)) {
        reasons.push_back("icon is invalid - use internal category/name format");
    }
    if (header != 0 && size != (std::numeric_limits<int>::min)()) {
        reasons.push_back("use either size or header but not both");
    }
    const auto& sizes = headerSizes();
    if (header < 0 || static_cast<std::size_t>(header) >= sizes.size()) {
        // Not mentioning 0 is valid too - same as omitting it
        reasons.push_back("header should be in the range 1.." +
                          std::to_string(sizes.size() - 1));
    }
    if (size != (std::numeric_limits<int>::min)() && (size < 1 || size > 100)) {
        // arbitrary boundaries
        reasons.push_back("size is out of sensible range");
    }
    if (indent < 0 || indent > 100) {
        // arbitrary boundaries
        reasons.push_back("indent is out of sensible range");
    }
    if (!color.empty()) {
        if (!parseColor().has_value()) {
            reasons.push_back("unknown color \"" + color + "\"");
        } else if (text.empty() && textToDisplay().empty() && !starred && !separator) {
            reasons.push_back("color set but nothing to apply it to");
        }
    }
    if (iconCrossed && link.empty() && icon.empty()) {
        reasons.push_back("iconCrossed set without icon or link");
    }
    if (!extraImage.empty()) {
        checkExtraImage(validator, reasons);
    }
    if (!std::isnan(imageSize) && extraImage.empty()) {
        reasons.push_back("imageSize is only valid for an extraImage");
    }
    return reasons;
}

// --- Rendering ---

std::shared_ptr<gdx::Actor> FormattedLine::render(float labelWidth,
                                                 IconDisplay iconDisplay) const {
    if (!extraImage.empty()) return renderExtraImage(labelWidth);

    const auto& sizes = headerSizes();
    int fontSize = 0;
    if (header >= 1 && static_cast<std::size_t>(header) < sizes.size()) {
        fontSize = sizes[static_cast<std::size_t>(header)];
    } else if (size == (std::numeric_limits<int>::min)()) {
        fontSize = Constants::defaultFontSize;
    } else {
        fontSize = size;
    }
    const gdx::Color labelColor = starred ? defaultColor() : displayColor();

    auto table = std::make_shared<gdx::Table>();
    gdx::Table& tableRef = *table;
    int iconCount = 0;
    const float iconSize = std::max(minIconSize, static_cast<float>(fontSize) * 1.5f);
    if (linkType() != LinkType::None && iconDisplay == IconDisplay::All) {
        tableRef.add(images::ImageGetter::getImage(linkImage)).size(iconSize).padRight(iconPad);
        ++iconCount;
    }
    if (iconDisplay != IconDisplay::None) {
        iconCount += renderIcon(table, iconToDisplay(), iconSize);
    }
    if (starred) {
        auto image = images::ImageGetter::getImage(starImage);
        image->setColor(displayColor());
        tableRef.add(image).size(iconSize).padRight(iconPad);
        ++iconCount;
    }
    if (!textToDisplay().empty()) {
        const float usedWidth = static_cast<float>(iconCount) * (iconSize + iconPad);
        const float rawExtraIndentWidth = [&]() -> float {
            if (centered) return 0.0f;
            if (indent == 0 && iconCount == 0) return 0.0f;
            if (indent == 0) return iconPad;
            if (iconCount == 0) {
                return static_cast<float>(indent) * indentPad - usedWidth;
            }
            return static_cast<float>(indent - 1) * indentPad +
                   static_cast<float>(indentOneAtNumIcons) * (minIconSize + iconPad) + iconPad -
                   usedWidth;
        }();
        const float extraIntentWidth = std::max(0.0f, rawExtraIndentWidth);

        std::shared_ptr<gdx::Label> label;
        if (gdx::str::contains(textToDisplay(), kGuillemetLeft)) {
            label = std::make_shared<components::widgets::ColorMarkupLabel>(
                textToDisplay(), fontSize, gdx::Color::WHITE, iconCount != 0);
        } else {
            label = components::extensions::toLabel(
                textToDisplay(), labelColor, fontSize, gdx::Align::left, iconCount != 0);
        }
        label->setWrap(labelWidth > 0.0f);
        label->setAlignment(align());
        const float padRight = centered ? usedWidth + extraIntentWidth : 0.0f;
        if (labelWidth == 0.0f) {
            tableRef.add(label).padLeft(extraIntentWidth).padRight(padRight).align(align());
        } else {
            tableRef.add(label)
                .width(std::max(labelWidth - usedWidth - extraIntentWidth - padRight,
                                labelWidth * 0.5f))
                .padRight(padRight)
                .align(align());
        }
    }
    return table;
}

std::shared_ptr<gdx::Table> FormattedLine::renderExtraImage(float labelWidth) const {
    auto table = std::make_shared<gdx::Table>();
    auto getExtraImage = [this]() -> std::shared_ptr<gdx::Image> {
        if (images::ImageGetter::imageExists(extraImage)) {
            if (centered) {
                auto drawable = images::ImageGetter::getDrawable(extraImage);
                if (drawable) {
                    return cropToContent(*drawable);
                }
                return nullptr;
            }
            return images::ImageGetter::getImage(extraImage);
        }
        const auto externalImage = images::ImageGetter::findExternalImage(extraImage);
        if (!externalImage.has_value()) return nullptr;
        return images::ImageGetter::getExternalImage(*externalImage);
    };

    try {
        auto image = getExtraImage();
        if (!image) return table;
        // limit the larger coordinate to a given max size
        const float maxSize = std::isnan(imageSize) ? labelWidth : imageSize;
        float width = 0.0f;
        float height = 0.0f;
        const float imageWidth = image->getWidth();
        const float imageHeight = image->getHeight();
        if (imageWidth > imageHeight) {
            width = maxSize;
            height = imageHeight > 0.0f ? maxSize * imageHeight / imageWidth : maxSize;
        } else {
            height = maxSize;
            width = imageHeight > 0.0f ? maxSize * imageWidth / imageHeight : maxSize;
        }
        table->add(image).size(width, height);
    } catch (const std::exception& exception) {
        utils::Log::error("Exception while rendering civilopedia text", exception);
    }
    return table;
}

int FormattedLine::renderIcon(const std::shared_ptr<gdx::Table>& table,
                              const std::string& iconToDisplayValue,
                              float iconSize) const {
    // prerequisites: iconToDisplay has form "category/name", category can be mapped to
    // a `CivilopediaCategories`, and that knows how to get an Image.
    if (iconToDisplayValue.empty()) return 0;
    const auto parts = gdx::str::split(iconToDisplayValue, '/');
    if (parts.size() < 2) return 0;
    const auto category = CivilopediaCategoriesUtil::fromLink(parts[0]);
    if (!category.has_value()) return 0;
    const CivilopediaImageGetter& getImage = CivilopediaCategoriesUtil::getImage(*category);
    if (!getImage) return 0;
    // Mirrors Kotlin's `split('/', limit = 2)`: everything after the first separator is the name.
    const std::string entryName = iconToDisplayValue.substr(parts[0].size() + 1);
    auto image = getImage(entryName, iconSize);
    if (!image) return 0;

    if (iconCrossed) {
        table->add(images::ImageGetter::getCrossedImage(image, iconSize))
            .size(iconSize)
            .padRight(iconPad);
    } else {
        table->add(image).size(iconSize).padRight(iconPad);
    }
    return 1;
}

// --- Image cropping helpers ---

void FormattedLine::IntRectangle::grow(int h, int v) {
    x -= h;
    width += h + h;
    y -= v;
    // Faithful port of upstream's `height += y + y` expression (a known upstream quirk);
    // the subsequent `intersection(original)` clamps the result to the source rectangle.
    height += y + y;
}

FormattedLine::IntRectangle FormattedLine::IntRectangle::intersection(
    const IntRectangle& r) const {
    const int tx1 = std::max(x, r.x);
    const int ty1 = std::max(y, r.y);
    const int tx2 = std::min(x + width, r.x + r.width);
    const int ty2 = std::min(y + height, r.y + r.height);
    IntRectangle result;
    result.x = tx1;
    result.y = ty1;
    result.width = tx2 - tx1;
    result.height = ty2 - ty1;
    return result;
}

std::shared_ptr<gdx::Image> FormattedLine::cropToContent(
    const gdx::TextureRegionDrawable& drawable) const {
    const IntRectangle rect = getContentSize(drawable);
    const gdx::TextureRegion& region = drawable.getRegion();
    gdx::TextureRegion newRegion(region.getTexture(), rect.x, rect.y, rect.width, rect.height);
    return std::make_shared<gdx::Image>(
        std::make_shared<gdx::TextureRegionDrawable>(std::move(newRegion)));
}

FormattedLine::IntRectangle FormattedLine::getContentSize(
    const gdx::TextureRegionDrawable& drawable) const {
    const gdx::TextureRegion& region = drawable.getRegion();
    const auto hooks = currentFormattedLineHooks();
    std::shared_ptr<gdx::Pixmap> pixMap;
    if (hooks.getReadonlyPixmap && region.getTexture()) {
        pixMap = hooks.getReadonlyPixmap(*region.getTexture());
    }
    if (!pixMap) {
        // No CPU-readable texture data available: render the untrimmed region.
        IntRectangle untrimmed;
        untrimmed.x = region.getRegionX();
        untrimmed.y = region.getRegionY();
        untrimmed.width = region.getRegionWidth();
        untrimmed.height = region.getRegionHeight();
        return untrimmed;
    }

    // Not Gdx: integers! (the Gdx counterpart is a float Rectangle)
    IntRectangle result;
    result.x = region.getRegionX();
    result.y = region.getRegionY();
    result.width = region.getRegionWidth();
    result.height = region.getRegionHeight();
    const IntRectangle original = result;

    while (result.height > 0 && isRowEmpty(*pixMap, result, result.height - 1)) {
        result.height -= 1;
    }
    while (result.height > 0 && isRowEmpty(*pixMap, result, 0)) {
        result.y += 1;
        result.height -= 1;
    }
    while (result.width > 0 && isColumnEmpty(*pixMap, result, result.width - 1)) {
        result.width -= 1;
    }
    while (result.width > 0 && isColumnEmpty(*pixMap, result, 0)) {
        result.x += 1;
        result.width -= 1;
    }

    result.grow(std::max(1, original.width / 40), std::max(1, original.height / 40));
    return result.intersection(original);
}

bool FormattedLine::isRowEmpty(const gdx::Pixmap& pixmap,
                               const IntRectangle& bounds,
                               int relativeY) {
    const int y = bounds.y + relativeY;
    for (int x = bounds.x; x < bounds.x + bounds.width; ++x) {
        // `getPixel(x, y) and 255 == 0` - tests the low byte of the packed RGBA8888 value.
        if ((pixmap.getPixel(x, y).rgba8888() & 255u) != 0u) return false;
    }
    return true;
}

bool FormattedLine::isColumnEmpty(const gdx::Pixmap& pixmap,
                                  const IntRectangle& bounds,
                                  int relativeX) {
    const int x = bounds.x + relativeX;
    for (int y = bounds.y; y < bounds.y + bounds.height; ++y) {
        if ((pixmap.getPixel(x, y).rgba8888() & 255u) != 0u) return false;
    }
    return true;
}

// --- Debug / equality diagnostics ---

std::string FormattedLine::toString() const {
    if (isEmpty()) return "(empty)";
    if (separator) return "(separator)";
    if (!extraImage.empty()) return "(extraImage='" + extraImage + "')";
    if (header > 0) return "(header=" + std::to_string(header) + ")'" + text + "'";
    if (linkType() == LinkType::None) return "'" + text + "'";
    return "'" + text + "'->" + link;
}

int FormattedLine::hashCode() const {
    throw std::logic_error("FormattedLine isn't supposed to be compared or used as hash key");
}

bool FormattedLine::equals(const FormattedLine& other) const {
    (void)other;
    throw std::logic_error("FormattedLine isn't supposed to be compared or used as hash key");
}

// --- Companion: unique link resolution ---

std::string FormattedLine::getUniqueLink(const models::ruleset::unique::Unique& unique) {
    const auto& explicitLinks =
        unique.getModifiers(models::ruleset::unique::UniqueType::CivilopediaLink);
    if (!explicitLinks.empty() && !explicitLinks.front().params.empty()) {
        return explicitLinks.front().params[0];
    }

    const models::ruleset::Ruleset* ruleSet = getCurrentRulesetPtr();
    if (ruleSet == nullptr) return "";

    std::lock_guard<std::mutex> lock(uniqueLinkCacheMutex());
    if (!uniqueLinkCacheInitialized() || ruleSet != rulesetCachedInNameMap()) {
        allObjectNamesCategoryMap() = initNamesCategoryMap(*ruleSet);
        rulesetCachedInNameMap() = ruleSet;
        uniqueLinkCacheInitialized() = true;
    }

    auto lookup = [](const std::string& parameter) -> std::optional<CivilopediaCategories> {
        const auto it = allObjectNamesCategoryMap().find(parameter);
        if (it == allObjectNamesCategoryMap().end()) return std::nullopt;
        return it->second;
    };

    for (const std::string& parameter : unique.params) {
        if (const auto category = lookup(parameter); category.has_value()) {
            return CivilopediaCategoriesUtil::name(*category) + "/" + parameter;
        }
    }
    for (const auto& modifier : unique.modifiers) {
        for (const std::string& parameter : modifier.params) {
            if (const auto category = lookup(parameter); category.has_value()) {
                return CivilopediaCategoriesUtil::name(*category) + "/" + parameter;
            }
        }
    }
    return "";
}

void FormattedLine::invalidateUniqueLinkCache() {
    std::lock_guard<std::mutex> lock(uniqueLinkCacheMutex());
    rulesetCachedInNameMap() = nullptr;
    allObjectNamesCategoryMap().clear();
    uniqueLinkCacheInitialized() = false;
}

void FormattedLine::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(formattedLineHooksMutex());
    formattedLineHooksSlot() = std::move(hooks);
}

FormattedLine::RuntimeHooks FormattedLine::getRuntimeHooks() {
    return currentFormattedLineHooks();
}

void FormattedLine::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(formattedLineHooksMutex());
    formattedLineHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::civilopediascreen
