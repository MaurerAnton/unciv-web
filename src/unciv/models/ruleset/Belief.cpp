#include "unciv/models/ruleset/Belief.hpp"

#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models::ruleset {

namespace {

// Mirrors Constants.headingFontSize.
constexpr int kHeadingFontSize = 24;

// Mirrors MultiFilter constants.
constexpr char kAndPrefixChar = '{';
constexpr std::string_view kAndSeparator = "} {";
constexpr char kAndSuffixChar = '}';
constexpr std::string_view kNotPrefix = "non-[";
constexpr char kNotSuffixChar = ']';

bool isMultiFilterAnd(std::string_view input) noexcept {
    return !input.empty() &&
           input.front() == kAndPrefixChar &&
           input.back() == kAndSuffixChar &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == kNotSuffixChar &&
           input.substr(0, kNotPrefix.size()) == kNotPrefix;
}

template <typename FilterFn>
bool evalMultiFilter(std::string_view input, const FilterFn& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (pos <= inner.size()) {
            const std::size_t sep = inner.find(kAndSeparator, pos);
            if (sep == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, sep - pos), filterFunction)) {
                return false;
            }
            pos = sep + kAndSeparator.size();
        }
        return true;
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner =
            input.substr(kNotPrefix.size(), input.size() - kNotPrefix.size() - 1);
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

// --- BeliefType metadata ---

std::size_t beliefTypeIndex(BeliefType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(BELIEF_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid BeliefType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<BeliefTypeMetadata, BELIEF_TYPE_COUNT>& beliefTypeTable() {
    static const std::array<BeliefTypeMetadata, BELIEF_TYPE_COUNT> kTable = {{
        {BeliefType::None, "None", "", false, false},
        {BeliefType::Pantheon, "Pantheon", "#44c6cc", true, false},
        {BeliefType::Founder, "Founder", "#c00000", false, true},
        {BeliefType::Follower, "Follower", "#ccaa44", true, false},
        {BeliefType::Enhancer, "Enhancer", "#72cc45", false, true},
        {BeliefType::Any, "Any", "", false, false}
    }};
    return kTable;
}

const std::unordered_map<std::string, BeliefType>& beliefTypeNameMap() {
    static const std::unordered_map<std::string, BeliefType> kMap = [] {
        std::unordered_map<std::string, BeliefType> map;
        map.reserve(BELIEF_TYPE_COUNT);
        for (const auto& meta : beliefTypeTable()) {
            map.emplace(meta.name, meta.type);
        }
        return map;
    }();
    return kMap;
}

// --- RuntimeHooks storage ---

std::mutex& beliefHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Belief::RuntimeHooks& beliefHooksSlot() {
    static Belief::RuntimeHooks hooks;
    return hooks;
}

Belief::RuntimeHooks currentBeliefHooks() {
    std::lock_guard<std::mutex> lock(beliefHooksMutex());
    return beliefHooksSlot();
}

nlohmann::json makeUniqueFormattedLineJson(const Ruleset* ruleset,
                                           const unique::Unique& unique,
                                           const Belief::RuntimeHooks& hooks) {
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
    return line;
}

} // namespace

// ============================================================================
// BeliefTypeUtil & free helpers
// ============================================================================

const std::array<BeliefType, BELIEF_TYPE_COUNT>& BeliefTypeUtil::entries() {
    static const std::array<BeliefType, BELIEF_TYPE_COUNT> kEntries = {
        BeliefType::None,
        BeliefType::Pantheon,
        BeliefType::Founder,
        BeliefType::Follower,
        BeliefType::Enhancer,
        BeliefType::Any
    };
    return kEntries;
}

const std::array<BeliefType, BELIEF_TYPE_COUNT>& BeliefTypeUtil::values() {
    return entries();
}

const BeliefTypeMetadata& BeliefTypeUtil::metadata(BeliefType type) {
    return beliefTypeTable()[beliefTypeIndex(type)];
}

const std::string& BeliefTypeUtil::name(BeliefType type) {
    return metadata(type).name;
}

const std::string& BeliefTypeUtil::color(BeliefType type) {
    return metadata(type).color;
}

bool BeliefTypeUtil::isFollower(BeliefType type) {
    return metadata(type).isFollower;
}

bool BeliefTypeUtil::isFounder(BeliefType type) {
    return metadata(type).isFounder;
}

int BeliefTypeUtil::ordinal(BeliefType type) {
    return static_cast<int>(beliefTypeIndex(type));
}

BeliefType BeliefTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument("No enum constant unciv::models::ruleset::BeliefType." +
                                    std::string(typeName));
    }
    return *parsed;
}

