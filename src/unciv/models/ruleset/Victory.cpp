#include "unciv/models/ruleset/Victory.hpp"

#include "unciv/models/ruleset/unique/Countables.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::models::ruleset {

namespace {

// Mirrors Constants.unknownNationName and Constants.unknownCityName from com.unciv.Constants.
constexpr const char* kUnknownNationName = "???";
constexpr const char* kUnknownCityName = "???";

std::mutex& victoryHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Victory::RuntimeHooks& victoryHooksSlot() {
    static Victory::RuntimeHooks hooks;
    return hooks;
}

Victory::RuntimeHooks currentVictoryHooks() {
    std::lock_guard<std::mutex> lock(victoryHooksMutex());
    return victoryHooksSlot();
}

std::mutex& milestoneHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Milestone::RuntimeHooks& milestoneHooksSlot() {
    static Milestone::RuntimeHooks hooks;
    return hooks;
}

Milestone::RuntimeHooks currentMilestoneHooks() {
    std::lock_guard<std::mutex> lock(milestoneHooksMutex());
    return milestoneHooksSlot();
}

std::size_t milestoneTypeIndex(MilestoneType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(MILESTONE_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid MilestoneType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<MilestoneTypeMetadata, MILESTONE_TYPE_COUNT>& milestoneTypeMetadataTable() {
    static const std::array<MilestoneTypeMetadata, MILESTONE_TYPE_COUNT> kTable = [] {
        auto makeEntry = [](MilestoneType type, const char* name, const char* text) {
            return MilestoneTypeMetadata{
                type,
                name,
                text,
                translations::getPlaceholderText(text)
            };
        };
        return std::array<MilestoneTypeMetadata, MILESTONE_TYPE_COUNT>{{
            makeEntry(MilestoneType::BuiltBuilding, "BuiltBuilding", "Build [building]"),
            makeEntry(MilestoneType::BuildingBuiltGlobally,
                      "BuildingBuiltGlobally",
                      "Anyone should build [building]"),
            makeEntry(MilestoneType::AddedSSPartsInCapital,
                      "AddedSSPartsInCapital",
                      "Add all [comment] in capital"),
            makeEntry(MilestoneType::DestroyAllPlayers,
                      "DestroyAllPlayers",
                      "Destroy all players"),
            makeEntry(MilestoneType::CaptureAllCapitals,
                      "CaptureAllCapitals",
                      "Capture all capitals"),
            makeEntry(MilestoneType::CompletePolicyBranches,
                      "CompletePolicyBranches",
                      "Complete [amount] Policy branches"),
            makeEntry(MilestoneType::WorldReligion,
                      "WorldReligion",
                      "Become the world religion"),
            makeEntry(MilestoneType::WinDiplomaticVote,
                      "WinDiplomaticVote",
                      "Win diplomatic vote"),
            makeEntry(MilestoneType::ScoreAfterTimeOut,
                      "ScoreAfterTimeOut",
                      "Have highest score after max turns"),
            makeEntry(MilestoneType::MoreCountableThanEachPlayer,
                      "MoreCountableThanEachPlayer",
                      "Have more [countable] than each player's [countable]"),
            makeEntry(MilestoneType::HaveCountable,
                      "HaveCountable",
                      "Have at least [amount] [countable]")
        }};
    }();
    return kTable;
}

const std::unordered_map<std::string, MilestoneType>& milestoneTypeNameMap() {
    static const std::unordered_map<std::string, MilestoneType> kMap = [] {
        std::unordered_map<std::string, MilestoneType> map;
        map.reserve(MILESTONE_TYPE_COUNT);
        for (const auto& meta : milestoneTypeMetadataTable()) {
            map.emplace(meta.name, meta.type);
        }
        return map;
    }();
    return kMap;
}

std::size_t completionStatusIndex(Victory::CompletionStatus status) {
    const int raw = static_cast<int>(status);
    if (raw < 0 || raw >= static_cast<int>(Victory::COMPLETION_STATUS_COUNT)) {
        throw std::invalid_argument("Invalid Victory::CompletionStatus enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, Victory::COMPLETION_STATUS_COUNT>& completionStatusNamesTable() {
    static const std::array<std::string, Victory::COMPLETION_STATUS_COUNT> kNames = {
        "Completed",
        "Partially",
        "Incomplete"
    };
    return kNames;
}

const std::unordered_map<std::string, Victory::CompletionStatus>& completionStatusNameMap() {
    static const std::unordered_map<std::string, Victory::CompletionStatus> kMap = {
        {"Completed", Victory::CompletionStatus::Completed},
        {"Partially", Victory::CompletionStatus::Partially},
        {"Incomplete", Victory::CompletionStatus::Incomplete}
    };
    return kMap;
}

std::size_t focusIndex(Victory::Focus focus) {
    const int raw = static_cast<int>(focus);
    if (raw < 0 || raw >= static_cast<int>(Victory::FOCUS_COUNT)) {
        throw std::invalid_argument("Invalid Victory::Focus enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, Victory::FOCUS_COUNT>& focusNamesTable() {
    static const std::array<std::string, Victory::FOCUS_COUNT> kNames = {
        "Production",
        "Gold",
        "Culture",
        "Science",
        "Faith",
        "Military",
        "CityStates",
        "Score"
    };
    return kNames;
}

const std::unordered_map<std::string, Victory::Focus>& focusNameMap() {
    static const std::unordered_map<std::string, Victory::Focus> kMap = {
        {"Production", Victory::Focus::Production},
        {"Gold", Victory::Focus::Gold},
        {"Culture", Victory::Focus::Culture},
        {"Science", Victory::Focus::Science},
        {"Faith", Victory::Focus::Faith},
        {"Military", Victory::Focus::Military},
        {"CityStates", Victory::Focus::CityStates},
        {"Score", Victory::Focus::Score}
    };
    return kMap;
}

nlohmann::json makeUniqueFormattedLineJson(const Ruleset& ruleset,
                                           const unique::Unique& unique,
                                           const Victory::RuntimeHooks& hooks) {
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

// ============================================================================
// Milestone runtime hook fallback helpers
// ============================================================================

const logic::GameInfo* queryCivGameInfo(const Milestone::RuntimeHooks& hooks,
                                        const logic::civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* queryGameInfoRuleset(const Milestone::RuntimeHooks& hooks,
                                    const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    const auto countableHooks = unique::CountablesUtil::getRuntimeHooks();
    if (countableHooks.getGameInfoRuleset) {
        return countableHooks.getGameInfoRuleset(gameInfo);
    }
    return nullptr;
}

std::vector<const logic::civilization::Civilization*> queryGameInfoCivilizations(
    const Milestone::RuntimeHooks& hooks,
    const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(gameInfo);
    }
    const auto countableHooks = unique::CountablesUtil::getRuntimeHooks();
    if (countableHooks.getGameInfoCivilizations) {
        return countableHooks.getGameInfoCivilizations(gameInfo);
    }
    return {};
}

bool queryIsCivMajor(const Milestone::RuntimeHooks& hooks,
                     const logic::civilization::Civilization& civ) {
    return hooks.isCivMajor ? hooks.isCivMajor(civ) : false;
}

bool queryIsCivDefeated(const Milestone::RuntimeHooks& hooks,
                        const logic::civilization::Civilization& civ) {
    if (hooks.isCivDefeated) {
        return hooks.isCivDefeated(civ);
    }
    if (hooks.isCivAlive) {
        return !hooks.isCivAlive(civ);
    }
    const auto countableHooks = unique::CountablesUtil::getRuntimeHooks();
    if (countableHooks.isCivAlive) {
        return !countableHooks.isCivAlive(civ);
    }
    return false;
}

bool queryIsCivAlive(const Milestone::RuntimeHooks& hooks,
                     const logic::civilization::Civilization& civ) {
    if (hooks.isCivAlive) {
        return hooks.isCivAlive(civ);
    }
    if (hooks.isCivDefeated) {
        return !hooks.isCivDefeated(civ);
    }
    const auto countableHooks = unique::CountablesUtil::getRuntimeHooks();
    if (countableHooks.isCivAlive) {
        return countableHooks.isCivAlive(civ);
    }
    return false;
}

std::vector<const logic::civilization::Civilization*> queryGameInfoAliveMajorCivs(
    const Milestone::RuntimeHooks& hooks,
    const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoAliveMajorCivs) {
        return hooks.getGameInfoAliveMajorCivs(gameInfo);
    }
    std::vector<const logic::civilization::Civilization*> result;
    for (const auto* civ : queryGameInfoCivilizations(hooks, gameInfo)) {
        if (civ != nullptr && queryIsCivMajor(hooks, *civ) && queryIsCivAlive(hooks, *civ)) {
            result.push_back(civ);
        }
    }
    return result;
}

std::vector<const logic::city::City*> queryCivCities(
    const Milestone::RuntimeHooks& hooks,
    const logic::civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto countableHooks = unique::CountablesUtil::getRuntimeHooks();
    if (countableHooks.getCivCities) {
        return countableHooks.getCivCities(civ);
    }
    return {};
}

std::vector<const logic::city::City*> queryGameInfoCities(
    const Milestone::RuntimeHooks& hooks,
    const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoCities) {
        return hooks.getGameInfoCities(gameInfo);
    }
    std::vector<const logic::city::City*> result;
    for (const auto* civ : queryGameInfoCivilizations(hooks, gameInfo)) {
        if (civ == nullptr) {
            continue;
        }
        auto civCities = queryCivCities(hooks, *civ);
        result.insert(result.end(), civCities.begin(), civCities.end());
    }
    return result;
}

int queryGameInfoTurns(const Milestone::RuntimeHooks& hooks, const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoTurns) {
        return hooks.getGameInfoTurns(gameInfo);
    }
    const auto countableHooks = unique::CountablesUtil::getRuntimeHooks();
    if (countableHooks.getGameInfoTurns) {
        return countableHooks.getGameInfoTurns(gameInfo);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getGameInfoTurns) {
        if (const auto t = ctxHooks.getGameInfoTurns(&gameInfo); t.has_value()) {
            return *t;
        }
    }
    return 0;
}

int queryCivCompletedPolicyBranchesCount(const Milestone::RuntimeHooks& hooks,
                                         const logic::civilization::Civilization& civ) {
    if (hooks.getCivCompletedPolicyBranchesCount) {
        return hooks.getCivCompletedPolicyBranchesCount(civ);
    }
    const auto countableHooks = unique::CountablesUtil::getRuntimeHooks();
    if (countableHooks.getCivCompletedPolicyBranchesCount) {
        return countableHooks.getCivCompletedPolicyBranchesCount(civ);
    }
    return 0;
}

bool queryIsBuildingBuiltInCity(const Milestone::RuntimeHooks& hooks,
                                const logic::city::City& city,
                                const std::string& buildingName) {
    if (hooks.isBuildingBuiltInCity) {
        return hooks.isBuildingBuiltInCity(city, buildingName);
    }
    const auto countableHooks = unique::CountablesUtil::getRuntimeHooks();
    if (countableHooks.getCityBuiltBuildingNames) {
        const auto built = countableHooks.getCityBuiltBuildingNames(city);
        return built.find(buildingName) != built.end();
    }
    return false;
}

const logic::civilization::Civilization* queryCityCiv(const Milestone::RuntimeHooks& hooks,
                                                      const logic::city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto countableHooks = unique::CountablesUtil::getRuntimeHooks();
    if (countableHooks.getCityCiv) {
        return countableHooks.getCityCiv(city);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    return nullptr;
}

const logic::map::tile::Tile* queryCityCenterTile(const Milestone::RuntimeHooks& hooks,
                                                  const logic::city::City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCenterTileOrNull) {
        return ctxHooks.getCityCenterTileOrNull(&city);
    }
    return nullptr;
}

unique::GameContext makeCivGameContext(const Milestone::RuntimeHooks& hooks,
                                       const logic::civilization::Civilization& civ) {
    unique::GameContext::Params params;
    params.civInfo = const_cast<logic::civilization::Civilization*>(&civ);
    if (const logic::GameInfo* gi = queryCivGameInfo(hooks, civ); gi != nullptr) {
        params.gameInfo = const_cast<logic::GameInfo*>(gi);
        params.deduceGameInfo = false;
    } else {
        params.deduceGameInfo = true;
    }
    return unique::GameContext(params);
}

MilestoneType requireMilestoneType(const std::optional<MilestoneType>& type,
                                   const std::string& uniqueDescription) {
    if (!type.has_value()) {
        throw std::logic_error("Milestone has unrecognized MilestoneType: " + uniqueDescription);
    }
    return *type;
}

int parseRequiredIntParam(const std::string& paramText) {
    const auto parsed = gdx::str::toIntOrNull(paramText);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer milestone parameter: " + paramText);
    }
    return *parsed;
}

} // namespace

// ============================================================================
// MilestoneTypeUtil
// ============================================================================

const std::array<MilestoneType, MILESTONE_TYPE_COUNT>& MilestoneTypeUtil::entries() {
    static const std::array<MilestoneType, MILESTONE_TYPE_COUNT> kEntries = {
        MilestoneType::BuiltBuilding,
        MilestoneType::BuildingBuiltGlobally,
        MilestoneType::AddedSSPartsInCapital,
        MilestoneType::DestroyAllPlayers,
        MilestoneType::CaptureAllCapitals,
        MilestoneType::CompletePolicyBranches,
        MilestoneType::WorldReligion,
        MilestoneType::WinDiplomaticVote,
        MilestoneType::ScoreAfterTimeOut,
        MilestoneType::MoreCountableThanEachPlayer,
        MilestoneType::HaveCountable
    };
    return kEntries;
}

const std::array<MilestoneType, MILESTONE_TYPE_COUNT>& MilestoneTypeUtil::values() {
    return entries();
}

const MilestoneTypeMetadata& MilestoneTypeUtil::metadata(MilestoneType type) {
    return milestoneTypeMetadataTable()[milestoneTypeIndex(type)];
}

const std::string& MilestoneTypeUtil::name(MilestoneType type) {
    return metadata(type).name;
}

const std::string& MilestoneTypeUtil::text(MilestoneType type) {
    return metadata(type).text;
}

const std::string& MilestoneTypeUtil::placeholderText(MilestoneType type) {
    return metadata(type).placeholderText;
}

std::optional<MilestoneType> MilestoneTypeUtil::findByUniqueDescription(
    std::string_view uniqueDescription) {
    const std::string targetPlaceholder = translations::getPlaceholderText(uniqueDescription);
    for (const auto& meta : milestoneTypeMetadataTable()) {
        if (targetPlaceholder == meta.placeholderText) {
            return meta.type;
        }
    }
    return std::nullopt;
}

MilestoneType MilestoneTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::MilestoneType." + std::string(typeName));
    }
    return *parsed;
}

std::optional<MilestoneType> MilestoneTypeUtil::safeValueOf(std::string_view typeName) {
    const auto& map = milestoneTypeNameMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool MilestoneTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& MilestoneTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : milestoneTypeMetadataTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json MilestoneTypeUtil::toJson(MilestoneType type) {
    return nlohmann::json(name(type));
}

MilestoneType MilestoneTypeUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for MilestoneType");
    }
    return valueOf(j.get<std::string>());
}

