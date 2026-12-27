#include "unciv/models/ruleset/unique/Unique.hpp"

#include "unciv/models/Counter.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/Randomness.hpp"

#include <algorithm>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::unique {

struct Unique::ModifiersMapStorage {
    gdx::OrderedMap<UniqueType, std::vector<Unique>> map;
};

namespace {

constexpr const char* kCityStatesName = "City-States";
constexpr const char* kUniqueOrDelimiter = "\" OR \"";

std::mutex& uniqueRuntimeHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Unique::RuntimeHooks& uniqueRuntimeHooksSlot() {
    static Unique::RuntimeHooks hooks;
    return hooks;
}

Unique::RuntimeHooks currentUniqueRuntimeHooks() {
    std::lock_guard<std::mutex> lock(uniqueRuntimeHooksMutex());
    return uniqueRuntimeHooksSlot();
}

const std::vector<Unique>& emptyModifiersList() {
    static const std::vector<Unique> kEmpty;
    return kEmpty;
}

const gdx::OrderedMap<UniqueType, std::vector<Unique>>& emptyModifiersMap() {
    static const gdx::OrderedMap<UniqueType, std::vector<Unique>> kEmpty;
    return kEmpty;
}

std::string defaultGlobalUniqueSourceDescription(const Unique& unique) {
    if (unique.modifiers.empty()) {
        return "Global Effect";
    }
    if (!unique.modifiers.front().type.has_value()) {
        return "Global Effect";
    }
    switch (*unique.modifiers.front().type) {
        case UniqueType::ConditionalGoldenAge:
            return "Golden Age";
        case UniqueType::ConditionalHappy:
            return "Happiness";
        case UniqueType::ConditionalWLTKD:
            return "We Love The King Day";
        default:
            return "Global Effect";
    }
}

bool parameterPositionAcceptsNumber(const std::optional<UniqueType>& type, std::size_t index) {
    if (!type.has_value()) {
        return true;
    }
    const auto& paramTypeNames = UniqueTypeUtil::parameterTypeNames(*type);
    if (index >= paramTypeNames.size()) {
        return false;
    }
    return gdx::contains(paramTypeNames[index], std::string("amount"));
}

float parseFloatStrict(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float parameter: " + std::string(text));
    }
    return *parsed;
}

} // namespace

void Unique::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(uniqueRuntimeHooksMutex());
    uniqueRuntimeHooksSlot() = std::move(hooks);
}

Unique::RuntimeHooks Unique::getRuntimeHooks() {
    return currentUniqueRuntimeHooks();
}

void Unique::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(uniqueRuntimeHooksMutex());
    uniqueRuntimeHooksSlot() = RuntimeHooks{};
}

Unique::Unique() {
    initializeFromText();
}

Unique::Unique(std::string textValue,
               std::optional<UniqueTarget> sourceType,
               std::optional<std::string> sourceName)
    : text(std::move(textValue)),
      sourceObjectType(sourceType),
      sourceObjectName(std::move(sourceName)) {
    initializeFromText();
}

Unique::Unique(const Unique& other) = default;
Unique& Unique::operator=(const Unique& other) = default;
Unique::Unique(Unique&& other) noexcept = default;
Unique& Unique::operator=(Unique&& other) noexcept = default;
Unique::~Unique() = default;

