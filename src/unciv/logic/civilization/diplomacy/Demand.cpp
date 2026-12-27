#include "unciv/logic/civilization/diplomacy/Demand.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::logic::civilization::diplomacy {

namespace {

std::size_t demandIndex(Demand demand) {
    const int raw = static_cast<int>(demand);
    if (raw < 0 || raw >= static_cast<int>(DEMAND_COUNT)) {
        throw std::invalid_argument("Invalid Demand enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<DemandMetadata, DEMAND_COUNT>& metadataTable() {
    static const std::array<DemandMetadata, DEMAND_COUNT> kTable = {
        DemandMetadata{
            Demand::DontSpyOnUs,
            "DontSpyOnUs",
            DiplomacyFlags::AgreedToNotSendSpies,
            DiplomacyFlags::DiscoveredSpiesInOurCities,
            DiplomacyFlags::IgnoreThemSendingSpies,
            DiplomaticModifiers::RefusedToNotSendingSpiesToUs,
            DiplomaticModifiers::BetrayedPromiseToNotSendingSpiesToUs,
            DiplomaticModifiers::FulfilledPromiseToNotSpy,
            AlertType::DemandToStopSpyingOnUs,
            AlertType::SpyingOnUsDespiteOurPromise,
            "Stop spying on us.",
            "We see our people are not welcome in your lands... we will take our attention elsewhere.",
            "I'll do what's necessary for my empire to survive.",
            "Take back your spy and your broken promises.",
            "[civName] agreed to stop spying on us!",
            "[civName] refused to stop spying on us!",
            "We promised not to send spies to them ([turns] turns remaining)",
            "They promised not to send spies to us ([turns] turns remaining)"
        },
        DemandMetadata{
            Demand::DoNotSpreadReligion,
            "DoNotSpreadReligion",
            DiplomacyFlags::AgreedToNotSpreadReligion,
            DiplomacyFlags::SpreadReligionInOurCities,
            DiplomacyFlags::IgnoreThemSpreadingReligion,
            DiplomaticModifiers::RefusedToNotSpreadReligionToUs,
            DiplomaticModifiers::BetrayedPromiseToNotSpreadReligionToUs,
            DiplomaticModifiers::FulfilledPromiseToNotSpreadReligion,
            AlertType::DemandToStopSpreadingReligion,
            AlertType::ReligionSpreadDespiteOurPromise,
            "Please don't spread your religion to us.",
            "Very well, we shall spread our faith elsewhere.",
            "We shall do as we please.",
            "We noticed you have continued spreading your religion to us, despite your promise. This will have....consequences.",
            "[civName] agreed to stop spreading religion to us!",
            "[civName] refused to stop spreading religion to us!",
            "We promised not to spread religion to them ([turns] turns remaining)",
            "They promised not to spread religion to us ([turns] turns remaining)"
        },
        DemandMetadata{
            Demand::DoNotSettleNearUs,
            "DoNotSettleNearUs",
            DiplomacyFlags::AgreedToNotSettleNearUs,
            DiplomacyFlags::SettledCitiesNearUs,
            DiplomacyFlags::IgnoreThemSettlingNearUs,
            DiplomaticModifiers::RefusedToNotSettleCitiesNearUs,
            DiplomaticModifiers::BetrayedPromiseToNotSettleCitiesNearUs,
            DiplomaticModifiers::FulfilledPromiseToNotSettleCitiesNearUs,
            AlertType::DemandToStopSettlingCitiesNear,
            AlertType::CitySettledNearOtherCivDespiteOurPromise,
            "Please don't settle new cities near us.",
            "Very well, we shall look for new lands to settle.",
            "We shall do as we please.",
            "We noticed your new city near our borders, despite your promise. This will have....implications.",
            "[civName] agreed to stop settling cities near us!",
            "[civName] refused to stop settling cities near us!",
            "We promised not to settle near them ([turns] turns remaining)",
            "They promised not to settle near us ([turns] turns remaining)"
        },
        DemandMetadata{
            Demand::DoNotAttackUs,
            "DoNotAttackUs",
            DiplomacyFlags::AgreedToNotAttackUs,
            // First violation = notice military presence near border;
            // second violation = declare war after promising not to.
            DiplomacyFlags::MilitaryPresenceNearBorderOrAttackedUsDespitePromise,
            DiplomacyFlags::IgnoreMilitaryPresenceNearBorder,
            DiplomaticModifiers::RefusedToPromiseNotToAttackUs,
            DiplomaticModifiers::BetrayedPromiseToNotAttackUs,
            DiplomaticModifiers::FulfilledPromiseToNotAttackUs,
            AlertType::DemandToNotAttackUs,
            AlertType::AttackedUsDespitePromise,
            "We have noticed substantial military activity near our borders. How should we interpret this?",
            "Do not worry. Our soldiers are merely passing by.",
            "Our military stands ready to finish what diplomacy could not! (DECLARE WAR)",
            "You have exposed yourself as a treacherous warmonger.",
            "[civName] has promised not to attack us!",
            "[civName] declared war on us after we questioned the positioning of their military!",
            "We promised not to attack them ([turns] turns remaining)",
            "They promised not to attack us ([turns] turns remaining)"
        }
    };
    return kTable;
}

const std::unordered_map<std::string, Demand>& demandMap() {
    static const std::unordered_map<std::string, Demand> kMap = [] {
        std::unordered_map<std::string, Demand> map;
        map.reserve(DEMAND_COUNT);
        for (const auto& entry : metadataTable()) {
            map.emplace(entry.name, entry.demand);
        }
        return map;
    }();
    return kMap;
}

GameInfo* resolveGameInfoForCiv(const Civilization& civ,
                                const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivGameInfo) return hooks.getCivGameInfo(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
    if (const auto h = map::mapunit::MapUnit::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
    if (const auto h = models::ruleset::unique::GameContext::getRuntimeHooks(); h.getCivGameInfo) {
        return h.getCivGameInfo(&civ);
    }
    return nullptr;
}

bool resolveIsEspionageEnabled(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const GameInfo* gi = resolveGameInfoForCiv(civ, hooks);
    if (gi == nullptr) return false;
    if (hooks.isGameInfoEspionageEnabled) return hooks.isGameInfoEspionageEnabled(*gi);
    if (const auto h = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
        h.isEspionageEnabled) {
        return h.isEspionageEnabled(gi);
    }
    if (hooks.getGameInfoParameters) {
        if (const auto* params = hooks.getGameInfoParameters(*gi)) {
            return params->espionageEnabled;
        }
    }
    if (const auto h = city::City::getRuntimeHooks(); h.getGameInfoParameters) {
        if (const auto* params = h.getGameInfoParameters(*gi)) {
            return params->espionageEnabled;
        }
    }
    return false;
}

bool resolveIsReligionEnabled(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    const GameInfo* gi = resolveGameInfoForCiv(civ, hooks);
    if (gi == nullptr) return false;
    if (hooks.isGameInfoReligionEnabled) return hooks.isGameInfoReligionEnabled(*gi);
    if (const auto h = city::City::getRuntimeHooks(); h.isGameInfoReligionEnabled) {
        return h.isGameInfoReligionEnabled(*gi);
    }
    if (const auto h = managers::ReligionManager::getRuntimeHooks(); h.isGameInfoReligionEnabled) {
        return h.isGameInfoReligionEnabled(*gi);
    }
    return false;
}

} // namespace

const std::array<Demand, DEMAND_COUNT>& DemandUtil::entries() {
    static const std::array<Demand, DEMAND_COUNT> kEntries = {
        Demand::DontSpyOnUs,
        Demand::DoNotSpreadReligion,
        Demand::DoNotSettleNearUs,
        Demand::DoNotAttackUs
    };
    return kEntries;
}

const std::array<Demand, DEMAND_COUNT>& DemandUtil::values() {
    return entries();
}

const DemandMetadata& DemandUtil::metadata(Demand demand) {
    return metadataTable()[demandIndex(demand)];
}

const std::string& DemandUtil::name(Demand demand) {
    return metadata(demand).name;
}

int DemandUtil::ordinal(Demand demand) {
    return static_cast<int>(demandIndex(demand));
}

bool DemandUtil::show(Demand demand, const Civilization& civ) {
    switch (demand) {
        case Demand::DontSpyOnUs:
            return resolveIsEspionageEnabled(civ);
        case Demand::DoNotSpreadReligion:
            return resolveIsReligionEnabled(civ);
        case Demand::DoNotSettleNearUs:
            return true;
        case Demand::DoNotAttackUs:
            // This ultimatum is currently issued only by AI civilizations to human players.
            return false;
    }
    return true;
}

std::optional<Demand> DemandUtil::fromDemandAlert(AlertType alert) noexcept {
    for (const auto& entry : metadataTable()) {
        if (entry.demandAlert == alert) {
            return entry.demand;
        }
    }
    return std::nullopt;
}

std::optional<Demand> DemandUtil::fromViolationAlert(AlertType alert) noexcept {
    for (const auto& entry : metadataTable()) {
        if (entry.violationDiscoveredAlert == alert) {
            return entry.demand;
        }
    }
    return std::nullopt;
}

Demand DemandUtil::valueOf(std::string_view demandName) {
    const auto parsed = safeValueOf(demandName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::diplomacy::Demand." +
            std::string(demandName));
    }
    return *parsed;
}

std::optional<Demand> DemandUtil::safeValueOf(std::string_view demandName) {
    const auto& map = demandMap();
    const auto it = map.find(std::string(demandName));
    if (it == map.end()) return std::nullopt;
    return it->second;
}

bool DemandUtil::isValid(std::string_view demandName) {
    return safeValueOf(demandName).has_value();
}

const gdx::OrderedSet<std::string>& DemandUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entry : metadataTable()) {
            out.insert(entry.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json DemandUtil::toJson(Demand demand) {
    return nlohmann::json(name(demand));
}

Demand DemandUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for Demand");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const DemandMetadata& demandMetadata(Demand demand) {
    return DemandUtil::metadata(demand);
}

const std::string& demandName(Demand demand) {
    return DemandUtil::name(demand);
}

int demandOrdinal(Demand demand) {
    return DemandUtil::ordinal(demand);
}

bool demandShow(Demand demand, const Civilization& civ) {
    return DemandUtil::show(demand, civ);
}

Demand demandValueOf(std::string_view demandName) {
    return DemandUtil::valueOf(demandName);
}

std::optional<Demand> demandSafeValueOf(std::string_view demandName) {
    return DemandUtil::safeValueOf(demandName);
}

std::ostream& operator<<(std::ostream& os, Demand demand) {
    return os << DemandUtil::name(demand);
}

void to_json(nlohmann::json& j, Demand demand) {
    j = DemandUtil::toJson(demand);
}

void from_json(const nlohmann::json& j, Demand& demand) {
    demand = DemandUtil::fromJson(j);
}

} // namespace unciv::logic::civilization::diplomacy