const std::string& milestoneTypeName(MilestoneType type) {
    return MilestoneTypeUtil::name(type);
}

const std::string& milestoneTypeText(MilestoneType type) {
    return MilestoneTypeUtil::text(type);
}

MilestoneType milestoneTypeValueOf(std::string_view typeName) {
    return MilestoneTypeUtil::valueOf(typeName);
}

std::optional<MilestoneType> milestoneTypeSafeValueOf(std::string_view typeName) {
    return MilestoneTypeUtil::safeValueOf(typeName);
}

std::ostream& operator<<(std::ostream& os, MilestoneType type) {
    return os << MilestoneTypeUtil::name(type);
}

void to_json(nlohmann::json& j, MilestoneType type) {
    j = MilestoneTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, MilestoneType& type) {
    type = MilestoneTypeUtil::fromJson(j);
}

// ============================================================================
// Victory
// ============================================================================

Victory::Victory() = default;

Victory::Victory(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

Victory::Victory(const Victory& other)
    : stats::INamed(other),
      unique::IHasUniques(other),
      IRulesetObject(other),
      RulesetObject(other),
      victoryScreenHeader(other.victoryScreenHeader),
      hiddenInVictoryScreen(other.hiddenInVictoryScreen),
      milestones(other.milestones),
      requiredSpaceshipParts(other.requiredSpaceshipParts),
      victoryString(other.victoryString),
      defeatString(other.defeatString) {}

Victory& Victory::operator=(const Victory& other) {
    if (this != &other) {
        RulesetObject::operator=(other);
        victoryScreenHeader = other.victoryScreenHeader;
        hiddenInVictoryScreen = other.hiddenInVictoryScreen;
        milestones = other.milestones;
        requiredSpaceshipParts = other.requiredSpaceshipParts;
        victoryString = other.victoryString;
        defeatString = other.defeatString;
        invalidateCaches();
    }
    return *this;
}

Victory::Victory(Victory&& other) noexcept
    : stats::INamed(std::move(other)),
      unique::IHasUniques(std::move(other)),
      IRulesetObject(std::move(other)),
      RulesetObject(std::move(other)),
      victoryScreenHeader(std::move(other.victoryScreenHeader)),
      hiddenInVictoryScreen(other.hiddenInVictoryScreen),
      milestones(std::move(other.milestones)),
      requiredSpaceshipParts(std::move(other.requiredSpaceshipParts)),
      victoryString(std::move(other.victoryString)),
      defeatString(std::move(other.defeatString)) {
    other.invalidateCaches();
}

Victory& Victory::operator=(Victory&& other) noexcept {
    if (this != &other) {
        RulesetObject::operator=(std::move(other));
        victoryScreenHeader = std::move(other.victoryScreenHeader);
        hiddenInVictoryScreen = other.hiddenInVictoryScreen;
        milestones = std::move(other.milestones);
        requiredSpaceshipParts = std::move(other.requiredSpaceshipParts);
        victoryString = std::move(other.victoryString);
        defeatString = std::move(other.defeatString);
        invalidateCaches();
        other.invalidateCaches();
    }
    return *this;
}

Victory::~Victory() = default;

const std::vector<Milestone>& Victory::milestoneObjects() const {
    if (!milestoneObjectsCache_ || cachedMilestonesSource_ != milestones) {
        auto built = std::make_unique<std::vector<Milestone>>();
        built->reserve(milestones.size());
        for (const std::string& milestoneDesc : milestones) {
            built->emplace_back(milestoneDesc, this);
        }
        milestoneObjectsCache_ = std::move(built);
        cachedMilestonesSource_ = milestones;
    }
    return *milestoneObjectsCache_;
}

const Counter<std::string>& Victory::requiredSpaceshipPartsAsCounter() const {
    if (!requiredSpaceshipPartsCounterCache_.has_value() ||
        cachedSpaceshipPartsSource_ != requiredSpaceshipParts) {
        Counter<std::string> parts;
        for (const std::string& spaceshipPart : requiredSpaceshipParts) {
            parts.add(spaceshipPart, 1);
        }
        requiredSpaceshipPartsCounterCache_ = std::move(parts);
        cachedSpaceshipPartsSource_ = requiredSpaceshipParts;
    }
    return *requiredSpaceshipPartsCounterCache_;
}

void Victory::invalidateCaches() const noexcept {
    milestoneObjectsCache_.reset();
    cachedMilestonesSource_.clear();
    requiredSpaceshipPartsCounterCache_.reset();
    cachedSpaceshipPartsSource_.clear();
}

bool Victory::enablesMaxTurns() const {
    const auto& objs = milestoneObjects();
    return std::any_of(objs.begin(), objs.end(), [](const Milestone& milestone) {
        return milestone.type == MilestoneType::ScoreAfterTimeOut;
    });
}

unique::UniqueTarget Victory::getUniqueTarget() const {
    return unique::UniqueTarget::Victory;
}

std::string Victory::makeLink() const {
    return "Victory/" + name;
}

std::vector<nlohmann::json> Victory::getCivilopediaTextLines(const Ruleset& ruleset) const {
    std::vector<nlohmann::json> lines;
    const auto& objs = milestoneObjects();
    lines.reserve(3 + objs.size() + uniques.size() + 1);

    lines.push_back(nlohmann::json{{"text", victoryScreenHeader}});
    lines.push_back(nlohmann::json{
        {"extraImage", "VictoryIllustrations/" + name + "/Won"},
        {"centered", true}
    });
    lines.push_back(nlohmann::json::object());

    for (const Milestone& milestone : objs) {
        lines.push_back(milestone.getFormattedLine());
    }

    // Mirrors uniquesToCivilopediaTextLines(lines) with default leadingSeparator = FormattedLine().
    const auto hooks = currentVictoryHooks();
    bool addedLeadingSpace = false;
    for (const unique::Unique& unique : uniqueObjects()) {
        if (unique.isHiddenToUsers()) {
            continue;
        }
        if (!addedLeadingSpace) {
            addedLeadingSpace = true;
            lines.push_back(nlohmann::json::object());
        }
        lines.push_back(makeUniqueFormattedLineJson(ruleset, unique, hooks));
    }

    return lines;
}

const std::array<Victory::CompletionStatus, Victory::COMPLETION_STATUS_COUNT>&
Victory::completionStatusEntries() {
    static const std::array<CompletionStatus, COMPLETION_STATUS_COUNT> kEntries = {
        CompletionStatus::Completed,
        CompletionStatus::Partially,
        CompletionStatus::Incomplete
    };
    return kEntries;
}

const std::string& Victory::completionStatusName(CompletionStatus status) {
    return completionStatusNamesTable()[completionStatusIndex(status)];
}

Victory::CompletionStatus Victory::completionStatusValueOf(std::string_view statusName) {
    const auto parsed = completionStatusSafeValueOf(statusName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::Victory::CompletionStatus." +
            std::string(statusName));
    }
    return *parsed;
}