void Unique::initializeFromText() {
    placeholderText = translations::getPlaceholderText(text);
    params = translations::getPlaceholderParameters(text);
    type = UniqueTypeUtil::fromPlaceholderText(placeholderText);
    if (!type.has_value()) {
        deprecatedType = DeprecatedUniqueTypeUtil::fromPlaceholderText(placeholderText);
    } else {
        deprecatedType.reset();
    }

    const std::vector<std::string> modifierTexts = translations::getModifierTexts(text);
    modifiers.clear();
    modifiers.reserve(modifierTexts.size());
    for (const std::string& modText : modifierTexts) {
        modifiers.emplace_back(modText);
    }

    if (!modifiers.empty()) {
        auto storage = std::make_shared<ModifiersMapStorage>();
        for (const Unique& mod : modifiers) {
            if (mod.type.has_value()) {
                storage->map[*mod.type].push_back(mod);
            }
        }
        if (!storage->map.empty()) {
            modifiersMapStorage_ = std::move(storage);
        } else {
            modifiersMapStorage_.reset();
        }
    } else {
        modifiersMapStorage_.reset();
    }

    isTimedTriggerable = hasModifier(UniqueType::ConditionalTimedUnique);

    isTriggerable = false;
    if (type.has_value()) {
        if (isTimedTriggerable) {
            isTriggerable = true;
        } else {
            const UniqueTargetSet& targets = UniqueTypeUtil::targetTypes(*type);
            for (UniqueTarget target : targets) {
                if (UniqueTargetUtil::canAcceptUniqueTarget(target, UniqueTarget::Triggerable) ||
                    UniqueTargetUtil::canAcceptUniqueTarget(target, UniqueTarget::UnitTriggerable)) {
                    isTriggerable = true;
                    break;
                }
            }
        }
    }

    allParams = params;
    for (const Unique& mod : modifiers) {
        allParams.insert(allParams.end(), mod.params.begin(), mod.params.end());
    }

    isLocalEffect = gdx::contains(params, std::string("in this city")) ||
                    hasModifier(UniqueType::ConditionalInThisCity);

    isOtherModifierType = false;
    if (type.has_value()) {
        const UniqueTargetSet& targets = UniqueTypeUtil::targetTypes(*type);
        for (UniqueTarget target : targets) {
            if (UniqueTargetUtil::modifierType(target) == ModifierType::Other) {
                isOtherModifierType = true;
                break;
            }
        }
    }

    statsCache_.reset();
}

const stats::Stats& Unique::stats() const {
    if (!statsCache_.has_value()) {
        const std::string* firstStatParam = nullptr;
        for (const std::string& param : params) {
            if (stats::Stats::isStats(param)) {
                firstStatParam = &param;
                break;
            }
        }
        if (firstStatParam == nullptr) {
            statsCache_.emplace();
        } else {
            statsCache_.emplace(stats::Stats::parse(*firstStatParam));
        }
    }
    return *statsCache_;
}

bool Unique::hasFlag(UniqueFlag flag) const {
    if (type.has_value() && UniqueTypeUtil::hasFlag(*type, flag)) {
        return true;
    }
    if (deprecatedType.has_value() &&
        DeprecatedUniqueTypeUtil::hasFlagName(*deprecatedType, UniqueFlagUtil::name(flag))) {
        return true;
    }
    return false;
}

bool Unique::isHiddenToUsers() const {
    return hasFlag(UniqueFlag::HiddenToUsers) || hasModifier(UniqueType::ModifierHiddenFromUsers);
}

const std::vector<Unique>& Unique::getModifiers(UniqueType modifierType) const {
    if (!modifiersMapStorage_) {
        return emptyModifiersList();
    }
    const auto* list = modifiersMapStorage_->map.getPtr(modifierType);
    return list != nullptr ? *list : emptyModifiersList();
}

const gdx::OrderedMap<UniqueType, std::vector<Unique>>& Unique::getModifiersMap() const {
    if (!modifiersMapStorage_) {
        return emptyModifiersMap();
    }
    return modifiersMapStorage_->map;
}

bool Unique::hasModifier(UniqueType modifierType) const {
    return modifiersMapStorage_ && modifiersMapStorage_->map.contains(modifierType);
}

bool Unique::isModifiedByGameSpeed() const {
    return hasModifier(UniqueType::ModifiedByGameSpeed);
}

bool Unique::isModifiedByGameProgress() const {
    return hasModifier(UniqueType::ModifiedByGameProgress);
}

float Unique::getGameProgressModifier(const logic::civilization::Civilization& civ) const {
    const auto hooks = currentUniqueRuntimeHooks();
    const float gameProgress =
        hooks.getCivGameProgress ? hooks.getCivGameProgress(civ).value_or(0.0f) : 0.0f;
    return getGameProgressModifier(gameProgress);
}

float Unique::getGameProgressModifier(float gameProgress) const {
    float modifier = 1.0f;
    for (const Unique& unique : getModifiers(UniqueType::ModifiedByGameProgress)) {
        if (unique.params.empty()) {
            continue;
        }
        // Mod creators likely expect this to stack multiplicatively, otherwise they would use a single modifier.
        modifier *= 1.0f + (parseFloatStrict(unique.params[0]) / 100.0f - 1.0f) * gameProgress;
    }
    return modifier;
}

