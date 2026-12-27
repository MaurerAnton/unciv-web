#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/metadata/BaseRuleset.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"

#include <cmath>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace unciv::ui::objectdescriptions {

namespace {

std::mutex& formattedLineHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

FormattedLineData::RuntimeHooks& formattedLineHooksSlot() {
    static FormattedLineData::RuntimeHooks hooks;
    return hooks;
}

FormattedLineData::RuntimeHooks currentFormattedLineHooks() {
    std::lock_guard<std::mutex> lock(formattedLineHooksMutex());
    return formattedLineHooksSlot();
}

struct UniqueLinkCacheState {
    std::mutex mutex;
    const models::ruleset::Ruleset* cachedRuleset = nullptr;
    std::unordered_map<std::string, std::string> objectNameToCategory;
};

UniqueLinkCacheState& uniqueLinkCache() {
    static UniqueLinkCacheState state;
    return state;
}

bool isUnitTypeHiddenFromCivilopedia(const models::ruleset::unit::UnitType& unitType) {
    for (const std::string& raw : unitType.uniques) {
        const models::ruleset::unique::Unique u(
            raw, models::ruleset::unique::UniqueTarget::UnitType, unitType.name);
        if (u.type == models::ruleset::unique::UniqueType::HiddenFromCivilopedia) {
            return true;
        }
    }
    return false;
}

std::unordered_map<std::string, std::string> initNamesCategoryMap(
    const models::ruleset::Ruleset& ruleSet) {
    // Order matches FormattedLine.kt initNamesCategoryMap so higher-precedence categories
    // overwrite lower-precedence ones in case of name conflicts (e.g. Railroad).
    std::unordered_map<std::string, std::string> result;

    auto addValueMap = [&](const auto& orderedMap, const char* categoryName) {
        for (const auto& [key, value] : orderedMap) {
            if (!value.isHiddenFromCivilopedia(ruleSet)) {
                result[key] = categoryName;
            }
        }
    };

    auto addSharedPtrMap = [&](const auto& orderedMap, const char* categoryName) {
        for (const auto& [key, ptr] : orderedMap) {
            if (ptr != nullptr && !ptr->isHiddenFromCivilopedia(ruleSet)) {
                result[key] = categoryName;
            }
        }
    };

    addValueMap(ruleSet.tutorials, "Tutorial");
    addValueMap(ruleSet.beliefs, "Belief");
    addValueMap(ruleSet.difficulties, "Difficulty");
    addValueMap(ruleSet.unitPromotions, "Promotion");
    addSharedPtrMap(ruleSet.policies, "Policy");
    addValueMap(ruleSet.terrains, "Terrain");
    addValueMap(ruleSet.tileImprovements, "Improvement");
    addValueMap(ruleSet.tileResources, "Resource");
    addValueMap(ruleSet.nations, "Nation");

    for (const auto& [key, unitType] : ruleSet.unitTypes) {
        if (!isUnitTypeHiddenFromCivilopedia(unitType)) {
            result[key] = "UnitType";
        }
    }

    addValueMap(ruleSet.units, "Unit");
    addSharedPtrMap(ruleSet.technologies, "Technology");

    for (const auto& [key, building] : ruleSet.buildings) {
        if (building.type() == models::ruleset::Building::BuildingType::Building &&
            !building.isHiddenFromCivilopedia(ruleSet)) {
            result[key] = "Building";
        }
    }

    for (const auto& [key, building] : ruleSet.buildings) {
        const auto bType = building.type();
        if ((bType == models::ruleset::Building::BuildingType::Wonder ||
             bType == models::ruleset::Building::BuildingType::NationalWonder) &&
            !building.isHiddenFromCivilopedia(ruleSet)) {
            result[key] = "Wonder";
        }
    }

    addValueMap(ruleSet.unitNameGroups, "UnitNameGroup");

    return result;
}

const models::ruleset::Ruleset* resolveCurrentRuleset(
    const FormattedLineData::RuntimeHooks& hooks,
    const models::ruleset::Ruleset* explicitRuleset) {
    if (explicitRuleset != nullptr) {
        return explicitRuleset;
    }
    if (hooks.getCurrentRuleset) {
        if (const auto* hooked = hooks.getCurrentRuleset()) {
            return hooked;
        }
    }
    if (UncivGame::isCurrentInitialized()) {
        if (const auto gameInfo = UncivGame::getGameInfoOrNull()) {
            return &gameInfo->ruleset;
        }
        const std::string& vanillaName =
            models::metadata::fullName(models::metadata::BaseRuleset::Civ_V_Vanilla);
        if (const auto* vanilla = models::ruleset::RulesetCache::instance().get(vanillaName)) {
            return vanilla;
        }
    }
    return nullptr;
}

class FormattedLineListBuilderImpl final : public FormattedLineListBuilder {
public:
    FormattedLineListBuilderImpl(const FormattedLineData& defaultLine,
                                 std::size_t capacity,
                                 const models::ruleset::Ruleset* ruleset)
        : defaultsLine_(defaultLine), ruleset_(ruleset) {
        lines_.reserve(capacity);
    }