std::optional<Victory::CompletionStatus> Victory::completionStatusSafeValueOf(
    std::string_view statusName) {
    const auto& map = completionStatusNameMap();
    const auto it = map.find(std::string(statusName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool Victory::isValidCompletionStatus(std::string_view statusName) {
    return completionStatusSafeValueOf(statusName).has_value();
}

const gdx::OrderedSet<std::string>& Victory::completionStatusNames() {
    static const gdx::OrderedSet<std::string> kNames = {
        "Completed",
        "Partially",
        "Incomplete"
    };
    return kNames;
}

const std::array<Victory::Focus, Victory::FOCUS_COUNT>& Victory::focusEntries() {
    static const std::array<Focus, FOCUS_COUNT> kEntries = {
        Focus::Production,
        Focus::Gold,
        Focus::Culture,
        Focus::Science,
        Focus::Faith,
        Focus::Military,
        Focus::CityStates,
        Focus::Score
    };
    return kEntries;
}

const std::string& Victory::focusName(Focus focus) {
    return focusNamesTable()[focusIndex(focus)];
}

Victory::Focus Victory::focusValueOf(std::string_view focusNameValue) {
    const auto parsed = focusSafeValueOf(focusNameValue);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::models::ruleset::Victory::Focus." +
            std::string(focusNameValue));
    }
    return *parsed;
}

std::optional<Victory::Focus> Victory::focusSafeValueOf(std::string_view focusNameValue) {
    const auto& map = focusNameMap();
    const auto it = map.find(std::string(focusNameValue));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool Victory::isValidFocus(std::string_view focusNameValue) {
    return focusSafeValueOf(focusNameValue).has_value();
}

const gdx::OrderedSet<std::string>& Victory::focusNames() {
    static const gdx::OrderedSet<std::string> kNames = {
        "Production",
        "Gold",
        "Culture",
        "Science",
        "Faith",
        "Military",
        "CityStates",
        "Score"
    };
    return kNames;
}

Victory Victory::clone() const {
    return Victory(*this);
}

bool Victory::equals(const Victory& other) const {
    return equalsRulesetObject(other) &&
           victoryScreenHeader == other.victoryScreenHeader &&
           hiddenInVictoryScreen == other.hiddenInVictoryScreen &&
           milestones == other.milestones &&
           requiredSpaceshipParts == other.requiredSpaceshipParts &&
           victoryString == other.victoryString &&
           defeatString == other.defeatString;
}

nlohmann::json Victory::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Victory::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (victoryScreenHeader != DEFAULT_VICTORY_SCREEN_HEADER) {
        j["victoryScreenHeader"] = victoryScreenHeader;
    }
    if (hiddenInVictoryScreen) {
        j["hiddenInVictoryScreen"] = hiddenInVictoryScreen;
    }
    if (!milestones.empty()) {
        j["milestones"] = milestones;
    }
    if (!requiredSpaceshipParts.empty()) {
        j["requiredSpaceshipParts"] = requiredSpaceshipParts;
    }
    if (victoryString != DEFAULT_VICTORY_STRING) {
        j["victoryString"] = victoryString;
    }
    if (defeatString != DEFAULT_DEFEAT_STRING) {
        j["defeatString"] = defeatString;
    }
}

void Victory::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    victoryScreenHeader = DEFAULT_VICTORY_SCREEN_HEADER;
    hiddenInVictoryScreen = false;
    milestones.clear();
    requiredSpaceshipParts.clear();
    victoryString = DEFAULT_VICTORY_STRING;
    defeatString = DEFAULT_DEFEAT_STRING;
    invalidateCaches();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("victoryScreenHeader"); it != j.end() && it->is_string()) {
        victoryScreenHeader = it->get<std::string>();
    }
    if (const auto it = j.find("hiddenInVictoryScreen"); it != j.end() && it->is_boolean()) {
        hiddenInVictoryScreen = it->get<bool>();
    }
    if (const auto it = j.find("milestones"); it != j.end() && it->is_array()) {
        milestones.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                milestones.push_back(elem.get<std::string>());
            }
        }
    }
    if (const auto it = j.find("requiredSpaceshipParts"); it != j.end() && it->is_array()) {
        requiredSpaceshipParts.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                requiredSpaceshipParts.push_back(elem.get<std::string>());
            }
        }
    }
    if (const auto it = j.find("victoryString"); it != j.end() && it->is_string()) {
        victoryString = it->get<std::string>();
    }
    if (const auto it = j.find("defeatString"); it != j.end() && it->is_string()) {
        defeatString = it->get<std::string>();
    }
}

