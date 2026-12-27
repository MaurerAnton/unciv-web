#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DeclareWar.hpp"
#include "unciv/logic/civilization/diplomacy/Demand.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyFunctions.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/trade/TradeEvaluation.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::logic::civilization::diplomacy {

namespace {

// Canonical string constants mirroring com.unciv.Constants
constexpr std::string_view kConstPeaceTreaty = "Peace Treaty";
constexpr std::string_view kConstOpenBorders = "Open Borders";

std::mutex& diplomacyHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

DiplomacyManager::RuntimeHooks& diplomacyHooksSlot() {
    static DiplomacyManager::RuntimeHooks hooks;
    return hooks;
}

DiplomacyManager::RuntimeHooks currentDiplomacyHooks() {
    std::lock_guard<std::mutex> lock(diplomacyHooksMutex());
    return diplomacyHooksSlot();
}

constexpr float toPercent(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

int roundToInt(float value) noexcept {
    return static_cast<int>(std::floor(value + 0.5f));
}

float floatSign(float value) noexcept {
    if (value > 0.0f) return 1.0f;
    if (value < 0.0f) return -1.0f;
    return 0.0f;
}

int compareEnumSign(RelationshipLevel lhs, RelationshipLevel rhs) noexcept {
    const int a = static_cast<int>(lhs);
    const int b = static_cast<int>(rhs);
    if (a < b) return -1;
    if (a > b) return 1;
    return 0;
}

float parseFloatOrZero(std::string_view s) {
    const auto parsed = gdx::str::toFloatOrNull(s);
    return parsed.value_or(0.0f);
}

int parseIntOrZero(std::string_view s) {
    const auto parsed = gdx::str::toIntOrNull(s);
    return parsed.value_or(0);
}

int parseJsonInt(const nlohmann::json& raw, int fallback) {
    const nlohmann::json& j = json::detail::unwrapGdxValue(raw);
    if (j.is_number_integer()) return j.get<int>();
    if (j.is_number_unsigned()) return static_cast<int>(j.get<std::uint64_t>());
    if (j.is_number_float()) return static_cast<int>(j.get<double>());
    if (j.is_string()) {
        const auto parsed = gdx::str::toIntOrNull(j.get_ref<const std::string&>());
        if (parsed.has_value()) return *parsed;
    }
    return fallback;
}

float parseJsonFloat(const nlohmann::json& raw, float fallback) {
    const nlohmann::json& j = json::detail::unwrapGdxValue(raw);
    if (j.is_number()) return j.get<float>();
    if (j.is_string()) {
        const auto parsed = gdx::str::toFloatOrNull(j.get_ref<const std::string&>());
        if (parsed.has_value()) return *parsed;
    }
    return fallback;
}

// --- Enum metadata tables ---

std::size_t relationshipLevelIndex(RelationshipLevel level) {
    const int raw = static_cast<int>(level);
    if (raw < 0 || raw >= static_cast<int>(RELATIONSHIP_LEVEL_COUNT)) {
        throw std::invalid_argument("Invalid RelationshipLevel enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, RELATIONSHIP_LEVEL_COUNT>& relationshipLevelNamesTable() {
    static const std::array<std::string, RELATIONSHIP_LEVEL_COUNT> kNames = {
        "Unforgivable",
        "Enemy",
        "Afraid",
        "Competitor",
        "Neutral",
        "Favorable",
        "Friend",
        "Ally"
    };
    return kNames;
}

const std::array<gdx::Color, RELATIONSHIP_LEVEL_COUNT>& relationshipLevelColorsTable() {
    static const std::array<gdx::Color, RELATIONSHIP_LEVEL_COUNT> kColors = {
        gdx::Color::BROWN,
        gdx::Color::ORANGE,
        gdx::Color::YELLOW,
        gdx::Color::GRAY,
        gdx::Color::WHITE,
        gdx::Color(0x14cc3cffu), // HSV(133, 90, 80)
        gdx::Color::ROYAL,
        gdx::Color::CYAN
    };
    return kColors;
}

const std::unordered_map<std::string, RelationshipLevel>& relationshipLevelMap() {
    static const std::unordered_map<std::string, RelationshipLevel> kMap = [] {
        std::unordered_map<std::string, RelationshipLevel> map;
        map.reserve(RELATIONSHIP_LEVEL_COUNT);
        const auto& entries = RelationshipLevelUtil::entries();
        const auto& names = relationshipLevelNamesTable();
        for (std::size_t i = 0; i < RELATIONSHIP_LEVEL_COUNT; ++i) {
            map.emplace(names[i], entries[i]);
        }
        return map;
    }();
    return kMap;
}

std::size_t diplomacyFlagIndex(DiplomacyFlags flag) {
    const int raw = static_cast<int>(flag);
    if (raw < 0 || raw >= static_cast<int>(DIPLOMACY_FLAGS_COUNT)) {
        throw std::invalid_argument("Invalid DiplomacyFlags enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, DIPLOMACY_FLAGS_COUNT>& diplomacyFlagsNamesTable() {
    static const std::array<std::string, DIPLOMACY_FLAGS_COUNT> kNames = {
        "DeclinedLuxExchange",
        "DeclinedPeace",
        "DeclinedResearchAgreement",
        "DeclinedEmbassy",
        "DeclinedOpenBorders",
        "DeclaredWar",
        "DeclarationOfFriendship",
        "DeclinedDeclarationOfFriendship",
        "DefensivePact",
        "DeclinedDefensivePact",
        "DeclinedJoinWarOffer",
        "ResearchAgreement",
        "BorderConflict",
        "TilesStolen",

        "SettledCitiesNearUs",
        "AgreedToNotSettleNearUs",
        "IgnoreThemSettlingNearUs",

        "SpreadReligionInOurCities",
        "AgreedToNotSpreadReligion",
        "IgnoreThemSpreadingReligion",

        "DiscoveredSpiesInOurCities",
        "AgreedToNotSendSpies",
        "IgnoreThemSendingSpies",

        "AgreedToNotAttackUs",
        "MilitaryPresenceNearBorderOrAttackedUsDespitePromise",
        "IgnoreMilitaryPresenceNearBorder",

        "ProvideMilitaryUnit",
        "MarriageCooldown",
        "NotifiedAfraid",
        "RecentlyPledgedProtection",
        "RecentlyWithdrewProtection",
        "AngerFreeIntrusion",

        "RememberDestroyedProtectedMinor",
        "RememberAttackedProtectedMinor",
        "RememberBulliedProtectedMinor",
        "RememberSidedWithProtectedMinor",

        "Denunciation",
        "WaryOf",
        "Bullied",
        "RecentlyAttacked",
        "ResourceTradesCutShort"
    };
    return kNames;
}

const std::unordered_map<std::string, DiplomacyFlags>& diplomacyFlagsMap() {
    static const std::unordered_map<std::string, DiplomacyFlags> kMap = [] {
        std::unordered_map<std::string, DiplomacyFlags> map;
        map.reserve(DIPLOMACY_FLAGS_COUNT);
        const auto& entries = DiplomacyFlagsUtil::entries();
        const auto& names = diplomacyFlagsNamesTable();
        for (std::size_t i = 0; i < DIPLOMACY_FLAGS_COUNT; ++i) {
            map.emplace(names[i], entries[i]);
        }
        return map;
    }();
    return kMap;
}

std::size_t diplomaticModifierIndex(DiplomaticModifiers modifier) {
    const int raw = static_cast<int>(modifier);
    if (raw < 0 || raw >= static_cast<int>(DIPLOMATIC_MODIFIERS_COUNT)) {
        throw std::invalid_argument("Invalid DiplomaticModifiers enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, DIPLOMATIC_MODIFIERS_COUNT>& diplomaticModifiersNamesTable() {
    static const std::array<std::string, DIPLOMATIC_MODIFIERS_COUNT> kNames = {
        "DeclaredWarOnUs",
        "WarMongerer",
        "CapturedOurCities",
        "DeclaredFriendshipWithOurEnemies",
        "BetrayedDeclarationOfFriendship",
        "SignedDefensivePactWithOurEnemies",
        "BetrayedDefensivePact",
        "Denunciation",
        "DenouncedOurAllies",
        "RefusedToNotSettleCitiesNearUs",
        "RefusedToNotSpreadReligionToUs",
        "RefusedToNotSendingSpiesToUs",
        "RefusedToPromiseNotToAttackUs",
        "BetrayedPromiseToNotSettleCitiesNearUs",
        "BetrayedPromiseToNotSpreadReligionToUs",
        "BetrayedPromiseToNotSendingSpiesToUs",
        "BetrayedPromiseToNotAttackUs",
        "BetrayedPromiseToNotAttackOtherCiv",

        "UnacceptableDemands",
        "UsedNuclearWeapons",
        "StealingTerritory",
        "DestroyedProtectedMinor",
        "AttackedProtectedMinor",
        "AttackedAlliedMinor",
        "BulliedProtectedMinor",
        "SidedWithProtectedMinor",
        "SpiedOnUs",
        "StoleOurAlly",

        "EstablishedEmbassy",
        "ReceivedEmbassy",
        "SharedEmbassies",
        "YearsOfPeace",
        "SharedEnemy",
        "LiberatedCity",
        "DeclarationOfFriendship",
        "DeclaredFriendshipWithOurAllies",
        "DefensivePact",
        "SignedDefensivePactWithOurAllies",
        "DenouncedOurEnemies",
        "OpenBorders",
        "FulfilledPromiseToNotSettleCitiesNearUs",
        "FulfilledPromiseToNotSpreadReligion",
        "FulfilledPromiseToNotSpy",
        "FulfilledPromiseToNotAttackUs",
        "GaveUsUnits",
        "GaveUsGifts",
        "ReturnedCapturedUnits",
        "BelieveSameReligion"
    };
    return kNames;
}

const std::array<std::string, DIPLOMATIC_MODIFIERS_COUNT>& diplomaticModifiersTextsTable() {
    static const std::array<std::string, DIPLOMATIC_MODIFIERS_COUNT> kTexts = {
        "You declared war on us!",
        "Your warmongering ways are unacceptable to us.",
        "You have captured our cities!",
        "You have declared friendship with our enemies!",
        "Your so-called 'friendship' is worth nothing.",
        "You have signed a defensive pact with our enemy!",
        "Your so-called 'defensive pact' is worth nothing.",
        "You have publicly denounced us!",
        "You have denounced our allies",
        "You refused to stop settling cities near us",
        "You refused to stop spreading religion to us",
        "You refused to stop spying on us",
        "You declared war on us after we questioned the positioning of your military.",
        "You betrayed your promise to not settle cities near us",
        "You betrayed your promise to not spread your religion to us",
        "You betrayed your promise to stop spying on us",
        "You betrayed your promise to not attack us!",
        "You were observed betraying your promise to not declare war!",

        "Your arrogant demands are in bad taste",
        "Your use of nuclear weapons is disgusting!",
        "You have stolen our lands!",
        "You destroyed City-States that were under our protection!",
        "You attacked City-States that were under our protection!",
        "You attacked our allied City-States!",
        "You demanded tribute from City-States that were under our protection!",
        "You sided with a City-State over us",
        "You spied on us!",
        "You took the alliance we had with a City-State",

        "We have an embassy in your capital",
        "You have an embassy in our capital",
        "We have shared embassies",
        "Years of peace have strengthened our relations.",
        "Our mutual military struggle brings us closer together.",
        "We applaud your liberation of conquered cities!",
        "We have signed a public declaration of friendship",
        "You have declared friendship with our allies",
        "We have signed a promise to protect each other.",
        "You have signed a defensive pact with our ally",
        "You have denounced our enemies",
        "Our open borders have brought us closer together.",
        "You fulfilled your promise to stop settling cities near us!",
        "You fulfilled your promise to stop spreading religion to us!",
        "You fulfilled your promise to stop spying on us!",
        "You fulfilled your promise to not attack us!",
        "You gave us units!",
        "We appreciate your gifts",
        "You returned captured units to us",
        "We believe in the same religion"
    };
    return kTexts;
}

// --- RuntimeHook resolution helpers with automatic fallback to lower-layer registries ---

GameInfo* resolveCivGameInfo(const Civilization& civ,
                             const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivGameInfo) return hooks.getCivGameInfo(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
    if (const auto h = trade::TradeLogic::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
    if (const auto h = map::mapunit::MapUnit::getRuntimeHooks(); h.getCivGameInfo) return h.getCivGameInfo(civ);
    if (const auto h = models::ruleset::unique::GameContext::getRuntimeHooks(); h.getCivGameInfo) {
        return h.getCivGameInfo(&civ);
    }
    return nullptr;
}

const models::ruleset::Ruleset* resolveGameInfoRuleset(const GameInfo& gameInfo,
                                                       const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getGameInfoRuleset) return hooks.getGameInfoRuleset(gameInfo);
    if (const auto h = city::City::getRuntimeHooks(); h.getGameInfoRuleset) return h.getGameInfoRuleset(gameInfo);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.getGameInfoRuleset) return h.getGameInfoRuleset(gameInfo);
    if (const auto h = map::mapunit::MapUnit::getRuntimeHooks(); h.getGameInfoRuleset) return h.getGameInfoRuleset(gameInfo);
    return nullptr;
}

const models::ruleset::Ruleset* resolveCivRuleset(const Civilization& civ,
                                                  const DiplomacyManager::RuntimeHooks& hooks) {
    if (const GameInfo* gi = resolveCivGameInfo(civ, hooks)) {
        if (const auto* rs = resolveGameInfoRuleset(*gi, hooks)) return rs;
    }
    if (const auto h = trade::TradeLogic::getRuntimeHooks(); h.getCivRuleset) return h.getCivRuleset(civ);
    return nullptr;
}

const models::ruleset::Speed& resolveCivSpeed(const Civilization& civ,
                                              const DiplomacyManager::RuntimeHooks& hooks) {
    static const models::ruleset::Speed kDefaultSpeed;
    if (const GameInfo* gi = resolveCivGameInfo(civ, hooks)) {
        if (hooks.getGameInfoSpeed) {
            if (const auto* sp = hooks.getGameInfoSpeed(*gi)) return *sp;
        }
        if (const auto h = city::City::getRuntimeHooks(); h.getGameInfoSpeed) {
            if (const auto* sp = h.getGameInfoSpeed(*gi)) return *sp;
        }
    }
    if (const auto h = trade::TradeLogic::getRuntimeHooks(); h.getCivSpeed) {
        if (const auto* sp = h.getCivSpeed(civ)) return *sp;
    }
    return kDefaultSpeed;
}

Civilization* resolveGameInfoCiv(GameInfo& gameInfo,
                                 const std::string& civId,
                                 const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getGameInfoCivilization) return hooks.getGameInfoCivilization(gameInfo, civId);
    if (const auto h = city::City::getRuntimeHooks(); h.getGameInfoCivilization) {
        return h.getGameInfoCivilization(gameInfo, civId);
    }
    if (const auto h = trade::TradeLogic::getRuntimeHooks(); h.getGameInfoCivilization) {
        return h.getGameInfoCivilization(gameInfo, civId);
    }
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.getGameInfoCivilization) {
        return h.getGameInfoCivilization(gameInfo, civId);
    }
    if (const auto h = map::mapunit::MapUnit::getRuntimeHooks(); h.getGameInfoCivilization) {
        return h.getGameInfoCivilization(gameInfo, civId);
    }
    return nullptr;
}

std::vector<Civilization*> resolveGameInfoCivs(const GameInfo& gameInfo,
                                               const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getGameInfoCivilizations) return hooks.getGameInfoCivilizations(gameInfo);
    if (const auto h = city::City::getRuntimeHooks(); h.getGameInfoCivilizations) {
        return h.getGameInfoCivilizations(gameInfo);
    }
    return {};
}

std::string resolveCivId(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivId) return hooks.getCivId(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivId) return h.getCivId(civ);
    if (const auto h = PopupAlert::getRuntimeHooks(); h.getCivId) return h.getCivId(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.getCivId) return h.getCivId(civ);
    if (const auto h = models::ruleset::unique::GameContext::getRuntimeHooks(); h.getCivId) {
        return h.getCivId(&civ).value_or("");
    }
    return {};
}

std::string resolveCivName(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivName) return hooks.getCivName(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivName) return h.getCivName(civ);
    if (const auto h = PopupAlert::getRuntimeHooks(); h.getCivName) return h.getCivName(civ);
    return resolveCivId(civ, hooks);
}

models::ruleset::unique::GameContext resolveCivState(const Civilization& civ,
                                                     const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivState) return hooks.getCivState(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivState) return h.getCivState(civ);
    if (const auto h = map::mapunit::MapUnit::getRuntimeHooks(); h.getCivState) return h.getCivState(civ);
    return models::ruleset::unique::GameContext(const_cast<Civilization*>(&civ));
}

bool resolveIsHuman(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivHuman) return hooks.isCivHuman(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivHuman) return h.isCivHuman(civ);
    if (const auto h = trade::TradeLogic::getRuntimeHooks(); h.isCivHuman) return h.isCivHuman(civ);
    return false;
}