float Unique::getGameProgressModifier(std::size_t researchedTechCount,
                                      std::size_t totalTechCount,
                                      std::size_t adoptedPolicyCount,
                                      std::size_t totalPolicyCount) const {
    const float techComplete =
        totalTechCount > 0
            ? static_cast<float>(researchedTechCount) / static_cast<float>(totalTechCount)
            : 0.0f;
    const float policyComplete =
        totalPolicyCount > 0
            ? static_cast<float>(adoptedPolicyCount) / static_cast<float>(totalPolicyCount)
            : 0.0f;
    return getGameProgressModifier(std::max(techComplete, policyComplete));
}

bool Unique::hasTriggerConditional() const {
    if (modifiers.empty()) {
        return false;
    }
    for (const Unique& conditional : modifiers) {
        if (!conditional.type.has_value()) {
            continue;
        }
        const UniqueTargetSet& targets = UniqueTypeUtil::targetTypes(*conditional.type);
        for (UniqueTarget target : targets) {
            if (UniqueTargetUtil::canAcceptUniqueTarget(target, UniqueTarget::TriggerCondition) ||
                UniqueTargetUtil::canAcceptUniqueTarget(target, UniqueTarget::UnitActionModifier) ||
                UniqueTargetUtil::canAcceptUniqueTarget(target, UniqueTarget::UnitTriggerCondition)) {
                return true;
            }
        }
    }
    return false;
}

bool Unique::evaluateConditional(const Unique* unique,
                                 const Unique& conditional,
                                 const GameContext& state) {
    const auto hooks = currentUniqueRuntimeHooks();
    if (hooks.conditionalApplies) {
        return hooks.conditionalApplies(unique, conditional, state);
    }
    // Without Conditionals linked, non-filtering modifiers (e.g. HiddenFromUsers, ForEvery*)
    // always apply, matching Conditionals.kt's leading `if (conditional.isOtherModifierType) return true`.
    return conditional.isOtherModifierType;
}

bool Unique::conditionalsApply(const GameContext& state) const {
    const auto hooks = currentUniqueRuntimeHooks();
    bool result = true;
    auto evaluate = [&]() {
        if (state.ignoreConditionals) {
            result = true;
            return;
        }
        // Always allow Timed conditional uniques. They are managed elsewhere.
        if (isTimedTriggerable) {
            result = true;
            return;
        }
        if (modifiers.empty()) {
            result = true;
            return;
        }
        for (const Unique& modifier : modifiers) {
            const bool applies = hooks.conditionalApplies
                                     ? hooks.conditionalApplies(this, modifier, state)
                                     : modifier.isOtherModifierType;
            if (!applies) {
                result = false;
                return;
            }
        }
        result = true;
    };

    if (hooks.timeThis) {
        hooks.timeThis("Unique.conditionalsApply", evaluate);
    } else {
        evaluate();
    }
    return result;
}

int Unique::getUniqueMultiplier(const GameContext& gameContext) const {
    if (gameContext == GameContext::ignoreMultiplicationForCaching()) {
        return 1;
    }

    const auto hooks = currentUniqueRuntimeHooks();
    auto resolveCountable = [&](std::string_view param) -> std::optional<int> {
        if (hooks.getCountableAmount) {
            return hooks.getCountableAmount(param, gameContext);
        }
        return gdx::str::toIntOrNull(param);
    };

    int amount = 1;

    const auto& forEveryModifiers = getModifiers(UniqueType::ForEveryCountable);
    for (const Unique& conditional : forEveryModifiers) {
        // Multiple multipliers DO multiply.
        const int multiplier =
            conditional.params.empty() ? 0 : resolveCountable(conditional.params[0]).value_or(0);
        amount *= multiplier;
    }

    const auto& forEveryAmountModifiers = getModifiers(UniqueType::ForEveryAmountCountable);
    for (const Unique& conditional : forEveryAmountModifiers) {
        // Multiple multipliers DO multiply.
        if (conditional.params.size() < 2) {
            amount = 0;
            continue;
        }
        const int multiplier = resolveCountable(conditional.params[1]).value_or(0);
        const auto perEveryOpt = gdx::str::toIntOrNull(conditional.params[0]);
        if (!perEveryOpt.has_value()) {
            throw std::invalid_argument("Invalid integer parameter: " + conditional.params[0]);
        }
        const int perEvery = *perEveryOpt;
        if (perEvery == 0) {
            amount = 0;
            continue;
        }
        amount *= multiplier / perEvery;
    }

    if (logic::map::tile::Tile* tile = gameContext.relevantTile(); tile != nullptr) {
        const auto& forEveryAdjacentTileModifiers = getModifiers(UniqueType::ForEveryAdjacentTile);
        for (const Unique& conditional : forEveryAdjacentTileModifiers) {
            if (conditional.params.empty() || !hooks.countAdjacentTilesMatchingFilter) {
                amount = 0;
                continue;
            }
            const int multiplier =
                hooks.countAdjacentTilesMatchingFilter(*tile, conditional.params[0]);
            amount *= multiplier;
        }
    }

    return std::max(amount, 0);
}