Victory Victory::fromJson(const nlohmann::json& j) {
    Victory result;
    result.loadFromJson(j);
    return result;
}

void Victory::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(victoryHooksMutex());
    victoryHooksSlot() = std::move(hooks);
}

Victory::RuntimeHooks Victory::getRuntimeHooks() {
    return currentVictoryHooks();
}

void Victory::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(victoryHooksMutex());
    victoryHooksSlot() = RuntimeHooks{};
}

std::ostream& operator<<(std::ostream& os, Victory::CompletionStatus status) {
    return os << Victory::completionStatusName(status);
}

void to_json(nlohmann::json& j, Victory::CompletionStatus status) {
    j = Victory::completionStatusName(status);
}

void from_json(const nlohmann::json& j, Victory::CompletionStatus& status) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for Victory::CompletionStatus");
    }
    status = Victory::completionStatusValueOf(j.get<std::string>());
}

std::ostream& operator<<(std::ostream& os, Victory::Focus focus) {
    return os << Victory::focusName(focus);
}

void to_json(nlohmann::json& j, Victory::Focus focus) {
    j = Victory::focusName(focus);
}

void from_json(const nlohmann::json& j, Victory::Focus& focus) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for Victory::Focus");
    }
    focus = Victory::focusValueOf(j.get<std::string>());
}

void to_json(nlohmann::json& j, const Victory& victory) {
    j = victory.toJson();
}

void from_json(const nlohmann::json& j, Victory& victory) {
    victory.loadFromJson(j);
}

// ============================================================================
// Milestone
// ============================================================================

Milestone::Milestone(std::string uniqueDescriptionValue, const Victory* parentVictoryPtr)
    : uniqueDescription(std::move(uniqueDescriptionValue)),
      type(MilestoneTypeUtil::findByUniqueDescription(uniqueDescription)),
      params(translations::getPlaceholderParameters(uniqueDescription)),
      parentVictory_(parentVictoryPtr) {}

Milestone::Milestone(std::string uniqueDescriptionValue, const Victory& parentVictoryRef)
    : Milestone(std::move(uniqueDescriptionValue), &parentVictoryRef) {}

Counter<std::string> Milestone::getIncompleteSpaceshipParts(
    const logic::civilization::Civilization& civInfo) const {
    Counter<std::string> incompleteSpaceshipParts =
        parentVictory_ != nullptr ? parentVictory_->requiredSpaceshipPartsAsCounter().clone()
                                  : Counter<std::string>();
    const auto hooks = currentMilestoneHooks();
    if (hooks.getCivCurrentSpaceshipParts) {
        incompleteSpaceshipParts.remove(hooks.getCivCurrentSpaceshipParts(civInfo));
    }
    return incompleteSpaceshipParts;
}

int Milestone::originalMajorCapitalsOwned(
    const logic::civilization::Civilization& civInfo) const {
    const auto hooks = currentMilestoneHooks();
    int count = 0;
    for (const logic::city::City* city : queryCivCities(hooks, civInfo)) {
        if (city == nullptr) {
            continue;
        }
        if (hooks.isCityOriginalCapital && hooks.isCityOriginalCapital(*city) &&
            hooks.getCityFoundingCiv) {
            const logic::civilization::Civilization* foundingCiv = hooks.getCityFoundingCiv(*city);
            if (foundingCiv != nullptr && queryIsCivMajor(hooks, *foundingCiv)) {
                ++count;
            }
        }
    }
    return count;
}

gdx::OrderedSet<const logic::civilization::Civilization*>
Milestone::civsWithPotentialCapitalsToOwn(const logic::GameInfo& gameInfo) const {
    const auto hooks = currentMilestoneHooks();
    gdx::OrderedSet<const logic::civilization::Civilization*> result;

    // Capitals that still exist, even if the founding civ is defeated.
    for (const logic::city::City* city : queryGameInfoCities(hooks, gameInfo)) {
        if (city == nullptr) {
            continue;
        }
        if (hooks.isCityOriginalCapital && hooks.isCityOriginalCapital(*city) &&
            hooks.getCityFoundingCiv) {
            const logic::civilization::Civilization* foundingCiv = hooks.getCityFoundingCiv(*city);
            if (foundingCiv != nullptr && queryIsCivMajor(hooks, *foundingCiv)) {
                result.insert(foundingCiv);
            }
        }
    }

    // If a major civ is alive, it can still found a capital, so include it as well.
    for (const logic::civilization::Civilization* civ : queryGameInfoCivilizations(hooks, gameInfo)) {
        if (civ != nullptr && queryIsCivMajor(hooks, *civ) && !queryIsCivDefeated(hooks, *civ)) {
            result.insert(civ);
        }
    }

    return result;
}