bool resolveIsMajor(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivMajor) return hooks.isCivMajor(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivMajor) return h.isCivMajor(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.isCivMajor) return h.isCivMajor(civ);
    return false;
}

bool resolveIsCityState(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivCityState) return hooks.isCivCityState(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivCityState) return h.isCivCityState(civ);
    if (const auto h = map::mapunit::MapUnit::getRuntimeHooks(); h.isCivCityState) {
        return h.isCivCityState(civ);
    }
    return false;
}

bool resolveIsSpectator(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivSpectator) return hooks.isCivSpectator(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.isCivSpectator) return h.isCivSpectator(civ);
    if (const auto h = map::mapunit::MapUnit::getRuntimeHooks(); h.isCivSpectator) {
        return h.isCivSpectator(civ);
    }
    return false;
}

bool resolveIsDefeated(const Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivDefeated) return hooks.isCivDefeated(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivDefeated) return h.isCivDefeated(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.isCivDefeated) return h.isCivDefeated(civ);
    return false;
}

bool resolveIsAtWarWith(const Civilization& civ,
                        const Civilization& other,
                        const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.isCivAtWarWith) return hooks.isCivAtWarWith(civ, other);
    if (const auto h = city::City::getRuntimeHooks(); h.isCivAtWarWith) {
        return h.isCivAtWarWith(civ, other);
    }
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.isCivAtWarWith) {
        return h.isCivAtWarWith(civ, other);
    }
    return false;
}

std::vector<Civilization*> resolveKnownCivs(const Civilization& civ,
                                            const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivKnownCivs) return hooks.getCivKnownCivs(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivKnownCivs) return h.getCivKnownCivs(civ);
    if (const auto h = trade::TradeLogic::getRuntimeHooks(); h.getCivKnownCivs) {
        return h.getCivKnownCivs(civ);
    }
    return {};
}

std::vector<Civilization*> resolveKnownCivsWithSpectators(
    const Civilization& civ,
    const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivKnownCivsWithSpectators) return hooks.getCivKnownCivsWithSpectators(civ);
    if (const auto h = managers::TechManager::getRuntimeHooks(); h.getCivKnownCivsWithSpectators) {
        return h.getCivKnownCivsWithSpectators(civ);
    }
    return resolveKnownCivs(civ, hooks);
}

std::vector<city::City*> resolveCivCities(const Civilization& civ,
                                          const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivCities) return hooks.getCivCities(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivCities) return h.getCivCities(civ);
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.getCivCities) return h.getCivCities(civ);
    return {};
}

city::City* resolveCivCapital(const Civilization& civ,
                              const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivCapital) return hooks.getCivCapital(civ);
    if (const auto h = city::City::getRuntimeHooks(); h.getCivCapital) return h.getCivCapital(civ);
    for (city::City* c : resolveCivCities(civ, hooks)) {
        if (c != nullptr && c->isCapital()) return c;
    }
    return nullptr;
}

std::vector<map::mapunit::MapUnit*> resolveCivUnits(const Civilization& civ,
                                                    const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivUnits) return hooks.getCivUnits(civ);
    if (hooks.getCivUnitManager) {
        if (auto* um = hooks.getCivUnitManager(const_cast<Civilization&>(civ))) {
            return um->getCivUnits();
        }
    }
    if (const auto h = map::tile::Tile::getRuntimeHooks(); h.getCivUnits) return h.getCivUnits(civ);
    return {};
}

DiplomacyManager* resolveDiplomacyManager(const Civilization& civ,
                                          const Civilization& other,
                                          const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivDiplomacyManager) return hooks.getCivDiplomacyManager(civ, other);
    if (const auto h = PopupAlert::getRuntimeHooks(); h.getDiplomacyManager) {
        return h.getDiplomacyManager(const_cast<Civilization&>(civ),
                                     const_cast<Civilization&>(other));
    }
    return nullptr;
}

Civilization* resolveAllyCiv(const Civilization& civ,
                             const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivAllyCiv) return hooks.getCivAllyCiv(civ);
    return nullptr;
}

bool resolveCivHasUnique(const Civilization& civ,
                         models::ruleset::unique::UniqueType uniqueType,
                         const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.civHasUnique) return hooks.civHasUnique(civ, uniqueType);
    if (const auto h = city::City::getRuntimeHooks(); h.civHasUnique) {
        return h.civHasUnique(civ, uniqueType);
    }
    return false;
}

void resolveForEachMatchingUnique(
    const Civilization& civ,
    models::ruleset::unique::UniqueType uniqueType,
    const DiplomacyManager::RuntimeHooks& hooks,
    const std::function<void(const models::ruleset::unique::Unique&)>& op) {
    const auto state = resolveCivState(civ, hooks);
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.forEachCivMatchingUnique) {
        h.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (hooks.getCivMatchingUniques) {
        for (const auto* u : hooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) op(*u);
        }
    }
}

void resolveForEachTriggeredUnique(
    const Civilization& civ,
    models::ruleset::unique::UniqueType trigger,
    const models::ruleset::unique::GameContext& gameContext,
    bool ignoreCities,
    const DiplomacyManager::RuntimeHooks& hooks,
    const std::function<void(const models::ruleset::unique::Unique&)>& op) {
    const std::function<bool(const models::ruleset::unique::Unique&)> noFilter = {};
    if (hooks.forEachCivTriggeredUnique) {
        hooks.forEachCivTriggeredUnique(civ, trigger, gameContext, noFilter, ignoreCities, op);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.forEachCivTriggeredUnique) {
        h.forEachCivTriggeredUnique(civ, trigger, gameContext, noFilter, ignoreCities, op);
        return;
    }
    if (hooks.getCivTriggeredUniques) {
        for (const auto* u : hooks.getCivTriggeredUniques(civ, trigger, gameContext, noFilter)) {
            if (u != nullptr) op(*u);
        }
    }
}

bool resolveCivMatchesFilter(const Civilization& civ,
                             std::string_view filter,
                             const DiplomacyManager::RuntimeHooks& hooks) {
    const auto state = resolveCivState(civ, hooks);
    if (hooks.civMatchesFilter) return hooks.civMatchesFilter(civ, filter, state, true);
    if (const auto h = city::City::getRuntimeHooks(); h.civMatchesFilter) {
        return h.civMatchesFilter(civ, filter, state, true);
    }
    return false;
}

void resolveUpdateCivResources(Civilization& civ, const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.updateCivResources) {
        hooks.updateCivResources(civ);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.updateCivResources) {
        h.updateCivResources(civ);
    }
}

void resolveAddNotification(Civilization& civ,
                            const std::string& text,
                            const std::vector<std::shared_ptr<NotificationAction>>& actions,
                            NotificationCategory category,
                            const std::vector<std::string>& icons,
                            const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.addCivNotification) {
        h.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto h = PopupAlert::getRuntimeHooks(); h.addCivNotification) {
        h.addCivNotification(civ, text, actions, category, icons);
    }
}

void resolveAddPopupAlert(Civilization& civ,
                          const PopupAlert& popup,
                          const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.addCivPopupAlert) {
        hooks.addCivPopupAlert(civ, popup);
        return;
    }
    if (const auto h = city::City::getRuntimeHooks(); h.addCivPopupAlert) {
        h.addCivPopupAlert(civ, popup);
    }
}

const managers::ReligionManager* resolveReligionManager(const Civilization& civ,
                                                        const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivReligionManager) return hooks.getCivReligionManager(civ);
    if (const auto h = managers::ReligionManager::getRuntimeHooks(); h.getCivReligionManager) {
        return h.getCivReligionManager(civ);
    }
    return nullptr;
}

CityStateFunctions resolveCityStateFunctions(Civilization& civ,
                                             const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivCityStateFunctions) {
        if (auto* csf = hooks.getCivCityStateFunctions(civ)) return *csf;
    }
    return CityStateFunctions(civ);
}

DiplomacyFunctions resolveDiplomacyFunctions(Civilization& civ,
                                             const DiplomacyManager::RuntimeHooks& hooks) {
    if (hooks.getCivDiplomacyFunctions) {
        if (auto* df = hooks.getCivDiplomacyFunctions(civ)) return *df;
    }
    return DiplomacyFunctions(civ);
}

} // namespace