std::vector<const Unique*> Unique::getMultiplied(const GameContext& gameContext) const {
    const int multiplier = getUniqueMultiplier(gameContext);
    return std::vector<const Unique*>(static_cast<std::size_t>(multiplier), this);
}

std::optional<DeprecationAnnotation> Unique::getDeprecationAnnotation() const {
    if (type.has_value()) {
        if (const auto& ann = UniqueTypeUtil::getDeprecationAnnotation(*type); ann.has_value()) {
            return ann;
        }
    }
    if (deprecatedType.has_value()) {
        if (const auto depAnn = DeprecatedUniqueTypeUtil::getDeprecationAnnotation(*deprecatedType);
            depAnn.has_value()) {
            DeprecationAnnotation converted;
            converted.message = depAnn->message;
            converted.replaceWith.expression = depAnn->replaceWith.expression;
            switch (depAnn->level) {
                case DeprecatedUniqueAnnotation::Level::Warning:
                    converted.level = DeprecationLevel::Warning;
                    break;
                case DeprecatedUniqueAnnotation::Level::Error:
                    converted.level = DeprecationLevel::Error;
                    break;
                case DeprecatedUniqueAnnotation::Level::Hidden:
                    converted.level = DeprecationLevel::Hidden;
                    break;
            }
            return converted;
        }
    }
    return std::nullopt;
}

std::string Unique::getSourceNameForUser() const {
    if (!sourceObjectType.has_value()) {
        return "";
    }
    switch (*sourceObjectType) {
        case UniqueTarget::Global: {
            const auto hooks = currentUniqueRuntimeHooks();
            if (hooks.getGlobalUniqueSourceDescription) {
                return hooks.getGlobalUniqueSourceDescription(*this);
            }
            return defaultGlobalUniqueSourceDescription(*this);
        }
        case UniqueTarget::Wonder:
            return "Wonders";
        case UniqueTarget::InternationalProject:
            return "International Projects";
        case UniqueTarget::Building:
            return "Buildings";
        case UniqueTarget::Policy:
            return "Policies";
        case UniqueTarget::CityState:
            return kCityStatesName;
        default:
            return UniqueTargetUtil::name(*sourceObjectType);
    }
}

int Unique::getNthIndex(std::string_view target, const std::vector<std::string>& list, int n) {
    int count = 0;
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (list[i] == target) {
            if (count == n) {
                return static_cast<int>(i);
            }
            count += 1;
        }
    }
    return -1;
}

std::string Unique::getReplacementText(const Ruleset& ruleset) const {
    const auto hooks = currentUniqueRuntimeHooks();
    auto validator = [&ruleset, &hooks](const Unique& candidate) -> bool {
        if (hooks.hasNoValidationErrors) {
            return hooks.hasNoValidationErrors(ruleset, candidate);
        }
        return false;
    };
    return getReplacementText(validator);
}