float Milestone::getMoreCountableThanOtherCivPercent(
    const logic::civilization::Civilization& civ,
    const logic::civilization::Civilization& otherCiv) const {
    const auto hooks = currentMilestoneHooks();
    const int countable1 =
        unique::CountablesUtil::getCountableAmount(params.at(0), makeCivGameContext(hooks, civ))
            .value_or(0);
    const int countable2 =
        unique::CountablesUtil::getCountableAmount(params.at(1), makeCivGameContext(hooks, otherCiv))
            .value_or(0);
    if (countable2 <= 0) {
        // Protect against zero division and negative resulting percent;
        // extra 0.1 ensures qualifying strictly as > 100%.
        return (countable1 > countable2) ? 100.1f : 0.0f;
    }
    return static_cast<float>(countable1) / static_cast<float>(countable2) * 100.0f;
}

bool Milestone::getMoreCountableThanOtherCivRelevant(
    const logic::civilization::Civilization& civ,
    const logic::civilization::Civilization& otherCiv) const {
    const auto hooks = currentMilestoneHooks();
    return &civ != &otherCiv && queryIsCivMajor(hooks, otherCiv) && queryIsCivAlive(hooks, otherCiv);
}

int Milestone::getCountableToDo() const {
    return gdx::str::toIntOrNull(params.at(0)).value_or(0);
}

int Milestone::getCountableDone(const logic::civilization::Civilization& civInfo) const {
    const auto hooks = currentMilestoneHooks();
    return unique::CountablesUtil::getCountableAmount(
               params.at(1), makeCivGameContext(hooks, civInfo))
        .value_or(0);
}

bool Milestone::hasBeenCompletedBy(const logic::civilization::Civilization& civInfo) const {
    const MilestoneType milestoneType = requireMilestoneType(type, uniqueDescription);
    const auto hooks = currentMilestoneHooks();

    switch (milestoneType) {
        case MilestoneType::BuiltBuilding: {
            const std::string& buildingName = params.at(0);
            for (const logic::city::City* city : queryCivCities(hooks, civInfo)) {
                if (city != nullptr && queryIsBuildingBuiltInCity(hooks, *city, buildingName)) {
                    return true;
                }
            }
            return false;
        }

        case MilestoneType::AddedSSPartsInCapital:
            return getIncompleteSpaceshipParts(civInfo).isEmpty();

        case MilestoneType::DestroyAllPlayers: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            if (gameInfo == nullptr) {
                return false;
            }
            const auto aliveMajorCivs = queryGameInfoAliveMajorCivs(hooks, *gameInfo);
            return aliveMajorCivs.size() == 1 && aliveMajorCivs.front() == &civInfo;
        }

        case MilestoneType::CaptureAllCapitals: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            if (gameInfo == nullptr) {
                return false;
            }
            return originalMajorCapitalsOwned(civInfo) ==
                   static_cast<int>(civsWithPotentialCapitalsToOwn(*gameInfo).size());
        }

        case MilestoneType::CompletePolicyBranches: {
            const int requiredBranches = parseRequiredIntParam(params.at(0));
            return queryCivCompletedPolicyBranchesCount(hooks, civInfo) >= requiredBranches;
        }

        case MilestoneType::HaveCountable:
            return getCountableDone(civInfo) >= getCountableToDo();

        case MilestoneType::MoreCountableThanEachPlayer: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            if (gameInfo == nullptr) {
                return false;
            }
            std::vector<const logic::civilization::Civilization*> relevantCivs;
            for (const logic::civilization::Civilization* otherCiv :
                 queryGameInfoCivilizations(hooks, *gameInfo)) {
                if (otherCiv != nullptr &&
                    getMoreCountableThanOtherCivRelevant(civInfo, *otherCiv)) {
                    relevantCivs.push_back(otherCiv);
                }
            }
            if (relevantCivs.empty()) {
                return false;
            }
            for (const logic::civilization::Civilization* otherCiv : relevantCivs) {
                if (!(getMoreCountableThanOtherCivPercent(civInfo, *otherCiv) > 100.0f)) {
                    return false;
                }
            }
            return true;
        }

        case MilestoneType::BuildingBuiltGlobally: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            if (gameInfo == nullptr) {
                return false;
            }
            const std::string& buildingName = params.at(0);
            for (const logic::city::City* city : queryGameInfoCities(hooks, *gameInfo)) {
                if (city != nullptr && queryIsBuildingBuiltInCity(hooks, *city, buildingName)) {
                    return true;
                }
            }
            return false;
        }

        case MilestoneType::WinDiplomaticVote:
            return hooks.hasCivEverWonDiplomaticVote && hooks.hasCivEverWonDiplomaticVote(civInfo);

        case MilestoneType::ScoreAfterTimeOut: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            if (gameInfo == nullptr) {
                return false;
            }
            const int turns = queryGameInfoTurns(hooks, *gameInfo);
            const int maxTurns = hooks.getGameInfoMaxTurns ? hooks.getGameInfoMaxTurns(*gameInfo) : 0;
            if (turns < maxTurns) {
                return false;
            }
            const auto aliveMajorCivs = queryGameInfoAliveMajorCivs(hooks, *gameInfo);
            const logic::civilization::Civilization* highestCiv = nullptr;
            int highestScore = 0;
            for (const logic::civilization::Civilization* candidate : aliveMajorCivs) {
                if (candidate == nullptr) {
                    continue;
                }
                const int score =
                    hooks.calculateCivTotalScore ? hooks.calculateCivTotalScore(*candidate) : 0;
                if (highestCiv == nullptr || highestScore < score) {
                    highestCiv = candidate;
                    highestScore = score;
                }
            }
            return highestCiv == &civInfo;
        }

        case MilestoneType::WorldReligion: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            if (gameInfo == nullptr) {
                return false;
            }
            if (!hooks.isGameInfoReligionEnabled || !hooks.isGameInfoReligionEnabled(*gameInfo)) {
                return false;
            }
            const Religion* civReligion =
                hooks.getCivReligion ? hooks.getCivReligion(civInfo) : nullptr;
            if (civReligion == nullptr) {
                return false;
            }
            for (const logic::civilization::Civilization* civ :
                 queryGameInfoCivilizations(hooks, *gameInfo)) {
                if (civ == nullptr || !queryIsCivMajor(hooks, *civ) ||
                    !queryIsCivAlive(hooks, *civ)) {
                    continue;
                }
                if (!hooks.isMajorityReligionForCiv ||
                    !hooks.isMajorityReligionForCiv(*civ, *civReligion)) {
                    return false;
                }
            }
            return true;
        }
    }

    return false;
}

std::shared_ptr<gdx::TextButton> Milestone::getMilestoneButton(const std::string& text,
                                                               bool achieved) const {
    const auto hooks = currentMilestoneHooks();
    std::shared_ptr<gdx::TextButton> textButton;
    if (hooks.createTextButton) {
        textButton = hooks.createTextButton(text, true);
    }
    if (!textButton) {
        textButton = std::make_shared<gdx::TextButton>(
            translations::tr(text, /*hideIcons=*/true));
    }
    textButton->setColor(achieved ? gdx::Color::GREEN : gdx::Color::GRAY);
    return textButton;
}