// ============================================================================
// RelationshipLevelUtil
// ============================================================================

const std::array<RelationshipLevel, RELATIONSHIP_LEVEL_COUNT>& RelationshipLevelUtil::entries() {
    static const std::array<RelationshipLevel, RELATIONSHIP_LEVEL_COUNT> kEntries = {
        RelationshipLevel::Unforgivable,
        RelationshipLevel::Enemy,
        RelationshipLevel::Afraid,
        RelationshipLevel::Competitor,
        RelationshipLevel::Neutral,
        RelationshipLevel::Favorable,
        RelationshipLevel::Friend,
        RelationshipLevel::Ally
    };
    return kEntries;
}

const std::array<RelationshipLevel, RELATIONSHIP_LEVEL_COUNT>& RelationshipLevelUtil::values() {
    return entries();
}

const std::string& RelationshipLevelUtil::name(RelationshipLevel level) {
    return relationshipLevelNamesTable()[relationshipLevelIndex(level)];
}

const gdx::Color& RelationshipLevelUtil::color(RelationshipLevel level) {
    return relationshipLevelColorsTable()[relationshipLevelIndex(level)];
}

int RelationshipLevelUtil::ordinal(RelationshipLevel level) {
    return static_cast<int>(relationshipLevelIndex(level));
}

RelationshipLevel RelationshipLevelUtil::plus(RelationshipLevel level, int delta) noexcept {
    const int newOrdinal = std::clamp(
        static_cast<int>(level) + delta,
        0,
        static_cast<int>(RELATIONSHIP_LEVEL_COUNT) - 1);
    return static_cast<RelationshipLevel>(newOrdinal);
}

RelationshipLevel RelationshipLevelUtil::valueOf(std::string_view levelName) {
    const auto parsed = safeValueOf(levelName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::diplomacy::RelationshipLevel." +
            std::string(levelName));
    }
    return *parsed;
}

std::optional<RelationshipLevel> RelationshipLevelUtil::safeValueOf(std::string_view levelName) {
    const auto& map = relationshipLevelMap();
    const auto it = map.find(std::string(levelName));
    if (it == map.end()) return std::nullopt;
    return it->second;
}

bool RelationshipLevelUtil::isValid(std::string_view levelName) {
    return safeValueOf(levelName).has_value();
}

const gdx::OrderedSet<std::string>& RelationshipLevelUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : relationshipLevelNamesTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json RelationshipLevelUtil::toJson(RelationshipLevel level) {
    return nlohmann::json(name(level));
}

RelationshipLevel RelationshipLevelUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for RelationshipLevel");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

RelationshipLevel operator+(RelationshipLevel level, int delta) noexcept {
    return RelationshipLevelUtil::plus(level, delta);
}

const std::string& relationshipLevelName(RelationshipLevel level) {
    return RelationshipLevelUtil::name(level);
}

const gdx::Color& relationshipLevelColor(RelationshipLevel level) {
    return RelationshipLevelUtil::color(level);
}

int relationshipLevelOrdinal(RelationshipLevel level) {
    return RelationshipLevelUtil::ordinal(level);
}

RelationshipLevel relationshipLevelValueOf(std::string_view levelName) {
    return RelationshipLevelUtil::valueOf(levelName);
}

std::optional<RelationshipLevel> relationshipLevelSafeValueOf(std::string_view levelName) {
    return RelationshipLevelUtil::safeValueOf(levelName);
}

std::ostream& operator<<(std::ostream& os, RelationshipLevel level) {
    return os << RelationshipLevelUtil::name(level);
}

void to_json(nlohmann::json& j, RelationshipLevel level) {
    j = RelationshipLevelUtil::toJson(level);
}

void from_json(const nlohmann::json& j, RelationshipLevel& level) {
    level = RelationshipLevelUtil::fromJson(j);
}

// ============================================================================
// DiplomacyFlagsUtil
// ============================================================================

const std::array<DiplomacyFlags, DIPLOMACY_FLAGS_COUNT>& DiplomacyFlagsUtil::entries() {
    static const std::array<DiplomacyFlags, DIPLOMACY_FLAGS_COUNT> kEntries = {
        DiplomacyFlags::DeclinedLuxExchange,
        DiplomacyFlags::DeclinedPeace,
        DiplomacyFlags::DeclinedResearchAgreement,
        DiplomacyFlags::DeclinedEmbassy,
        DiplomacyFlags::DeclinedOpenBorders,
        DiplomacyFlags::DeclaredWar,
        DiplomacyFlags::DeclarationOfFriendship,
        DiplomacyFlags::DeclinedDeclarationOfFriendship,
        DiplomacyFlags::DefensivePact,
        DiplomacyFlags::DeclinedDefensivePact,
        DiplomacyFlags::DeclinedJoinWarOffer,
        DiplomacyFlags::ResearchAgreement,
        DiplomacyFlags::BorderConflict,
        DiplomacyFlags::TilesStolen,

        DiplomacyFlags::SettledCitiesNearUs,
        DiplomacyFlags::AgreedToNotSettleNearUs,
        DiplomacyFlags::IgnoreThemSettlingNearUs,

        DiplomacyFlags::SpreadReligionInOurCities,
        DiplomacyFlags::AgreedToNotSpreadReligion,
        DiplomacyFlags::IgnoreThemSpreadingReligion,

        DiplomacyFlags::DiscoveredSpiesInOurCities,
        DiplomacyFlags::AgreedToNotSendSpies,
        DiplomacyFlags::IgnoreThemSendingSpies,

        DiplomacyFlags::AgreedToNotAttackUs,
        DiplomacyFlags::MilitaryPresenceNearBorderOrAttackedUsDespitePromise,
        DiplomacyFlags::IgnoreMilitaryPresenceNearBorder,

        DiplomacyFlags::ProvideMilitaryUnit,
        DiplomacyFlags::MarriageCooldown,
        DiplomacyFlags::NotifiedAfraid,
        DiplomacyFlags::RecentlyPledgedProtection,
        DiplomacyFlags::RecentlyWithdrewProtection,
        DiplomacyFlags::AngerFreeIntrusion,

        DiplomacyFlags::RememberDestroyedProtectedMinor,
        DiplomacyFlags::RememberAttackedProtectedMinor,
        DiplomacyFlags::RememberBulliedProtectedMinor,
        DiplomacyFlags::RememberSidedWithProtectedMinor,

        DiplomacyFlags::Denunciation,
        DiplomacyFlags::WaryOf,
        DiplomacyFlags::Bullied,
        DiplomacyFlags::RecentlyAttacked,
        DiplomacyFlags::ResourceTradesCutShort
    };
    return kEntries;
}

const std::array<DiplomacyFlags, DIPLOMACY_FLAGS_COUNT>& DiplomacyFlagsUtil::values() {
    return entries();
}

const std::string& DiplomacyFlagsUtil::name(DiplomacyFlags flag) {
    return diplomacyFlagsNamesTable()[diplomacyFlagIndex(flag)];
}

int DiplomacyFlagsUtil::ordinal(DiplomacyFlags flag) {
    return static_cast<int>(diplomacyFlagIndex(flag));
}

DiplomacyFlags DiplomacyFlagsUtil::valueOf(std::string_view flagName) {
    const auto parsed = safeValueOf(flagName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::diplomacy::DiplomacyFlags." +
            std::string(flagName));
    }
    return *parsed;
}

std::optional<DiplomacyFlags> DiplomacyFlagsUtil::safeValueOf(std::string_view flagName) {
    const auto& map = diplomacyFlagsMap();
    const auto it = map.find(std::string(flagName));
    if (it == map.end()) return std::nullopt;
    return it->second;
}

bool DiplomacyFlagsUtil::isValid(std::string_view flagName) {
    return safeValueOf(flagName).has_value();
}

const gdx::OrderedSet<std::string>& DiplomacyFlagsUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : diplomacyFlagsNamesTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json DiplomacyFlagsUtil::toJson(DiplomacyFlags flag) {
    return nlohmann::json(name(flag));
}

DiplomacyFlags DiplomacyFlagsUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for DiplomacyFlags");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const std::string& diplomacyFlagsName(DiplomacyFlags flag) {
    return DiplomacyFlagsUtil::name(flag);
}

int diplomacyFlagsOrdinal(DiplomacyFlags flag) {
    return DiplomacyFlagsUtil::ordinal(flag);
}

DiplomacyFlags diplomacyFlagsValueOf(std::string_view flagName) {
    return DiplomacyFlagsUtil::valueOf(flagName);
}

std::optional<DiplomacyFlags> diplomacyFlagsSafeValueOf(std::string_view flagName) {
    return DiplomacyFlagsUtil::safeValueOf(flagName);
}

std::ostream& operator<<(std::ostream& os, DiplomacyFlags flag) {
    return os << DiplomacyFlagsUtil::name(flag);
}

void to_json(nlohmann::json& j, DiplomacyFlags flag) {
    j = DiplomacyFlagsUtil::toJson(flag);
}

void from_json(const nlohmann::json& j, DiplomacyFlags& flag) {
    flag = DiplomacyFlagsUtil::fromJson(j);
}

// ============================================================================
// DiplomaticModifiersUtil
// ============================================================================

const std::array<DiplomaticModifiers, DIPLOMATIC_MODIFIERS_COUNT>&
DiplomaticModifiersUtil::entries() {
    static const std::array<DiplomaticModifiers, DIPLOMATIC_MODIFIERS_COUNT> kEntries = {
        DiplomaticModifiers::DeclaredWarOnUs,
        DiplomaticModifiers::WarMongerer,
        DiplomaticModifiers::CapturedOurCities,
        DiplomaticModifiers::DeclaredFriendshipWithOurEnemies,
        DiplomaticModifiers::BetrayedDeclarationOfFriendship,
        DiplomaticModifiers::SignedDefensivePactWithOurEnemies,
        DiplomaticModifiers::BetrayedDefensivePact,
        DiplomaticModifiers::Denunciation,
        DiplomaticModifiers::DenouncedOurAllies,
        DiplomaticModifiers::RefusedToNotSettleCitiesNearUs,
        DiplomaticModifiers::RefusedToNotSpreadReligionToUs,
        DiplomaticModifiers::RefusedToNotSendingSpiesToUs,
        DiplomaticModifiers::RefusedToPromiseNotToAttackUs,
        DiplomaticModifiers::BetrayedPromiseToNotSettleCitiesNearUs,
        DiplomaticModifiers::BetrayedPromiseToNotSpreadReligionToUs,
        DiplomaticModifiers::BetrayedPromiseToNotSendingSpiesToUs,
        DiplomaticModifiers::BetrayedPromiseToNotAttackUs,
        DiplomaticModifiers::BetrayedPromiseToNotAttackOtherCiv,

        DiplomaticModifiers::UnacceptableDemands,
        DiplomaticModifiers::UsedNuclearWeapons,
        DiplomaticModifiers::StealingTerritory,
        DiplomaticModifiers::DestroyedProtectedMinor,
        DiplomaticModifiers::AttackedProtectedMinor,
        DiplomaticModifiers::AttackedAlliedMinor,
        DiplomaticModifiers::BulliedProtectedMinor,
        DiplomaticModifiers::SidedWithProtectedMinor,
        DiplomaticModifiers::SpiedOnUs,
        DiplomaticModifiers::StoleOurAlly,

        DiplomaticModifiers::EstablishedEmbassy,
        DiplomaticModifiers::ReceivedEmbassy,
        DiplomaticModifiers::SharedEmbassies,
        DiplomaticModifiers::YearsOfPeace,
        DiplomaticModifiers::SharedEnemy,
        DiplomaticModifiers::LiberatedCity,
        DiplomaticModifiers::DeclarationOfFriendship,
        DiplomaticModifiers::DeclaredFriendshipWithOurAllies,
        DiplomaticModifiers::DefensivePact,
        DiplomaticModifiers::SignedDefensivePactWithOurAllies,
        DiplomaticModifiers::DenouncedOurEnemies,
        DiplomaticModifiers::OpenBorders,
        DiplomaticModifiers::FulfilledPromiseToNotSettleCitiesNearUs,
        DiplomaticModifiers::FulfilledPromiseToNotSpreadReligion,
        DiplomaticModifiers::FulfilledPromiseToNotSpy,
        DiplomaticModifiers::FulfilledPromiseToNotAttackUs,
        DiplomaticModifiers::GaveUsUnits,
        DiplomaticModifiers::GaveUsGifts,
        DiplomaticModifiers::ReturnedCapturedUnits,
        DiplomaticModifiers::BelieveSameReligion
    };
    return kEntries;
}

