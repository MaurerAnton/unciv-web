#include "unciv/models/ruleset/nation/Nation.hpp"

#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <cstddef>
#include <iterator>
#include <memory>
#include <mutex>
#include <utility>

namespace unciv::models::ruleset::nation {

namespace {

constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

std::mutex& nationHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Nation::RuntimeHooks& nationHooksSlot() {
    static Nation::RuntimeHooks hooks;
    return hooks;
}

Nation::RuntimeHooks currentNationHooks() {
    std::lock_guard<std::mutex> lock(nationHooksMutex());
    return nationHooksSlot();
}

std::string_view removeSurrounding(std::string_view input,
                                   std::string_view prefix,
                                   std::string_view suffix) noexcept {
    if (input.size() >= prefix.size() + suffix.size() &&
        gdx::str::startsWith(input, prefix) &&
        gdx::str::endsWith(input, suffix)) {
        return input.substr(prefix.size(), input.size() - prefix.size() - suffix.size());
    }
    return input;
}

bool isMultiFilterAnd(std::string_view input) noexcept {
    return !input.empty() &&
           input.front() == '{' &&
           input.back() == '}' &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == ']' &&
           gdx::str::startsWith(input, kNotPrefix);
}

template <typename Predicate>
bool evalMultiFilter(std::string_view input, const Predicate& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = removeSurrounding(input, "{", "}");
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = inner.find(kAndSeparator, pos);
            if (next == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, next - pos), filterFunction)) {
                return false;
            }
            pos = next + kAndSeparator.size();
        }
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner = removeSurrounding(input, kNotPrefix, "]");
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

int parseJsonInt(const nlohmann::json& elem) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_unsigned()) {
        return static_cast<int>(elem.get<std::uint64_t>());
    }
    if (elem.is_number_float()) {
        return static_cast<int>(elem.get<double>());
    }
    if (elem.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(elem.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    if (elem.is_object()) {
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonInt(*it);
        }
    }
    return 0;
}

void readStringField(const nlohmann::json& j, const char* key, std::string& out) {
    const auto it = j.find(key);
    if (it != j.end() && it->is_string()) {
        out = it->get<std::string>();
    }
}

void readOptionalStringField(const nlohmann::json& j,
                             const char* key,
                             std::optional<std::string>& out) {
    const auto it = j.find(key);
    if (it != j.end() && it->is_string()) {
        out = it->get<std::string>();
    }
}

void readStringArrayField(const nlohmann::json& j,
                          const char* key,
                          std::vector<std::string>& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array()) {
        return;
    }
    out.reserve(it->size());
    for (const auto& elem : *it) {
        if (elem.is_string()) {
            out.push_back(elem.get<std::string>());
        }
    }
}

void readIntArrayField(const nlohmann::json& j, const char* key, std::vector<int>& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array()) {
        return;
    }
    out.reserve(it->size());
    for (const auto& elem : *it) {
        out.push_back(parseJsonInt(elem));
    }
}

nlohmann::json makeUniqueLine(const Ruleset& ruleset,
                              const unique::Unique& unique,
                              int indent,
                              const Nation::RuntimeHooks& hooks) {
    nlohmann::json line = nlohmann::json::object();
    line["text"] = unique.getDisplayText();

    std::string link;
    const auto& explicitLinks = unique.getModifiers(unique::UniqueType::CivilopediaLink);
    if (!explicitLinks.empty() && !explicitLinks.front().params.empty()) {
        link = explicitLinks.front().params[0];
    } else if (hooks.resolveUniqueLink) {
        link = hooks.resolveUniqueLink(ruleset, unique);
    }

    if (!link.empty()) {
        line["link"] = std::move(link);
    }
    if (indent != 0) {
        line["indent"] = indent;
    }
    return line;
}

std::vector<unique::Unique> resolveCityStateBonusUniques(
    const std::shared_ptr<unique::UniqueMap>& maybeMap,
    const std::vector<std::string>& rawUniques,
    const std::string& cityStateTypeName) {
    std::vector<unique::Unique> result;
    if (maybeMap) {
        const auto all = maybeMap->getAllUniques();
        result.reserve(all.size());
        for (const unique::Unique* u : all) {
            if (u != nullptr) {
                result.push_back(*u);
            }
        }
        return result;
    }
    result.reserve(rawUniques.size());
    for (const std::string& raw : rawUniques) {
        result.emplace_back(raw, unique::UniqueTarget::CityState, cityStateTypeName);
    }
    return result;
}