std::string Unique::getReplacementText(
    const std::function<bool(const Unique&)>& isValidUnique) const {
    const auto deprecationAnnotation = getDeprecationAnnotation();
    if (!deprecationAnnotation.has_value()) {
        return "";
    }
    if (!type.has_value() && !deprecatedType.has_value()) {
        return "";
    }

    const std::string& replacementUniqueText = deprecationAnnotation->replaceWith.expression;
    const std::string& deprecatedSourceText =
        type.has_value() ? UniqueTypeUtil::text(*type)
                         : DeprecatedUniqueTypeUtil::text(*deprecatedType);
    const std::vector<std::string> deprecatedUniquePlaceholders =
        translations::getPlaceholderParameters(deprecatedSourceText);
    const std::vector<std::string> possibleUniques =
        gdx::str::split(replacementUniqueText, kUniqueOrDelimiter);

    // Here, for once, we DO want the conditional placeholder parameters together with the regular ones,
    // so we cheat the conditional detector by replacing '<' with ' '.
    // Note this is only done for the replacement, not the deprecated unique, thus parameters of
    // conditionals on the deprecated unique are ignored.

    std::vector<std::string> finalPossibleUniques;
    finalPossibleUniques.reserve(possibleUniques.size());

    for (const std::string& possibleUnique : possibleUniques) {
        std::string resultingUnique = possibleUnique;
        std::string cheatedPossibleUnique = possibleUnique;
        std::replace(cheatedPossibleUnique.begin(), cheatedPossibleUnique.end(), '<', ' ');

        Counter<std::string> timesParameterWasSeen;
        for (const std::string& parameter :
             translations::getPlaceholderParameters(cheatedPossibleUnique)) {
            const bool parameterHasSign =
                !parameter.empty() && (parameter[0] == '-' || parameter[0] == '+');
            const std::string parameterUnsigned =
                parameterHasSign ? parameter.substr(1) : parameter;
            const int timesSeen = timesParameterWasSeen[parameterUnsigned];

            // When deprecating a unique like "from [amount] to [amount]", replace the first [amount]
            // in the 'replaceWith' with the first [amount] in the unique, the second with the second, etc.
            const int parameterNumberInDeprecatedUnique =
                getNthIndex(parameterUnsigned, deprecatedUniquePlaceholders, timesSeen);

            if (parameterNumberInDeprecatedUnique < 0 ||
                static_cast<std::size_t>(parameterNumberInDeprecatedUnique) >= params.size()) {
                continue;
            }
            const auto paramIdx = static_cast<std::size_t>(parameterNumberInDeprecatedUnique);
            timesParameterWasSeen.add(parameterUnsigned, 1);

            const std::size_t positionInDeprecatedUnique =
                deprecatedSourceText.find("[" + parameterUnsigned + "]");
            std::string replacementText = params[paramIdx];

            if (!type.has_value() || parameterPositionAcceptsNumber(type, paramIdx)) {
                // Looks for a sign just before [amount] and detects replacing "-[-33]" with "[+33]"
                // and similar situations.
                const bool deprecatedHadPlusSign =
                    positionInDeprecatedUnique != std::string::npos &&
                    positionInDeprecatedUnique > 0 &&
                    deprecatedSourceText[positionInDeprecatedUnique - 1] == '+';
                const bool deprecatedHadMinusSign =
                    positionInDeprecatedUnique != std::string::npos &&
                    positionInDeprecatedUnique > 0 &&
                    deprecatedSourceText[positionInDeprecatedUnique - 1] == '-';
                const bool deprecatedHadSign = deprecatedHadPlusSign || deprecatedHadMinusSign;

                const std::size_t positionInNewUnique =
                    possibleUnique.find("[" + parameter + "]");
                const bool newHasMinusSign =
                    positionInNewUnique != std::string::npos &&
                    positionInNewUnique > 0 &&
                    possibleUnique[positionInNewUnique - 1] == '-';

                const bool replacementHasMinusSign =
                    !replacementText.empty() && replacementText[0] == '-';
                const bool replacementHasPlusSign =
                    !replacementText.empty() && replacementText[0] == '+';
                const bool replacementIsSigned = replacementHasPlusSign || replacementHasMinusSign;
                const std::string replacementTextUnsigned =
                    replacementIsSigned ? replacementText.substr(1) : replacementText;

                const bool replacementShouldBeNegative =
                    (deprecatedHadMinusSign == newHasMinusSign)
                        ? replacementHasMinusSign
                        : !replacementHasMinusSign;
                const bool replacementShouldBeSigned =
                    (deprecatedHadSign && !newHasMinusSign) || parameterHasSign;

                if (!(deprecatedHadSign || newHasMinusSign || replacementIsSigned)) {
                    // Keep replacementText as-is
                } else if (replacementShouldBeNegative) {
                    replacementText = "-" + replacementTextUnsigned;
                } else if (replacementShouldBeSigned) {
                    replacementText = "+" + replacementTextUnsigned;
                } else {
                    replacementText = replacementTextUnsigned;
                }
            }

            resultingUnique = gdx::str::replaceFirst(
                resultingUnique, "[" + parameter + "]", "[" + replacementText + "]");
        }
        finalPossibleUniques.push_back(std::move(resultingUnique));
    }

    if (finalPossibleUniques.size() == 1) {
        return finalPossibleUniques.front();
    }

    // Filter out possible replacements that are obviously wrong
    std::vector<std::string> uniquesWithNoErrors;
    if (isValidUnique) {
        for (const std::string& candidateText : finalPossibleUniques) {
            const Unique candidate(candidateText);
            if (isValidUnique(candidate)) {
                uniquesWithNoErrors.push_back(candidateText);
            }
        }
    }
    if (uniquesWithNoErrors.size() == 1) {
        return uniquesWithNoErrors.front();
    }

    const std::vector<std::string>& uniquesToUnify =
        uniquesWithNoErrors.empty() ? possibleUniques : uniquesWithNoErrors;
    return gdx::str::join(uniquesToUnify, "\", \"");
}