std::optional<BeliefType> BeliefTypeUtil::safeValueOf(std::string_view typeName) {
    const auto& map = beliefTypeNameMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool BeliefTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& BeliefTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : beliefTypeTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json BeliefTypeUtil::toJson(BeliefType type) {
    return nlohmann::json(name(type));
}

BeliefType BeliefTypeUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for BeliefType");
    }
    return valueOf(j.get<std::string>());
}

const BeliefTypeMetadata& beliefTypeMetadata(BeliefType type) {
    return BeliefTypeUtil::metadata(type);
}

const std::string& beliefTypeName(BeliefType type) {
    return BeliefTypeUtil::name(type);
}

const std::string& beliefTypeColor(BeliefType type) {
    return BeliefTypeUtil::color(type);
}

bool isBeliefTypeFollower(BeliefType type) {
    return BeliefTypeUtil::isFollower(type);
}

bool isBeliefTypeFounder(BeliefType type) {
    return BeliefTypeUtil::isFounder(type);
}

BeliefType beliefTypeValueOf(std::string_view typeName) {
    return BeliefTypeUtil::valueOf(typeName);
}

std::optional<BeliefType> beliefTypeSafeValueOf(std::string_view typeName) {
    return BeliefTypeUtil::safeValueOf(typeName);
}

std::ostream& operator<<(std::ostream& os, BeliefType type) {
    return os << BeliefTypeUtil::name(type);
}

void to_json(nlohmann::json& j, BeliefType type) {
    j = BeliefTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, BeliefType& type) {
    type = BeliefTypeUtil::fromJson(j);
}

// ============================================================================
// Belief
// ============================================================================

Belief::Belief(BeliefType beliefType) : type(beliefType) {}

Belief::Belief(std::string nameValue, BeliefType beliefType)
    : RulesetObject(std::move(nameValue)),
      type(beliefType) {}

unique::UniqueTarget Belief::getUniqueTarget() const {
    return BeliefTypeUtil::isFounder(type)
               ? unique::UniqueTarget::FounderBelief
               : unique::UniqueTarget::FollowerBelief;
}

bool Belief::matchesFilter(std::string_view filter,
                           const unique::GameContext* state,
                           bool multiFilter) const {
    auto matchTerm = [&](std::string_view term) -> bool {
        if (matchesSingleFilter(term, state)) {
            return true;
        }
        if (state != nullptr) {
            return hasTagUnique(term, *state);
        }
        return hasTagUnique(term);
    };

    if (multiFilter) {
        return evalMultiFilter(filter, matchTerm);
    }
    return matchTerm(filter);
}

bool Belief::matchesFilter(std::string_view filter,
                           const unique::GameContext& state,
                           bool multiFilter) const {
    return matchesFilter(filter, &state, multiFilter);
}

bool Belief::matchesSingleFilter(std::string_view filter,
                                 const unique::GameContext* state) const {
    (void)state;
    if (filter == name) {
        return true;
    }
    if (filter == "All" || filter == "all") {
        return true;
    }
    if (filter == BeliefTypeUtil::name(type)) {
        return true;
    }
    return false;
}

bool Belief::matchesSingleFilter(std::string_view filter,
                                 const unique::GameContext& state) const {
    return matchesSingleFilter(filter, &state);
}

std::string Belief::makeLink() const {
    return "Belief/" + name;
}

std::optional<nlohmann::json> Belief::getCivilopediaTextHeader() const {
    nlohmann::json header = nlohmann::json::object();
    header["text"] = name;
    header["icon"] = makeLink();
    header["header"] = 2;
    if (type == BeliefType::None) {
        header["color"] = "#e34a2b";
    }
    return header;
}