void appendJsonLines(std::vector<nlohmann::json>& dst, std::vector<nlohmann::json> src) {
    dst.insert(dst.end(),
               std::make_move_iterator(src.begin()),
               std::make_move_iterator(src.end()));
}

} // namespace

Nation::Nation(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

bool Nation::isCityState() const noexcept {
    return cityStateType.has_value();
}

bool Nation::isMajorCiv() const noexcept {
    return !isBarbarian() && !isCityState() && !isSpectator();
}

bool Nation::isBarbarian() const noexcept {
    return name == BARBARIANS;
}

bool Nation::isSpectator() const noexcept {
    return name == SPECTATOR;
}

unique::UniqueTarget Nation::getUniqueTarget() const {
    return unique::UniqueTarget::Nation;
}

std::string Nation::makeLink() const {
    return "Nation/" + name;
}

NationSubCategory Nation::getSubCategory() const {
    return byNationType(*this);
}

NationSubCategory Nation::getSubCategory(const Ruleset& ruleset) const {
    (void)ruleset;
    return byNationType(*this);
}

int Nation::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

NationSubCategory Nation::byNationType(const Nation& nation) {
    if (nation.isCityState()) {
        return NationSubCategory{1, CITY_STATES};
    }
    if (nation.isBarbarian()) {
        return NationSubCategory{2000, "Other"};
    }
    return NationSubCategory{0, "Civilizations"};
}

std::vector<nlohmann::json> Nation::getCivilopediaTextLines(const Ruleset& ruleset) const {
    const auto hooks = currentNationHooks();
    if (hooks.getNationCivilopediaTextLines) {
        return hooks.getNationCivilopediaTextLines(*this, ruleset);
    }

    // Mirrors NationDescriptions.getNationCivilopediaTextLines(ruleset).
    std::vector<nlohmann::json> lines;
    const Personality* personalityObj =
        (personality.has_value() && hooks.getRulesetPersonality)
            ? hooks.getRulesetPersonality(ruleset, *personality)
            : nullptr;

    if (isCityState() && hooks.getRulesetCityStateType) {
        if (const CityStateType* csType = hooks.getRulesetCityStateType(ruleset, *cityStateType)) {
            lines.push_back(nlohmann::json{
                {"text", "{Type}: {" + csType->name + "}"},
                {"header", 4},
                {"color", "#" + csType->getColor().toHexString(true)}
            });

            bool showResources = false;
            auto addBonusLines = [&](const std::string& header,
                                     const std::shared_ptr<unique::UniqueMap>& bonusMap,
                                     const std::vector<std::string>& rawBonusUniques) {
                const auto allBonuses =
                    resolveCityStateBonusUniques(bonusMap, rawBonusUniques, csType->name);
                bool anyVisible = false;
                for (const unique::Unique& unique : allBonuses) {
                    if (unique.isHiddenToUsers()) {
                        continue;
                    }
                    if (!anyVisible) {
                        anyVisible = true;
                        lines.push_back(nlohmann::json::object());
                        lines.push_back(nlohmann::json{{"text", "{" + header + "} "}});
                    }
                    lines.push_back(makeUniqueLine(ruleset, unique, 1, hooks));
                    if (unique.type == unique::UniqueType::CityStateUniqueLuxury) {
                        showResources = true;
                    }
                }
            };

            addBonusLines("When Friends:", csType->getFriendBonusUniqueMap(),
                          csType->friendBonusUniques);
            addBonusLines("When Allies:", csType->getAllyBonusUniqueMap(),
                          csType->allyBonusUniques);

            if (showResources && hooks.getCityStateOnlyResources) {
                const auto mercantileResources = hooks.getCityStateOnlyResources(ruleset);
                if (!mercantileResources.empty()) {
                    lines.push_back(nlohmann::json::object());
                    lines.push_back(nlohmann::json{{"text", "The unique luxury is one of:"}});
                    for (const auto& [resName, resLink] : mercantileResources) {
                        lines.push_back(nlohmann::json{
                            {"text", resName},
                            {"link", resLink},
                            {"indent", 1}
                        });
                    }
                }
            }
            lines.push_back(nlohmann::json{{"separator", true}});
        }
    }

    if (!leaderName.empty()) {
        lines.push_back(nlohmann::json{
            {"extraImage", "LeaderIcons/" + leaderName},
            {"imageSize", 200.0f}
        });
        lines.push_back(nlohmann::json{
            {"text", getLeaderDisplayName()},
            {"centered", true},
            {"header", 3}
        });
    }
    if (personalityObj != nullptr) {
        lines.push_back(nlohmann::json{
            {"text", "{Personality}: {" + personalityObj->toString() + "}"},
            {"link", personalityObj->makeLink()},
            {"centered", true}
        });
    }
    if (!leaderName.empty() || personalityObj != nullptr) {
        lines.push_back(nlohmann::json::object());
    }

    if (!uniqueName.empty()) {
        lines.push_back(nlohmann::json{
            {"text", "{" + uniqueName + "}:"},
            {"header", 4}
        });
    }
    if (!uniqueText.empty()) {
        lines.push_back(nlohmann::json{
            {"text", uniqueText},
            {"indent", 1}
        });
    } else {
        for (const unique::Unique& unique : uniqueObjects()) {
            if (!unique.isHiddenToUsers()) {
                lines.push_back(makeUniqueLine(ruleset, unique, 0, hooks));
            }
        }
    }
    lines.push_back(nlohmann::json::object());

    const gdx::OrderedSet<std::string> effectiveStartBias = getStartBias(ruleset);
    if (!effectiveStartBias.empty()) {
        std::size_t index = 0;
        for (const std::string& bias : effectiveStartBias) {
            std::string terrainLink;
            if (bias.find('[') == std::string::npos) {
                terrainLink = bias;
            } else {
                const auto params = translations::getPlaceholderParameters(bias);
                terrainLink = params.empty() ? bias : params.front();
            }

            nlohmann::json biasLine = nlohmann::json::object();
            biasLine["text"] =
                (index == 0 ? std::string("[Start bias:] ") : std::string()) +
                translations::tr(bias);
            biasLine["link"] = "Terrain/" + terrainLink;
            if (index != 0) {
                biasLine["indent"] = 1;
            }
            if (gdx::str::startsWith(bias, "Avoid ")) {
                biasLine["iconCrossed"] = true;
            }
            lines.push_back(std::move(biasLine));
            ++index;
        }
        lines.push_back(nlohmann::json::object());
    }

    if (hooks.getUniqueBuildingLines) {
        appendJsonLines(lines, hooks.getUniqueBuildingLines(*this, ruleset));
    }
    if (hooks.getUniqueUnitLines) {
        appendJsonLines(lines, hooks.getUniqueUnitLines(*this, ruleset));
    }
    if (hooks.getUniqueImprovementLines) {
        appendJsonLines(lines, hooks.getUniqueImprovementLines(*this, ruleset));
    }

    return lines;
}

std::string Nation::getLeaderDisplayName(std::string_view title) const {
    if (isCityState() || isSpectator()) {
        return name;
    }
    if (title.empty()) {
        return "[" + leaderName + "] of [" + name + "]";
    }
    return "[" + translations::fillPlaceholders(title, leaderName) + "] of [" + name + "]";
}

const std::string& Nation::getStyleOrCivName() const noexcept {
    return style.empty() ? name : style;
}

const ImmutableColor& Nation::getOuterColor() const noexcept {
    return outerColorObject_;
}

const ImmutableColor& Nation::getInnerColor() const noexcept {
    return innerColorObject_;
}

gdx::OrderedSet<std::string> Nation::getStartBias(
    const Ruleset& ruleset,
    const unique::GameContext& gameContext) const {
    const CityStateType* resolvedType = nullptr;
    if (cityStateType.has_value()) {
        const auto hooks = currentNationHooks();
        if (hooks.getRulesetCityStateType) {
            resolvedType = hooks.getRulesetCityStateType(ruleset, *cityStateType);
        }
    }
    return getStartBias(resolvedType, gameContext);
}

gdx::OrderedSet<std::string> Nation::getStartBias(
    const CityStateType* resolvedCityStateType,
    const unique::GameContext& gameContext) const {
    gdx::OrderedSet<std::string> result;
    for (const std::string& bias : startBias) {
        result.insert(bias);
    }

    for (const unique::Unique* unique :
         uniqueMap().getMatchingUniques(unique::UniqueType::StartBias, gameContext)) {
        if (unique != nullptr && !unique->params.empty()) {
            result.insert(unique->params[0]);
        }
    }

    if (!cityStateType.has_value() || resolvedCityStateType == nullptr) {
        return result;
    }

    if (const auto csMap = resolvedCityStateType->getUniqueMap()) {
        for (const unique::Unique* unique :
             csMap->getMatchingUniques(unique::UniqueType::StartBias, gameContext)) {
            if (unique != nullptr && !unique->params.empty()) {
                result.insert(unique->params[0]);
            }
        }
    } else if (!resolvedCityStateType->uniques.empty()) {
        // Fallback when CityStateType::setUniqueMapBuilder has not been registered yet.
        unique::UniqueMap fallbackMap;
        for (const std::string& rawUnique : resolvedCityStateType->uniques) {
            fallbackMap.addUnique(unique::Unique(
                rawUnique, unique::UniqueTarget::CityState, resolvedCityStateType->name));
        }
        for (const unique::Unique* unique :
             fallbackMap.getMatchingUniques(unique::UniqueType::StartBias, gameContext)) {
            if (unique != nullptr && !unique->params.empty()) {
                result.insert(unique->params[0]);
            }
        }
    }

    return result;
}

void Nation::setTransients() {
    outerColorObject_ = safeColorFromRGB(outerColor);
    if (!innerColor.has_value()) {
        innerColorObject_ = ImmutableColor(gdx::Color(CHARCOAL_RGBA));
    } else {
        innerColorObject_ = safeColorFromRGB(*innerColor);
    }

    forestsAndJunglesAreRoads =
        uniqueMap().hasUnique(unique::UniqueType::ForestsAndJunglesAreRoads);
    ignoreHillMovementCost = uniqueMap().hasUnique(unique::UniqueType::IgnoreHillMovementCost);
}

bool Nation::matchesFilter(std::string_view filter,
                           const unique::GameContext* state,
                           bool multiFilter) const {
    if (multiFilter) {
        return evalMultiFilter(filter, [&](std::string_view part) {
            return matchesSingleOrTag(part, state);
        });
    }
    return matchesSingleOrTag(filter, state);
}

bool Nation::matchesFilter(std::string_view filter,
                           const unique::GameContext& state,
                           bool multiFilter) const {
    return matchesFilter(filter, &state, multiFilter);
}

bool Nation::matchesSingleOrTag(std::string_view filter,
                                const unique::GameContext* state) const {
    if (matchesSingleFilter(filter)) {
        return true;
    }
    if (state != nullptr) {
        return hasTagUnique(filter, *state);
    }
    return hasTagUnique(filter);
}

bool Nation::matchesSingleFilter(std::string_view filter) const {
    if (filter == "All" || filter == "all") {
        return true;
    }
    if (filter == "Major") {
        return isMajorCiv();
    }
    if (filter == CITY_STATES || filter == "City-State") {
        return isCityState();
    }
    return filter == name;
}

gdx::Color Nation::colorFromRGB(int r, int g, int b) {
    return gdx::Color::fromRGB(r, g, b, 255);
}

gdx::Color Nation::colorFromRGB(const std::vector<int>& rgb) {
    const int r = rgb.size() > 0 ? rgb[0] : 255;
    const int g = rgb.size() > 1 ? rgb[1] : 255;
    const int b = rgb.size() > 2 ? rgb[2] : 255;
    return colorFromRGB(r, g, b);
}

ImmutableColor Nation::safeColorFromRGB(const std::vector<int>& rgb) {
    if (rgb.size() >= 3) {
        return ImmutableColor(colorFromRGB(rgb));
    }
    return ImmutableColor(gdx::Color::PURPLE);
}

Nation Nation::clone() const {
    return Nation(*this);
}

bool Nation::equals(const Nation& other) const {
    return equalsRulesetObject(other) &&
           leaderName == other.leaderName &&
           style == other.style &&
           cityStateType == other.cityStateType &&
           preferredVictoryType == other.preferredVictoryType &&
           declaringWar == other.declaringWar &&
           attacked == other.attacked &&
           defeated == other.defeated &&
           denounced == other.denounced &&
           neutralDenouncing == other.neutralDenouncing &&
           hateDenouncing == other.hateDenouncing &&
           declaringFriendship == other.declaringFriendship &&
           acceptingDemand == other.acceptingDemand &&
           neutralRejectingDemand == other.neutralRejectingDemand &&
           hateRejectingDemand == other.hateRejectingDemand &&
           introduction == other.introduction &&
           tradeRequest == other.tradeRequest &&
           neutralHello == other.neutralHello &&
           hateHello == other.hateHello &&
           outerColor == other.outerColor &&
           uniqueName == other.uniqueName &&
           uniqueText == other.uniqueText &&
           innerColor == other.innerColor &&
           startBias == other.startBias &&
           personality == other.personality &&
           startIntroPart1 == other.startIntroPart1 &&
           startIntroPart2 == other.startIntroPart2 &&
           spyNames == other.spyNames &&
           favoredReligion == other.favoredReligion &&
           cities == other.cities;
}

nlohmann::json Nation::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Nation::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (!leaderName.empty()) {
        j["leaderName"] = leaderName;
    }
    if (!style.empty()) {
        j["style"] = style;
    }
    if (cityStateType.has_value()) {
        j["cityStateType"] = *cityStateType;
    }
    if (preferredVictoryType != NEUTRAL_VICTORY_TYPE) {
        j["preferredVictoryType"] = preferredVictoryType;
    }

    if (!declaringWar.empty()) {
        j["declaringWar"] = declaringWar;
    }
    if (!attacked.empty()) {
        j["attacked"] = attacked;
    }
    if (!defeated.empty()) {
        j["defeated"] = defeated;
    }
    if (!denounced.empty()) {
        j["denounced"] = denounced;
    }
    if (!neutralDenouncing.empty()) {
        j["neutralDenouncing"] = neutralDenouncing;
    }
    if (!hateDenouncing.empty()) {
        j["hateDenouncing"] = hateDenouncing;
    }
    if (!declaringFriendship.empty()) {
        j["declaringFriendship"] = declaringFriendship;
    }
    if (!acceptingDemand.empty()) {
        j["acceptingDemand"] = acceptingDemand;
    }
    if (!neutralRejectingDemand.empty()) {
        j["neutralRejectingDemand"] = neutralRejectingDemand;
    }
    if (!hateRejectingDemand.empty()) {
        j["hateRejectingDemand"] = hateRejectingDemand;
    }
    if (!introduction.empty()) {
        j["introduction"] = introduction;
    }
    if (!tradeRequest.empty()) {
        j["tradeRequest"] = tradeRequest;
    }
    if (!neutralHello.empty()) {
        j["neutralHello"] = neutralHello;
    }
    if (!hateHello.empty()) {
        j["hateHello"] = hateHello;
    }

    if (!outerColor.empty()) {
        j["outerColor"] = outerColor;
    }
    if (!uniqueName.empty()) {
        j["uniqueName"] = uniqueName;
    }
    if (!uniqueText.empty()) {
        j["uniqueText"] = uniqueText;
    }
    if (innerColor.has_value()) {
        j["innerColor"] = *innerColor;
    }
    if (!startBias.empty()) {
        j["startBias"] = startBias;
    }
    if (personality.has_value()) {
        j["personality"] = *personality;
    }
    if (!startIntroPart1.empty()) {
        j["startIntroPart1"] = startIntroPart1;
    }
    if (!startIntroPart2.empty()) {
        j["startIntroPart2"] = startIntroPart2;
    }
    if (!spyNames.empty()) {
        j["spyNames"] = spyNames;
    }
    if (favoredReligion.has_value()) {
        j["favoredReligion"] = *favoredReligion;
    }
    if (!cities.empty()) {
        j["cities"] = cities;
    }
}