std::string Unique::toString() const {
    if (!type.has_value()) {
        return "\"" + text + "\"";
    }
    return UniqueTypeUtil::toString(*type) + " (\"" + text + "\")";
}

std::string Unique::getDisplayText() const {
    const bool noneHidden = std::none_of(
        modifiers.begin(), modifiers.end(),
        [](const Unique& modifier) { return modifier.isHiddenToUsers(); });
    if (noneHidden) {
        return text;
    }

    const bool allHidden = std::all_of(
        modifiers.begin(), modifiers.end(),
        [](const Unique& modifier) { return modifier.isHiddenToUsers(); });
    if (allHidden) {
        return translations::removeConditionals(text);
    }

    std::string result = translations::removeConditionals(text);
    for (const Unique& modifier : modifiers) {
        if (!modifier.isHiddenToUsers()) {
            result += " <";
            result += modifier.text;
            result += '>';
        }
    }
    return result;
}

bool Unique::operator==(const Unique& other) const {
    return text == other.text &&
           sourceObjectType == other.sourceObjectType &&
           sourceObjectName == other.sourceObjectName;
}

std::int32_t Unique::hashCode() const {
    const std::int32_t textHash = GameContext::javaStringHashCode(text);
    const std::int32_t typeHash =
        sourceObjectType.has_value() ? static_cast<std::int32_t>(*sourceObjectType) + 1 : 0;
    const std::int32_t nameHash =
        sourceObjectName.has_value() ? GameContext::javaStringHashCode(*sourceObjectName) : 0;
    return utils::hashOf(textHash, typeHash, nameHash);
}

nlohmann::json Unique::toJson() const {
    if (!sourceObjectType.has_value() && !sourceObjectName.has_value()) {
        return nlohmann::json(text);
    }
    nlohmann::json j = nlohmann::json::object();
    j["text"] = text;
    if (sourceObjectType.has_value()) {
        j["sourceObjectType"] = UniqueTargetUtil::name(*sourceObjectType);
    }
    if (sourceObjectName.has_value()) {
        j["sourceObjectName"] = *sourceObjectName;
    }
    return j;
}

Unique Unique::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return Unique(j.get<std::string>());
    }
    if (!j.is_object()) {
        return Unique();
    }

    std::string parsedText;
    if (const auto it = j.find("text"); it != j.end() && it->is_string()) {
        parsedText = it->get<std::string>();
    }

    std::optional<UniqueTarget> parsedTarget;
    if (const auto it = j.find("sourceObjectType"); it != j.end() && !it->is_null()) {
        if (it->is_string()) {
            parsedTarget = UniqueTargetUtil::safeValueOf(it->get<std::string>());
        } else if (it->is_number_integer()) {
            const int raw = it->get<int>();
            if (raw >= 0 && raw < static_cast<int>(UNIQUE_TARGET_COUNT)) {
                parsedTarget = static_cast<UniqueTarget>(raw);
            }
        }
    }

    std::optional<std::string> parsedSourceName;
    if (const auto it = j.find("sourceObjectName"); it != j.end() && it->is_string()) {
        parsedSourceName = it->get<std::string>();
    }

    return Unique(std::move(parsedText), parsedTarget, std::move(parsedSourceName));
}

std::ostream& operator<<(std::ostream& os, const Unique& unique) {
    return os << unique.toString();
}

void to_json(nlohmann::json& j, const Unique& unique) {
    j = unique.toJson();
}

void from_json(const nlohmann::json& j, Unique& unique) {
    unique = Unique::fromJson(j);
}

} // namespace unciv::models::ruleset::unique