const std::array<DiplomaticModifiers, DIPLOMATIC_MODIFIERS_COUNT>&
DiplomaticModifiersUtil::values() {
    return entries();
}

const utils::EnumLookup<DiplomaticModifiers>& DiplomaticModifiersUtil::lookup() {
    static const utils::EnumLookup<DiplomaticModifiers> kLookup(
        entries(),
        [](DiplomaticModifiers modifier) { return name(modifier); });
    return kLookup;
}

const std::string& DiplomaticModifiersUtil::name(DiplomaticModifiers modifier) {
    return diplomaticModifiersNamesTable()[diplomaticModifierIndex(modifier)];
}

const std::string& DiplomaticModifiersUtil::text(DiplomaticModifiers modifier) {
    return diplomaticModifiersTextsTable()[diplomaticModifierIndex(modifier)];
}

int DiplomaticModifiersUtil::ordinal(DiplomaticModifiers modifier) {
    return static_cast<int>(diplomaticModifierIndex(modifier));
}

DiplomaticModifiers DiplomaticModifiersUtil::valueOf(std::string_view modifierName) {
    const auto parsed = safeValueOf(modifierName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::diplomacy::DiplomaticModifiers." +
            std::string(modifierName));
    }
    return *parsed;
}

std::optional<DiplomaticModifiers> DiplomaticModifiersUtil::safeValueOf(
    std::string_view modifierName) {
    return lookup().safeValueOf(modifierName);
}

bool DiplomaticModifiersUtil::isValid(std::string_view modifierName) {
    return lookup().isValid(modifierName);
}

const gdx::OrderedSet<std::string>& DiplomaticModifiersUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : diplomaticModifiersNamesTable()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json DiplomaticModifiersUtil::toJson(DiplomaticModifiers modifier) {
    return nlohmann::json(name(modifier));
}

DiplomaticModifiers DiplomaticModifiersUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for DiplomaticModifiers");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const std::string& diplomaticModifiersName(DiplomaticModifiers modifier) {
    return DiplomaticModifiersUtil::name(modifier);
}

const std::string& diplomaticModifiersText(DiplomaticModifiers modifier) {
    return DiplomaticModifiersUtil::text(modifier);
}

int diplomaticModifiersOrdinal(DiplomaticModifiers modifier) {
    return DiplomaticModifiersUtil::ordinal(modifier);
}

DiplomaticModifiers diplomaticModifiersValueOf(std::string_view modifierName) {
    return DiplomaticModifiersUtil::valueOf(modifierName);
}

std::optional<DiplomaticModifiers> diplomaticModifiersSafeValueOf(std::string_view modifierName) {
    return DiplomaticModifiersUtil::safeValueOf(modifierName);
}

std::ostream& operator<<(std::ostream& os, DiplomaticModifiers modifier) {
    return os << DiplomaticModifiersUtil::name(modifier);
}

void to_json(nlohmann::json& j, DiplomaticModifiers modifier) {
    j = DiplomaticModifiersUtil::toJson(modifier);
}

void from_json(const nlohmann::json& j, DiplomaticModifiers& modifier) {
    modifier = DiplomaticModifiersUtil::fromJson(j);
}

// ============================================================================
// DiplomacyManager
// ============================================================================

DiplomacyManager::DiplomacyManager(Civilization& civilization, std::string otherCivNameVal)
    : civInfo(&civilization),
      otherCivName(std::move(otherCivNameVal)),
      smoothedOpinionOfOtherCiv_(0.0f),
      cachedSmoothedOpinionOfOtherCiv_(0.0f) {
    updateHasOpenBorders();
}

DiplomacyManager::DiplomacyManager(Civilization& civilization, Civilization& otherCivRef)
    : civInfo(&civilization),
      otherCivName(resolveCivId(otherCivRef, currentDiplomacyHooks())),
      otherCivCache_(&otherCivRef),
      smoothedOpinionOfOtherCiv_(0.0f),
      cachedSmoothedOpinionOfOtherCiv_(0.0f) {
    updateHasOpenBorders();
}

Civilization& DiplomacyManager::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("DiplomacyManager::civInfo is not initialized");
    }
    return *civInfo;
}

const Civilization& DiplomacyManager::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("DiplomacyManager::civInfo is not initialized");
    }
    return *civInfo;
}

Civilization* DiplomacyManager::getOtherCivOrNull() const {
    if (otherCivCache_ != nullptr) {
        return otherCivCache_;
    }
    if (civInfo == nullptr || otherCivName.empty()) {
        return nullptr;
    }
    const auto hooks = currentDiplomacyHooks();
    if (GameInfo* gi = resolveCivGameInfo(*civInfo, hooks)) {
        otherCivCache_ = resolveGameInfoCiv(*gi, otherCivName, hooks);
    }
    return otherCivCache_;
}

Civilization& DiplomacyManager::otherCiv() const {
    Civilization* resolved = getOtherCivOrNull();
    if (resolved == nullptr) {
        throw std::logic_error("DiplomacyManager::otherCiv could not be resolved for '" +
                               otherCivName + "'");
    }
    return *resolved;
}

const models::ruleset::unique::GameContext& DiplomacyManager::state() const {
    if (!contextCache_.has_value()) {
        contextCache_.emplace(civInfo, getOtherCivOrNull());
    }
    return *contextCache_;
}

void DiplomacyManager::invalidateTransientCaches() const noexcept {
    otherCivCache_ = nullptr;
    contextCache_.reset();
}

float DiplomacyManager::smoothedOpinionEmaPeriod() const {
    const auto hooks = currentDiplomacyHooks();
    return EMA_PERIOD * resolveCivSpeed(getCivInfo(), hooks).modifier;
}

void DiplomacyManager::saveSmoothedOpinionOfOtherCiv() {
    smoothedOpinionOfOtherCiv_ = cachedSmoothedOpinionOfOtherCiv_;
    const float period = smoothedOpinionEmaPeriod();
    cachedSmoothedOpinionOfOtherCiv_ =
        (opinionOfOtherCiv() + smoothedOpinionOfOtherCiv_ * (period - 1.0f)) / period;
}

float DiplomacyManager::smoothedOpinionDelta() const {
    return opinionOfOtherCiv() - smoothedOpinionOfOtherCiv_;
}

DiplomacyManager DiplomacyManager::clone() const {
    DiplomacyManager toReturn;
    toReturn.otherCivName = otherCivName;
    toReturn.diplomaticStatus = diplomaticStatus;
    toReturn.trades.reserve(trades.size());
    for (const auto& tradeItem : trades) {
        toReturn.trades.push_back(tradeItem.clone());
    }
    toReturn.influence_ = influence_;
    toReturn.flagsCountdown = flagsCountdown;
    toReturn.diplomaticModifiers = diplomaticModifiers;
    toReturn.totalOfScienceDuringRA = totalOfScienceDuringRA;
    toReturn.smoothedOpinionOfOtherCiv_ = smoothedOpinionOfOtherCiv_;
    toReturn.cachedSmoothedOpinionOfOtherCiv_ = cachedSmoothedOpinionOfOtherCiv_;
    return toReturn;
}

DiplomacyManager& DiplomacyManager::otherCivDiplomacy() const {
    const auto hooks = currentDiplomacyHooks();
    DiplomacyManager* otherDiplo = resolveDiplomacyManager(otherCiv(), getCivInfo(), hooks);
    if (otherDiplo == nullptr) {
        throw std::logic_error("DiplomacyManager::otherCivDiplomacy returned null");
    }
    return *otherDiplo;
}

int DiplomacyManager::turnsToPeaceTreaty() const {
    for (const auto& tradeItem : trades) {
        for (const auto& offer : tradeItem.ourOffers) {
            if (offer.name == kConstPeaceTreaty && offer.duration > 0) {
                return offer.duration;
            }
        }
    }
    return 0;
}

float DiplomacyManager::opinionOfOtherCiv() const {
    float modifierSum = 0.0f;
    for (const auto& [key, val] : diplomaticModifiers) {
        (void)key;
        modifierSum += val;
    }
    // Angry about attacked CS and destroyed CS do not stack.
    if (hasModifier(DiplomaticModifiers::DestroyedProtectedMinor) &&
        hasModifier(DiplomaticModifiers::AttackedProtectedMinor)) {
        modifierSum -= getModifier(DiplomaticModifiers::AttackedProtectedMinor);
    }
    return modifierSum;
}

bool DiplomacyManager::compareRelationshipLevel(RelationshipLevel level, int comparesAs) const {
    const auto hooks = currentDiplomacyHooks();
    if (!resolveIsCityState(getCivInfo(), hooks)) {
        return compareEnumSign(relationshipLevel(), level) == comparesAs;
    }
    switch (level) {
        case RelationshipLevel::Afraid: {
            if (comparesAs < 0) return getInfluence() < 0.0f;
            if (comparesAs > 0) return getInfluence() >= 30.0f || relationshipLevel() > level;
            const float inf = getInfluence();
            return inf >= 0.0f && inf < 30.0f && relationshipLevel() == level;
        }
        case RelationshipLevel::Neutral: {
            if (comparesAs < 0) return getInfluence() < 0.0f || relationshipLevel() < level;
            if (comparesAs > 0) return getInfluence() >= 30.0f;
            const float inf = getInfluence();
            return inf >= 0.0f && inf < 30.0f && relationshipLevel() == level;
        }
        case RelationshipLevel::Competitor:
            // Competitor lies between Afraid and Neutral, so this one needs the distinction.
            return compareEnumSign(relationshipLevel(), level) == comparesAs;
        default:
            // Afraid and Neutral compare alike against every other level, so the tribute check is not needed.
            return compareEnumSign(relationshipIgnoreAfraid(), level) == comparesAs;
    }
}

bool DiplomacyManager::isRelationshipLevelEQ(RelationshipLevel level) const {
    return compareRelationshipLevel(level, 0);
}

bool DiplomacyManager::isRelationshipLevelLT(RelationshipLevel level) const {
    return compareRelationshipLevel(level, -1);
}

bool DiplomacyManager::isRelationshipLevelGT(RelationshipLevel level) const {
    return compareRelationshipLevel(level, 1);
}

bool DiplomacyManager::isRelationshipLevelLE(RelationshipLevel level) const {
    if (level == RelationshipLevel::Ally) return true;
    return compareRelationshipLevel(level + 1, -1);
}

bool DiplomacyManager::isRelationshipLevelGE(RelationshipLevel level) const {
    if (level == RelationshipLevel::Unforgivable) return true;
    return compareRelationshipLevel(level + (-1), 1);
}

RelationshipLevel DiplomacyManager::relationshipLevel() const {
    const auto hooks = currentDiplomacyHooks();
    const RelationshipLevel level = relationshipIgnoreAfraid();
    if (level != RelationshipLevel::Neutral || !resolveIsCityState(getCivInfo(), hooks)) {
        return level;
    }
    const CityStateFunctions csf = resolveCityStateFunctions(*civInfo, hooks);
    if (csf.getTributeWillingness(otherCiv()) > 0) {
        return RelationshipLevel::Afraid;
    }
    return RelationshipLevel::Neutral;
}

RelationshipLevel DiplomacyManager::relationshipIgnoreAfraid() const {
    const auto hooks = currentDiplomacyHooks();
    const Civilization& civ = getCivInfo();
    const Civilization& other = otherCiv();

    if (resolveIsHuman(civ, hooks) && resolveIsHuman(other, hooks)) {
        return RelationshipLevel::Neutral; // People make their own choices.
    }

    if (resolveIsHuman(civ, hooks)) {
        return otherCivDiplomacy().relationshipLevel();
    }

    if (resolveIsCityState(civ, hooks)) {
        const float inf = getInfluence();
        if (inf <= -30.0f) return RelationshipLevel::Unforgivable; // getInfluence tests isAtWarWith
        if (inf < 0.0f) return RelationshipLevel::Enemy;
        if (inf >= 60.0f && resolveAllyCiv(civ, hooks) == &other) return RelationshipLevel::Ally;
        if (inf >= 30.0f) return RelationshipLevel::Friend;
        return RelationshipLevel::Neutral;
    }

    const float opinion = opinionOfOtherCiv();
    if (opinion <= -80.0f) return RelationshipLevel::Unforgivable;
    if (opinion <= -40.0f || resolveIsAtWarWith(civ, other, hooks)) {
        return RelationshipLevel::Enemy; // During wartime, estimation may be enemy OR unforgivable
    }
    if (opinion <= -15.0f) return RelationshipLevel::Competitor;

    if (opinion >= 80.0f) return RelationshipLevel::Ally;
    if (opinion >= 40.0f) return RelationshipLevel::Friend;
    if (opinion >= 15.0f) return RelationshipLevel::Favorable;
    return RelationshipLevel::Neutral;
}