BeliefSubCategory Belief::getSubCategory() const {
    return byBeliefType(type);
}

BeliefSubCategory Belief::getSubCategory(const Ruleset& ruleset) const {
    (void)ruleset;
    return byBeliefType(type);
}

int Belief::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

BeliefSubCategory Belief::byBeliefType(BeliefType beliefType) {
    std::optional<std::string> label;
    if (beliefType != BeliefType::None && beliefType != BeliefType::Any) {
        label = BeliefTypeUtil::name(beliefType);
    }
    return BeliefSubCategory{BeliefTypeUtil::ordinal(beliefType), std::move(label)};
}

std::vector<nlohmann::json> Belief::getCivilopediaTextLines(const Ruleset& ruleset) const {
    return buildCivilopediaLinesInternal(false, &ruleset);
}

std::vector<nlohmann::json> Belief::getCivilopediaTextLines(bool withHeader) const {
    return buildCivilopediaLinesInternal(withHeader, nullptr);
}

std::vector<nlohmann::json> Belief::buildCivilopediaLinesInternal(bool withHeader,
                                                                  const Ruleset* ruleset) const {
    std::vector<nlohmann::json> lines;
    const auto hooks = currentBeliefHooks();

    if (withHeader) {
        lines.push_back(nlohmann::json{
            {"text", name},
            {"size", kHeadingFontSize},
            {"centered", true},
            {"link", makeLink()}
        });
        lines.push_back(nlohmann::json::object());
    }

    if (type != BeliefType::None) {
        nlohmann::json typeLine = nlohmann::json::object();
        typeLine["text"] = "{Type}: {" + BeliefTypeUtil::name(type) + "}";
        const std::string& typeColor = BeliefTypeUtil::color(type);
        if (!typeColor.empty()) {
            typeLine["color"] = typeColor;
        }
        if (withHeader) {
            typeLine["centered"] = true;
        }
        lines.push_back(std::move(typeLine));
    }

    // Mirrors addUniques(FormattedLineListBuilder.SeparatorType.None) - no leading spacer.
    for (const unique::Unique& unique : uniqueObjects()) {
        if (unique.isHiddenToUsers()) {
            continue;
        }
        lines.push_back(makeUniqueFormattedLineJson(ruleset, unique, hooks));
    }

    return lines;
}

std::vector<const Belief*> Belief::getBeliefsMatching(std::string_view targetName,
                                                      const Ruleset& ruleset) {
    const auto hooks = currentBeliefHooks();
    if (!hooks.getRulesetBeliefs) {
        return {};
    }
    return getBeliefsMatching(targetName, hooks.getRulesetBeliefs(ruleset), &ruleset);
}

std::vector<const Belief*> Belief::getBeliefsMatching(
    std::string_view targetName,
    const std::vector<const Belief*>& beliefs,
    const Ruleset* ruleset) {
    std::vector<const Belief*> result;
    for (const Belief* belief : beliefs) {
        if (belief == nullptr) {
            continue;
        }
        if (ruleset != nullptr && belief->isHiddenFromCivilopedia(*ruleset)) {
            continue;
        }
        if (belief->hasUniquesMentioning(targetName)) {
            result.push_back(belief);
        }
    }
    return result;
}

std::vector<nlohmann::json> Belief::getCivilopediaTextMatching(std::string_view targetName,
                                                               const Ruleset& ruleset,
                                                               bool withSeeAlso) {
    const std::vector<const Belief*> matchingBeliefs = getBeliefsMatching(targetName, ruleset);
    std::vector<nlohmann::json> lines;
    if (matchingBeliefs.empty()) {
        return lines;
    }
    if (withSeeAlso) {
        lines.push_back(nlohmann::json::object());
        lines.push_back(nlohmann::json{{"text", "{See also}:"}});
    }
    for (const Belief* belief : matchingBeliefs) {
        lines.push_back(nlohmann::json{
            {"text", belief->name},
            {"link", belief->makeLink()},
            {"indent", 1}
        });
    }
    return lines;
}