void Nation::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    leaderName.clear();
    style.clear();
    cityStateType.reset();
    preferredVictoryType = NEUTRAL_VICTORY_TYPE;

    declaringWar.clear();
    attacked.clear();
    defeated.clear();
    denounced.clear();
    neutralDenouncing.clear();
    hateDenouncing.clear();
    declaringFriendship.clear();
    acceptingDemand.clear();
    neutralRejectingDemand.clear();
    hateRejectingDemand.clear();
    introduction.clear();
    tradeRequest.clear();
    neutralHello.clear();
    hateHello.clear();

    outerColor.clear();
    uniqueName.clear();
    uniqueText.clear();
    innerColor.reset();
    startBias.clear();
    personality.reset();
    startIntroPart1.clear();
    startIntroPart2.clear();
    spyNames.clear();
    favoredReligion.reset();
    cities.clear();

    // Reset transients to pre-setTransients defaults (matching Nation.kt).
    outerColorObject_ = ImmutableColor(1.0f, 1.0f, 1.0f, 1.0f);
    innerColorObject_ = ImmutableColor(0.0f, 0.0f, 0.0f, 1.0f);
    forestsAndJunglesAreRoads = false;
    ignoreHillMovementCost = false;

    if (!j.is_object()) {
        return;
    }

    readStringField(j, "leaderName", leaderName);
    readStringField(j, "style", style);
    readOptionalStringField(j, "cityStateType", cityStateType);
    readStringField(j, "preferredVictoryType", preferredVictoryType);

    readStringField(j, "declaringWar", declaringWar);
    readStringField(j, "attacked", attacked);
    readStringField(j, "defeated", defeated);
    readStringField(j, "denounced", denounced);
    readStringField(j, "neutralDenouncing", neutralDenouncing);
    readStringField(j, "hateDenouncing", hateDenouncing);
    readStringField(j, "declaringFriendship", declaringFriendship);
    readStringField(j, "acceptingDemand", acceptingDemand);
    readStringField(j, "neutralRejectingDemand", neutralRejectingDemand);
    readStringField(j, "hateRejectingDemand", hateRejectingDemand);
    readStringField(j, "introduction", introduction);
    readStringField(j, "tradeRequest", tradeRequest);
    readStringField(j, "neutralHello", neutralHello);
    readStringField(j, "hateHello", hateHello);

    readIntArrayField(j, "outerColor", outerColor);
    readStringField(j, "uniqueName", uniqueName);
    readStringField(j, "uniqueText", uniqueText);
    if (const auto it = j.find("innerColor"); it != j.end() && it->is_array()) {
        std::vector<int> parsedInner;
        parsedInner.reserve(it->size());
        for (const auto& elem : *it) {
            parsedInner.push_back(parseJsonInt(elem));
        }
        innerColor = std::move(parsedInner);
    }
    readStringArrayField(j, "startBias", startBias);
    readOptionalStringField(j, "personality", personality);
    readStringField(j, "startIntroPart1", startIntroPart1);
    readStringField(j, "startIntroPart2", startIntroPart2);
    readStringArrayField(j, "spyNames", spyNames);
    readOptionalStringField(j, "favoredReligion", favoredReligion);
    readStringArrayField(j, "cities", cities);
}

Nation Nation::fromJson(const nlohmann::json& j) {
    Nation result;
    result.loadFromJson(j);
    return result;
}

void Nation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(nationHooksMutex());
    nationHooksSlot() = std::move(hooks);
}

Nation::RuntimeHooks Nation::getRuntimeHooks() {
    return currentNationHooks();
}

void Nation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(nationHooksMutex());
    nationHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const Nation& nation) {
    j = nation.toJson();
}

void from_json(const nlohmann::json& j, Nation& nation) {
    nation.loadFromJson(j);
}

} // namespace unciv::models::ruleset::nation