bool DiplomacyManager::believesSameReligion() const {
    const auto hooks = currentDiplomacyHooks();
    const auto* civReligionMgr = resolveReligionManager(getCivInfo(), hooks);
    if (civReligionMgr == nullptr) return false;
    const models::Religion* civMajorityReligion = civReligionMgr->getMajorityReligion();
    if (civMajorityReligion == nullptr) return false;
    const auto* otherReligionMgr = resolveReligionManager(otherCiv(), hooks);
    if (otherReligionMgr == nullptr) return false;
    return otherReligionMgr->isMajorityReligionForCiv(*civMajorityReligion);
}

int DiplomacyManager::getTurnsToRelationshipChange() const {
    const auto hooks = currentDiplomacyHooks();
    if (resolveIsCityState(otherCiv(), hooks)) {
        return otherCivDiplomacy().getTurnsToRelationshipChange();
    }

    if (resolveIsCityState(getCivInfo(), hooks) && !resolveIsCityState(otherCiv(), hooks)) {
        const float dropPerTurn = getCityStateInfluenceDegrade();
        if (dropPerTurn == 0.0f) return 0;
        if (isRelationshipLevelEQ(RelationshipLevel::Ally)) {
            return static_cast<int>(std::ceil((getInfluence() - 60.0f) / dropPerTurn)) + 1;
        }
        if (isRelationshipLevelEQ(RelationshipLevel::Friend)) {
            return static_cast<int>(std::ceil((getInfluence() - 30.0f) / dropPerTurn)) + 1;
        }
        return 0;
    }
    return 0;
}

void DiplomacyManager::addInfluence(float amount) {
    setInfluence(influence_ + amount);
}

void DiplomacyManager::reduceInfluence(float amount) {
    if (influence_ <= 0.0f) return;
    setInfluence(std::max(0.0f, influence_ - amount));
}

void DiplomacyManager::withCityStateBonusCacheUpdate(
    const std::function<void(DiplomacyManager&)>& action) {
    const auto hooks = currentDiplomacyHooks();
    const bool wasFriend = getInfluence() >= 30.0f;
    Civilization* oldAlly = resolveAllyCiv(getCivInfo(), hooks);
    if (action) {
        action(*this);
    }
    const bool isFriend = getInfluence() >= 30.0f;
    if (resolveIsCityState(getCivInfo(), hooks) && wasFriend != isFriend &&
        oldAlly == resolveAllyCiv(getCivInfo(), hooks)) {
        resolveUpdateCivResources(otherCiv(), hooks);
    }
}

void DiplomacyManager::setInfluence(float amount) {
    withCityStateBonusCacheUpdate([amount](DiplomacyManager& dm) {
        dm.influence_ = std::max(amount, MINIMUM_INFLUENCE);
        const auto hooks = currentDiplomacyHooks();
        resolveCityStateFunctions(dm.getCivInfo(), hooks).updateAllyCivForCityState();
    });
}

float DiplomacyManager::getInfluence() const {
    const auto hooks = currentDiplomacyHooks();
    if (resolveIsAtWarWith(getCivInfo(), otherCiv(), hooks)) {
        return MINIMUM_INFLUENCE;
    }
    return influence_;
}

float DiplomacyManager::getCityStateInfluenceRestingPoint() const {
    const auto hooks = currentDiplomacyHooks();
    const Civilization& civ = getCivInfo();
    const Civilization& other = otherCiv();
    float restingPoint = 0.0f;

    resolveForEachMatchingUnique(
        other,
        models::ruleset::unique::UniqueType::CityStateRestingPoint,
        hooks,
        [&restingPoint](const models::ruleset::unique::Unique& unique) {
            restingPoint += static_cast<float>(parseIntOrZero(unique.params[0]));
        });

    const auto cities = resolveCivCities(civ, hooks);
    city::City* capital = resolveCivCapital(civ, hooks);
    if (!cities.empty() && capital != nullptr) {
        const auto* otherReligionMgr = resolveReligionManager(other, hooks);
        const std::optional<std::string> otherRelName =
            (otherReligionMgr != nullptr && otherReligionMgr->religion != nullptr)
                ? std::optional<std::string>(otherReligionMgr->religion->name)
                : std::nullopt;
        const std::optional<std::string> capitalMajorityRel =
            capital->religion.getMajorityReligionName();

        resolveForEachMatchingUnique(
            other,
            models::ruleset::unique::UniqueType::RestingPointOfCityStatesFollowingReligionChange,
            hooks,
            [&restingPoint, &otherRelName, &capitalMajorityRel](
                const models::ruleset::unique::Unique& unique) {
                if (otherRelName == capitalMajorityRel) {
                    restingPoint += static_cast<float>(parseIntOrZero(unique.params[0]));
                }
            });
    }

    if (diplomaticStatus == DiplomaticStatus::Protector) restingPoint += 10.0f;

    if (hasFlag(DiplomacyFlags::WaryOf)) restingPoint -= 20.0f;

    return restingPoint;
}

float DiplomacyManager::getCityStateInfluenceDegrade() const {
    if (getInfluence() <= getCityStateInfluenceRestingPoint()) {
        return 0.0f;
    }

    const auto hooks = currentDiplomacyHooks();
    const Civilization& civ = getCivInfo();
    const Civilization& other = otherCiv();

    const CityStatePersonality personality =
        hooks.getCivCityStatePersonality ? hooks.getCivCityStatePersonality(civ)
                                         : CityStatePersonality::Neutral;
    const bool isAggressor =
        hooks.isCivMinorCivAggressor ? hooks.isCivMinorCivAggressor(other) : false;

    float decrement = 1.0f;
    if (personality == CityStatePersonality::Hostile) {
        decrement = 1.5f;
    } else if (isAggressor) {
        decrement = 2.0f;
    }

    float modifierPercent = 0.0f;
    resolveForEachMatchingUnique(
        other,
        models::ruleset::unique::UniqueType::CityStateInfluenceDegradation,
        hooks,
        [&modifierPercent](const models::ruleset::unique::Unique& unique) {
            modifierPercent += parseFloatOrZero(unique.params[0]);
        });

    const auto cities = resolveCivCities(civ, hooks);
    city::City* capital = resolveCivCapital(civ, hooks);
    const std::optional<std::string> religion =
        (cities.empty() || capital == nullptr) ? std::nullopt
                                               : capital->religion.getMajorityReligionName();
    const auto* otherReligionMgr = resolveReligionManager(other, hooks);
    if (religion.has_value() && otherReligionMgr != nullptr &&
        otherReligionMgr->religion != nullptr &&
        *religion == otherReligionMgr->religion->name) {
        modifierPercent -= 25.0f; // 25% slower degrade when sharing a religion
    }

    if (const GameInfo* gi = resolveCivGameInfo(civ, hooks)) {
        for (Civilization* thirdCiv : resolveGameInfoCivs(*gi, hooks)) {
            if (thirdCiv == nullptr) continue;
            if (!resolveIsMajor(*thirdCiv, hooks) || thirdCiv == &other) continue;
            resolveForEachMatchingUnique(
                *thirdCiv,
                models::ruleset::unique::UniqueType::OtherCivsCityStateRelationsDegradeFaster,
                hooks,
                [&modifierPercent](const models::ruleset::unique::Unique& unique) {
                    modifierPercent += parseFloatOrZero(unique.params[0]);
                });
        }
    }

    return std::max(0.0f, decrement) * toPercent(std::max(-100.0f, modifierPercent));
}

bool DiplomacyManager::canDeclareWar() const {
    const auto hooks = currentDiplomacyHooks();
    return !resolveIsDefeated(getCivInfo(), hooks) && !resolveIsDefeated(otherCiv(), hooks) &&
           turnsToPeaceTreaty() == 0 && diplomaticStatus != DiplomaticStatus::War;
}

void DiplomacyManager::declareWar() {
    declareWar(DeclareWarReason(WarType::DirectWar));
}

void DiplomacyManager::declareWar(const DeclareWarReason& declareWarReason) {
    DeclareWar::declareWar(*this, declareWarReason);
}

void DiplomacyManager::declareWarForCityState(Civilization& cityState, WarType warType) {
    sideWithCityState();
    declareWar(DeclareWarReason(warType, &cityState));
    const auto hooks = currentDiplomacyHooks();
    DiplomacyManager* cityStateDiplomacy = resolveDiplomacyManager(cityState, getCivInfo(), hooks);
    if (cityStateDiplomacy != nullptr) {
        cityStateDiplomacy->addInfluence(20.0f); // You went to war for us!
    }
}

int DiplomacyManager::goldPerTurn() const {
    int goldPerTurnForUs = 0;
    for (const auto& tradeItem : trades) {
        for (const auto& offer : tradeItem.ourOffers) {
            if (offer.type == trade::TradeOfferType::Gold_Per_Turn) {
                goldPerTurnForUs -= offer.amount;
            }
        }
        for (const auto& offer : tradeItem.theirOffers) {
            if (offer.type == trade::TradeOfferType::Gold_Per_Turn) {
                goldPerTurnForUs += offer.amount;
            }
        }
    }
    return goldPerTurnForUs;
}

models::ruleset::tile::ResourceSupplyList DiplomacyManager::resourcesFromTrade() const {
    models::ruleset::tile::ResourceSupplyList newResourceSupplyList;
    const auto hooks = currentDiplomacyHooks();
    const models::ruleset::Ruleset* ruleset = resolveCivRuleset(getCivInfo(), hooks);
    if (ruleset == nullptr) {
        return newResourceSupplyList;
    }

    const auto& resourcesMap = ruleset->tileResources;
    auto isResourceFilter = [&resourcesMap](const trade::TradeOffer& offer) {
        if (offer.type != trade::TradeOfferType::Strategic_Resource &&
            offer.type != trade::TradeOfferType::Luxury_Resource) {
            return false;
        }
        const auto* res = resourcesMap.getPtr(offer.name);
        return res != nullptr && !res->isStockpiled();
    };

    for (const auto& tradeItem : trades) {
        for (const auto& offer : tradeItem.ourOffers) {
            if (isResourceFilter(offer)) {
                newResourceSupplyList.add(resourcesMap.at(offer.name), "Trade", -offer.amount);
            }
        }
        for (const auto& offer : tradeItem.theirOffers) {
            if (isResourceFilter(offer)) {
                newResourceSupplyList.add(resourcesMap.at(offer.name), "Trade", offer.amount);
            }
        }
    }

    return newResourceSupplyList;
}

gdx::OrderedSet<Civilization*> DiplomacyManager::getCommonKnownCivs() const {
    const auto hooks = currentDiplomacyHooks();
    const auto ourKnown = resolveKnownCivs(getCivInfo(), hooks);
    const auto theirKnownList = resolveKnownCivs(otherCiv(), hooks);
    gdx::OrderedSet<Civilization*> theirKnownSet;
    for (Civilization* c : theirKnownList) {
        if (c != nullptr) theirKnownSet.insert(c);
    }
    gdx::OrderedSet<Civilization*> common;
    for (Civilization* c : ourKnown) {
        if (c != nullptr && theirKnownSet.contains(c)) {
            common.insert(c);
        }
    }
    return common;
}

gdx::OrderedSet<Civilization*> DiplomacyManager::getCommonKnownCivsWithSpectators() const {
    const auto hooks = currentDiplomacyHooks();
    const auto ourKnown = resolveKnownCivsWithSpectators(getCivInfo(), hooks);
    const auto theirKnownList = resolveKnownCivsWithSpectators(otherCiv(), hooks);
    gdx::OrderedSet<Civilization*> theirKnownSet;
    for (Civilization* c : theirKnownList) {
        if (c != nullptr) theirKnownSet.insert(c);
    }
    gdx::OrderedSet<Civilization*> common;
    for (Civilization* c : ourKnown) {
        if (c != nullptr && theirKnownSet.contains(c)) {
            common.insert(c);
        }
    }
    return common;
}

bool DiplomacyManager::isConsideredFriendlyTerritory() const {
    const auto hooks = currentDiplomacyHooks();
    if (resolveIsCityState(getCivInfo(), hooks) &&
        (isRelationshipLevelGE(RelationshipLevel::Friend) ||
         resolveCivHasUnique(otherCiv(),
                             models::ruleset::unique::UniqueType::CityStateTerritoryAlwaysFriendly,
                             hooks))) {
        return true;
    }

    // If they can enter us, then we are considered friendly territory for them.
    return otherCivDiplomacy().hasOpenBorders;
}