std::vector<nlohmann::json> Belief::getCivilopediaTextMatching(
    std::string_view targetName,
    const std::vector<const Belief*>& beliefs,
    const Ruleset* ruleset,
    bool withSeeAlso) {
    const std::vector<const Belief*> matchingBeliefs =
        getBeliefsMatching(targetName, beliefs, ruleset);
    std::vector<nlohmann::json> lines;
    if (matchingBeliefs.empty()) {
        return lines;
    }
    if (withSeeAlso) {
        lines.push_back(nlohmann::json::object());
        lines.push_back(nlohmann::json{{"text", "{See also}:"}});
    }
    for (const Belief* belief : matchingBeliefs) {
        lines.push_back(nlohmann::json{
            {"text", belief->name},
            {"link", belief->makeLink()},
            {"indent", 1}
        });
    }
    return lines;
}

Belief Belief::getCivilopediaBeliefsEntry(const Ruleset& ruleset) {
    (void)ruleset;
    return getCivilopediaBeliefsEntry();
}

Belief Belief::getCivilopediaBeliefsEntry() {
    Belief entry;
    entry.name = "Beliefs";
    entry.civilopediaText = {
        nlohmann::json{
            {"text",
             "There are four types of beliefs: Pantheon, Founder, Follower and Enhancer beliefs."}
        },
        nlohmann::json{
            {"text",
             "Pantheon and Follower beliefs apply to each city following your religion, "
             "while Founder and Enhancer beliefs only apply to the founder of a religion."}
        }
    };
    return entry;
}

Belief Belief::getCivilopediaReligionEntry(const Ruleset& ruleset) {
    const auto hooks = currentBeliefHooks();
    std::vector<std::string> religions =
        hooks.getRulesetReligions ? hooks.getRulesetReligions(ruleset) : std::vector<std::string>{};
    return getCivilopediaReligionEntry(religions);
}

Belief Belief::getCivilopediaReligionEntry(const std::vector<std::string>& religions) {
    const auto hooks = currentBeliefHooks();
    std::vector<std::string> sortedReligions = religions;

    std::optional<metadata::LocaleCollator> collator;
    if (!hooks.compareLocaleStrings) {
        if (hooks.getGameSettings) {
            if (metadata::GameSettings* settings = hooks.getGameSettings(); settings != nullptr) {
                collator = settings->getCollatorFromLocale();
            }
        }
        if (!collator.has_value()) {
            collator.emplace();
        }
    }

    std::stable_sort(
        sortedReligions.begin(),
        sortedReligions.end(),
        [&](const std::string& lhs, const std::string& rhs) {
            const std::string lhsTr = translations::tr(lhs, true);
            const std::string rhsTr = translations::tr(rhs, true);
            if (hooks.compareLocaleStrings) {
                return hooks.compareLocaleStrings(lhsTr, rhsTr);
            }
            return collator->compare(lhsTr, rhsTr) < 0;
        });

    Belief entry;
    entry.name = "Religions";
    entry.civilopediaText.reserve(sortedReligions.size());
    for (const std::string& religionName : sortedReligions) {
        entry.civilopediaText.push_back(nlohmann::json{
            {"text", religionName},
            {"icon", "Belief/" + religionName}
        });
    }
    return entry;
}

Belief Belief::clone() const {
    return Belief(*this);
}

bool Belief::equals(const Belief& other) const {
    return equalsRulesetObject(other) && type == other.type;
}

nlohmann::json Belief::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Belief::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (type != BeliefType::None) {
        j["type"] = BeliefTypeUtil::name(type);
    }
}

void Belief::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    type = BeliefType::None;

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("type"); it != j.end() && it->is_string()) {
        type = BeliefTypeUtil::valueOf(it->get<std::string>());
    }
}

Belief Belief::fromJson(const nlohmann::json& j) {
    Belief result;
    result.loadFromJson(j);
    return result;
}

void Belief::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(beliefHooksMutex());
    beliefHooksSlot() = std::move(hooks);
}

Belief::RuntimeHooks Belief::getRuntimeHooks() {
    return currentBeliefHooks();
}

void Belief::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(beliefHooksMutex());
    beliefHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const Belief& belief) {
    j = belief.toJson();
}

void from_json(const nlohmann::json& j, Belief& belief) {
    belief.loadFromJson(j);
}

} // namespace unciv::models::ruleset