    std::vector<FormattedLineData> build() override {
        return lines_;
    }

    void add(const LineOverrides& overrides) override {
        lines_.push_back(defaultsLine_.copy(overrides));
    }

    void add(const std::string& text,
             const std::string& link,
             const std::string& icon,
             const std::string& extraImage,
             float imageSize,
             int size,
             int header,
             int indent,
             float padding,
             const std::string& color,
             bool separator,
             bool starred,
             bool centered,
             bool iconCrossed) override {
        lines_.emplace_back(text,
                            link,
                            icon,
                            extraImage,
                            imageSize,
                            size,
                            header,
                            indent,
                            padding,
                            color,
                            separator,
                            starred,
                            centered,
                            iconCrossed);
    }

    void add(const FormattedLineData& line) override {
        lines_.push_back(line);
    }

    void add(const models::ruleset::unique::Unique& unique) override {
        lines_.emplace_back(unique, defaultsLine_.indent, ruleset_);
    }

    void add(const models::ruleset::unique::Unique& unique, int indent) override {
        lines_.emplace_back(unique, indent, ruleset_);
    }

    void add(const std::string& extraImage, float imageSize) override {
        FormattedLineData::Params params;
        params.extraImage = extraImage;
        params.imageSize = imageSize;
        lines_.emplace_back(params);
    }

    void add(const std::vector<FormattedLineData>& newLines) override {
        lines_.insert(lines_.end(), newLines.begin(), newLines.end());
    }

    void addJsonLines(const std::vector<nlohmann::json>& newJsonLines) override {
        lines_.reserve(lines_.size() + newJsonLines.size());
        for (const auto& j : newJsonLines) {
            lines_.push_back(FormattedLineData::fromJson(j));
        }
    }

    void add(SeparatorType separatorType) override {
        addSeparatorTo(separatorType, *this, defaultsLine_.size, defaultsLine_.color);
    }

    void add(SeparatorType separatorType, int size, const std::string& color) override {
        addSeparatorTo(separatorType, *this, size, color);
    }

    void space() override {
        lines_.emplace_back();
    }

    void separator() override {
        separator(defaultsLine_.size, defaultsLine_.color);
    }

    void separator(int size, const std::string& color) override {
        FormattedLineData::Params params;
        params.separator = true;
        params.size = size;
        params.color = color;
        lines_.emplace_back(params);
    }

    void addUniques(
        const std::vector<models::ruleset::unique::Unique>& uniques,
        SeparatorType leadingSeparator,
        bool colorConsumesResources,
        const std::function<void()>& extraSeparator,
        const std::function<bool(const models::ruleset::unique::Unique&)>& exclude) override {
        bool firstEmitted = false;
        for (const auto& unique : uniques) {
            if (unique.isHiddenToUsers() || (exclude && exclude(unique))) {
                continue;
            }
            if (!firstEmitted) {
                firstEmitted = true;
                add(leadingSeparator);
                if (extraSeparator) {
                    extraSeparator();
                }
            }
            // Optionally special-case ConsumesResources to give it a reddish color. Also ensures
            // link always points to the resource (the other constructor guesses the first object
            // by name in the Unique parameters).
            if (colorConsumesResources &&
                unique.type == models::ruleset::unique::UniqueType::ConsumesResources) {
                const std::string resourceParam =
                    unique.params.size() > 1 ? unique.params[1] : std::string{};
                LineOverrides overrides;
                overrides.text = unique.getDisplayText();
                overrides.link = "Resources/" + resourceParam;
                overrides.color = "#F42";
                add(overrides);
            } else {
                add(unique);
            }
        }
    }

    void addSeeAlso(const std::vector<const models::ruleset::IRulesetObject*>& seeAlso) override {
        bool hasAny = false;
        for (const auto* item : seeAlso) {
            if (item != nullptr) {
                hasAny = true;
                break;
            }
        }
        if (!hasAny) {
            return;
        }
        space();
        addText("{See also}:");
        for (const auto* item : seeAlso) {
            if (item == nullptr) {
                continue;
            }
            LineOverrides overrides;
            overrides.text = item->name;
            overrides.link = item->makeLink();
            overrides.indent = 1;
            add(overrides);
        }
    }

    void defaults(const FormattedLineData& line) override {
        defaultsLine_ = line;
    }

    const FormattedLineData& defaults() const override {
        return defaultsLine_;
    }