void DiplomacyManager::updateHasOpenBorders() {
    const auto hooks = currentDiplomacyHooks();
    Civilization* otherPtr = getOtherCivOrNull();
    bool hasOpenBordersOffer = false;
    for (const auto& tradeItem : trades) {
        for (const auto& offer : tradeItem.theirOffers) {
            if (offer.name == kConstOpenBorders && offer.duration > 0) {
                hasOpenBordersOffer = true;
                break;
            }
        }
        if (hasOpenBordersOffer) break;
    }

    // City-states can enter ally's territory (the opposite is true anyway even without open borders).
    const bool newHasOpenBorders =
        (civInfo != nullptr && otherPtr != nullptr &&
         resolveAllyCiv(*civInfo, hooks) == otherPtr) ||
        hasOpenBordersOffer;

    const bool bordersWereClosed = hasOpenBorders && !newHasOpenBorders;
    hasOpenBorders = newHasOpenBorders;

    if (bordersWereClosed && civInfo != nullptr && otherPtr != nullptr) {
        // Borders were closed, get out!
        std::vector<map::mapunit::MapUnit*> unitsToTeleport;
        for (map::mapunit::MapUnit* unit : resolveCivUnits(*civInfo, hooks)) {
            if (unit != nullptr && unit->currentTile != nullptr &&
                unit->currentTile->getOwner() == otherPtr) {
                unitsToTeleport.push_back(unit);
            }
        }
        for (map::mapunit::MapUnit* unit : unitsToTeleport) {
            unit->movement.teleportToClosestMoveableTile();
        }
    }
}

void DiplomacyManager::makePeaceOneSide() {
    withCityStateBonusCacheUpdate([](DiplomacyManager& dm) {
        dm.diplomaticStatus = DiplomaticStatus::Peace;
    });

    const auto hooks = currentDiplomacyHooks();
    Civilization& civ = getCivInfo();
    Civilization& other = otherCiv();

    // Get out of others' territory.
    std::vector<map::mapunit::MapUnit*> unitsToTeleport;
    for (map::mapunit::MapUnit* unit : resolveCivUnits(civ, hooks)) {
        if (unit != nullptr && unit->hasTile() && unit->getTile().getOwner() == &other) {
            unitsToTeleport.push_back(unit);
        }
    }
    for (map::mapunit::MapUnit* unit : unitsToTeleport) {
        unit->movement.teleportToClosestMoveableTile();
    }

    for (Civilization* thirdCiv : resolveKnownCivs(civ, hooks)) {
        if (thirdCiv == nullptr) continue;
        // Our ally city-states make peace with us.
        if (resolveAllyCiv(*thirdCiv, hooks) == &civ &&
            resolveIsAtWarWith(*thirdCiv, other, hooks)) {
            if (DiplomacyManager* thirdCivDiplo = resolveDiplomacyManager(*thirdCiv, other, hooks)) {
                thirdCivDiplo->makePeace();
                // Make the peace treaty so that the civ can't declare war immediately.
                thirdCivDiplo->addPeaceTreaty();
            }
        }
        // Other City-States that are not our ally don't like that we made peace with their enemy.
        if (resolveAllyCiv(*thirdCiv, hooks) != &civ &&
            resolveIsAtWarWith(*thirdCiv, other, hooks)) {
            if (DiplomacyManager* thirdCivDiplo = resolveDiplomacyManager(*thirdCiv, civ, hooks)) {
                thirdCivDiplo->addInfluence(-10.0f);
            }
        }
    }
}

void DiplomacyManager::addPeaceTreaty() {
    const auto hooks = currentDiplomacyHooks();
    const models::ruleset::Speed& speed = resolveCivSpeed(getCivInfo(), hooks);
    trade::TradeLogic tradeLogic(getCivInfo(), otherCiv());
    tradeLogic.currentTrade.ourOffers.add(
        trade::TradeOffer(std::string(kConstPeaceTreaty), trade::TradeOfferType::Treaty, speed));
    tradeLogic.currentTrade.theirOffers.add(
        trade::TradeOffer(std::string(kConstPeaceTreaty), trade::TradeOfferType::Treaty, speed));
    trades.push_back(tradeLogic.currentTrade);
    otherCivDiplomacy().trades.push_back(tradeLogic.currentTrade.reverse());
}

void DiplomacyManager::makePeace() {
    makePeaceOneSide();
    otherCivDiplomacy().makePeaceOneSide();

    const auto hooks = currentDiplomacyHooks();
    Civilization& civ = getCivInfo();
    Civilization& other = otherCiv();
    const std::string civName = resolveCivName(civ, hooks);
    const std::string otherName = resolveCivName(other, hooks);

    for (Civilization* thirdCiv : getCommonKnownCivsWithSpectators()) {
        if (thirdCiv == nullptr) continue;
        resolveAddNotification(
            *thirdCiv,
            "[" + civName + "] and [" + otherName + "] have signed a Peace Treaty!",
            {},
            NotificationCategory::Diplomacy,
            {civName, NotificationIcon::Diplomacy, otherName},
            hooks);
    }

    const auto civState = resolveCivState(civ, hooks);
    resolveForEachTriggeredUnique(
        civ,
        models::ruleset::unique::UniqueType::TriggerUponSigningPeace,
        civState,
        false,
        hooks,
        [&civ, &other, &hooks](const models::ruleset::unique::Unique& unique) {
            if (!unique.params.empty() && resolveCivMatchesFilter(other, unique.params[0], hooks)) {
                models::ruleset::unique::UniqueTriggerActivation::triggerUnique(unique, civ);
            }
        });

    const auto otherState = resolveCivState(other, hooks);
    resolveForEachTriggeredUnique(
        other,
        models::ruleset::unique::UniqueType::TriggerUponSigningPeace,
        otherState,
        false,
        hooks,
        [&civ, &other, &hooks](const models::ruleset::unique::Unique& unique) {
            if (!unique.params.empty() && resolveCivMatchesFilter(civ, unique.params[0], hooks)) {
                models::ruleset::unique::UniqueTriggerActivation::triggerUnique(unique, other);
            }
        });
}

bool DiplomacyManager::hasFlag(DiplomacyFlags flag) const {
    return flagsCountdown.contains(DiplomacyFlagsUtil::name(flag));
}

void DiplomacyManager::setFlag(DiplomacyFlags flag, int amount, bool adjustWithGameSpeed) {
    const auto hooks = currentDiplomacyHooks();
    const int value = adjustWithGameSpeed
                          ? roundToInt(static_cast<float>(amount) *
                                       resolveCivSpeed(getCivInfo(), hooks).modifier)
                          : amount;
    flagsCountdown.insertOrAssign(DiplomacyFlagsUtil::name(flag), value);
}

int DiplomacyManager::getFlag(DiplomacyFlags flag) const {
    return flagsCountdown.getOrDefault(DiplomacyFlagsUtil::name(flag), 0);
}

void DiplomacyManager::removeFlag(DiplomacyFlags flag) {
    flagsCountdown.erase(DiplomacyFlagsUtil::name(flag));
}

void DiplomacyManager::addModifier(DiplomaticModifiers modifier,
                                   float amount,
                                   std::optional<float> limit) {
    const std::string& modifierString = DiplomaticModifiersUtil::name(modifier);
    if (!hasModifier(modifier)) {
        setModifier(modifier, 0.0f);
    }
    float newValue = diplomaticModifiers.at(modifierString) + amount;
    if (limit.has_value()) {
        if (*limit < 0.0f) {
            newValue = std::max(newValue, *limit);
        } else {
            newValue = std::min(newValue, *limit);
        }
    }
    diplomaticModifiers.insertOrAssign(modifierString, newValue);
    if (diplomaticModifiers.at(modifierString) == 0.0f) {
        diplomaticModifiers.erase(modifierString);
    }
}

void DiplomacyManager::setModifier(DiplomaticModifiers modifier, float amount) {
    diplomaticModifiers.insertOrAssign(DiplomaticModifiersUtil::name(modifier), amount);
}

void DiplomacyManager::addDiminishingModifier(DiplomaticModifiers modifier, float amount) {
    const float current = getModifier(modifier);
    const float delta =
        (amount == 0.0f || floatSign(amount) != floatSign(current))
            ? amount
            : (amount * amount / (current + amount));
    addModifier(modifier, delta);
}

float DiplomacyManager::getModifier(DiplomaticModifiers modifier) const {
    if (!hasModifier(modifier)) return 0.0f;
    return diplomaticModifiers.at(DiplomaticModifiersUtil::name(modifier));
}

void DiplomacyManager::removeModifier(DiplomaticModifiers modifier) {
    diplomaticModifiers.erase(DiplomaticModifiersUtil::name(modifier));
}

bool DiplomacyManager::hasModifier(DiplomaticModifiers modifier) const {
    return diplomaticModifiers.contains(DiplomaticModifiersUtil::name(modifier));
}

void DiplomacyManager::replaceModifier(DiplomaticModifiers oldModifier,
                                       DiplomaticModifiers newModifier,
                                       float amount) {
    removeModifier(oldModifier);
    addModifier(newModifier, amount);
}

void DiplomacyManager::signDeclarationOfFriendship() {
    const auto hooks = currentDiplomacyHooks();
    Civilization& civ = getCivInfo();
    Civilization& other = otherCiv();

    setModifier(DiplomaticModifiers::DeclarationOfFriendship, 35.0f);
    otherCivDiplomacy().setModifier(DiplomaticModifiers::DeclarationOfFriendship, 35.0f);

    // Lasts as long as other diplomatic deals, so it scales with game speed like them.
    const int duration = resolveCivSpeed(civ, hooks).dealDuration;
    setFlag(DiplomacyFlags::DeclarationOfFriendship, duration);
    otherCivDiplomacy().setFlag(DiplomacyFlags::DeclarationOfFriendship, duration);

    const std::string civName = resolveCivName(civ, hooks);
    const std::string otherName = resolveCivName(other, hooks);
    for (Civilization* thirdCiv : getCommonKnownCivsWithSpectators()) {
        if (thirdCiv == nullptr) continue;
        resolveAddNotification(
            *thirdCiv,
            "[" + civName + "] and [" + otherName +
                "] have signed a Declaration of Friendship!",
            {},
            NotificationCategory::Diplomacy,
            {civName, NotificationIcon::Diplomacy, otherName},
            hooks);
        if (resolveIsSpectator(*thirdCiv, hooks)) continue;
        if (DiplomacyManager* dm1 = resolveDiplomacyManager(*thirdCiv, civ, hooks)) {
            dm1->setFriendshipBasedModifier();
        }
        if (DiplomacyManager* dm2 = resolveDiplomacyManager(*thirdCiv, other, hooks)) {
            dm2->setFriendshipBasedModifier();
        }
    }

    // Ignore conditionals as triggerUnique will check again, which would otherwise square
    // UniqueType::ConditionalChance probabilities.
    resolveForEachTriggeredUnique(
        civ,
        models::ruleset::unique::UniqueType::TriggerUponDeclaringFriendship,
        models::ruleset::unique::GameContext::ignoreConditionalsContext(),
        false,
        hooks,
        [&civ](const models::ruleset::unique::Unique& unique) {
            models::ruleset::unique::UniqueTriggerActivation::triggerUnique(unique, civ);
        });
    resolveForEachTriggeredUnique(
        other,
        models::ruleset::unique::UniqueType::TriggerUponDeclaringFriendship,
        models::ruleset::unique::GameContext::ignoreConditionalsContext(),
        false,
        hooks,
        [&other](const models::ruleset::unique::Unique& unique) {
            models::ruleset::unique::UniqueTriggerActivation::triggerUnique(unique, other);
        });
}

void DiplomacyManager::setFriendshipBasedModifier() {
    removeModifier(DiplomaticModifiers::DeclaredFriendshipWithOurAllies);
    removeModifier(DiplomaticModifiers::DeclaredFriendshipWithOurEnemies);

    const auto hooks = currentDiplomacyHooks();
    const Civilization& civ = getCivInfo();
    const Civilization& other = otherCiv();

    std::vector<Civilization*> civsOtherCivHasDoFWith;
    for (Civilization* candidate : getCommonKnownCivs()) {
        if (candidate == nullptr) continue;
        if (const DiplomacyManager* dm = resolveDiplomacyManager(*candidate, other, hooks)) {
            if (dm->hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
                civsOtherCivHasDoFWith.push_back(candidate);
            }
        }
    }

    for (Civilization* thirdCiv : civsOtherCivHasDoFWith) {
        const DiplomacyManager* ourDiploWithThird = resolveDiplomacyManager(civ, *thirdCiv, hooks);
        if (ourDiploWithThird == nullptr) continue;
        const RelationshipLevel ourRelWithThird = ourDiploWithThird->relationshipIgnoreAfraid();

        const DiplomaticModifiers modifierType =
            (ourRelWithThird == RelationshipLevel::Unforgivable ||
             ourRelWithThird == RelationshipLevel::Enemy)
                ? DiplomaticModifiers::DeclaredFriendshipWithOurEnemies
                : DiplomaticModifiers::DeclaredFriendshipWithOurAllies;

        float modifierValue = 0.0f;
        switch (ourRelWithThird) {
            case RelationshipLevel::Unforgivable: modifierValue = -15.0f; break;
            case RelationshipLevel::Enemy: modifierValue = -5.0f; break;
            case RelationshipLevel::Friend: modifierValue = 5.0f; break;
            case RelationshipLevel::Ally: modifierValue = 15.0f; break;
            default: modifierValue = 0.0f; break;
        }
        addModifier(modifierType, modifierValue);
    }
}