std::string Milestone::getVictoryScreenButtonHeaderText(
    bool completed,
    const logic::civilization::Civilization& civInfo) const {
    const MilestoneType milestoneType = requireMilestoneType(type, uniqueDescription);
    const auto hooks = currentMilestoneHooks();

    switch (milestoneType) {
        case MilestoneType::BuildingBuiltGlobally:
        case MilestoneType::WinDiplomaticVote:
        case MilestoneType::ScoreAfterTimeOut:
        case MilestoneType::BuiltBuilding:
            return uniqueDescription;

        case MilestoneType::CompletePolicyBranches: {
            const std::string amountToDo = translations::tr(params.at(0));
            const std::string amountDone =
                completed
                    ? amountToDo
                    : translations::tr(queryCivCompletedPolicyBranchesCount(hooks, civInfo));
            return "{" + uniqueDescription + "} (" + amountDone + "/" + amountToDo + ")";
        }

        case MilestoneType::HaveCountable: {
            const int amountToDo = getCountableToDo();
            const int amountDone =
                completed ? amountToDo : std::min(getCountableDone(civInfo), amountToDo);
            return "{" + uniqueDescription + "} (" + translations::tr(amountDone) + "/" +
                   translations::tr(amountToDo) + ")";
        }

        case MilestoneType::CaptureAllCapitals: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            const int amountToDo =
                gameInfo != nullptr
                    ? static_cast<int>(civsWithPotentialCapitalsToOwn(*gameInfo).size())
                    : 0;
            const int amountDone = completed ? amountToDo : originalMajorCapitalsOwned(civInfo);
            const bool hideCivCount =
                hooks.shouldCivHideCivCount && hooks.shouldCivHideCivCount(civInfo);
            if (hideCivCount) {
                return "{" + uniqueDescription + "} (" + translations::tr(amountDone) + "/?)";
            }
            return "{" + uniqueDescription + "} (" + translations::tr(amountDone) + "/" +
                   translations::tr(amountToDo) + ")";
        }

        case MilestoneType::DestroyAllPlayers: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            int majorCount = 0;
            int aliveOtherMajorCount = 0;
            if (gameInfo != nullptr) {
                for (const logic::civilization::Civilization* civ :
                     queryGameInfoCivilizations(hooks, *gameInfo)) {
                    if (civ != nullptr && queryIsCivMajor(hooks, *civ)) {
                        ++majorCount;
                    }
                }
                for (const logic::civilization::Civilization* civ :
                     queryGameInfoAliveMajorCivs(hooks, *gameInfo)) {
                    if (civ != nullptr && civ != &civInfo) {
                        ++aliveOtherMajorCount;
                    }
                }
            }
            const int amountToDo = majorCount - 1; // Do not count yourself.
            const int amountDone = completed ? amountToDo : (amountToDo - aliveOtherMajorCount);
            const bool hideCivCount =
                hooks.shouldCivHideCivCount && hooks.shouldCivHideCivCount(civInfo);
            if (hideCivCount) {
                return "{" + uniqueDescription + "} (" + translations::tr(amountDone) + "/?)";
            }
            return "{" + uniqueDescription + "} (" + translations::tr(amountDone) + "/" +
                   translations::tr(amountToDo) + ")";
        }

        case MilestoneType::MoreCountableThanEachPlayer: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            std::vector<const logic::civilization::Civilization*> relevantCivs;
            if (gameInfo != nullptr) {
                for (const logic::civilization::Civilization* otherCiv :
                     queryGameInfoCivilizations(hooks, *gameInfo)) {
                    if (otherCiv != nullptr &&
                        getMoreCountableThanOtherCivRelevant(civInfo, *otherCiv)) {
                        relevantCivs.push_back(otherCiv);
                    }
                }
            }
            const int amountToDo = static_cast<int>(relevantCivs.size());
            int amountDone = 0;
            for (const logic::civilization::Civilization* otherCiv : relevantCivs) {
                if (getMoreCountableThanOtherCivPercent(civInfo, *otherCiv) > 100.0f) {
                    ++amountDone;
                }
            }
            const bool hideCivCount =
                hooks.shouldCivHideCivCount && hooks.shouldCivHideCivCount(civInfo);
            if (hideCivCount) {
                return "{" + uniqueDescription + "} (" + translations::tr(amountDone) + "/?)";
            }
            return "{" + uniqueDescription + "} (" + translations::tr(amountDone) + "/" +
                   translations::tr(amountToDo) + ")";
        }

        case MilestoneType::AddedSSPartsInCapital: {
            const Counter<std::string> completeSpaceshipParts =
                hooks.getCivCurrentSpaceshipParts ? hooks.getCivCurrentSpaceshipParts(civInfo)
                                                  : Counter<std::string>();
            Counter<std::string> incompleteSpaceshipParts =
                parentVictory_ != nullptr
                    ? parentVictory_->requiredSpaceshipPartsAsCounter().clone()
                    : Counter<std::string>();
            const int amountToDo = incompleteSpaceshipParts.sumValues();
            incompleteSpaceshipParts.remove(completeSpaceshipParts);
            const int amountDone = amountToDo - incompleteSpaceshipParts.sumValues();
            return "{" + uniqueDescription + "} (" + translations::tr(amountDone) + "/" +
                   translations::tr(amountToDo) + ")";
        }

        case MilestoneType::WorldReligion: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            int aliveMajorCount = 0;
            if (gameInfo != nullptr) {
                for (const logic::civilization::Civilization* civ :
                     queryGameInfoCivilizations(hooks, *gameInfo)) {
                    if (civ != nullptr && queryIsCivMajor(hooks, *civ) &&
                        queryIsCivAlive(hooks, *civ)) {
                        ++aliveMajorCount;
                    }
                }
            }
            const int amountToDo = aliveMajorCount - 1; // Do not count yourself.
            const Religion* civReligion =
                hooks.getCivReligion ? hooks.getCivReligion(civInfo) : nullptr;
            int amountDone = 0;
            if (completed) {
                amountDone = amountToDo;
            } else if (civReligion == nullptr) {
                amountDone = 0;
            } else if (hooks.isReligionPantheon && hooks.isReligionPantheon(*civReligion)) {
                amountDone = 1;
            } else if (gameInfo != nullptr) {
                for (const logic::civilization::Civilization* civ :
                     queryGameInfoCivilizations(hooks, *gameInfo)) {
                    if (civ != nullptr && queryIsCivMajor(hooks, *civ) &&
                        queryIsCivAlive(hooks, *civ) && hooks.isMajorityReligionForCiv &&
                        hooks.isMajorityReligionForCiv(*civ, *civReligion)) {
                        ++amountDone;
                    }
                }
            }
            return "{" + uniqueDescription + "} (" + translations::tr(amountDone) + "/" +
                   translations::tr(amountToDo) + ")";
        }
    }

    return uniqueDescription;
}