    const models::ruleset::Ruleset* rulesetContext() const override {
        return ruleset_;
    }

private:
    std::vector<FormattedLineData> lines_;
    FormattedLineData defaultsLine_;
    const models::ruleset::Ruleset* ruleset_ = nullptr;
};

} // namespace

// ============================================================================
// FormattedLineData
// ============================================================================

FormattedLineData::FormattedLineData(const Params& params)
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

FormattedLineData::FormattedLineData(std::string textVal,
                                     std::string linkVal,
                                     std::string iconVal,
                                     std::string extraImageVal,
                                     float imageSizeVal,
                                     int sizeVal,
                                     int headerVal,
                                     int indentVal,
                                     float paddingVal,
                                     std::string colorVal,
                                     bool separatorVal,
                                     bool starredVal,
                                     bool centeredVal,
                                     bool iconCrossedVal)
    : text(std::move(textVal)),
      link(std::move(linkVal)),
      icon(std::move(iconVal)),
      extraImage(std::move(extraImageVal)),
      imageSize(imageSizeVal),
      size(sizeVal),
      header(headerVal),
      indent(indentVal),
      padding(paddingVal),
      color(std::move(colorVal)),
      separator(separatorVal),
      starred(starredVal),
      centered(centeredVal),
      iconCrossed(iconCrossedVal) {}

FormattedLineData::FormattedLineData(const models::ruleset::unique::Unique& unique,
                                     int indentVal,
                                     const models::ruleset::Ruleset* ruleset)
    : text(unique.getDisplayText()),
      link(getUniqueLink(unique, ruleset)),
      indent(indentVal) {}

FormattedLineData::FormattedLineData(std::string textVal, std::string linkVal)
    : text(std::move(textVal)), link(std::move(linkVal)) {}

FormattedLineData FormattedLineData::copy(const Overrides& overrides) const {
    FormattedLineData result = *this;
    if (overrides.text.has_value()) result.text = *overrides.text;
    if (overrides.link.has_value()) result.link = *overrides.link;
    if (overrides.icon.has_value()) result.icon = *overrides.icon;
    if (overrides.extraImage.has_value()) result.extraImage = *overrides.extraImage;
    if (overrides.imageSize.has_value()) result.imageSize = *overrides.imageSize;
    if (overrides.size.has_value()) result.size = *overrides.size;
    if (overrides.header.has_value()) result.header = *overrides.header;
    if (overrides.indent.has_value()) result.indent = *overrides.indent;
    if (overrides.padding.has_value()) result.padding = *overrides.padding;
    if (overrides.color.has_value()) result.color = *overrides.color;
    if (overrides.separator.has_value()) result.separator = *overrides.separator;
    if (overrides.starred.has_value()) result.starred = *overrides.starred;
    if (overrides.centered.has_value()) result.centered = *overrides.centered;
    if (overrides.iconCrossed.has_value()) result.iconCrossed = *overrides.iconCrossed;
    return result;
}

bool FormattedLineData::isEmpty() const {
    return text.empty() && extraImage.empty() && !starred && icon.empty() && link.empty() &&
           !separator;
}

nlohmann::json FormattedLineData::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!text.empty()) j["text"] = text;
    if (!link.empty()) j["link"] = link;
    if (!icon.empty()) j["icon"] = icon;
    if (!extraImage.empty()) j["extraImage"] = extraImage;
    if (!std::isnan(imageSize)) j["imageSize"] = imageSize;
    if (size != kDefaultSize) j["size"] = size;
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