void DiplomacyManager::signDefensivePact(int duration) {
    const auto hooks = currentDiplomacyHooks();
    Civilization& civ = getCivInfo();
    Civilization& other = otherCiv();

    // Note: These modifiers are additive to the friendship modifiers.
    setModifier(DiplomaticModifiers::DefensivePact, 10.0f);
    otherCivDiplomacy().setModifier(DiplomaticModifiers::DefensivePact, 10.0f);
    setFlag(DiplomacyFlags::DefensivePact, duration);
    otherCivDiplomacy().setFlag(DiplomacyFlags::DefensivePact, duration);
    diplomaticStatus = DiplomaticStatus::DefensivePact;
    otherCivDiplomacy().diplomaticStatus = DiplomaticStatus::DefensivePact;

    const std::string civName = resolveCivName(civ, hooks);
    const std::string otherName = resolveCivName(other, hooks);
    for (Civilization* thirdCiv : getCommonKnownCivsWithSpectators()) {
        if (thirdCiv == nullptr) continue;
        resolveAddNotification(
            *thirdCiv,
            "[" + civName + "] and [" + otherName + "] have signed a Defensive Pact!",
            {},
            NotificationCategory::Diplomacy,
            {civName, NotificationIcon::Diplomacy, otherName},
            hooks);
        if (resolveIsSpectator(*thirdCiv, hooks)) return;
        if (DiplomacyManager* dm = resolveDiplomacyManager(*thirdCiv, civ, hooks)) {
            dm->setDefensivePactBasedModifier();
        }
    }

    // Ignore conditionals as triggerUnique will check again, which would otherwise square
    // UniqueType::ConditionalChance probabilities.
    resolveForEachTriggeredUnique(
        civ,
        models::ruleset::unique::UniqueType::TriggerUponSigningDefensivePact,
        models::ruleset::unique::GameContext::ignoreConditionalsContext(),
        false,
        hooks,
        [&civ](const models::ruleset::unique::Unique& unique) {
            models::ruleset::unique::UniqueTriggerActivation::triggerUnique(unique, civ);
        });
    resolveForEachTriggeredUnique(
        other,
        models::ruleset::unique::UniqueType::TriggerUponSigningDefensivePact,
        models::ruleset::unique::GameContext::ignoreConditionalsContext(),
        false,
        hooks,
        [&other](const models::ruleset::unique::Unique& unique) {
            models::ruleset::unique::UniqueTriggerActivation::triggerUnique(unique, other);
        });
}

void DiplomacyManager::setDefensivePactBasedModifier() {
    removeModifier(DiplomaticModifiers::SignedDefensivePactWithOurAllies);
    removeModifier(DiplomaticModifiers::SignedDefensivePactWithOurEnemies);

    const auto hooks = currentDiplomacyHooks();
    const Civilization& civ = getCivInfo();
    const Civilization& other = otherCiv();

    std::vector<Civilization*> civsTheyHavePactWith;
    for (Civilization* candidate : getCommonKnownCivs()) {
        if (candidate == nullptr) continue;
        if (const DiplomacyManager* dm = resolveDiplomacyManager(other, *candidate, hooks)) {
            if (dm->hasFlag(DiplomacyFlags::DefensivePact)) {
                civsTheyHavePactWith.push_back(candidate);
            }
        }
    }

    for (Civilization* thirdCiv : civsTheyHavePactWith) {
        const DiplomacyManager* ourDiploWithThird = resolveDiplomacyManager(civ, *thirdCiv, hooks);
        if (ourDiploWithThird == nullptr) continue;
        const RelationshipLevel ourRelWithThird = ourDiploWithThird->relationshipIgnoreAfraid();

        const DiplomaticModifiers modifierType =
            (ourRelWithThird == RelationshipLevel::Unforgivable ||
             ourRelWithThird == RelationshipLevel::Enemy)
                ? DiplomaticModifiers::SignedDefensivePactWithOurEnemies
                : DiplomaticModifiers::SignedDefensivePactWithOurAllies;

        float modifierValue = 0.0f;
        switch (ourRelWithThird) {
            case RelationshipLevel::Unforgivable: modifierValue = -15.0f; break;
            case RelationshipLevel::Enemy: modifierValue = -10.0f; break;
            case RelationshipLevel::Friend: modifierValue = 2.0f; break;
            case RelationshipLevel::Ally: modifierValue = 5.0f; break;
            default: modifierValue = 0.0f; break;
        }
        addModifier(modifierType, modifierValue);
    }
}

void DiplomacyManager::setReligionBasedModifier() {
    if (otherCivDiplomacy().believesSameReligion()) {
        // They share the same majority religion.
        setModifier(DiplomaticModifiers::BelieveSameReligion, 5.0f);
    } else {
        // Their majority religions differ or one or both don't have a majority religion at all.
        removeModifier(DiplomaticModifiers::BelieveSameReligion);
    }
}

void DiplomacyManager::denounce() {
    activateDenounceEffects();
}

void DiplomacyManager::activateDenounceEffects() {
    const auto hooks = currentDiplomacyHooks();
    Civilization& civ = getCivInfo();
    Civilization& other = otherCiv();
    const std::string civName = resolveCivName(civ, hooks);
    const std::string civId = resolveCivId(civ, hooks);
    const std::string otherName = resolveCivName(other, hooks);

    // Log the relationship at the point of denouncing.
    utils::Log::debug(
        "%s (opinion: %.1f, smoothed opinion change: %.1f) decided to denounce %s because...",
        civName,
        [this]() { return opinionOfOtherCiv(); },
        [this]() { return smoothedOpinionDelta(); },
        otherCivName);
    for (const auto& [modifier, value] : diplomaticModifiers) {
        utils::Log::debug("- %s: %.1f", modifier, value);
    }

    // The other civ's opinion of us drops by 35 if we are the only civ to denounce them;
    // subsequent denunciations have diminishing impact (-35, -25, -18, -12, ...).
    int activeDenunciationsAgainstOtherCiv = 0;
    for (Civilization* known : resolveKnownCivs(other, hooks)) {
        if (known == nullptr) continue;
        if (const DiplomacyManager* dm = resolveDiplomacyManager(*known, other, hooks)) {
            if (dm->hasFlag(DiplomacyFlags::Denunciation)) {
                ++activeDenunciationsAgainstOtherCiv;
            }
        }
    }

    const float otherCivOpinionChangeFromBeingDenounced =
        INITIAL_OPINION_CHANGE_WHEN_DENOUNCED *
        std::pow(2.0f, -0.5f * static_cast<float>(activeDenunciationsAgainstOtherCiv));
    utils::Log::debug(
        "%s is upset that %s denounced them: %.1f opinion",
        otherCivName,
        civName,
        otherCivOpinionChangeFromBeingDenounced);
    otherCivDiplomacy().addDiminishingModifier(
        DiplomaticModifiers::Denunciation, otherCivOpinionChangeFromBeingDenounced);

    // Denouncements are active for 30 turns.
    setFlag(DiplomacyFlags::Denunciation, 30);

    // The denounced civ gets a popup and a notification reminder for the rest of the turn.
    resolveAddPopupAlert(other, PopupAlert(AlertType::Denounced, civId), hooks);
    resolveAddNotification(
        other,
        "[" + civName + "] has denounced us!",
        {},
        NotificationCategory::Diplomacy,
        {NotificationIcon::Diplomacy, civName},
        hooks);

    // Denunciation results in removal of embassies for both sides.
    resolveDiplomacyFunctions(civ, hooks).removeEmbassies(other);

    // Propagate denunciation reaction to mutually known civilizations.
    for (Civilization* thirdCiv : getCommonKnownCivsWithSpectators()) {
        if (thirdCiv == nullptr) continue;
        resolveAddNotification(
            *thirdCiv,
            "[" + civName + "] has denounced [" + otherName + "]!",
            {},
            NotificationCategory::Diplomacy,
            {civName, NotificationIcon::Diplomacy, otherName},
            hooks);

        if (resolveIsSpectator(*thirdCiv, hooks)) continue;

        DiplomacyManager* thirdCivDiploWithUs = resolveDiplomacyManager(*thirdCiv, civ, hooks);
        const DiplomacyManager* thirdCivDiploWithTarget =
            resolveDiplomacyManager(*thirdCiv, other, hooks);
        if (thirdCivDiploWithUs == nullptr || thirdCivDiploWithTarget == nullptr) continue;

        const RelationshipLevel thirdRelWithTarget =
            thirdCivDiploWithTarget->relationshipIgnoreAfraid();
        switch (thirdRelWithTarget) {
            case RelationshipLevel::Unforgivable:
                thirdCivDiploWithUs->addModifier(DiplomaticModifiers::DenouncedOurEnemies, 15.0f);
                break;
            case RelationshipLevel::Enemy:
                thirdCivDiploWithUs->addModifier(DiplomaticModifiers::DenouncedOurEnemies, 5.0f);
                break;
            case RelationshipLevel::Friend:
                thirdCivDiploWithUs->addModifier(DiplomaticModifiers::DenouncedOurAllies, -5.0f);
                break;
            case RelationshipLevel::Ally:
                thirdCivDiploWithUs->addModifier(DiplomaticModifiers::DenouncedOurAllies, -15.0f);
                break;
            default:
                break;
        }
    }
}

void DiplomacyManager::queueOtherCivPopupIfUnique(const PopupAlert& popup) {
    const auto hooks = currentDiplomacyHooks();
    Civilization& other = otherCiv();
    if (hooks.hasCivPopupAlert && hooks.hasCivPopupAlert(other, popup.type, popup.value)) {
        return;
    }
    resolveAddPopupAlert(other, popup, hooks);
}

void DiplomacyManager::agreeToDemand(Demand demand) {
    const auto hooks = currentDiplomacyHooks();
    const auto& meta = DemandUtil::metadata(demand);
    const std::string civName = resolveCivName(getCivInfo(), hooks);
    const std::string civId = resolveCivId(getCivInfo(), hooks);

    otherCivDiplomacy().setFlag(meta.agreedToDemand, 100, true);
    addModifier(DiplomaticModifiers::UnacceptableDemands, -10.0f);
    const std::string text = models::translations::fillPlaceholders(meta.agreedToDemandText, civName);
    resolveAddNotification(
        otherCiv(),
        text,
        {},
        NotificationCategory::Diplomacy,
        {NotificationIcon::Diplomacy, civName},
        hooks);
    queueOtherCivPopupIfUnique(PopupAlert(AlertType::AcceptingDemand, civId));
}

void DiplomacyManager::refuseDemand(Demand demand) {
    const auto hooks = currentDiplomacyHooks();
    const auto& meta = DemandUtil::metadata(demand);
    const std::string civName = resolveCivName(getCivInfo(), hooks);
    const std::string civId = resolveCivId(getCivInfo(), hooks);

    addModifier(DiplomaticModifiers::UnacceptableDemands, -20.0f);
    otherCivDiplomacy().setFlag(meta.willIgnoreViolation, 100, true);
    const std::string text = models::translations::fillPlaceholders(meta.refusedDemandText, civName);
    resolveAddNotification(
        otherCiv(),
        text,
        {},
        NotificationCategory::Diplomacy,
        {NotificationIcon::Diplomacy, civName},
        hooks);
    queueOtherCivPopupIfUnique(PopupAlert(AlertType::RejectingDemand, civId));
    if (demand == Demand::DoNotAttackUs) {
        // No modifier penalty for refusal; they respect our honesty.
        declareWar();
    } else {
        otherCivDiplomacy().addModifier(meta.refusedDiplomaticModifier, -15.0f);
    }
}

void DiplomacyManager::sideWithCityState() {
    otherCivDiplomacy().setModifier(DiplomaticModifiers::SidedWithProtectedMinor, -5.0f);
    otherCivDiplomacy().setFlag(DiplomacyFlags::RememberSidedWithProtectedMinor, 25);
}