std::vector<std::shared_ptr<gdx::TextButton>> Milestone::getVictoryScreenButtons(
    Victory::CompletionStatus completionStatus,
    const logic::civilization::Civilization& civInfo) const {
    const bool isCompleted = (completionStatus == Victory::CompletionStatus::Completed);
    std::shared_ptr<gdx::TextButton> headerButton = getMilestoneButton(
        getVictoryScreenButtonHeaderText(isCompleted, civInfo), isCompleted);

    if (completionStatus == Victory::CompletionStatus::Completed ||
        completionStatus == Victory::CompletionStatus::Incomplete) {
        // When done or not working on this milestone, only show the header button.
        return {std::move(headerButton)};
    }

    // Otherwise, append the partial buttons for each sub-step.
    std::vector<std::shared_ptr<gdx::TextButton>> buttons;
    buttons.push_back(std::move(headerButton));

    if (!type.has_value()) {
        return buttons;
    }

    const auto hooks = currentMilestoneHooks();
    switch (*type) {
        case MilestoneType::BuiltBuilding:
        case MilestoneType::BuildingBuiltGlobally:
        case MilestoneType::ScoreAfterTimeOut:
        case MilestoneType::WinDiplomaticVote:
        case MilestoneType::HaveCountable:
            // No extra buttons necessary.
            break;

        case MilestoneType::AddedSSPartsInCapital: {
            const Counter<std::string> completedSpaceshipParts =
                hooks.getCivCurrentSpaceshipParts ? hooks.getCivCurrentSpaceshipParts(civInfo)
                                                  : Counter<std::string>();
            const Counter<std::string> incompleteSpaceshipParts =
                getIncompleteSpaceshipParts(civInfo);

            for (const auto& [partKey, count] : completedSpaceshipParts) {
                for (int i = 0; i < count; ++i) {
                    buttons.push_back(getMilestoneButton(partKey, true));
                }
            }
            for (const auto& [partKey, count] : incompleteSpaceshipParts) {
                for (int i = 0; i < count; ++i) {
                    buttons.push_back(getMilestoneButton(partKey, false));
                }
            }
            break;
        }

        case MilestoneType::DestroyAllPlayers: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            const bool hideCivCount =
                hooks.shouldCivHideCivCount && hooks.shouldCivHideCivCount(civInfo);
            if (gameInfo != nullptr) {
                for (const logic::civilization::Civilization* civ :
                     queryGameInfoCivilizations(hooks, *gameInfo)) {
                    if (civ == nullptr || civ == &civInfo || !queryIsCivMajor(hooks, *civ)) {
                        continue;
                    }
                    const bool knowsCiv = hooks.civKnows && hooks.civKnows(civInfo, *civ);
                    if (hideCivCount && !knowsCiv) {
                        continue;
                    }
                    const bool defeated = queryIsCivDefeated(hooks, *civ);
                    const std::string civLabel =
                        (knowsCiv || defeated)
                            ? (hooks.getCivName ? hooks.getCivName(*civ) : std::string{})
                            : std::string(kUnknownNationName);
                    buttons.push_back(getMilestoneButton("Destroy [" + civLabel + "]", defeated));
                }
            }
            if (hideCivCount) {
                buttons.push_back(getMilestoneButton(
                    std::string("Destroy ? * [") + kUnknownNationName + "]", false));
            }
            break;
        }

        case MilestoneType::CaptureAllCapitals: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            const bool hideCivCount =
                hooks.shouldCivHideCivCount && hooks.shouldCivHideCivCount(civInfo);
            if (gameInfo != nullptr) {
                std::vector<const logic::civilization::Civilization*> majorCivs;
                for (const logic::civilization::Civilization* civ :
                     queryGameInfoCivilizations(hooks, *gameInfo)) {
                    if (civ != nullptr && queryIsCivMajor(hooks, *civ)) {
                        majorCivs.push_back(civ);
                    }
                }

                std::unordered_map<const logic::civilization::Civilization*,
                                   const logic::city::City*>
                    originalCapitals;
                for (const logic::city::City* city : queryGameInfoCities(hooks, *gameInfo)) {
                    if (city != nullptr && hooks.isCityOriginalCapital &&
                        hooks.isCityOriginalCapital(*city)) {
                        const logic::civilization::Civilization* foundingCiv =
                            hooks.getCityFoundingCiv ? hooks.getCityFoundingCiv(*city) : nullptr;
                        originalCapitals[foundingCiv] = city;
                    }
                }

                for (const logic::civilization::Civilization* civ : majorCivs) {
                    const auto it = originalCapitals.find(civ);
                    const logic::city::City* city =
                        (it != originalCapitals.end()) ? it->second : nullptr;
                    if (city != nullptr) {
                        const logic::map::tile::Tile* centerTile = queryCityCenterTile(hooks, *city);
                        const bool isKnown = (centerTile != nullptr && hooks.civHasExploredTile &&
                                              hooks.civHasExploredTile(civInfo, *centerTile));
                        if (hideCivCount && !isKnown) {
                            continue;
                        }
                        const std::string cityLabel =
                            isKnown ? (hooks.getCityName ? hooks.getCityName(*city) : std::string{})
                                    : std::string(kUnknownCityName);
                        const bool ownedByCiv = (queryCityCiv(hooks, *city) == &civInfo);
                        buttons.push_back(
                            getMilestoneButton("Capture [" + cityLabel + "]", ownedByCiv));
                    } else {
                        const bool knowsCiv = hooks.civKnows && hooks.civKnows(civInfo, *civ);
                        const bool defeated = queryIsCivDefeated(hooks, *civ);
                        const std::string civLabel =
                            (knowsCiv || defeated)
                                ? (hooks.getCivName ? hooks.getCivName(*civ) : std::string{})
                                : std::string(kUnknownNationName);
                        buttons.push_back(
                            getMilestoneButton("Destroy [" + civLabel + "]", defeated));
                    }
                }
            }
            if (hideCivCount) {
                buttons.push_back(getMilestoneButton(
                    std::string("Capture ? * [") + kUnknownCityName + "]", false));
            }
            break;
        }

        case MilestoneType::CompletePolicyBranches: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            const Ruleset* ruleset =
                gameInfo != nullptr ? queryGameInfoRuleset(hooks, *gameInfo) : nullptr;
            if (ruleset != nullptr && hooks.getRulesetPolicyBranchFinishers) {
                for (const std::string& finisher : hooks.getRulesetPolicyBranchFinishers(*ruleset)) {
                    const bool adopted =
                        hooks.isPolicyAdoptedByCiv && hooks.isPolicyAdoptedByCiv(civInfo, finisher);
                    buttons.push_back(getMilestoneButton(finisher, adopted));
                }
            }
            break;
        }

        case MilestoneType::MoreCountableThanEachPlayer: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            const bool hideCivCount =
                hooks.shouldCivHideCivCount && hooks.shouldCivHideCivCount(civInfo);
            if (gameInfo != nullptr) {
                for (const logic::civilization::Civilization* otherCiv :
                     queryGameInfoCivilizations(hooks, *gameInfo)) {
                    if (otherCiv == nullptr ||
                        !getMoreCountableThanOtherCivRelevant(civInfo, *otherCiv)) {
                        continue;
                    }
                    const bool knowsOther = hooks.civKnows && hooks.civKnows(civInfo, *otherCiv);
                    if (hideCivCount && !knowsOther) {
                        continue;
                    }
                    const std::string civName =
                        knowsOther
                            ? (hooks.getCivName ? hooks.getCivName(*otherCiv) : std::string{})
                            : std::string(kUnknownNationName);
                    const float percent = getMoreCountableThanOtherCivPercent(civInfo, *otherCiv);
                    // Hide the percent if it is below 1% or at least double (>= 200%).
                    const std::string milestoneText =
                        (percent < 1.0f || percent >= 200.0f)
                            ? ("[" + civName + "]")
                            : ("[" + civName + "] [" +
                               std::to_string(static_cast<int>(percent)) + "]%");
                    buttons.push_back(getMilestoneButton(milestoneText, percent > 100.0f));
                }
            }
            if (hideCivCount) {
                buttons.push_back(
                    getMilestoneButton(std::string("[") + kUnknownNationName + "]", false));
            }
            break;
        }

        case MilestoneType::WorldReligion: {
            const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
            const bool hideCivCount =
                hooks.shouldCivHideCivCount && hooks.shouldCivHideCivCount(civInfo);
            const Religion* civReligion =
                hooks.getCivReligion ? hooks.getCivReligion(civInfo) : nullptr;
            const bool isPantheon =
                (civReligion != nullptr && hooks.isReligionPantheon &&
                 hooks.isReligionPantheon(*civReligion));

            if (gameInfo != nullptr) {
                for (const logic::civilization::Civilization* civ :
                     queryGameInfoCivilizations(hooks, *gameInfo)) {
                    if (civ == nullptr || !queryIsCivMajor(hooks, *civ) ||
                        !queryIsCivAlive(hooks, *civ)) {
                        continue;
                    }
                    const bool knowsCiv = hooks.civKnows && hooks.civKnows(civInfo, *civ);
                    if (hideCivCount && !knowsCiv) {
                        continue;
                    }
                    const std::string civLabel =
                        knowsCiv ? (hooks.getCivName ? hooks.getCivName(*civ) : std::string{})
                                 : std::string(kUnknownNationName);
                    const bool milestoneMet =
                        civReligion != nullptr && (!isPantheon || &civInfo == civ) &&
                        hooks.isMajorityReligionForCiv &&
                        hooks.isMajorityReligionForCiv(*civ, *civReligion);
                    buttons.push_back(
                        getMilestoneButton("Majority religion of [" + civLabel + "]", milestoneMet));
                }
            }
            if (hideCivCount) {
                buttons.push_back(getMilestoneButton(
                    std::string("Majority religion of ? * [") + kUnknownCityName + "]", false));
            }
            break;
        }
    }

    return buttons;
}