FormattedLineData FormattedLineData::fromJson(const nlohmann::json& j) {
    FormattedLineData line;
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

std::vector<nlohmann::json> FormattedLineData::toJsonList(
    const std::vector<FormattedLineData>& lines) {
    std::vector<nlohmann::json> result;
    result.reserve(lines.size());
    for (const auto& line : lines) {
        result.push_back(line.toJson());
    }
    return result;
}

std::vector<FormattedLineData> FormattedLineData::fromJsonList(
    const std::vector<nlohmann::json>& jsonLines) {
    std::vector<FormattedLineData> result;
    result.reserve(jsonLines.size());
    for (const auto& j : jsonLines) {
        result.push_back(fromJson(j));
    }
    return result;
}

std::string FormattedLineData::getUniqueLink(const models::ruleset::unique::Unique& unique,
                                             const models::ruleset::Ruleset* ruleset) {
    const auto& explicitLinks =
        unique.getModifiers(models::ruleset::unique::UniqueType::CivilopediaLink);
    if (!explicitLinks.empty() && !explicitLinks.front().params.empty()) {
        return explicitLinks.front().params[0];
    }

    const RuntimeHooks hooks = currentFormattedLineHooks();
    if (hooks.resolveUniqueLink) {
        return hooks.resolveUniqueLink(unique, ruleset);
    }

    const models::ruleset::Ruleset* activeRuleset = resolveCurrentRuleset(hooks, ruleset);
    if (activeRuleset == nullptr) {
        return {};
    }

    auto& cache = uniqueLinkCache();
    std::lock_guard<std::mutex> lock(cache.mutex);
    if (cache.cachedRuleset != activeRuleset) {
        cache.objectNameToCategory = initNamesCategoryMap(*activeRuleset);
        cache.cachedRuleset = activeRuleset;
    }

    for (const std::string& parameter : unique.params) {
        const auto it = cache.objectNameToCategory.find(parameter);
        if (it != cache.objectNameToCategory.end()) {
            return it->second + "/" + parameter;
        }
    }
    for (const auto& modifier : unique.modifiers) {
        for (const std::string& parameter : modifier.params) {
            const auto it = cache.objectNameToCategory.find(parameter);
            if (it != cache.objectNameToCategory.end()) {
                return it->second + "/" + parameter;
            }
        }
    }
    return {};
}

void FormattedLineData::invalidateUniqueLinkCache() {
    auto& cache = uniqueLinkCache();
    std::lock_guard<std::mutex> lock(cache.mutex);
    cache.cachedRuleset = nullptr;
    cache.objectNameToCategory.clear();
}

void FormattedLineData::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(formattedLineHooksMutex());
    formattedLineHooksSlot() = std::move(hooks);
}

FormattedLineData::RuntimeHooks FormattedLineData::getRuntimeHooks() {
    return currentFormattedLineHooks();
}

void FormattedLineData::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(formattedLineHooksMutex());
    formattedLineHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const FormattedLineData& line) {
    j = line.toJson();
}

void from_json(const nlohmann::json& j, FormattedLineData& line) {
    line = FormattedLineData::fromJson(j);
}

// ============================================================================
// FormattedLineListBuilder
// ============================================================================

std::vector<FormattedLineData> FormattedLineListBuilder::buildCivilopediaText(
    const FormattedLineData& defaultLine,
    std::size_t capacity,
    const std::function<void(FormattedLineListBuilder&)>& block,
    const models::ruleset::Ruleset* ruleset) {
    FormattedLineListBuilderImpl builder(defaultLine, capacity, ruleset);
    if (block) {
        block(builder);
    }
    return builder.build();
}

std::vector<FormattedLineData> FormattedLineListBuilder::buildCivilopediaText(
    const std::function<void(FormattedLineListBuilder&)>& block,
    const models::ruleset::Ruleset* ruleset) {
    return buildCivilopediaText(FormattedLineData{}, 16u, block, ruleset);
}

std::vector<FormattedLineData> FormattedLineListBuilder::buildCivilopediaText(
    const models::ruleset::Ruleset& ruleset,
    const std::function<void(FormattedLineListBuilder&)>& block) {
    return buildCivilopediaText(FormattedLineData{}, 16u, block, &ruleset);
}

void FormattedLineListBuilder::addSeparatorTo(SeparatorType separatorType,
                                              FormattedLineListBuilder& to,
                                              int size,
                                              const std::string& color) {
    switch (separatorType) {
        case SeparatorType::None:
            break;
        case SeparatorType::Space:
            to.space();
            break;
        case SeparatorType::Line:
            to.separator(size, color);
            break;
    }
}

void FormattedLineListBuilder::addText(std::string text) {
    LineOverrides overrides;
    overrides.text = std::move(text);
    add(overrides);
}

void FormattedLineListBuilder::addText(std::string text, std::string link) {
    LineOverrides overrides;
    overrides.text = std::move(text);
    overrides.link = std::move(link);
    add(overrides);
}

void FormattedLineListBuilder::addText(std::string text, LineOverrides overrides) {
    overrides.text = std::move(text);
    add(overrides);
}

void FormattedLineListBuilder::addObjects(
    const std::vector<const models::ruleset::IRulesetObject*>& input,
    int indent) {
    for (const auto* item : input) {
        if (item == nullptr) {
            continue;
        }
        FormattedLineData::Params params;
        params.text = item->name;
        params.link = item->makeLink();
        params.indent = indent;
        add(FormattedLineData(params));
    }
}

void FormattedLineListBuilder::separatorWithColor(const std::string& color) {
    separator(defaults().size, color);
}

void FormattedLineListBuilder::addUniques(
    const models::ruleset::unique::IHasUniques& source,
    SeparatorType leadingSeparator,
    bool colorConsumesResources,
    const std::function<void()>& extraSeparator,
    const std::function<bool(const models::ruleset::unique::Unique&)>& exclude) {
    addUniques(source.uniqueObjects(), leadingSeparator, colorConsumesResources, extraSeparator,
               exclude);
}

} // namespace unciv::ui::objectdescriptions