void DiplomacyManager::becomeWary() {
    if (hasFlag(DiplomacyFlags::WaryOf)) return; // Once is enough.
    setFlag(DiplomacyFlags::WaryOf, -1);         // Never expires.
    const auto hooks = currentDiplomacyHooks();
    const std::string civName = resolveCivName(getCivInfo(), hooks);
    resolveAddNotification(
        otherCiv(),
        "City-States grow wary of your aggression. The resting point for Influence has decreased by [20] for [" +
            civName + "].",
        {},
        NotificationCategory::Diplomacy,
        {civName},
        hooks);
}

void DiplomacyManager::giftGold(int gold, bool isPureGift) {
    const auto hooks = currentDiplomacyHooks();
    const models::ruleset::Ruleset* ruleset = resolveCivRuleset(getCivInfo(), hooks);
    const float multiplier =
        ruleset != nullptr
            ? (isPureGift ? ruleset->modOptions.constants.goldGiftMultiplier
                          : ruleset->modOptions.constants.goldGiftTradeMultiplier)
            : (isPureGift ? models::ModConstants::defaults.goldGiftMultiplier
                          : models::ModConstants::defaults.goldGiftTradeMultiplier);
    const int currentGold = roundToInt(static_cast<float>(gold) * multiplier);

    const int otherGold = otherCivDiplomacy().getGoldGifts();
    if (otherGold > currentGold) {
        otherCivDiplomacy().recieveGoldGifts(-currentGold);
    } else {
        otherCivDiplomacy().removeModifier(DiplomaticModifiers::GaveUsGifts);
        recieveGoldGifts(currentGold - otherGold);
    }
}

void DiplomacyManager::recieveGoldGifts(int gold) {
    const auto hooks = currentDiplomacyHooks();
    const double inflation = trade::TradeEvaluation().getGoldInflation(getCivInfo());
    const float goldGiftModifier = resolveCivSpeed(getCivInfo(), hooks).goldGiftModifier;
    const double diplomaticValueOfTrade =
        (static_cast<double>(gold) * inflation) / (static_cast<double>(goldGiftModifier) * 100.0);
    addModifier(DiplomaticModifiers::GaveUsGifts, static_cast<float>(diplomaticValueOfTrade));
}

int DiplomacyManager::getGoldGifts() const {
    const auto hooks = currentDiplomacyHooks();
    // The inverse of how we calculate GaveUsGifts gives us how much gold it is worth.
    const float giftAmount = getModifier(DiplomaticModifiers::GaveUsGifts);
    const float goldGiftModifier = resolveCivSpeed(getCivInfo(), hooks).goldGiftModifier;
    const double inflation = trade::TradeEvaluation().getGoldInflation(getCivInfo());
    return static_cast<int>(
        (static_cast<double>(giftAmount) * static_cast<double>(goldGiftModifier) * 100.0) /
        inflation);
}

bool DiplomacyManager::equals(const DiplomacyManager& other) const {
    return otherCivName == other.otherCivName &&
           trades == other.trades &&
           diplomaticStatus == other.diplomaticStatus &&
           flagsCountdown == other.flagsCountdown &&
           diplomaticModifiers == other.diplomaticModifiers &&
           influence_ == other.influence_ &&
           totalOfScienceDuringRA == other.totalOfScienceDuringRA &&
           smoothedOpinionOfOtherCiv_ == other.smoothedOpinionOfOtherCiv_ &&
           cachedSmoothedOpinionOfOtherCiv_ == other.cachedSmoothedOpinionOfOtherCiv_;
}

nlohmann::json DiplomacyManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    if (!otherCivName.empty()) {
        j["otherCivName"] = otherCivName;
    }
    if (!trades.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& tradeItem : trades) {
            arr.push_back(tradeItem.toJson());
        }
        j["trades"] = std::move(arr);
    }
    if (diplomaticStatus != DiplomaticStatus::War) {
        j["diplomaticStatus"] = DiplomaticStatusUtil::toJson(diplomaticStatus);
    }
    if (!flagsCountdown.empty()) {
        nlohmann::json obj = nlohmann::json::object();
        for (const auto& [flagName, turns] : flagsCountdown) {
            obj[flagName] = turns;
        }
        j["flagsCountdown"] = std::move(obj);
    }
    if (!diplomaticModifiers.empty()) {
        nlohmann::json obj = nlohmann::json::object();
        for (const auto& [modName, val] : diplomaticModifiers) {
            obj[modName] = val;
        }
        j["diplomaticModifiers"] = std::move(obj);
    }
    if (influence_ != 0.0f) {
        j["influence"] = influence_;
    }
    if (totalOfScienceDuringRA != 0) {
        j["totalOfScienceDuringRA"] = totalOfScienceDuringRA;
    }
    if (smoothedOpinionOfOtherCiv_ != OLD_SAVEFILE_INITIAL_SMOOTHED_OPINION) {
        j["smoothedOpinionOfOtherCiv"] = smoothedOpinionOfOtherCiv_;
    }
    if (cachedSmoothedOpinionOfOtherCiv_ != OLD_SAVEFILE_INITIAL_SMOOTHED_OPINION) {
        j["cachedSmoothedOpinionOfOtherCiv"] = cachedSmoothedOpinionOfOtherCiv_;
    }

    return j;
}

void DiplomacyManager::loadFromJson(const nlohmann::json& j) {
    invalidateTransientCaches();
    hasOpenBorders = false;
    otherCivName.clear();
    trades.clear();
    diplomaticStatus = DiplomaticStatus::War;
    flagsCountdown.clear();
    diplomaticModifiers.clear();
    influence_ = 0.0f;
    totalOfScienceDuringRA = 0;
    smoothedOpinionOfOtherCiv_ = OLD_SAVEFILE_INITIAL_SMOOTHED_OPINION;
    cachedSmoothedOpinionOfOtherCiv_ = OLD_SAVEFILE_INITIAL_SMOOTHED_OPINION;

    const nlohmann::json& obj = json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (const auto it = obj.find("otherCivName"); it != obj.end() && !it->is_null()) {
        const nlohmann::json& v = json::detail::unwrapGdxValue(*it);
        if (v.is_string()) {
            otherCivName = v.get<std::string>();
        }
    }
    if (const auto it = obj.find("trades"); it != obj.end() && !it->is_null()) {
        const nlohmann::json& arr = json::detail::unwrapGdxValue(*it);
        if (arr.is_array()) {
            trades.reserve(arr.size());
            for (const auto& entry : arr) {
                trades.push_back(trade::Trade::fromJson(entry));
            }
        }
    }
    if (const auto it = obj.find("diplomaticStatus"); it != obj.end() && !it->is_null()) {
        diplomaticStatus = DiplomaticStatusUtil::fromJson(*it);
    }
    if (const auto it = obj.find("flagsCountdown"); it != obj.end() && !it->is_null()) {
        const nlohmann::json& mapObj = json::detail::unwrapGdxValue(*it);
        if (mapObj.is_object()) {
            for (auto mit = mapObj.begin(); mit != mapObj.end(); ++mit) {
                if (mit.key() == "class") continue;
                flagsCountdown.insertOrAssign(mit.key(), parseJsonInt(mit.value(), 0));
            }
        }
    }
    if (const auto it = obj.find("diplomaticModifiers"); it != obj.end() && !it->is_null()) {
        const nlohmann::json& mapObj = json::detail::unwrapGdxValue(*it);
        if (mapObj.is_object()) {
            for (auto mit = mapObj.begin(); mit != mapObj.end(); ++mit) {
                if (mit.key() == "class") continue;
                diplomaticModifiers.insertOrAssign(mit.key(), parseJsonFloat(mit.value(), 0.0f));
            }
        }
    }
    if (const auto it = obj.find("influence"); it != obj.end() && !it->is_null()) {
        influence_ = parseJsonFloat(*it, 0.0f);
    }
    if (const auto it = obj.find("totalOfScienceDuringRA"); it != obj.end() && !it->is_null()) {
        totalOfScienceDuringRA = parseJsonInt(*it, 0);
    }
    if (const auto it = obj.find("smoothedOpinionOfOtherCiv"); it != obj.end() && !it->is_null()) {
        smoothedOpinionOfOtherCiv_ = parseJsonFloat(*it, OLD_SAVEFILE_INITIAL_SMOOTHED_OPINION);
    }
    if (const auto it = obj.find("cachedSmoothedOpinionOfOtherCiv");
        it != obj.end() && !it->is_null()) {
        cachedSmoothedOpinionOfOtherCiv_ =
            parseJsonFloat(*it, OLD_SAVEFILE_INITIAL_SMOOTHED_OPINION);
    }
}

DiplomacyManager DiplomacyManager::fromJson(const nlohmann::json& j) {
    DiplomacyManager dm;
    dm.loadFromJson(j);
    return dm;
}

void DiplomacyManager::registerRuntimeHooks() {
    auto popupHooks = PopupAlert::getRuntimeHooks();
    if (!popupHooks.signDeclarationOfFriendship) {
        popupHooks.signDeclarationOfFriendship = [](DiplomacyManager& dm) {
            dm.signDeclarationOfFriendship();
        };
    }
    if (!popupHooks.setOtherCivDiplomacyFlag) {
        popupHooks.setOtherCivDiplomacyFlag =
            [](DiplomacyManager& dm, const std::string& flagName, int duration) {
                if (const auto parsed = DiplomacyFlagsUtil::safeValueOf(flagName)) {
                    dm.otherCivDiplomacy().setFlag(*parsed, duration);
                }
            };
    }
    if (!popupHooks.canDeclareWar) {
        popupHooks.canDeclareWar = [](const DiplomacyManager& dm) {
            return dm.canDeclareWar();
        };
    }
    if (!popupHooks.declareWar) {
        popupHooks.declareWar = [](DiplomacyManager& dm) {
            dm.declareWar();
        };
    }
    if (!popupHooks.declareWarForCityState) {
        popupHooks.declareWarForCityState =
            [](DiplomacyManager& dm, Civilization& cityState, const std::string& warTypeName) {
                if (const auto parsed = WarTypeUtil::safeValueOf(warTypeName)) {
                    dm.declareWarForCityState(cityState, *parsed);
                }
            };
    }
    if (!popupHooks.sideWithCityState) {
        popupHooks.sideWithCityState = [](DiplomacyManager& dm) {
            dm.sideWithCityState();
        };
    }
    if (!popupHooks.agreeToDemand) {
        popupHooks.agreeToDemand = [](DiplomacyManager& dm, AlertType demandAlert) {
            if (const auto demand = DemandUtil::fromDemandAlert(demandAlert)) {
                dm.agreeToDemand(*demand);
            }
        };
    }
    if (!popupHooks.refuseDemand) {
        popupHooks.refuseDemand = [](DiplomacyManager& dm, AlertType demandAlert) {
            if (const auto demand = DemandUtil::fromDemandAlert(demandAlert)) {
                dm.refuseDemand(*demand);
            }
        };
    }
    if (!popupHooks.getDemandTexts) {
        popupHooks.getDemandTexts =
            [](AlertType demandAlert) -> std::optional<std::pair<std::string, std::string>> {
            if (const auto demand = DemandUtil::fromDemandAlert(demandAlert)) {
                const auto& meta = DemandUtil::metadata(*demand);
                return std::make_pair(meta.acceptDemandText, meta.refuseDemandText);
            }
            return std::nullopt;
        };
    }
    if (!popupHooks.getCityStateNotificationActions) {
        popupHooks.getCityStateNotificationActions = [](const Civilization& cityState) {
            const auto hooks = currentDiplomacyHooks();
            return resolveCityStateFunctions(const_cast<Civilization&>(cityState), hooks)
                .getNotificationActions();
        };
    }
    if (!popupHooks.removeCityStateProtector) {
        popupHooks.removeCityStateProtector =
            [](Civilization& cityState, Civilization& protectorCiv, bool forced) {
                const auto hooks = currentDiplomacyHooks();
                resolveCityStateFunctions(cityState, hooks)
                    .removeProtectorCiv(protectorCiv, forced);
            };
    }
    PopupAlert::setRuntimeHooks(std::move(popupHooks));
}

void DiplomacyManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(diplomacyHooksMutex());
    diplomacyHooksSlot() = std::move(hooks);
}

DiplomacyManager::RuntimeHooks DiplomacyManager::getRuntimeHooks() {
    return currentDiplomacyHooks();
}

void DiplomacyManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(diplomacyHooksMutex());
    diplomacyHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const DiplomacyManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, DiplomacyManager& manager) {
    manager.loadFromJson(j);
}

} // namespace unciv::logic::civilization::diplomacy