Victory::Focus Milestone::getFocusFromCountable(const std::string& countableText,
                                                const Ruleset* ruleset) const {
    const auto matched = unique::CountablesUtil::getMatching(countableText, ruleset);
    if (!matched.has_value()) {
        return Victory::Focus::Score;
    }

    switch (*matched) {
        case unique::Countables::Stats: {
            const auto stat = stats::StatUtil::safeValueOf(countableText);
            if (!stat.has_value()) {
                return Victory::Focus::Production;
            }
            switch (*stat) {
                case stats::Stat::Production:
                    return Victory::Focus::Production;
                case stats::Stat::Food:
                    return Victory::Focus::Production;
                case stats::Stat::Gold:
                    return Victory::Focus::Gold;
                case stats::Stat::Science:
                    return Victory::Focus::Science;
                case stats::Stat::Culture:
                    return Victory::Focus::Culture;
                case stats::Stat::Happiness:
                    return Victory::Focus::Gold;
                case stats::Stat::Faith:
                    return Victory::Focus::Faith;
            }
            return Victory::Focus::Production;
        }

        case unique::Countables::Cities:
        case unique::Countables::FilteredCities:
        case unique::Countables::FilteredBuildings:
        case unique::Countables::OwnedTiles:
            return Victory::Focus::Production;

        case unique::Countables::Units:
        case unique::Countables::FilteredUnits:
            return Victory::Focus::Military;

        case unique::Countables::PolicyBranches:
        case unique::Countables::FilteredPolicies:
            return Victory::Focus::Culture;

        case unique::Countables::TileResources:
        case unique::Countables::TileFilterTiles:
            return Victory::Focus::Production;

        default:
            return Victory::Focus::Score;
    }
}

Victory::Focus Milestone::getFocus(const logic::civilization::Civilization& civInfo) const {
    const MilestoneType milestoneType = requireMilestoneType(type, uniqueDescription);
    const auto hooks = currentMilestoneHooks();
    const logic::GameInfo* gameInfo = queryCivGameInfo(hooks, civInfo);
    const Ruleset* ruleset =
        gameInfo != nullptr ? queryGameInfoRuleset(hooks, *gameInfo) : nullptr;

    switch (milestoneType) {
        case MilestoneType::BuiltBuilding:
        case MilestoneType::BuildingBuiltGlobally: {
            if (ruleset != nullptr && hooks.getRulesetBuilding) {
                const Building* building = hooks.getRulesetBuilding(*ruleset, params.at(0));
                if (building == nullptr) {
                    throw std::out_of_range("Building not found in ruleset: " + params.at(0));
                }
                // Evaluates tech prerequisite check before defaulting to Production focus.
                if (hooks.isBuildingResearched && !hooks.isBuildingResearched(civInfo, *building)) {
                    return Victory::Focus::Science;
                }
            }
            return Victory::Focus::Production;
        }

        case MilestoneType::AddedSSPartsInCapital: {
            if (ruleset != nullptr && (hooks.getRulesetBuilding || hooks.getRulesetUnit)) {
                const Counter<std::string> incompleteParts = getIncompleteSpaceshipParts(civInfo);
                for (const std::string& partName : incompleteParts.keys()) {
                    const Building* building =
                        hooks.getRulesetBuilding ? hooks.getRulesetBuilding(*ruleset, partName)
                                                 : nullptr;
                    if (building != nullptr) {
                        if (hooks.isBuildingResearched &&
                            !hooks.isBuildingResearched(civInfo, *building)) {
                            return Victory::Focus::Science;
                        }
                        continue;
                    }
                    const unit::BaseUnit* baseUnit =
                        hooks.getRulesetUnit ? hooks.getRulesetUnit(*ruleset, partName) : nullptr;
                    if (baseUnit != nullptr) {
                        if (hooks.isUnitResearched &&
                            !hooks.isUnitResearched(civInfo, *baseUnit)) {
                            return Victory::Focus::Science;
                        }
                        continue;
                    }
                    if (hooks.getRulesetBuilding && hooks.getRulesetUnit) {
                        throw std::out_of_range(
                            "Spaceship part construction not found in ruleset: " + partName);
                    }
                }
            }
            return Victory::Focus::Production;
        }

        case MilestoneType::DestroyAllPlayers:
        case MilestoneType::CaptureAllCapitals:
            return Victory::Focus::Military;

        case MilestoneType::CompletePolicyBranches:
            return Victory::Focus::Culture;

        case MilestoneType::MoreCountableThanEachPlayer:
            return getFocusFromCountable(params.at(0), ruleset);

        case MilestoneType::HaveCountable:
            return getFocusFromCountable(params.at(1), ruleset);

        case MilestoneType::WinDiplomaticVote:
            return Victory::Focus::CityStates;

        case MilestoneType::ScoreAfterTimeOut:
            return Victory::Focus::Score;

        case MilestoneType::WorldReligion:
            return Victory::Focus::Faith;
    }

    return Victory::Focus::Score;
}

nlohmann::json Milestone::getFormattedLine() const {
    const MilestoneType milestoneType = requireMilestoneType(type, uniqueDescription);
    switch (milestoneType) {
        // Uses Wonder/ link prefix so wonder entries resolve properly in Civilopedia.
        case MilestoneType::BuiltBuilding:
            return nlohmann::json{
                {"text", uniqueDescription},
                {"link", "Wonder/" + params.at(0)}
            };
        case MilestoneType::BuildingBuiltGlobally:
            return nlohmann::json{
                {"text", uniqueDescription},
                {"link", "Wonder/" + params.at(0)}
            };
        case MilestoneType::WorldReligion:
            return nlohmann::json{
                {"text", uniqueDescription},
                {"link", "Tutorials/Religion"}
            };
        case MilestoneType::CompletePolicyBranches:
            return nlohmann::json{
                {"text", uniqueDescription},
                {"link", "Policies"}
            };
        default:
            return nlohmann::json{
                {"text", uniqueDescription},
                {"starred", true}
            };
    }
}

bool Milestone::equals(const Milestone& other) const {
    return uniqueDescription == other.uniqueDescription &&
           type == other.type &&
           params == other.params &&
           parentVictory_ == other.parentVictory_;
}

nlohmann::json Milestone::toJson() const {
    return nlohmann::json(uniqueDescription);
}

void Milestone::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(milestoneHooksMutex());
    milestoneHooksSlot() = std::move(hooks);
}

Milestone::RuntimeHooks Milestone::getRuntimeHooks() {
    return currentMilestoneHooks();
}

void Milestone::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(milestoneHooksMutex());
    milestoneHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const Milestone& milestone) {
    j = milestone.toJson();
}

} // namespace unciv::models::ruleset
