#include "unciv/logic/GameInfo.hpp"
#include "unciv/json/UncivJson.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/logic/GameStarter.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/Timers.hpp"
#include "unciv/logic/automation/city/ConstructionAutomation.hpp"
#include "unciv/logic/automation/civilization/BarbarianManager.hpp"
#include "unciv/logic/automation/civilization/NextTurnAutomation.hpp"
#include "unciv/logic/automation/unit/UnitAutomation.hpp"
#include "unciv/logic/automation/unit/WorkerAutomation.hpp"
#include "unciv/logic/files/FileChooser.hpp"
#include "unciv/logic/files/FileConversions.hpp"
#include "unciv/logic/files/MapSaver.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/github/Github.hpp"
#include "unciv/logic/map/mapgenerator/MapResourceSetting.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/pathingmap/RouteNode.hpp"
#include "unciv/logic/multiplayer/ApiVersion.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/logic/multiplayer/MultiplayerFiles.hpp"
#include "unciv/logic/multiplayer/MultiplayerGamePreview.hpp"
#include "unciv/logic/multiplayer/apiv2/ApiV2.hpp"
#include "unciv/logic/multiplayer/apiv2/RawWebSocketSession.hpp"
#include "unciv/logic/multiplayer/apiv2/UncivNetworkException.hpp"
#include "unciv/logic/multiplayer/chat/ChatWebSocket.hpp"
#include "unciv/logic/multiplayer/storage/ApiV2FileStorageEmulator.hpp"
#include "unciv/logic/multiplayer/storage/MultiplayerServer.hpp"
#include "unciv/logic/simulation/Simulation.hpp"
#include "unciv/models/metadata/LocaleCode.hpp"
#include "unciv/models/ruleset/GlobalUniques.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/unique/TemporaryUnique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/ruleset/unit/UnitNameGroup.hpp"
#include "unciv/models/translations/TranslationCache.hpp"
#include "unciv/models/translations/Translations.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/audio/MusicMood.hpp"
#include "unciv/ui/audio/MusicTrackChooserFlags.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/MayaCalendar.hpp"
#include "unciv/ui/components/fonts/FontRulesetIcons.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/objectdescriptions/BaseUnitDescriptions.hpp"
#include "unciv/ui/objectdescriptions/BuildingDescriptions.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"
#include "unciv/ui/objectdescriptions/ImprovementDescriptions.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"
#include "unciv/ui/screens/diplomacyscreen/DiplomacyScreen.hpp"
#include "unciv/ui/screens/pickerscreens/PolicyPickerScreen.hpp"
#include "unciv/ui/screens/pickerscreens/PromotionPickerScreen.hpp"
#include "unciv/ui/screens/worldscreen/WorldScreen.hpp"
#include "unciv/ui/screens/worldscreen/worldmap/WorldMapHolder.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/TileView.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>

#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/BackwardCompatibility.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/BattleUnitCapture.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/city/GreatPersonPointsBreakdown.hpp"
#include "unciv/logic/city/managers/CityEspionageManager.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/CivConstructions.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/ExploredRegion.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DeclareWar.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyTurnManager.hpp"
#include "unciv/logic/civilization/managers/EspionageManager.hpp"
#include "unciv/logic/civilization/managers/GoldenAgeManager.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/PolicyManager.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/RuinsManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/TurnManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestImplementation.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/civilization/transients/CapitalConnectionsFinder.hpp"
#include "unciv/logic/civilization/transients/CivInfoStatsForNextTurn.hpp"
#include "unciv/logic/civilization/transients/CivInfoTransientCache.hpp"
#include "unciv/logic/map/AStar.hpp"
#include "unciv/logic/map/BFS.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/MapPathing.hpp"
#include "unciv/logic/map/MapVisualization.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerator.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MapRegions.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MinorCivPlacer.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/Region.hpp"
#include "unciv/logic/map/mapgenerator/resourceplacement/LuxuryResourcePlacementLogic.hpp"
#include "unciv/logic/map/mapgenerator/resourceplacement/StrategicBonusResourcePlacementLogic.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/movement/MovementCost.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/map/tile/TileHistory.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/logic/trade/TradeEvaluation.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Event.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/PolicyBranch.hpp"
#include "unciv/models/ruleset/RuinReward.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/Countables.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/LocalUniqueCache.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/BaseUnitCost.hpp"
#include "unciv/models/ruleset/validation/ModCompatibility.hpp"
#include "unciv/models/ruleset/validation/RulesetValidator.hpp"
#include "unciv/models/ruleset/validation/Suppression.hpp"
#include "unciv/models/ruleset/validation/UniqueValidator.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/DebugUtils.hpp"
#include "unciv/utils/Log.hpp"
#include "unciv/utils/Randomness.hpp"

namespace unciv::logic {

namespace {

std::mutex& gameInfoHooksMutex() {
    static std::mutex mutex;
    return mutex;
}

GameInfo::RuntimeHooks& gameInfoHooksStorage() {
    static GameInfo::RuntimeHooks hooks;
    return hooks;
}

std::recursive_mutex& registerHooksMutex() {
    static std::recursive_mutex mutex;
    return mutex;
}

thread_local int registerHooksDepth = 0;

struct RegisterHooksReentrancyGuard {
    bool active = false;

    RegisterHooksReentrancyGuard() {
        if (registerHooksDepth == 0) {
            registerHooksDepth = 1;
            active = true;
        }
    }

    ~RegisterHooksReentrancyGuard() {
        if (active) {
            registerHooksDepth = 0;
        }
    }

    explicit operator bool() const noexcept { return active; }
};

std::int64_t nowEpochMillis() {
    const auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
}

void runTimed(std::string_view spanName, const std::function<void()>& body) {
    GameInfo::RuntimeHooks hooks = GameInfo::getRuntimeHooks();
    if (hooks.timeThis) {
        hooks.timeThis(spanName, body);
    } else {
        body();
    }
}

std::uint32_t rotl32(std::uint32_t value, unsigned int bits) noexcept {
    return (value << bits) | (value >> (32U - bits));
}

// Portable FIPS 180-4 SHA-1 implementation for cross-platform checksum computation.
std::array<std::uint8_t, 20> computeSha1(std::string_view input) {
    std::uint32_t h0 = 0x67452301U;
    std::uint32_t h1 = 0xEFCDAB89U;
    std::uint32_t h2 = 0x98BADCFEU;
    std::uint32_t h3 = 0x10325476U;
    std::uint32_t h4 = 0xC3D2E1F0U;

    std::vector<std::uint8_t> data(input.begin(), input.end());
    const std::uint64_t bitLen = static_cast<std::uint64_t>(data.size()) * 8ULL;

    data.push_back(0x80U);
    while ((data.size() % 64U) != 56U) {
        data.push_back(0x00U);
    }
    for (int shift = 56; shift >= 0; shift -= 8) {
        data.push_back(static_cast<std::uint8_t>((bitLen >> shift) & 0xFFULL));
    }

    std::array<std::uint32_t, 80> w{};
    for (std::size_t chunk = 0; chunk < data.size(); chunk += 64U) {
        for (std::size_t i = 0; i < 16U; ++i) {
            const std::size_t offset = chunk + i * 4U;
            w[i] = (static_cast<std::uint32_t>(data[offset]) << 24U) |
                   (static_cast<std::uint32_t>(data[offset + 1U]) << 16U) |
                   (static_cast<std::uint32_t>(data[offset + 2U]) << 8U) |
                   static_cast<std::uint32_t>(data[offset + 3U]);
        }
        for (std::size_t i = 16U; i < 80U; ++i) {
            w[i] = rotl32(w[i - 3U] ^ w[i - 8U] ^ w[i - 14U] ^ w[i - 16U], 1U);
        }

        std::uint32_t a = h0;
        std::uint32_t b = h1;
        std::uint32_t c = h2;
        std::uint32_t d = h3;
        std::uint32_t e = h4;

        for (std::size_t i = 0; i < 80U; ++i) {
            std::uint32_t f = 0;
            std::uint32_t k = 0;
            if (i < 20U) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999U;
            } else if (i < 40U) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1U;
            } else if (i < 60U) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCU;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6U;
            }
            const std::uint32_t temp = rotl32(a, 5U) + f + e + k + w[i];
            e = d;
            d = c;
            c = rotl32(b, 30U);
            b = a;
            a = temp;
        }

        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }

    std::array<std::uint8_t, 20> digest{};
    const std::array<std::uint32_t, 5> words = {h0, h1, h2, h3, h4};
    for (std::size_t i = 0; i < 5U; ++i) {
        digest[i * 4U] = static_cast<std::uint8_t>((words[i] >> 24U) & 0xFFU);
        digest[i * 4U + 1U] = static_cast<std::uint8_t>((words[i] >> 16U) & 0xFFU);
        digest[i * 4U + 2U] = static_cast<std::uint8_t>((words[i] >> 8U) & 0xFFU);
        digest[i * 4U + 3U] = static_cast<std::uint8_t>(words[i] & 0xFFU);
    }
    return digest;
}

// Standard RFC 4648 Base64 encoding matching LibGDX `Base64Coder.encode(bytes)` / `FileConversions.encode`.
std::string base64Encode(const std::uint8_t* bytes, std::size_t length) {
    static constexpr char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((length + 2U) / 3U) * 4U);

    std::size_t i = 0;
    while (i + 3U <= length) {
        const std::uint32_t triple = (static_cast<std::uint32_t>(bytes[i]) << 16U) |
                                     (static_cast<std::uint32_t>(bytes[i + 1U]) << 8U) |
                                     static_cast<std::uint32_t>(bytes[i + 2U]);
        out.push_back(kAlphabet[(triple >> 18U) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 12U) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 6U) & 0x3FU]);
        out.push_back(kAlphabet[triple & 0x3FU]);
        i += 3U;
    }
    const std::size_t rem = length - i;
    if (rem == 1U) {
        const std::uint32_t triple = static_cast<std::uint32_t>(bytes[i]) << 16U;
        out.push_back(kAlphabet[(triple >> 18U) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 12U) & 0x3FU]);
        out.push_back('=');
        out.push_back('=');
    } else if (rem == 2U) {
        const std::uint32_t triple = (static_cast<std::uint32_t>(bytes[i]) << 16U) |
                                     (static_cast<std::uint32_t>(bytes[i + 1U]) << 8U);
        out.push_back(kAlphabet[(triple >> 18U) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 12U) & 0x3FU]);
        out.push_back(kAlphabet[(triple >> 6U) & 0x3FU]);
        out.push_back('=');
    }
    return out;
}

std::string replaceChar(std::string_view input, char from, char to) {
    std::string result(input);
    std::replace(result.begin(), result.end(), from, to);
    return result;
}

std::vector<std::shared_ptr<civilization::NotificationAction>> convertTriggerActions(
    const std::vector<models::ruleset::unique::TriggerNotificationAction>& triggerActions) {
    using ActionKind = models::ruleset::unique::TriggerNotificationAction::Kind;
    std::vector<std::shared_ptr<civilization::NotificationAction>> result;
    result.reserve(triggerActions.size());
    for (const auto& action : triggerActions) {
        switch (action.kind) {
            case ActionKind::Location:
                result.push_back(std::make_shared<civilization::LocationAction>(
                    map::HexCoord(action.location.x, action.location.y)));
                break;
            case ActionKind::MapUnit:
                result.push_back(std::make_shared<civilization::MapUnitAction>(
                    map::HexCoord(action.location.x, action.location.y), action.unitId));
                break;
            case ActionKind::Policy:
                result.push_back(std::make_shared<civilization::PolicyAction>(action.name));
                break;
            case ActionKind::Tech:
                result.push_back(std::make_shared<civilization::TechAction>(
                    action.name.value_or(std::string{})));
                break;
        }
    }
    return result;
}

models::ruleset::unique::TriggerReligionState toTriggerReligionState(
    civilization::managers::ReligionState rs) noexcept {
    using RS = civilization::managers::ReligionState;
    using TRS = models::ruleset::unique::TriggerReligionState;
    switch (rs) {
        case RS::None: return TRS::None;
        case RS::Pantheon: return TRS::Pantheon;
        case RS::FoundingReligion: return TRS::FoundingReligion;
        case RS::Religion: return TRS::Religion;
        case RS::EnhancingReligion: return TRS::EnhancingReligion;
        case RS::EnhancedReligion: return TRS::EnhancedReligion;
    }
    return TRS::None;
}

models::ruleset::unique::Conditionals::ReligionStage toConditionalReligionStage(
    civilization::managers::ReligionState rs) noexcept {
    using RS = civilization::managers::ReligionState;
    using Stage = models::ruleset::unique::Conditionals::ReligionStage;
    switch (rs) {
        case RS::None: return Stage::None;
        case RS::Pantheon: return Stage::Pantheon;
        case RS::FoundingReligion: return Stage::FoundingReligion;
        case RS::Religion: return Stage::Religion;
        case RS::EnhancingReligion: return Stage::EnhancingReligion;
        case RS::EnhancedReligion: return Stage::EnhancedReligion;
    }
    return Stage::None;
}

models::ruleset::BeliefType fromTriggerBeliefType(
    models::ruleset::unique::TriggerBeliefType tbt) noexcept {
    using TBT = models::ruleset::unique::TriggerBeliefType;
    using BT = models::ruleset::BeliefType;
    switch (tbt) {
        case TBT::None: return BT::None;
        case TBT::Pantheon: return BT::Pantheon;
        case TBT::Founder: return BT::Founder;
        case TBT::Follower: return BT::Follower;
        case TBT::Enhancer: return BT::Enhancer;
        case TBT::Any: return BT::Any;
    }
    return BT::None;
}

std::shared_ptr<map::mapunit::MapUnit> createMapUnitForCiv(
    const models::ruleset::unit::BaseUnit& baseUnit,
    civilization::Civilization& civInfo,
    std::optional<int> unitId) {
    auto unit = std::make_shared<map::mapunit::MapUnit>();
    unit->name = baseUnit.name;
    unit->civ = &civInfo;
    unit->owner = civInfo.civID;
    if (unitId.has_value()) {
        unit->id = *unitId;
    } else if (civInfo.gameInfo != nullptr) {
        unit->id = civInfo.gameInfo->getNextUnitId();
    } else {
        unit->id = Constants::NO_ID;
    }
    if (civInfo.gameInfo != nullptr) {
        unit->setTransients(civInfo.gameInfo->ruleset);
    }
    unit->currentMovement = static_cast<float>(unit->getMaxMovement());
    return unit;
}

std::string resolveUniqueLinkForRuleset(const models::ruleset::Ruleset& rs,
                                        const models::ruleset::unique::Unique& unique) {
    using namespace models::ruleset;
    using UniqueType = models::ruleset::unique::UniqueType;

    const auto& explicitLinks = unique.getModifiers(UniqueType::CivilopediaLink);
    if (!explicitLinks.empty() && !explicitLinks.front().params.empty()) {
        return explicitLinks.front().params[0];
    }

    std::unordered_map<std::string, std::string> categoryByObject;
    auto addValueMap = [&](const auto& orderedMap, const char* category) {
        for (const auto& entry : orderedMap) {
            if (!entry.second.isHiddenFromCivilopedia(rs)) {
                categoryByObject[entry.first] = category;
            }
        }
    };
    auto addSharedPtrMap = [&](const auto& orderedMap, const char* category) {
        for (const auto& entry : orderedMap) {
            if (entry.second != nullptr && !entry.second->isHiddenFromCivilopedia(rs)) {
                categoryByObject[entry.first] = category;
            }
        }
    };

    addValueMap(rs.tutorials, "Tutorial");
    addValueMap(rs.beliefs, "Belief");
    addValueMap(rs.difficulties, "Difficulty");
    addValueMap(rs.unitPromotions, "Promotion");
    addSharedPtrMap(rs.policies, "Policy");
    addValueMap(rs.terrains, "Terrain");
    addValueMap(rs.tileImprovements, "Improvement");
    addValueMap(rs.tileResources, "Resource");
    addValueMap(rs.nations, "Nation");

    for (const auto& entry : rs.unitTypes) {
        const auto& unitType = entry.second;
        bool hidden = false;
        for (const std::string& raw : unitType.uniques) {
            const models::ruleset::unique::Unique parsed(
                raw, models::ruleset::unique::UniqueTarget::UnitType, unitType.name);
            if (parsed.type.has_value() && *parsed.type == UniqueType::HiddenFromCivilopedia) {
                hidden = true;
                break;
            }
        }
        if (!hidden) {
            categoryByObject[entry.first] = "UnitType";
        }
    }

    addValueMap(rs.units, "Unit");
    addSharedPtrMap(rs.technologies, "Technology");

    for (const auto& entry : rs.buildings) {
        const auto& building = entry.second;
        if (building.type() == Building::BuildingType::Building &&
            !building.isHiddenFromCivilopedia(rs)) {
            categoryByObject[entry.first] = "Building";
        }
    }
    for (const auto& entry : rs.buildings) {
        const auto& building = entry.second;
        const auto buildingType = building.type();
        if ((buildingType == Building::BuildingType::Wonder ||
             buildingType == Building::BuildingType::NationalWonder) &&
            !building.isHiddenFromCivilopedia(rs)) {
            categoryByObject[entry.first] = "Wonder";
        }
    }

    addValueMap(rs.unitNameGroups, "UnitNameGroup");

    auto lookup = [&](const std::string& parameter) -> std::string {
        const auto it = categoryByObject.find(parameter);
        if (it == categoryByObject.end()) {
            return {};
        }
        return it->second + "/" + parameter;
    };

    for (const std::string& parameter : unique.params) {
        if (std::string found = lookup(parameter); !found.empty()) {
            return found;
        }
    }
    for (const auto& modifier : unique.modifiers) {
        for (const std::string& parameter : modifier.params) {
            if (std::string found = lookup(parameter); !found.empty()) {
                return found;
            }
        }
    }
    return {};
}

std::vector<nlohmann::json> buildNationUniqueBuildingLines(
    const models::ruleset::nation::Nation& nation,
    const models::ruleset::Ruleset& ruleset) {
    using namespace ui::objectdescriptions;
    return FormattedLineData::toJsonList(
        FormattedLineListBuilder::buildCivilopediaText(ruleset, [&](FormattedLineListBuilder& builder) {
            for (const auto& [bKey, building] : ruleset.buildings) {
                (void)bKey;
                if (!building.uniqueTo.has_value() || !nation.matchesFilter(*building.uniqueTo)) {
                    continue;
                }
                if (building.isHiddenFromCivilopedia(ruleset)) {
                    continue;
                }
                builder.separator();
                builder.addText("{" + building.name + "} -", building.makeLink());
                if (building.replaces.has_value() && ruleset.buildings.contains(*building.replaces)) {
                    const models::ruleset::Building& originalBuilding =
                        ruleset.buildings.at(*building.replaces);
                    FormattedLineListBuilder::LineOverrides replacesOverrides;
                    replacesOverrides.text = "Replaces [" + originalBuilding.name + "]";
                    replacesOverrides.link = originalBuilding.makeLink();
                    replacesOverrides.indent = 1;
                    builder.add(replacesOverrides);
                    BuildingDescriptions::addBuildingDifferences(builder, originalBuilding, building);
                    builder.space();
                } else if (building.replaces.has_value()) {
                    FormattedLineListBuilder::LineOverrides missingOverrides;
                    missingOverrides.text = "Replaces [" + *building.replaces +
                                            "], which is not found in the ruleset!";
                    missingOverrides.indent = 1;
                    builder.add(missingOverrides);
                } else {
                    FormattedLineListBuilder::LineOverrides descOverrides;
                    descOverrides.text = BuildingDescriptions::getShortDescription(building, true);
                    descOverrides.indent = 1;
                    builder.add(descOverrides);
                }
            }
        }));
}

std::vector<nlohmann::json> buildNationUniqueUnitLines(
    const models::ruleset::nation::Nation& nation,
    const models::ruleset::Ruleset& ruleset) {
    using namespace ui::objectdescriptions;
    return FormattedLineData::toJsonList(
        FormattedLineListBuilder::buildCivilopediaText(ruleset, [&](FormattedLineListBuilder& builder) {
            for (const auto& [uKey, unit] : ruleset.units) {
                (void)uKey;
                if (unit.isHiddenFromCivilopedia(ruleset)) {
                    continue;
                }
                if (!unit.uniqueTo.has_value() || !nation.matchesFilter(*unit.uniqueTo)) {
                    continue;
                }
                builder.separator();
                builder.addText("{" + unit.name + "} -", "Unit/" + unit.name);
                if (unit.replaces.has_value() && ruleset.units.contains(*unit.replaces)) {
                    const models::ruleset::unit::BaseUnit& originalUnit =
                        ruleset.units.at(*unit.replaces);
                    FormattedLineListBuilder::LineOverrides replacesOverrides;
                    replacesOverrides.text = "Replaces [" + originalUnit.name + "]";
                    replacesOverrides.link = "Unit/" + originalUnit.name;
                    replacesOverrides.indent = 1;
                    builder.add(replacesOverrides);
                    if (unit.cost != originalUnit.cost) {
                        FormattedLineListBuilder::LineOverrides costOverrides;
                        costOverrides.text =
                            models::translations::tr("{Cost} ") +
                            models::translations::tr("[" + std::to_string(unit.cost) + "] vs [" +
                                                     std::to_string(originalUnit.cost) + "]");
                        costOverrides.indent = 1;
                        builder.add(costOverrides);
                    }
                    BaseUnitDescriptions::addUnitDifferences(builder, ruleset, originalUnit, unit, true, 1);
                } else if (unit.replaces.has_value()) {
                    FormattedLineListBuilder::LineOverrides missingOverrides;
                    missingOverrides.text = "Replaces [" + *unit.replaces +
                                            "], which is not found in the ruleset!";
                    missingOverrides.indent = 1;
                    builder.add(missingOverrides);
                } else {
                    const auto unitLines =
                        BaseUnitDescriptions::getBaseUnitCivilopediaTextLines(unit, ruleset);
                    for (const auto& line : unitLines) {
                        FormattedLineData::Overrides indentOverride;
                        indentOverride.indent = line.indent + 1;
                        builder.add(line.copy(indentOverride));
                    }
                }
                builder.space();
            }
        }));
}

std::vector<nlohmann::json> buildNationUniqueImprovementLines(
    const models::ruleset::nation::Nation& nation,
    const models::ruleset::Ruleset& ruleset) {
    using namespace ui::objectdescriptions;
    return FormattedLineData::toJsonList(
        FormattedLineListBuilder::buildCivilopediaText(ruleset, [&](FormattedLineListBuilder& builder) {
            for (const auto& [impKey, improvement] : ruleset.tileImprovements) {
                (void)impKey;
                if (improvement.isHiddenFromCivilopedia(ruleset)) {
                    continue;
                }
                if (!improvement.uniqueTo.has_value() || !nation.matchesFilter(*improvement.uniqueTo)) {
                    continue;
                }
                builder.separator();
                builder.addText(improvement.name, "Improvement/" + improvement.name);
                {
                    FormattedLineListBuilder::LineOverrides statsOverrides;
                    statsOverrides.text = improvement.cloneStats().toString();
                    statsOverrides.indent = 1;
                    builder.add(statsOverrides);
                }
                if (improvement.replaces.has_value() &&
                    ruleset.tileImprovements.contains(*improvement.replaces)) {
                    const models::ruleset::tile::TileImprovement& originalImprovement =
                        ruleset.tileImprovements.at(*improvement.replaces);
                    FormattedLineListBuilder::LineOverrides replacesOverrides;
                    replacesOverrides.text = "Replaces [" + originalImprovement.name + "]";
                    replacesOverrides.link = originalImprovement.makeLink();
                    replacesOverrides.indent = 1;
                    builder.add(replacesOverrides);
                    builder.add(ImprovementDescriptions::getDifferences(
                        ruleset, originalImprovement, improvement));
                    builder.space();
                } else if (improvement.replaces.has_value()) {
                    FormattedLineListBuilder::LineOverrides missingOverrides;
                    missingOverrides.text = "Replaces [" + *improvement.replaces +
                                            "], which is not found in the ruleset!";
                    missingOverrides.indent = 1;
                    builder.add(missingOverrides);
                } else {
                    builder.add(ImprovementDescriptions::getShortDescription(improvement, &ruleset));
                }
            }
        }));
}

} // namespace

// ============================================================================
// VictoryData
// ============================================================================

nlohmann::json VictoryData::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!winningCiv.empty()) {
        j["winningCiv"] = winningCiv;
    }
    if (!victoryType.empty()) {
        j["victoryType"] = victoryType;
    }
    if (victoryTurn != 0) {
        j["victoryTurn"] = victoryTurn;
    }
    return j;
}

VictoryData VictoryData::fromJson(const nlohmann::json& j) {
    VictoryData data;
    if (!j.is_object()) {
        return data;
    }
    if (j.contains("winningCiv") && j["winningCiv"].is_string()) {
        data.winningCiv = j["winningCiv"].get<std::string>();
    }
    if (j.contains("victoryType") && j["victoryType"].is_string()) {
        data.victoryType = j["victoryType"].get<std::string>();
    }
    if (j.contains("victoryTurn") && j["victoryTurn"].is_number_integer()) {
        data.victoryTurn = j["victoryTurn"].get<int>();
    }
    return data;
}

void to_json(nlohmann::json& j, const VictoryData& data) {
    j = data.toJson();
}

void from_json(const nlohmann::json& j, VictoryData& data) {
    data = VictoryData::fromJson(j);
}

// ============================================================================
// GameInfo constructors, copy/move, clone
// ============================================================================

GameInfo::GameInfo()
    : currentTurnStartTime(nowEpochMillis()),
      gameId(GameInfoPreview::randomGameId()) {
    RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.createBarbarians) {
        barbarians = hooks.createBarbarians();
    }
}

GameInfo::GameInfo(const GameInfo& other)
    : version(other.version),
      civilizations(other.civilizations),
      barbarians(other.barbarians),
      barbariansJson(other.barbariansJson),
      religions(other.religions),
      internationalProjects(other.internationalProjects),
      difficulty(other.difficulty),
      tileMap(other.tileMap),
      gameParameters(other.gameParameters),
      turns(other.turns),
      oneMoreTurnMode(other.oneMoreTurnMode),
      currentPlayer(other.currentPlayer),
      currentTurnStartTime(other.currentTurnStartTime),
      gameId(other.gameId),
      checksum(other.checksum),
      victoryData(other.victoryData),
      diplomaticVictoryVotesCast(other.diplomaticVictoryVotesCast),
      diplomaticVictoryVotesProcessed(other.diplomaticVictoryVotesProcessed),
      historyStartTurn(other.historyStartTurn),
      customSaveLocation(other.customSaveLocation),
      unitNamesTaken(other.unitNamesTaken),
      speed(other.speed),
      currentPlayerCiv(other.currentPlayerCiv),
      isUpToDate(other.isUpToDate),
      ruleset(other.ruleset),
      simulateMaxTurns(other.simulateMaxTurns),
      simulateUntilWin(other.simulateUntilWin),
      spaceResources(other.spaceResources),
      lastUnitId_(other.getLastUnitId()),
      difficultyObject_(nullptr),
      combinedGlobalUniques_(other.combinedGlobalUniques_) {
    tileMap.gameInfo = this;
    if (other.difficultyObject_ != nullptr) {
        difficultyObject_ = ruleset.difficulties.getPtr(other.difficultyObject_->name);
    }
}

GameInfo& GameInfo::operator=(const GameInfo& other) {
    if (this == &other) {
        return *this;
    }
    GameInfo copy(other);
    *this = std::move(copy);
    return *this;
}

GameInfo::GameInfo(GameInfo&& other) noexcept
    : version(std::move(other.version)),
      civilizations(std::move(other.civilizations)),
      barbarians(std::move(other.barbarians)),
      barbariansJson(std::move(other.barbariansJson)),
      religions(std::move(other.religions)),
      internationalProjects(std::move(other.internationalProjects)),
      difficulty(std::move(other.difficulty)),
      tileMap(std::move(other.tileMap)),
      gameParameters(std::move(other.gameParameters)),
      turns(other.turns),
      oneMoreTurnMode(other.oneMoreTurnMode),
      currentPlayer(std::move(other.currentPlayer)),
      currentTurnStartTime(other.currentTurnStartTime),
      gameId(std::move(other.gameId)),
      checksum(std::move(other.checksum)),
      victoryData(std::move(other.victoryData)),
      diplomaticVictoryVotesCast(std::move(other.diplomaticVictoryVotesCast)),
      diplomaticVictoryVotesProcessed(other.diplomaticVictoryVotesProcessed),
      historyStartTurn(other.historyStartTurn),
      customSaveLocation(std::move(other.customSaveLocation)),
      unitNamesTaken(std::move(other.unitNamesTaken)),
      speed(std::move(other.speed)),
      currentPlayerCiv(other.currentPlayerCiv),
      isUpToDate(other.isUpToDate),
      ruleset(std::move(other.ruleset)),
      simulateMaxTurns(other.simulateMaxTurns),
      simulateUntilWin(other.simulateUntilWin),
      spaceResources(std::move(other.spaceResources)),
      lastUnitId_(other.lastUnitId_),
      difficultyObject_(nullptr),
      combinedGlobalUniques_(std::move(other.combinedGlobalUniques_)),
      civMap_(std::move(other.civMap_)) {
    tileMap.gameInfo = this;
    for (auto& civPtr : civilizations) {
        if (civPtr && civPtr->gameInfo == &other) {
            civPtr->gameInfo = this;
            if (civPtr->state.gameInfo == &other) {
                civPtr->state.gameInfo = this;
            }
            for (auto& cityPtr : civPtr->cities) {
                if (cityPtr && cityPtr->state.gameInfo == &other) {
                    cityPtr->state.gameInfo = this;
                }
            }
        }
    }
    for (auto& [relKey, rel] : religions) {
        if (rel.gameInfo == &other) {
            rel.gameInfo = this;
        }
    }
    for (auto& [projKey, proj] : internationalProjects) {
        if (proj.gameInfo == &other) {
            proj.gameInfo = this;
        }
    }
    if (other.difficultyObject_ != nullptr) {
        difficultyObject_ = ruleset.difficulties.getPtr(difficulty);
    }
}

GameInfo& GameInfo::operator=(GameInfo&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    version = std::move(other.version);
    civilizations = std::move(other.civilizations);
    barbarians = std::move(other.barbarians);
    barbariansJson = std::move(other.barbariansJson);
    religions = std::move(other.religions);
    internationalProjects = std::move(other.internationalProjects);
    difficulty = std::move(other.difficulty);
    tileMap = std::move(other.tileMap);
    gameParameters = std::move(other.gameParameters);
    turns = other.turns;
    oneMoreTurnMode = other.oneMoreTurnMode;
    currentPlayer = std::move(other.currentPlayer);
    currentTurnStartTime = other.currentTurnStartTime;
    gameId = std::move(other.gameId);
    checksum = std::move(other.checksum);
    victoryData = std::move(other.victoryData);
    diplomaticVictoryVotesCast = std::move(other.diplomaticVictoryVotesCast);
    diplomaticVictoryVotesProcessed = other.diplomaticVictoryVotesProcessed;
    historyStartTurn = other.historyStartTurn;
    customSaveLocation = std::move(other.customSaveLocation);
    unitNamesTaken = std::move(other.unitNamesTaken);
    speed = std::move(other.speed);
    currentPlayerCiv = other.currentPlayerCiv;
    isUpToDate = other.isUpToDate;
    ruleset = std::move(other.ruleset);
    simulateMaxTurns = other.simulateMaxTurns;
    simulateUntilWin = other.simulateUntilWin;
    spaceResources = std::move(other.spaceResources);
    lastUnitId_ = other.lastUnitId_;
    combinedGlobalUniques_ = std::move(other.combinedGlobalUniques_);
    civMap_ = std::move(other.civMap_);
    {
        std::lock_guard<std::mutex> lock(settingsUnavailabilityMutex_);
        settingsUnavailability_.clear();
    }
    tileMap.gameInfo = this;
    for (auto& civPtr : civilizations) {
        if (civPtr && civPtr->gameInfo == &other) {
            civPtr->gameInfo = this;
            if (civPtr->state.gameInfo == &other) {
                civPtr->state.gameInfo = this;
            }
            for (auto& cityPtr : civPtr->cities) {
                if (cityPtr && cityPtr->state.gameInfo == &other) {
                    cityPtr->state.gameInfo = this;
                }
            }
        }
    }
    for (auto& [relKey, rel] : religions) {
        if (rel.gameInfo == &other) {
            rel.gameInfo = this;
        }
    }
    for (auto& [projKey, proj] : internationalProjects) {
        if (proj.gameInfo == &other) {
            proj.gameInfo = this;
        }
    }
    difficultyObject_ = (other.difficultyObject_ != nullptr)
                            ? ruleset.difficulties.getPtr(difficulty)
                            : nullptr;
    return *this;
}

bool GameInfo::isUnavailableBySettingsCached(const models::ruleset::unique::IHasUniques& obj) const {
    {
        std::lock_guard<std::mutex> lock(settingsUnavailabilityMutex_);
        const auto it = settingsUnavailability_.find(&obj);
        if (it != settingsUnavailability_.end()) {
            return it->second;
        }
    }
    const bool unavailable = obj.isUnavailableBySettings(*this);
    std::lock_guard<std::mutex> lock(settingsUnavailabilityMutex_);
    settingsUnavailability_[&obj] = unavailable;
    return unavailable;
}

models::InternationalProject* GameInfo::getInternationalProject(
    const std::optional<std::string>& name) {
    if (!name.has_value()) {
        return nullptr;
    }
    return internationalProjects.getPtr(*name);
}

const models::InternationalProject* GameInfo::getInternationalProject(
    const std::optional<std::string>& name) const {
    if (!name.has_value()) {
        return nullptr;
    }
    return internationalProjects.getPtr(*name);
}

models::InternationalProject* GameInfo::getInternationalProject(std::string_view name) {
    return internationalProjects.getPtr(std::string(name));
}

const models::InternationalProject* GameInfo::getInternationalProject(
    std::string_view name) const {
    return internationalProjects.getPtr(std::string(name));
}

models::InternationalProject& GameInfo::getOrCreateInternationalProject(const std::string& name) {
    auto* existing = internationalProjects.getPtr(name);
    if (existing == nullptr) {
        internationalProjects.insertOrAssign(name, models::InternationalProject(name));
        existing = internationalProjects.getPtr(name);
    }
    existing->setTransients(*this);
    return *existing;
}

void GameInfo::initializeInternationalProjects() {
    for (const auto& [name, building] : ruleset.buildings) {
        if (building.type() == models::ruleset::Building::BuildingType::InternationalProject) {
            getOrCreateInternationalProject(building.name);
        }
    }
}

GameInfo GameInfo::clone() const {
    GameInfo toReturn;
    toReturn.tileMap = tileMap.clone();
    toReturn.civilizations.reserve(civilizations.size());
    for (const auto& civPtr : civilizations) {
        if (civPtr) {
            toReturn.civilizations.push_back(civPtr->cloneShared());
        }
    }
    RuntimeHooks hooks = getRuntimeHooks();
    if (barbarians && hooks.cloneBarbarians) {
        toReturn.barbarians = hooks.cloneBarbarians(barbarians);
    }
    if (barbarians && hooks.barbariansToJson) {
        toReturn.barbariansJson = hooks.barbariansToJson(barbarians);
    } else {
        toReturn.barbariansJson = barbariansJson;
    }
    for (const auto& [key, rel] : religions) {
        toReturn.religions.insertOrAssign(key, rel.clone());
    }
    for (const auto& [key, proj] : internationalProjects) {
        toReturn.internationalProjects.insertOrAssign(key, proj.clone());
    }
    toReturn.currentPlayer = currentPlayer;
    toReturn.currentTurnStartTime = currentTurnStartTime;
    toReturn.turns = turns;
    toReturn.difficulty = difficulty;
    toReturn.gameParameters = gameParameters.clone();
    toReturn.gameId = gameId;
    for (const auto& [k, v] : diplomaticVictoryVotesCast) {
        toReturn.diplomaticVictoryVotesCast.insertOrAssign(k, v);
    }
    toReturn.diplomaticVictoryVotesProcessed = diplomaticVictoryVotesProcessed;
    toReturn.oneMoreTurnMode = oneMoreTurnMode;
    toReturn.customSaveLocation = customSaveLocation;
    if (victoryData.has_value()) {
        toReturn.victoryData = victoryData->copy();
    }
    toReturn.historyStartTurn = historyStartTurn;
    toReturn.setLastUnitId(getLastUnitId());
    toReturn.unitNamesTaken = unitNamesTaken;
    return toReturn;
}

std::shared_ptr<GameInfo> GameInfo::cloneShared() const {
    return std::make_shared<GameInfo>(clone());
}

int GameInfo::getNextUnitId() {
    std::lock_guard<std::mutex> lock(unitIdMutex_);
    return ++lastUnitId_;
}

void GameInfo::ensureLastUnitId() {
    std::lock_guard<std::mutex> lock(unitIdMutex_);
    if (lastUnitId_ != 0) {
        return;
    }
    int maxId = 0;
    for (const auto& tilePtr : tileMap.values()) {
        if (!tilePtr) {
            continue;
        }
        for (const auto* unit : tilePtr->getUnits()) {
            if (unit != nullptr && unit->id > maxId) {
                maxId = unit->id;
            }
        }
    }
    lastUnitId_ = maxId;
}

int GameInfo::getLastUnitId() const {
    std::lock_guard<std::mutex> lock(unitIdMutex_);
    return lastUnitId_;
}

void GameInfo::setLastUnitId(int value) {
    std::lock_guard<std::mutex> lock(unitIdMutex_);
    lastUnitId_ = value;
}

// ============================================================================
// Civilization lookup & view queries
// ============================================================================

civilization::Civilization& GameInfo::getPlayerToViewAs() {
    if (!gameParameters.isOnlineMultiplayer) {
        return getCurrentPlayerCivilization();
    }
    std::string userId;
    RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getMultiplayerUserId) {
        userId = hooks.getMultiplayerUserId();
    } else if (UncivGame::isCurrentInitialized()) {
        userId = UncivGame::current().settings.multiplayer.getUserId();
    }

    bool anyMatching = false;
    for (const auto& civPtr : civilizations) {
        if (civPtr && civPtr->playerId == userId) {
            anyMatching = true;
            break;
        }
    }

    if (anyMatching && !civilizations.empty()) {
        std::size_t civIndex = 0;
        for (std::size_t i = 0; i < civilizations.size(); ++i) {
            if (civilizations[i] && civilizations[i]->civID == currentPlayer) {
                civIndex = i;
                break;
            }
        }
        for (std::size_t step = 0; step < civilizations.size(); ++step) {
            auto& civPtr = civilizations[(civIndex + step) % civilizations.size()];
            if (civPtr && civPtr->playerId == userId) {
                return *civPtr;
            }
        }
    }
    return getSpectator(userId);
}

const gdx::OrderedMap<std::string, civilization::Civilization*>& GameInfo::getCivMap() const {
    if (civMap_.empty() && !civilizations.empty()) {
        updateCivMap();
    }
    return civMap_;
}

void GameInfo::clearCivilizations() {
    civilizations.clear();
    civMap_.clear();
}

void GameInfo::updateCivMap() const {
    civMap_.clear();
    for (const auto& civPtr : civilizations) {
        if (civPtr) {
            civMap_.insertOrAssign(civPtr->civID, civPtr.get());
        }
    }
}

std::vector<civilization::Civilization*> GameInfo::getCivilizationPointers() const {
    std::vector<civilization::Civilization*> result;
    result.reserve(civilizations.size());
    for (const auto& civPtr : civilizations) {
        if (civPtr) {
            result.push_back(civPtr.get());
        }
    }
    return result;
}

civilization::Civilization& GameInfo::getCivilization(const std::string& civID) {
    if (auto* civ = getCivilizationOrNull(civID)) {
        return *civ;
    }
    throw std::out_of_range("Civilization not found: " + civID);
}

const civilization::Civilization& GameInfo::getCivilization(const std::string& civID) const {
    if (const auto* civ = getCivilizationOrNull(civID)) {
        return *civ;
    }
    throw std::out_of_range("Civilization not found: " + civID);
}

civilization::Civilization* GameInfo::getCivilizationOrNull(const std::string& civID) {
    const auto& mapRef = getCivMap();
    if (const auto* found = mapRef.getPtr(civID)) {
        return *found;
    }
    for (const auto& civPtr : civilizations) {
        if (civPtr && civPtr->civID == civID) {
            return civPtr.get();
        }
    }
    return nullptr;
}

const civilization::Civilization* GameInfo::getCivilizationOrNull(const std::string& civID) const {
    const auto& mapRef = getCivMap();
    if (const auto* found = mapRef.getPtr(civID)) {
        return *found;
    }
    for (const auto& civPtr : civilizations) {
        if (civPtr && civPtr->civID == civID) {
            return civPtr.get();
        }
    }
    return nullptr;
}

civilization::Civilization& GameInfo::getCurrentPlayerCivilization() {
    if (currentPlayerCiv == nullptr) {
        throw std::runtime_error("GameInfo::currentPlayerCiv is not initialized");
    }
    return *currentPlayerCiv;
}

const civilization::Civilization& GameInfo::getCurrentPlayerCivilization() const {
    if (currentPlayerCiv == nullptr) {
        throw std::runtime_error("GameInfo::currentPlayerCiv is not initialized");
    }
    return *currentPlayerCiv;
}

std::vector<civilization::CivilizationInfoPreview> GameInfo::getCivilizationsAsPreviews() const {
    std::vector<civilization::CivilizationInfoPreview> previews;
    previews.reserve(civilizations.size());
    for (const auto& civPtr : civilizations) {
        if (civPtr) {
            previews.push_back(civPtr->asPreview());
        }
    }
    return previews;
}

civilization::Civilization& GameInfo::getBarbarianCivilization() {
    return getCivilization(std::string(Constants::barbarians));
}

const civilization::Civilization& GameInfo::getBarbarianCivilization() const {
    return getCivilization(std::string(Constants::barbarians));
}

const models::ruleset::nation::Difficulty& GameInfo::getDifficulty() const {
    if (difficultyObject_ == nullptr) {
        throw std::runtime_error("GameInfo::difficultyObject is not initialized");
    }
    return *difficultyObject_;
}

std::vector<city::City*> GameInfo::getCities() const {
    std::vector<city::City*> result;
    for (const auto& civPtr : civilizations) {
        if (!civPtr) {
            continue;
        }
        for (const auto& cityPtr : civPtr->cities) {
            if (cityPtr) {
                result.push_back(cityPtr.get());
            }
        }
    }
    return result;
}

std::vector<civilization::Civilization*> GameInfo::getAliveCityStates() const {
    std::vector<civilization::Civilization*> result;
    for (const auto& civPtr : civilizations) {
        if (civPtr && civPtr->isAlive() && civPtr->isCityState) {
            result.push_back(civPtr.get());
        }
    }
    return result;
}

std::vector<civilization::Civilization*> GameInfo::getAliveMajorCivs() const {
    std::vector<civilization::Civilization*> result;
    for (const auto& civPtr : civilizations) {
        if (civPtr && civPtr->isAlive() && civPtr->isMajorCiv) {
            result.push_back(civPtr.get());
        }
    }
    return result;
}

std::vector<civilization::Civilization*> GameInfo::getCivsSorted(
    bool includeCityStates,
    bool includeDefeated,
    const civilization::Civilization* civToSortFirst,
    const std::function<bool(const civilization::Civilization&)>& additionalFilter) const {
    RuntimeHooks hooks = getRuntimeHooks();
    std::optional<models::metadata::LocaleCollator> collator;
    if (!hooks.localeCompare && UncivGame::isCurrentInitialized()) {
        collator = GUI::getSettings().getCollatorFromLocale();
    }

    std::vector<civilization::Civilization*> result;
    result.reserve(civilizations.size());
    for (const auto& civPtr : civilizations) {
        if (!civPtr) {
            continue;
        }
        const auto& civ = *civPtr;
        if (civ.isBarbarian || civ.isSpectator ||
            (!includeDefeated && civ.isDefeated()) ||
            (!includeCityStates && civ.isCityState) ||
            (additionalFilter && !additionalFilter(civ))) {
            continue;
        }
        result.push_back(civPtr.get());
    }

    auto compareStrings = [&](std::string_view a, std::string_view b) -> int {
        if (hooks.localeCompare) {
            return hooks.localeCompare(a, b);
        }
        if (collator.has_value()) {
            return collator->compare(a, b);
        }
        const int cmp = a.compare(b);
        return (cmp < 0) ? -1 : (cmp > 0 ? 1 : 0);
    };

    std::stable_sort(
        result.begin(),
        result.end(),
        [&](const civilization::Civilization* lhs, const civilization::Civilization* rhs) {
            const bool lhsNotFirst = (lhs != civToSortFirst);
            const bool rhsNotFirst = (rhs != civToSortFirst);
            if (lhsNotFirst != rhsNotFirst) {
                return !lhsNotFirst;
            }
            if (lhs->isMajorCiv != rhs->isMajorCiv) {
                return lhs->isMajorCiv && !rhs->isMajorCiv;
            }
            const std::string lhsName = models::translations::tr(lhs->civName, /*hideIcons=*/true);
            const std::string rhsName = models::translations::tr(rhs->civName, /*hideIcons=*/true);
            return compareStrings(lhsName, rhsName) < 0;
        });

    return result;
}

civilization::Civilization& GameInfo::getSpectator(const std::string& playerId) {
    for (const auto& civPtr : civilizations) {
        if (civPtr && civPtr->isSpectator && civPtr->playerId == playerId) {
            return *civPtr;
        }
    }
    return createTemporarySpectatorCiv(playerId);
}

civilization::Civilization& GameInfo::createTemporarySpectatorCiv(const std::string& playerId) {
    auto spectator = std::make_shared<civilization::Civilization>(std::string(Constants::spectator));
    spectator->playerType = civilization::PlayerType::Human;
    spectator->playerId = playerId;
    spectator->playerMinutesBeforeForceResign = gameParameters.minutesUntilForceResign;
    civilizations.push_back(spectator);
    if (civMap_.empty()) {
        updateCivMap();
    } else {
        civMap_.insertOrAssign(spectator->civID, spectator.get());
    }
    spectator->gameInfo = this;
    spectator->setNationTransient();
    spectator->cache.updateState();
    spectator->cache.updateViewableTiles();
    spectator->setTransients();
    return *spectator;
}

bool GameInfo::isReligionEnabled() const {
    const auto* era = ruleset.eras.getPtr(gameParameters.startingEra);
    if (era != nullptr && era->hasUnique(models::ruleset::unique::UniqueType::DisablesReligion)) {
        return false;
    }
    if (ruleset.modOptions.hasUnique(models::ruleset::unique::UniqueType::DisableReligion)) {
        return false;
    }
    return true;
}

int GameInfo::getEquivalentTurn() const {
    const int totalTurns = speed.numTotalTurns();
    const auto* era = ruleset.eras.getPtr(gameParameters.startingEra);
    const int startPercent = (era != nullptr) ? era->startPercent : 0;
    return turns + (totalTurns * startPercent / 100);
}

int GameInfo::getYear(int turnOffset) const {
    return static_cast<int>(speed.turnToYear(getEquivalentTurn() + turnOffset));
}

std::string GameInfo::calculateChecksum() {
    const std::string oldChecksum = checksum;
    checksum.clear();
    const std::string serialized = toJson().dump();
    checksum = oldChecksum;
    const auto digest = computeSha1(serialized);
    return base64Encode(digest.data(), digest.size());
}

// ============================================================================
// Turn loop & notifications
// ============================================================================

bool GameInfo::isSimulation() const noexcept {
    return turns < utils::DebugUtils::SIMULATE_UNTIL_TURN ||
           (turns < simulateMaxTurns && simulateUntilWin);
}

void GameInfo::recordRankingStats() {
    for (const auto& civPtr : civilizations) {
        if (!civPtr || !civPtr->isMajorCiv || !civPtr->isAlive()) {
            continue;
        }
        civPtr->resetMilitaryMightCache();
        civPtr->statsHistory.recordRankingStats(*civPtr);
    }
}

void GameInfo::nextTurn(ui::screens::worldscreen::status::NextTurnProgress* progressBar,
                        bool shouldGainTime) {
    runTimed("GameInfo.nextTurn", [this, progressBar, shouldGainTime]() {
        if (civilizations.empty()) {
            return;
        }
        civilization::Civilization* player = currentPlayerCiv;
        std::size_t playerIndex = 0;
        for (std::size_t i = 0; i < civilizations.size(); ++i) {
            if (civilizations[i].get() == player) {
                playerIndex = i;
                break;
            }
        }
        if (player == nullptr) {
            player = civilizations.front().get();
            playerIndex = 0;
        }

        if (player->isHuman() && player->isAlive()) {
            const std::int64_t elapsedMs = nowEpochMillis() - currentTurnStartTime;
            player->totalTurnTimeSeconds += static_cast<int>(elapsedMs / 1000LL);
            ++player->turnsPlayedAsHuman;
        }

        if (gameParameters.isOnlineMultiplayer) {
            updateMinutesBeforeForceResign(*player, shouldGainTime);
        }

        auto setNextPlayer = [&]() {
            playerIndex = (playerIndex + 1U) % civilizations.size();
            if (playerIndex == 0U) {
                recordRankingStats();
                ++turns;
                if (utils::DebugUtils::SIMULATE_UNTIL_TURN != 0) {
                    utils::debug("Starting simulation of turn %s", turns);
                }
            }
            player = civilizations[playerIndex].get();
        };

        if (player->isHuman()) {
            civilization::managers::TurnManager(*player).endTurn(progressBar);
            setNextPlayer();
        }

        const bool isOnline = gameParameters.isOnlineMultiplayer;

        auto anyHumanAlive = [&]() -> bool {
            for (const auto& civPtr : civilizations) {
                if (civPtr && civPtr->isHuman() && civPtr->isAlive()) {
                    return true;
                }
            }
            return false;
        };

        auto firstHuman = [&]() -> const civilization::Civilization* {
            for (const auto& civPtr : civilizations) {
                if (civPtr && civPtr->isHuman()) {
                    return civPtr.get();
                }
            }
            return nullptr;
        };

        auto shouldAutoProcessHotseatPlayer = [&]() -> bool {
            return !isOnline && player->isDefeated() &&
                   (anyHumanAlive() || firstHuman() != player);
        };

        auto shouldAutoProcessOnlinePlayer = [&]() -> bool {
            return isOnline &&
                   (player->isSpectator ||
                    (player->isDefeated() && (anyHumanAlive() || firstHuman() != player)));
        };

        RuntimeHooks hooks = getRuntimeHooks();
        auto stopAutoPlayIfActive = [&]() {
            if (hooks.stopAutoPlay) {
                hooks.stopAutoPlay();
            } else if (UncivGame::isCurrentInitialized()) {
                auto ws = UncivGame::current().worldScreen();
                auto ugHooks = UncivGame::getRuntimeHooks();
                if (ws && ugHooks.stopWorldScreenAutoPlay) {
                    ugHooks.stopWorldScreenAutoPlay(*ws);
                }
            }
        };

        while (isSimulation() || player->isAI() || shouldAutoProcessHotseatPlayer() ||
               shouldAutoProcessOnlinePlayer()) {
            civilization::managers::TurnManager(*player).startTurn(progressBar);
            civilization::managers::TurnManager(*player).automateTurn();

            if (simulateUntilWin &&
                (player->victoryManager.hasWon() ||
                 (simulateMaxTurns >= 1 && simulateMaxTurns <= turns) ||
                 getAliveMajorCivs().empty())) {
                simulateUntilWin = false;
                simulateMaxTurns = 0;
                stopAutoPlayIfActive();
                break;
            }

            const bool autoPlaying = hooks.isAutoPlaying ? hooks.isAutoPlaying() : false;
            if (autoPlaying && player->victoryManager.hasWon() && !oneMoreTurnMode) {
                stopAutoPlayIfActive();
            }

            civilization::managers::TurnManager(*player).endTurn(progressBar);
            setNextPlayer();
        }

        if (turns == utils::DebugUtils::SIMULATE_UNTIL_TURN) {
            utils::DebugUtils::SIMULATE_UNTIL_TURN = 0;
        }

        currentTurnStartTime = nowEpochMillis();
        currentPlayer = player->civID;
        currentPlayerCiv = player;

        civilization::managers::TurnManager(*player).startTurn(progressBar);

        if (currentPlayerCiv->isSpectator) {
            currentPlayerCiv->popupAlerts.clear();
        }

        if (turns % 10 == 0 && hooks.chooseNextTurnMusicTrack) {
            hooks.chooseNextTurnMusicTrack(
                currentPlayerCiv->civName, currentPlayerCiv->isAtWar());
        }

        notifyOfCloseEnemyUnits(*player);
        player->notificationCountAtStartTurn = static_cast<int>(player->notifications.size());
    });
}

void GameInfo::updateMinutesBeforeForceResign(civilization::Civilization& player,
                                              bool shouldGainTime) {
    const std::int64_t elapsedMs = nowEpochMillis() - currentTurnStartTime;
    const int timeUsed = static_cast<int>(elapsedMs / 60000LL);
    const int timeRegained = shouldGainTime ? gameParameters.minutesRecoveredPerTurn : 0;
    const int rawNewTime = player.playerMinutesBeforeForceResign - timeUsed + timeRegained;
    const int maxNewTime = gameParameters.minutesUntilForceResign;
    player.playerMinutesBeforeForceResign = std::clamp(rawNewTime, 0, maxNewTime);
}

void GameInfo::notifyOfCloseEnemyUnits(civilization::Civilization& thisPlayer) {
    std::vector<map::tile::Tile*> enemyUnitsCloseToTerritory;
    for (auto* tile : thisPlayer.viewableTiles) {
        if (tile == nullptr || !tile->militaryUnit) {
            continue;
        }
        auto* enemyUnit = tile->militaryUnit.get();
        if (enemyUnit->civ == nullptr || enemyUnit->civ == &thisPlayer) {
            continue;
        }
        if (!thisPlayer.isAtWarWith(*enemyUnit->civ)) {
            continue;
        }
        const bool inOurTerritory = (tile->getOwner() == &thisPlayer);
        bool nearOurTerritoryAndVisible = false;
        if (!inOurTerritory) {
            bool anyOwnedNeighbor = false;
            for (const auto* neighbor : tile->neighbors()) {
                if (neighbor != nullptr && neighbor->getOwner() == &thisPlayer) {
                    anyOwnedNeighbor = true;
                    break;
                }
            }
            nearOurTerritoryAndVisible = anyOwnedNeighbor && enemyUnit->isVisibleTo(thisPlayer);
        }
        if (inOurTerritory || nearOurTerritoryAndVisible) {
            enemyUnitsCloseToTerritory.push_back(tile);
        }
    }

    std::vector<map::tile::Tile*> inTerritory;
    std::vector<map::tile::Tile*> nearTerritory;
    for (auto* tile : enemyUnitsCloseToTerritory) {
        if (tile->getOwner() == &thisPlayer) {
            inTerritory.push_back(tile);
        } else {
            nearTerritory.push_back(tile);
        }
    }

    addEnemyUnitNotification(thisPlayer, inTerritory, "in");
    addEnemyUnitNotification(thisPlayer, nearTerritory, "near");

    std::vector<city::City*> bombardableCities;
    for (const auto& cityPtr : thisPlayer.cities) {
        if (!cityPtr || !cityPtr->canBombard()) {
            continue;
        }
        const auto& centerTile = cityPtr->getCenterTile();
        const int range = cityPtr->getBombardRange();
        for (const auto* tile : enemyUnitsCloseToTerritory) {
            if (tile->aerialDistanceTo(centerTile) <= range) {
                bombardableCities.push_back(cityPtr.get());
                break;
            }
        }
    }
    addBombardNotification(thisPlayer, bombardableCities);
}

void GameInfo::processDiplomaticVictory() {
    if (diplomaticVictoryVotesProcessed) {
        return;
    }
    for (auto& civPtr : civilizations) {
        if (civPtr && civPtr->victoryManager.hasEnoughVotesForDiplomaticVictory()) {
            civPtr->victoryManager.hasEverWonDiplomaticVote = true;
        }
    }
    diplomaticVictoryVotesProcessed = true;
}

bool GameInfo::checkForVictory() {
    if (victoryData.has_value()) {
        return true;
    }
    for (auto& civPtr : civilizations) {
        if (!civPtr) {
            continue;
        }
        civilization::managers::TurnManager(*civPtr).updateWinningCiv();
        if (victoryData.has_value()) {
            return true;
        }
    }
    return false;
}

void GameInfo::addEnemyUnitNotification(civilization::Civilization& thisPlayer,
                                        const std::vector<map::tile::Tile*>& tiles,
                                        const std::string& inOrNear) {
    if (tiles.size() < 3U) {
        for (const auto* tile : tiles) {
            if (tile == nullptr || !tile->militaryUnit) {
                continue;
            }
            const std::string& unitName = tile->militaryUnit->name;
            thisPlayer.addNotification(
                "An enemy [" + unitName + "] was spotted " + inOrNear + " our territory",
                tile->position,
                civilization::NotificationCategory::War,
                {std::string(civilization::NotificationIcon::War), unitName});
        }
    } else {
        std::vector<std::shared_ptr<civilization::NotificationAction>> actions;
        actions.reserve(tiles.size());
        for (const auto* tile : tiles) {
            if (tile != nullptr) {
                actions.push_back(
                    std::make_shared<civilization::LocationAction>(tile->position));
            }
        }
        thisPlayer.addNotification(
            "[" + std::to_string(tiles.size()) + "] enemy units were spotted " + inOrNear +
                " our territory",
            std::move(actions),
            civilization::NotificationCategory::War,
            {std::string(civilization::NotificationIcon::War)});
    }
}

void GameInfo::addBombardNotification(civilization::Civilization& thisPlayer,
                                      const std::vector<city::City*>& cities) {
    if (cities.size() < 3U) {
        for (const auto* city : cities) {
            if (city == nullptr) {
                continue;
            }
            thisPlayer.addNotification(
                "Your city [" + city->name + "] can bombard the enemy!",
                std::make_shared<civilization::MapUnitAction>(city->location),
                civilization::NotificationCategory::War,
                {std::string(civilization::NotificationIcon::City),
                 std::string(civilization::NotificationIcon::Crosshair)});
        }
    } else {
        std::vector<std::shared_ptr<civilization::NotificationAction>> actions;
        actions.reserve(cities.size());
        for (const auto* city : cities) {
            if (city != nullptr) {
                actions.push_back(
                    std::make_shared<civilization::MapUnitAction>(city->location));
            }
        }
        thisPlayer.addNotification(
            "[" + std::to_string(cities.size()) + "] of your cities can bombard the enemy!",
            std::move(actions),
            civilization::NotificationCategory::War,
            {std::string(civilization::NotificationIcon::City),
             std::string(civilization::NotificationIcon::Crosshair)});
    }
}

bool GameInfo::notifyExploredResources(
    civilization::Civilization& civInfo,
    const std::string& resourceName,
    int maxDistance,
    const std::function<bool(const map::tile::Tile&)>& filter) {
    auto notification = getExploredResourcesNotification(civInfo, resourceName, maxDistance, filter);
    if (!notification.has_value()) {
        return false;
    }
    civInfo.notifications.push_back(std::move(*notification));
    return true;
}

bool GameInfo::notifyExploredResources(
    civilization::Civilization& civInfo,
    const models::ruleset::tile::TileResource& resource,
    int maxDistance,
    const std::function<bool(const map::tile::Tile&)>& filter) {
    auto notification = getExploredResourcesNotification(civInfo, &resource, maxDistance, filter);
    if (!notification.has_value()) {
        return false;
    }
    civInfo.notifications.push_back(std::move(*notification));
    return true;
}

std::optional<civilization::Notification> GameInfo::getExploredResourcesNotification(
    const civilization::Civilization& civ,
    const std::string& resourceName,
    int maxDistance,
    const std::function<bool(const map::tile::Tile&)>& filter) const {
    const auto* resource = ruleset.tileResources.getPtr(resourceName);
    return getExploredResourcesNotification(civ, resource, maxDistance, filter);
}

std::optional<civilization::Notification> GameInfo::getExploredResourcesNotification(
    const civilization::Civilization& civ,
    const models::ruleset::tile::TileResource* resource,
    int maxDistance,
    const std::function<bool(const map::tile::Tile&)>& filter) const {
    if (!civ.canSeeResource(resource) || resource == nullptr) {
        return std::nullopt;
    }

    struct CityTileAndDistance {
        const city::City* city = nullptr;
        const map::tile::Tile* tile = nullptr;
        int distance = 0;
    };

    // Include city-state allies' cities with our own
    std::vector<const city::City*> relevantCities;
    for (const auto& cityPtr : civ.cities) {
        if (cityPtr) {
            relevantCities.push_back(cityPtr.get());
        }
    }
    for (const auto* known : civ.getKnownCivs()) {
        if (known != nullptr && known->isCityState && known->getAllyCiv() == &civ) {
            for (const auto& cityPtr : known->cities) {
                if (cityPtr) {
                    relevantCities.push_back(cityPtr.get());
                }
            }
        }
    }

    // All sources of the resource on the map
    std::vector<const map::tile::Tile*> exploredRevealTiles;
    if (resource->hasUnique(models::ruleset::unique::UniqueType::CityStateOnlyResource)) {
        for (const auto* cs : getAliveCityStates()) {
            if (cs != nullptr && cs->cityStateResource.has_value() &&
                *cs->cityStateResource == resource->name) {
                if (const auto* cap = cs->getCapital()) {
                    exploredRevealTiles.push_back(&cap->getCenterTile());
                }
            }
        }
    } else {
        for (const auto& tilePtr : tileMap.values()) {
            if (tilePtr && tilePtr->tileResource() != nullptr &&
                *tilePtr->tileResource() == *resource) {
                exploredRevealTiles.push_back(tilePtr.get());
            }
        }
    }

    std::vector<CityTileAndDistance> candidates;
    for (const auto* tile : exploredRevealTiles) {
        if (tile == nullptr || !civ.hasExplored(*tile)) {
            continue;
        }
        if (filter && !filter(*tile)) {
            continue;
        }
        for (const auto* city : relevantCities) {
            const int dist = tile->aerialDistanceTo(city->getCenterTile());
            if (dist <= maxDistance) {
                candidates.push_back(CityTileAndDistance{city, tile, dist});
            }
        }
    }

    std::stable_sort(
        candidates.begin(),
        candidates.end(),
        [&civ](const CityTileAndDistance& a, const CityTileAndDistance& b) {
            const bool aForeign = (a.city->civ != &civ);
            const bool bForeign = (b.city->civ != &civ);
            if (aForeign != bForeign) {
                return !aForeign;
            }
            return a.distance < b.distance;
        });

    // Distinct by tile
    std::vector<CityTileAndDistance> exploredRevealInfo;
    std::unordered_set<const map::tile::Tile*> seenTiles;
    for (const auto& entry : candidates) {
        if (seenTiles.insert(entry.tile).second) {
            exploredRevealInfo.push_back(entry);
        }
    }

    if (exploredRevealInfo.empty()) {
        return std::nullopt;
    }

    const city::City* chosenCity = exploredRevealInfo.front().city;
    const auto& chosenCenter = chosenCity->getCenterTile();
    std::stable_sort(
        exploredRevealInfo.begin(),
        exploredRevealInfo.end(),
        [&chosenCenter](const CityTileAndDistance& a, const CityTileAndDistance& b) {
            return a.tile->aerialDistanceTo(chosenCenter) < b.tile->aerialDistanceTo(chosenCenter);
        });

    std::vector<std::shared_ptr<civilization::NotificationAction>> actions;
    actions.reserve(exploredRevealInfo.size());
    for (const auto& entry : exploredRevealInfo) {
        actions.push_back(
            std::make_shared<civilization::LocationAction>(entry.tile->position));
    }

    const std::size_t positionsCount = actions.size();
    const std::string text =
        (positionsCount == 1U)
            ? ("[" + resource->name + "] revealed near [" + chosenCity->name + "]")
            : ("[" + std::to_string(positionsCount) + "] sources of [" + resource->name +
               "] revealed, e.g. near [" + chosenCity->name + "]");

    return civilization::Notification(
        text,
        {"ResourceIcons/" + resource->name},
        std::move(actions),
        civilization::NotificationCategory::General);
}

// ============================================================================
// Transients & compatibility helpers
// ============================================================================

std::string GameInfo::repoNameToFolderName(std::string_view repoName, bool onlyOuterBlanks) {
    std::string result = onlyOuterBlanks ? std::string(repoName) : replaceChar(repoName, '-', ' ');
    if (!result.empty() && result.back() == ' ') {
        while (!result.empty() &&
               std::isspace(static_cast<unsigned char>(result.back())) != 0) {
            result.pop_back();
        }
        result.push_back('=');
    }
    if (!result.empty() && result.front() == ' ') {
        std::size_t firstNonSpace = 0;
        while (firstNonSpace < result.size() &&
               std::isspace(static_cast<unsigned char>(result[firstNonSpace])) != 0) {
            ++firstNonSpace;
        }
        result = "=" + result.substr(firstNonSpace);
    }
    return result;
}

void GameInfo::setTransients() {
    tileMap.gameInfo = this;

    convertOldSavesToNewSaves();

    // Normalize mod folder names with trailing/leading blanks
    {
        std::vector<std::pair<std::string, std::string>> renames;
        for (const auto& mod : gameParameters.mods) {
            const std::string newName = repoNameToFolderName(mod, /*onlyOuterBlanks=*/true);
            if (newName != mod) {
                renames.emplace_back(mod, newName);
            }
        }
        for (const auto& [oldName, newName] : renames) {
            gameParameters.mods.erase(oldName);
            gameParameters.mods.insert(newName);
        }
    }

    auto& cache = models::ruleset::RulesetCache::instance();

    // Fix hyphenated mod names that are stored with spaces on disk
    if (!cache.contains(gameParameters.baseRuleset)) {
        const std::string spaced = replaceChar(gameParameters.baseRuleset, '-', ' ');
        if (cache.contains(spaced)) {
            gameParameters.baseRuleset = spaced;
        }
    }

    {
        std::vector<std::pair<std::string, std::string>> renames;
        for (const auto& mod : gameParameters.mods) {
            if (!cache.contains(mod)) {
                const std::string spaced = replaceChar(mod, '-', ' ');
                if (cache.contains(spaced)) {
                    renames.emplace_back(mod, spaced);
                }
            }
        }
        for (const auto& [oldMod, newMod] : renames) {
            gameParameters.mods.erase(oldMod);
            gameParameters.mods.insert(newMod);
        }
    }

    difficultyObject_ = nullptr;
    ruleset = cache.getComplexRuleset(gameParameters);

    // Report missing mods early
    {
        std::vector<std::string> missingMods;
        if (!ruleset.mods.contains(gameParameters.baseRuleset)) {
            missingMods.push_back(gameParameters.baseRuleset);
        }
        for (const auto& mod : gameParameters.mods) {
            if (!ruleset.mods.contains(mod)) {
                missingMods.push_back(mod);
            }
        }
        if (!missingMods.empty()) {
            throw MissingModsException(std::move(missingMods));
        }
    }

    BackwardCompatibility::removeMissingModReferences(*this);
    updateCivMap();

    if (victoryData.has_value()) {
        victoryData->winningCivObject = &getCivilization(victoryData->winningCiv);
    }

    for (auto& [name, baseUnit] : ruleset.units) {
        baseUnit.setRuleset(ruleset);
    }
    for (auto& [name, building] : ruleset.buildings) {
        building.ruleset = &ruleset;
    }

    for (auto& civPtr : civilizations) {
        if (civPtr) {
            civPtr->gameInfo = this;
        }
    }
    for (auto& civPtr : civilizations) {
        if (civPtr) {
            civPtr->setNationTransient();
            civPtr->cache.updateState();
        }
    }

    for (auto& civPtr : civilizations) {
        if (!civPtr) {
            continue;
        }
        for (auto& [key, dm] : civPtr->diplomacy) {
            dm.civInfo = civPtr.get();
            dm.updateHasOpenBorders();
        }
    }

    setGlobalTransients();
    initializeInternationalProjects();

    tileMap.setTransients(ruleset);

    // Fix legacy 4.12.15 rectangular saves that lost MapShape.rectangular
    if (!tileMap.tileList.empty()) {
        int lowestRow = std::numeric_limits<int>::max();
        for (const auto& tilePtr : tileMap.tileList) {
            if (tilePtr) {
                lowestRow = std::min(lowestRow, tilePtr->getRow());
            }
        }
        std::size_t lowestRowCount = 0;
        for (const auto& tilePtr : tileMap.tileList) {
            if (tilePtr && tilePtr->getRow() == lowestRow) {
                ++lowestRowCount;
            }
        }
        if (lowestRowCount > 2U) {
            tileMap.mapParameters.shape = map::MapShape::rectangular;
        }
    }

    if (currentPlayer.empty()) {
        civilization::Civilization* chosen = nullptr;
        if (gameParameters.isOnlineMultiplayer) {
            for (const auto& civPtr : civilizations) {
                if (civPtr && civPtr->isHuman() && !civPtr->isSpectator) {
                    chosen = civPtr.get();
                    break;
                }
            }
        } else {
            for (const auto& civPtr : civilizations) {
                if (civPtr && civPtr->isHuman()) {
                    chosen = civPtr.get();
                    break;
                }
            }
        }
        if (chosen == nullptr) {
            for (const auto& civPtr : civilizations) {
                if (civPtr) {
                    chosen = civPtr.get();
                    break;
                }
            }
        }
        if (chosen != nullptr) {
            currentPlayerCiv = chosen;
            currentPlayer = currentPlayerCiv->civID;
        } else {
            currentPlayerCiv = nullptr;
        }
    } else {
        currentPlayerCiv = &getCivilization(currentPlayer);
    }

    for (auto& [name, religion] : religions) {
        religion.setTransients(*this);
    }

    for (auto& civPtr : civilizations) {
        if (civPtr) {
            civPtr->setTransients();
        }
    }
    tileMap.setNeutralTransients();

    BackwardCompatibility::convertFortify(*this);
    updateCivilizationState();

    spaceResources.clear();
    for (const auto& [name, building] : ruleset.buildings) {
        if (building.hasUnique(models::ruleset::unique::UniqueType::SpaceshipPart)) {
            for (const auto& [resName, amount] : building.getResourceRequirementsPerTurn()) {
                spaceResources.insert(resName);
            }
        }
    }
    for (const auto& [name, baseUnit] : ruleset.units) {
        if (baseUnit.hasUnique(models::ruleset::unique::UniqueType::SpaceshipPart)) {
            for (const auto& [resName, amount] : baseUnit.getResourceRequirementsPerTurn()) {
                spaceResources.insert(resName);
            }
        }
    }
    for (const auto& [name, victory] : ruleset.victories) {
        for (const auto& part : victory.requiredSpaceshipParts) {
            spaceResources.insert(part);
        }
    }

    RuntimeHooks hooks = getRuntimeHooks();
    if (!barbarians) {
        if (hooks.barbariansFromJson && !barbariansJson.is_null() && !barbariansJson.empty()) {
            barbarians = hooks.barbariansFromJson(barbariansJson);
        } else if (hooks.createBarbarians) {
            barbarians = hooks.createBarbarians();
        }
    }
    if (barbarians && hooks.setBarbariansTransients) {
        hooks.setBarbariansTransients(barbarians, *this);
    }

    BackwardCompatibility::migrateToTileHistory(*this);
    BackwardCompatibility::migrateGreatGeneralPools(*this);
    BackwardCompatibility::ensureUnitIds(*this);
}

void GameInfo::setGlobalTransients() {
    {
        std::lock_guard<std::mutex> lock(settingsUnavailabilityMutex_);
        settingsUnavailability_.clear();
    }

    auto estimateDifficulty = [](const models::ruleset::nation::Difficulty& d) -> float {
        return d.buildingCostModifier + d.policyCostModifier + d.researchCostModifier +
               d.unhappinessModifier - d.aiBuildingCostModifier - d.aiUnitCostModifier -
               d.aiUnhappinessModifier;
    };

    difficultyObject_ = ruleset.difficulties.getPtr(difficulty);
    if (difficultyObject_ == nullptr) {
        const models::ruleset::nation::Difficulty* best = nullptr;
        float bestEstimate = -std::numeric_limits<float>::infinity();
        for (const auto& [name, diff] : ruleset.difficulties) {
            const float est = estimateDifficulty(diff);
            if (best == nullptr || est > bestEstimate) {
                best = &diff;
                bestEstimate = est;
            }
        }
        if (best == nullptr) {
            throw UncivShowableException(
                "Invalid game: Specifies a ruleset with no entries for [Difficulty]");
        }
        difficultyObject_ = best;
    }

    if (const auto* foundSpeed = ruleset.speeds.getPtr(gameParameters.speed)) {
        speed = *foundSpeed;
    } else if (ruleset.speeds.empty()) {
        throw UncivShowableException(
            "Invalid game: Specifies a ruleset with no entries for [Speed]");
    } else if (gameParameters.isOnlineMultiplayer) {
        const std::string reportedSpeed = gameParameters.speed.substr(0, 64);
        throw UncivShowableException(
            "Game speed [" + reportedSpeed +
            "] is missing from your local ruleset. Please check your ruleset or mod version before retrying.");
    } else {
        const models::ruleset::Speed* closest = nullptr;
        float closestDelta = std::numeric_limits<float>::infinity();
        for (const auto& [name, sp] : ruleset.speeds) {
            const float delta = std::abs(sp.modifier - 1.0f);
            if (closest == nullptr || delta < closestDelta) {
                closest = &sp;
                closestDelta = delta;
            }
        }
        speed = *closest;
    }

    combinedGlobalUniques_ =
        models::ruleset::GlobalUniques::combine(ruleset.globalUniques, speed, *difficultyObject_);
}

void GameInfo::updateCivilizationState() {
    runTimed("GameInfo.updateCivilizationState", [this]() {
        // Update city-states first because major civ happiness depends on allied CS resources
        std::vector<civilization::Civilization*> ordered;
        ordered.reserve(civilizations.size());
        for (const auto& civPtr : civilizations) {
            if (civPtr) {
                ordered.push_back(civPtr.get());
            }
        }
        std::stable_sort(
            ordered.begin(),
            ordered.end(),
            [](const civilization::Civilization* a, const civilization::Civilization* b) {
                return a->isCityState && !b->isCityState;
            });

        for (auto* civInfo : ordered) {
            for (auto* unit : civInfo->units.getCivUnits()) {
                if (unit != nullptr) {
                    unit->updateVisibleTiles(/*updateCivViewableTiles=*/false);
                }
            }
            if (civInfo->playerType == civilization::PlayerType::Human) {
                civInfo->exploredRegion.setMapParameters(tileMap.mapParameters);
            }

            civInfo->cache.updateOurTiles();
            civInfo->cache.updateSightAndResources();
            civInfo->cache.updateCitiesConnectedToCapital(/*initialSetup=*/true);

            for (auto& cityPtr : civInfo->cities) {
                if (!cityPtr) {
                    continue;
                }
                cityPtr->cityStats.updateTileStats();
                cityPtr->cityStats.updateCityHappiness(cityPtr->cityConstructions.getStats());
            }

            for (auto& cityPtr : civInfo->cities) {
                if (!cityPtr) {
                    continue;
                }
                if (cityPtr->cityConstructions.getConstructionQueue().empty()) {
                    cityPtr->cityConstructions.chooseNextConstruction();
                }
                if (!ruleset.tileResources.contains(cityPtr->demandedResource)) {
                    cityPtr->demandedResource.clear();
                }
                cityPtr->cityStats.update();
            }
        }
    });
}

void GameInfo::convertOldSavesToNewSaves() {
    auto& cache = models::ruleset::RulesetCache::instance();
    std::optional<std::string> baseRulesetInMods;
    for (const auto& mod : gameParameters.mods) {
        const auto* rs = cache.getPtr(mod);
        if (rs != nullptr && rs->modOptions.isBaseRuleset) {
            baseRulesetInMods = mod;
            break;
        }
    }
    if (baseRulesetInMods.has_value()) {
        gameParameters.baseRuleset = *baseRulesetInMods;
        gdx::OrderedSet<std::string> filtered;
        for (const auto& mod : gameParameters.mods) {
            if (mod != *baseRulesetInMods) {
                filtered.insert(mod);
            }
        }
        gameParameters.mods = std::move(filtered);
    }
}

GameInfoPreview GameInfo::asPreview() const {
    return GameInfoPreview(*this);
}

// ============================================================================
// JSON serialization
// ============================================================================

nlohmann::json GameInfo::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    j["version"] = version.toJson();

    if (!civilizations.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& civPtr : civilizations) {
            if (civPtr) {
                arr.push_back(civPtr->toJson());
            }
        }
        j["civilizations"] = std::move(arr);
    }

    RuntimeHooks hooks = getRuntimeHooks();
    if (barbarians && hooks.barbariansToJson) {
        j["barbarians"] = hooks.barbariansToJson(barbarians);
    } else if (!barbariansJson.is_null() && !barbariansJson.empty()) {
        j["barbarians"] = barbariansJson;
    }

    if (!religions.empty()) {
        nlohmann::json relObj = nlohmann::json::object();
        for (const auto& [key, rel] : religions) {
            relObj[key] = rel.toJson();
        }
        j["religions"] = std::move(relObj);
    }

    if (!internationalProjects.empty()) {
        nlohmann::json projObj = nlohmann::json::object();
        for (const auto& [key, proj] : internationalProjects) {
            projObj[key] = proj.toJson();
        }
        j["internationalProjects"] = std::move(projObj);
    }

    if (difficulty != "Chieftain") {
        j["difficulty"] = difficulty;
    }
    j["tileMap"] = tileMap.toJson();
    j["gameParameters"] = gameParameters.toJson();
    if (turns != 0) {
        j["turns"] = turns;
    }
    if (oneMoreTurnMode) {
        j["oneMoreTurnMode"] = oneMoreTurnMode;
    }
    if (!currentPlayer.empty()) {
        j["currentPlayer"] = currentPlayer;
    }
    j["currentTurnStartTime"] = currentTurnStartTime;
    if (!gameId.empty()) {
        j["gameId"] = gameId;
    }
    if (!checksum.empty()) {
        j["checksum"] = checksum;
    }
    const int lastId = getLastUnitId();
    if (lastId != 0) {
        j["lastUnitId"] = lastId;
    }
    if (victoryData.has_value()) {
        j["victoryData"] = victoryData->toJson();
    }
    if (!diplomaticVictoryVotesCast.empty()) {
        nlohmann::json votesObj = nlohmann::json::object();
        for (const auto& [voter, target] : diplomaticVictoryVotesCast) {
            if (target.has_value()) {
                votesObj[voter] = *target;
            } else {
                votesObj[voter] = nullptr;
            }
        }
        j["diplomaticVictoryVotesCast"] = std::move(votesObj);
    }
    if (diplomaticVictoryVotesProcessed) {
        j["diplomaticVictoryVotesProcessed"] = diplomaticVictoryVotesProcessed;
    }
    if (historyStartTurn != -1) {
        j["historyStartTurn"] = historyStartTurn;
    }
    if (customSaveLocation.has_value()) {
        j["customSaveLocation"] = *customSaveLocation;
    }
    if (!unitNamesTaken.empty()) {
        j["unitNamesTaken"] = unitNamesTaken;
    }

    return j;
}

void GameInfo::loadFromJson(const nlohmann::json& j) {
    if (!j.is_object()) {
        return;
    }
    if (j.contains("version") && !j["version"].is_null()) {
        version = CompatibilityVersion::fromJson(j["version"]);
    }

    civilizations.clear();
    civMap_.clear();
    if (j.contains("civilizations") && j["civilizations"].is_array()) {
        civilizations.reserve(j["civilizations"].size());
        for (const auto& elem : j["civilizations"]) {
            civilizations.push_back(civilization::Civilization::fromJsonShared(elem));
        }
    }

    RuntimeHooks hooks = getRuntimeHooks();
    if (j.contains("barbarians") && !j["barbarians"].is_null()) {
        barbariansJson = j["barbarians"];
        if (hooks.barbariansFromJson) {
            barbarians = hooks.barbariansFromJson(barbariansJson);
        }
    } else {
        barbariansJson = nlohmann::json::object();
        if (hooks.createBarbarians) {
            barbarians = hooks.createBarbarians();
        }
    }

    religions.clear();
    if (j.contains("religions") && j["religions"].is_object()) {
        for (const auto& [key, val] : j["religions"].items()) {
            religions.insertOrAssign(key, models::Religion::fromJson(val));
        }
    }

    internationalProjects.clear();
    if (j.contains("internationalProjects") && j["internationalProjects"].is_object()) {
        for (const auto& [key, val] : j["internationalProjects"].items()) {
            internationalProjects.insertOrAssign(
                key, models::InternationalProject::fromJson(val));
        }
    }

    if (j.contains("difficulty") && j["difficulty"].is_string()) {
        difficulty = j["difficulty"].get<std::string>();
    }
    if (j.contains("tileMap") && !j["tileMap"].is_null()) {
        tileMap = map::TileMap::fromJson(j["tileMap"]);
    }
    if (j.contains("gameParameters") && !j["gameParameters"].is_null()) {
        gameParameters = models::metadata::GameParameters::fromJson(j["gameParameters"]);
    }
    if (j.contains("turns") && j["turns"].is_number_integer()) {
        turns = j["turns"].get<int>();
    }
    if (j.contains("oneMoreTurnMode") && j["oneMoreTurnMode"].is_boolean()) {
        oneMoreTurnMode = j["oneMoreTurnMode"].get<bool>();
    }
    if (j.contains("currentPlayer") && j["currentPlayer"].is_string()) {
        currentPlayer = j["currentPlayer"].get<std::string>();
    }
    if (j.contains("currentTurnStartTime") && j["currentTurnStartTime"].is_number_integer()) {
        currentTurnStartTime = j["currentTurnStartTime"].get<std::int64_t>();
    }
    if (j.contains("gameId") && j["gameId"].is_string()) {
        gameId = j["gameId"].get<std::string>();
    }
    if (j.contains("checksum") && j["checksum"].is_string()) {
        checksum = j["checksum"].get<std::string>();
    }
    if (j.contains("lastUnitId") && j["lastUnitId"].is_number_integer()) {
        setLastUnitId(j["lastUnitId"].get<int>());
    }
    if (j.contains("victoryData") && !j["victoryData"].is_null()) {
        victoryData = VictoryData::fromJson(j["victoryData"]);
    } else {
        victoryData.reset();
    }

    diplomaticVictoryVotesCast.clear();
    if (j.contains("diplomaticVictoryVotesCast") &&
        j["diplomaticVictoryVotesCast"].is_object()) {
        for (const auto& [voter, target] : j["diplomaticVictoryVotesCast"].items()) {
            if (target.is_string()) {
                diplomaticVictoryVotesCast.insertOrAssign(voter, target.get<std::string>());
            } else {
                diplomaticVictoryVotesCast.insertOrAssign(voter, std::nullopt);
            }
        }
    }

    if (j.contains("diplomaticVictoryVotesProcessed") &&
        j["diplomaticVictoryVotesProcessed"].is_boolean()) {
        diplomaticVictoryVotesProcessed = j["diplomaticVictoryVotesProcessed"].get<bool>();
    }
    if (j.contains("historyStartTurn") && j["historyStartTurn"].is_number_integer()) {
        historyStartTurn = j["historyStartTurn"].get<int>();
    }
    if (j.contains("customSaveLocation") && j["customSaveLocation"].is_string()) {
        customSaveLocation = j["customSaveLocation"].get<std::string>();
    } else {
        customSaveLocation.reset();
    }

    unitNamesTaken.clear();
    if (j.contains("unitNamesTaken") && j["unitNamesTaken"].is_array()) {
        for (const auto& elem : j["unitNamesTaken"]) {
            if (elem.is_string()) {
                unitNamesTaken.push_back(elem.get<std::string>());
            }
        }
    }
}

GameInfo GameInfo::fromJson(const nlohmann::json& j) {
    GameInfo info;
    info.loadFromJson(j);
    return info;
}

std::shared_ptr<GameInfo> GameInfo::fromJsonShared(const nlohmann::json& j) {
    auto info = std::make_shared<GameInfo>();
    info->loadFromJson(j);
    return info;
}

void to_json(nlohmann::json& j, const GameInfo& info) {
    j = info.toJson();
}

void from_json(const nlohmann::json& j, GameInfo& info) {
    info = GameInfo::fromJson(j);
}

// ============================================================================
// RuntimeHooks accessors & comprehensive cross-module wiring
// ============================================================================

void GameInfo::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(gameInfoHooksMutex());
    gameInfoHooksStorage() = std::move(hooks);
}

GameInfo::RuntimeHooks GameInfo::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(gameInfoHooksMutex());
    return gameInfoHooksStorage();
}

void GameInfo::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(gameInfoHooksMutex());
    gameInfoHooksStorage() = RuntimeHooks{};
}

void GameInfo::registerRuntimeHooks() {
    RegisterHooksReentrancyGuard reentrancyGuard;
    if (!reentrancyGuard) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(registerHooksMutex());

    // 1. Register lower-layer hook bundles first
    models::ruleset::Ruleset::registerRuntimeHooks();
    models::ruleset::unique::CountablesUtil::registerRuntimeIntegration();
    files::MapSaver::registerRuntimeHooks();
    files::UncivFiles::registerRuntimeHooks();
    multiplayer::Multiplayer::registerRuntimeHooks();
    github::Github::registerModCategoriesHooks();
    automation::Automation::registerRuntimeHooks();
    automation::Timers::registerRuntimeHooks();
    automation::city::ConstructionAutomation::registerRuntimeHooks();
    automation::civilization::BarbarianManager::registerRuntimeHooks();
    automation::civilization::NextTurnAutomation::registerRuntimeHooks();
    automation::unit::UnitAutomation::registerRuntimeHooks();
    automation::unit::WorkerAutomation::registerRuntimeHooks();
    view::MapUnitView::registerRuntimeHooks();
    view::TileView::registerRuntimeHooks();
    models::ruleset::unique::Conditionals::registerUniqueRuntimeHooks();
    models::ruleset::tech::Technology::registerTechColumnJsonHooks();
    models::ruleset::validation::ModCompatibility::registerConditionalsHooks();
    models::ruleset::validation::Suppression::registerUniqueParameterHooks();
    models::ruleset::validation::UniqueValidator::registerRuntimeHooks();
    models::ruleset::validation::RulesetValidator::registerRuntimeHooks();
    models::Religion::registerRuntimeHooks();
    models::InternationalProject::registerRuntimeHooks();
    models::Spy::registerRuntimeHooks();
    map::MapParameters::registerIntegrationHooks();
    map::tile::Tile::registerRuntimeHooks();
    map::TileMap::registerRuntimeHooks();
    map::mapunit::MapUnit::registerRuntimeHooks();
    map::mapunit::movement::MovementCost::registerRuntimeHooks();
    map::mapunit::movement::UnitMovement::registerRuntimeHooks();
    map::mapgenerator::MapGenerator::registerRuntimeHooks();
    map::mapgenerator::mapregions::MapRegions::registerRuntimeHooks();
    map::mapgenerator::mapregions::Region::registerRuntimeHooks();
    map::mapgenerator::resourceplacement::LuxuryResourcePlacementLogic::registerRuntimeHooks();
    map::mapgenerator::resourceplacement::StrategicBonusResourcePlacementLogic::registerRuntimeHooks();
    battle::ICombatant::registerRuntimeHooks();
    battle::BattleUnitCapture::registerRuntimeHooks();
    battle::Battle::registerRuntimeHooks();
    city::City::registerRuntimeHooks();
    civilization::diplomacy::DiplomacyManager::registerRuntimeHooks();
    civilization::managers::EspionageManager::registerRuntimeHooks();
    civilization::managers::quests::QuestImplementation::registerRuntimeHooks();
    civilization::managers::quests::QuestManager::registerRuntimeHooks();

    using Civ = civilization::Civilization;
    using UniqueType = models::ruleset::unique::UniqueType;
    using Unique = models::ruleset::unique::Unique;
    using GameContext = models::ruleset::unique::GameContext;
    using Stat = models::stats::Stat;

    // 1b. GameInfo::RuntimeHooks (preserve timeThis/autoPlay/BarbarianManager hooks)
    {
        auto h = GameInfo::getRuntimeHooks();
        if (!h.getMultiplayerUserId) {
            h.getMultiplayerUserId = []() -> std::string {
                if (UncivGame::isCurrentInitialized()) {
                    return UncivGame::current().settings.multiplayer.getUserId();
                }
                return {};
            };
        }
        if (!h.localeCompare) {
            h.localeCompare = [](std::string_view a, std::string_view b) -> int {
                if (UncivGame::isCurrentInitialized()) {
                    return GUI::getSettings().getCollatorFromLocale().compare(a, b);
                }
                const int cmp = a.compare(b);
                return cmp < 0 ? -1 : (cmp > 0 ? 1 : 0);
            };
        }
        if (!h.chooseNextTurnMusicTrack) {
            h.chooseNextTurnMusicTrack = [](const std::string& civName, bool isAtWar) {
                if (UncivGame::isCurrentInitialized()) {
                    if (auto* g = UncivGame::currentOrNull();
                        g != nullptr && g->musicController != nullptr) {
                        std::vector<std::string> moods{
                            ui::audio::MusicMood::peaceOrWar(isAtWar)};
                        g->musicController->chooseTrack(
                            civName, moods,
                            ui::audio::MusicTrackChooserFlagsUtil::setNextTurn());
                    }
                }
            };
        }
        GameInfo::setRuntimeHooks(std::move(h));
    }

    // 2. Ruleset::RuntimeHooks (BackwardCompatibility::updateDeprecations)
    {
        auto h = models::ruleset::Ruleset::getRuntimeHooks();
        if (!h.updateModOptionsDeprecations) {
            h.updateModOptionsDeprecations = [](models::ruleset::ModOptions& opts) {
                BackwardCompatibility::updateDeprecations(opts);
            };
        }
        models::ruleset::Ruleset::setRuntimeHooks(std::move(h));
    }

    // 3. UncivGame::RuntimeHooks
    {
        auto h = UncivGame::getRuntimeHooks();
        if (!h.getGameInfoParameters) {
            h.getGameInfoParameters = [](const GameInfo& gi) { return &gi.gameParameters; };
        }
        if (!h.getGameInfoRuleset) {
            h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        }
        if (!h.getGameInfoId) {
            h.getGameInfoId = [](const GameInfo& gi) { return gi.gameId; };
        }
        if (!h.hasPlayerWithId) {
            h.hasPlayerWithId = [](const GameInfo& gi, const std::string& userId) {
                for (const auto& civPtr : gi.civilizations) {
                    if (civPtr && civPtr->playerId == userId) return true;
                }
                return false;
            };
        }
        if (!h.getPlayerToViewAs) {
            h.getPlayerToViewAs = [](GameInfo& gi) -> std::shared_ptr<Civ> {
                Civ& civ = gi.getPlayerToViewAs();
                for (const auto& civPtr : gi.civilizations) {
                    if (civPtr.get() == &civ) return civPtr;
                }
                return nullptr;
            };
        }
        if (!h.getCivId) {
            h.getCivId = [](const Civ& civ) { return civ.civID; };
        }
        if (!h.countHumanPlayers) {
            h.countHumanPlayers = [](const GameInfo& gi) {
                int count = 0;
                for (const auto& civPtr : gi.civilizations) {
                    if (civPtr && civPtr->playerType == civilization::PlayerType::Human) ++count;
                }
                return count;
            };
        }
        UncivGame::setRuntimeHooks(std::move(h));
    }

    // 4. GameContext::RuntimeHooks
    {
        auto h = GameContext::getRuntimeHooks();
        if (!h.getCivGameInfo) {
            h.getCivGameInfo = [](const Civ* civ) -> GameInfo* {
                return civ != nullptr ? civ->gameInfo : nullptr;
            };
        }
        if (!h.getCityCiv) {
            h.getCityCiv = [](const city::City* c) -> Civ* { return c != nullptr ? c->civ : nullptr; };
        }
        if (!h.getUnitCiv) {
            h.getUnitCiv = [](const map::mapunit::MapUnit* u) -> Civ* {
                return u != nullptr ? u->civ : nullptr;
            };
        }
        if (!h.getTileMapGameInfo) {
            h.getTileMapGameInfo = [](const map::tile::Tile* t) -> GameInfo* {
                return (t != nullptr && t->tileMap != nullptr) ? t->tileMap->gameInfo : nullptr;
            };
        }
        if (!h.getCivResourceAmount) {
            h.getCivResourceAmount = [](const Civ* civ, const std::string& name) {
                return civ != nullptr ? civ->getResourceAmount(name) : 0;
            };
        }
        if (!h.getCivStatReserve) {
            h.getCivStatReserve = [](const Civ* civ, Stat stat) {
                return civ != nullptr ? civ->getStatReserve(stat) : 0;
            };
        }
        if (!h.getGameInfoTurns) {
            h.getGameInfoTurns = [](const GameInfo* gi) -> std::optional<std::int32_t> {
                return gi != nullptr ? std::optional<std::int32_t>(gi->turns) : std::nullopt;
            };
        }
        if (!h.getGameInfoGameId) {
            h.getGameInfoGameId = [](const GameInfo* gi) -> std::optional<std::string> {
                return gi != nullptr ? std::optional<std::string>(gi->gameId) : std::nullopt;
            };
        }
        if (!h.getGameInfoMapSeed) {
            h.getGameInfoMapSeed = [](const GameInfo* gi) -> std::optional<std::int64_t> {
                return gi != nullptr ? std::optional<std::int64_t>(gi->tileMap.mapParameters.seed)
                                     : std::nullopt;
            };
        }
        if (!h.getCivId) {
            h.getCivId = [](const Civ* civ) -> std::optional<std::string> {
                return civ != nullptr ? std::optional<std::string>(civ->civID) : std::nullopt;
            };
        }
        GameContext::setRuntimeHooks(std::move(h));
    }

    // 5. Unique::RuntimeHooks, IHasUniques::RuntimeHooks, LocalUniqueCache::RuntimeHooks
    {
        auto h = Unique::getRuntimeHooks();
        if (!h.getCivGameProgress) {
            h.getCivGameProgress = [](const Civ& civ) -> std::optional<float> {
                if (civ.gameInfo == nullptr) return std::nullopt;
                float techComplete = 0.0f;
                if (!civ.gameInfo->ruleset.technologies.empty()) {
                    techComplete =
                        static_cast<float>(civ.tech.techsResearched.size()) /
                        static_cast<float>(civ.gameInfo->ruleset.technologies.size());
                }
                float policyComplete = 0.0f;
                if (!civ.gameInfo->ruleset.policies.empty()) {
                    policyComplete =
                        static_cast<float>(civ.policies.adoptedPolicies.size()) /
                        static_cast<float>(civ.gameInfo->ruleset.policies.size());
                }
                return std::max(techComplete, policyComplete);
            };
        }
        if (!h.getGlobalUniqueSourceDescription) {
            h.getGlobalUniqueSourceDescription = [](const Unique& unique) {
                return models::ruleset::GlobalUniques::getUniqueSourceDescription(unique);
            };
        }
        Unique::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::unique::IHasUniques::getRuntimeHooks();
        if (!h.getCivPersonality) {
            h.getCivPersonality = [](const Civ& civ) { return &civ.getPersonality(); };
        }
        if (!h.getCurrentGameInfoOrNull) {
            h.getCurrentGameInfoOrNull = []() -> GameInfo* {
                auto gi = UncivGame::getGameInfoOrNull();
                return gi.get();
            };
        }
        if (!h.getPersonalityMatchingUniques) {
            h.getPersonalityMatchingUniques =
                [](const models::ruleset::nation::Personality& personality,
                   UniqueType ut,
                   const GameContext& ctx) -> std::vector<const Unique*> {
                return personality.getMatchingUniques(ut, ctx);
            };
        }
        models::ruleset::unique::IHasUniques::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::unique::LocalUniqueCache::getRuntimeHooks();
        if (!h.getCityCiv) {
            h.getCityCiv = [](const city::City& c) -> const Civ* { return c.civ; };
        }
        if (!h.getCivName) {
            h.getCivName = [](const Civ& civ) { return civ.civName; };
        }
        if (!h.getCivState) {
            h.getCivState = [](const Civ& civ) { return civ.state; };
        }
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& civ, UniqueType ut, const GameContext& ctx) {
                return civ.getMatchingUniques(ut, ctx);
            };
        }
        if (!h.getCityLocalMatchingUniques) {
            h.getCityLocalMatchingUniques =
                [](const city::City& c, UniqueType ut, const GameContext& ctx) {
                    return c.getLocalMatchingUniques(ut, ctx);
                };
        }
        if (!h.getUniqueTypeName) {
            h.getUniqueTypeName = [](UniqueType ut) -> std::string {
                return models::ruleset::unique::UniqueTypeUtil::name(ut);
            };
        }
        if (!h.uniqueConditionalsApply) {
            h.uniqueConditionalsApply = [](const Unique& u, const GameContext& ctx) {
                return u.conditionalsApply(ctx);
            };
        }
        if (!h.uniqueGetMultiplier) {
            h.uniqueGetMultiplier = [](const Unique& u, const GameContext& ctx) {
                return u.getUniqueMultiplier(ctx);
            };
        }
        models::ruleset::unique::LocalUniqueCache::setRuntimeHooks(std::move(h));
    }

    // 6. Conditionals::RuntimeHooks
    {
        auto h = models::ruleset::unique::Conditionals::getRuntimeHooks();
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.getGameInfoRuleset) {
            h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        }
        if (!h.getGameInfoParameters) {
            h.getGameInfoParameters = [](const GameInfo& gi) { return &gi.gameParameters; };
        }
        if (!h.getGameInfoSpeedModifiers) {
            h.getGameInfoSpeedModifiers =
                [](const GameInfo& gi) -> std::optional<models::ruleset::unique::Conditionals::SpeedModifiers> {
                models::ruleset::unique::Conditionals::SpeedModifiers sm;
                sm.modifier = gi.speed.modifier;
                sm.goldCostModifier = gi.speed.goldCostModifier;
                sm.productionCostModifier = gi.speed.productionCostModifier;
                sm.scienceCostModifier = gi.speed.scienceCostModifier;
                sm.cultureCostModifier = gi.speed.cultureCostModifier;
                sm.faithCostModifier = gi.speed.faithCostModifier;
                return sm;
            };
        }
        if (!h.getGameInfoDifficultyName) {
            h.getGameInfoDifficultyName = [](const GameInfo& gi) { return gi.difficulty; };
        }
        if (!h.isGameInfoReligionEnabled) {
            h.isGameInfoReligionEnabled = [](const GameInfo& gi) { return gi.isReligionEnabled(); };
        }
        if (!h.isGameInfoEspionageEnabled) {
            h.isGameInfoEspionageEnabled = [](const GameInfo& gi) { return gi.isEspionageEnabled(); };
        }
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) {
                std::vector<const Civ*> out;
                out.reserve(gi.civilizations.size());
                for (const auto& c : gi.civilizations) if (c) out.push_back(c.get());
                return out;
            };
        }
        if (!h.getGameInfoCities) {
            h.getGameInfoCities = [](const GameInfo& gi) {
                std::vector<const city::City*> out;
                for (auto* c : gi.getCities()) out.push_back(c);
                return out;
            };
        }
        if (!h.getGameInfoInternationalProject) {
            h.getGameInfoInternationalProject = [](const GameInfo& gi, std::string_view name) {
                return gi.getInternationalProject(name);
            };
        }
        if (!h.civMatchesFilter) {
            h.civMatchesFilter = [](const Civ& civ, std::string_view f, const GameContext& s) {
                return civ.matchesFilter(f, s);
            };
        }
        if (!h.isCivAtWar) h.isCivAtWar = [](const Civ& civ) { return civ.isAtWar(); };
        if (!h.getCivHappiness) h.getCivHappiness = [](const Civ& civ) { return civ.getHappiness(); };
        if (!h.isCivInGoldenAge) {
            h.isCivInGoldenAge = [](const Civ& civ) { return civ.goldenAges.isGoldenAge(); };
        }
        if (!h.getCivEraNumber) h.getCivEraNumber = [](const Civ& civ) { return civ.getEraNumber(); };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& civ) { return civ.isMajorCiv; };
        if (!h.isCivAlive) h.isCivAlive = [](const Civ& civ) { return civ.isAlive(); };
        if (!h.civIsTechResearched) {
            h.civIsTechResearched = [](const Civ& civ, std::string_view techName) {
                return civ.tech.isResearched(std::string(techName));
            };
        }
        if (!h.getCivResearchedTechnologies) {
            h.getCivResearchedTechnologies = [](const Civ& civ) {
                return civ.tech.researchedTechnologies;
            };
        }
        if (!h.getCivCurrentTechnology) {
            h.getCivCurrentTechnology = [](const Civ& civ) { return civ.tech.currentTechnology(); };
        }
        if (!h.civIsPolicyAdopted) {
            h.civIsPolicyAdopted = [](const Civ& civ, std::string_view policyName) {
                return civ.policies.isAdopted(std::string(policyName));
            };
        }
        if (!h.getCivReligion) {
            h.getCivReligion = [](const Civ& civ) -> const models::Religion* {
                return civ.religionManager.religion;
            };
        }
        if (!h.getCivReligionStage) {
            h.getCivReligionStage = [](const Civ& civ) {
                return toConditionalReligionStage(civ.religionManager.religionState());
            };
        }
        if (!h.getCivGreatProphetsEarned) {
            h.getCivGreatProphetsEarned = [](const Civ& civ) {
                return civ.religionManager.greatProphetsEarned();
            };
        }
        if (!h.getCivCities) {
            h.getCivCities = [](const Civ& civ) {
                std::vector<const city::City*> out;
                out.reserve(civ.cities.size());
                for (const auto& c : civ.cities) if (c) out.push_back(c.get());
                return out;
            };
        }
        if (!h.getCivCityCount) {
            h.getCivCityCount = [](const Civ& civ) { return static_cast<int>(civ.cities.size()); };
        }
        if (!h.getCivCapital) {
            h.getCivCapital = [](const Civ& civ) -> const city::City* { return civ.getCapital(); };
        }
        if (!h.cityMatchesFilter) {
            h.cityMatchesFilter = [](const city::City& c, std::string_view f, const Civ* viewer) {
                return c.matchesFilter(f, viewer);
            };
        }
        if (!h.getUnitCiv) h.getUnitCiv = [](const map::mapunit::MapUnit& u) -> const Civ* { return u.civ; };
        if (!h.tileMatchesFilter) {
            h.tileMatchesFilter = [](const map::tile::Tile& t, std::string_view f, const Civ* viewer) {
                return t.matchesFilter(f, viewer);
            };
        }
        if (!h.tileIsAdjacentTo) {
            h.tileIsAdjacentTo = [](const map::tile::Tile& t, std::string_view f, const Civ* viewer) {
                return t.isAdjacentTo(f, viewer);
            };
        }
        if (!h.isProjectGreatestContributor) {
            h.isProjectGreatestContributor = [](const models::InternationalProject& proj, const Civ& civ) {
                return proj.isGreatestContributor(civ);
            };
        }
        if (!h.projectHasContributionAbove) {
            h.projectHasContributionAbove =
                [](const models::InternationalProject& proj, const Civ& civ, int pct) {
                    return proj.hasContributionAbove(civ, pct);
                };
        }
        if (!h.getGameSettings) {
            h.getGameSettings = []() -> const models::metadata::GameSettings* {
                return UncivGame::isCurrentInitialized() ? &UncivGame::current().settings
                                                        : nullptr;
            };
        }
        if (!h.hasRulesetTileResource) {
            h.hasRulesetTileResource = [](const models::ruleset::Ruleset& rs,
                                          std::string_view name) {
                return rs.tileResources.contains(std::string(name));
            };
        }
        if (!h.hasRulesetTechnology) {
            h.hasRulesetTechnology = [](const models::ruleset::Ruleset& rs,
                                        std::string_view name) {
                return rs.technologies.contains(std::string(name));
            };
        }
        models::ruleset::unique::Conditionals::setRuntimeHooks(std::move(h));
    }

    // 7. CountablesUtil::RuntimeHooks
    {
        auto h = models::ruleset::unique::CountablesUtil::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.getGameInfoYear) {
            h.getGameInfoYear = [](const GameInfo& gi, int offset) { return gi.getYear(offset); };
        }
        if (!h.getGameInfoSpeedModifiers) {
            h.getGameInfoSpeedModifiers =
                [](const GameInfo& gi) -> std::optional<models::ruleset::unique::CountableSpeedModifiers> {
                models::ruleset::unique::CountableSpeedModifiers sm;
                sm.modifier = gi.speed.modifier;
                sm.goldCostModifier = gi.speed.goldCostModifier;
                sm.productionCostModifier = gi.speed.productionCostModifier;
                sm.scienceCostModifier = gi.speed.scienceCostModifier;
                sm.cultureCostModifier = gi.speed.cultureCostModifier;
                sm.faithCostModifier = gi.speed.faithCostModifier;
                return sm;
            };
        }
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) {
                std::vector<const Civ*> out;
                out.reserve(gi.civilizations.size());
                for (const auto& c : gi.civilizations) if (c) out.push_back(c.get());
                return out;
            };
        }
        if (!h.getGameInfoTileList) {
            h.getGameInfoTileList = [](const GameInfo& gi) {
                std::vector<const map::tile::Tile*> out;
                out.reserve(gi.tileMap.tileList.size());
                for (const auto& t : gi.tileMap.tileList) if (t) out.push_back(t.get());
                return out;
            };
        }
        if (!h.isCivAlive) h.isCivAlive = [](const Civ& civ) { return civ.isAlive(); };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& civ) { return civ.isCityState; };
        if (!h.civMatchesFilter) {
            h.civMatchesFilter = [](const Civ& civ, std::string_view f, const GameContext& s) {
                return civ.matchesFilter(f, s);
            };
        }
        if (!h.getCivCities) {
            h.getCivCities = [](const Civ& civ) {
                std::vector<const city::City*> out;
                out.reserve(civ.cities.size());
                for (const auto& c : civ.cities) if (c) out.push_back(c.get());
                return out;
            };
        }
        if (!h.getCivCityCount) {
            h.getCivCityCount = [](const Civ& civ) { return static_cast<int>(civ.cities.size()); };
        }
        if (!h.getCivUnitsSize) {
            h.getCivUnitsSize = [](const Civ& civ) { return civ.units.getCivUnitsSize(); };
        }
        if (!h.getCivUnits) {
            h.getCivUnits = [](const Civ& civ) {
                const auto units = civ.units.getCivUnits();
                std::vector<const map::mapunit::MapUnit*> out(units.begin(), units.end());
                return out;
            };
        }
        if (!h.getCivStatReserve) {
            h.getCivStatReserve = [](const Civ& civ, Stat stat) { return civ.getStatReserve(stat); };
        }
        if (!h.getCivStatPerTurn) {
            h.getCivStatPerTurn = [](const Civ& civ, Stat stat) {
                return civ.stats.statsForNextTurn.get(stat);
            };
        }
        if (!h.getCivResourceAmount) {
            h.getCivResourceAmount = [](const Civ& civ, std::string_view resName) {
                return civ.getResourceAmount(std::string(resName));
            };
        }
        if (!h.getCivResourceSupplyAmount) {
            h.getCivResourceSupplyAmount = [](const Civ& civ, std::string_view resName) {
                for (const auto& entry : civ.getCivResourceSupply()) {
                    if (entry.resource.name == resName) return entry.amount;
                }
                return 0;
            };
        }
        if (!h.getCivCompletedPolicyBranchesCount) {
            h.getCivCompletedPolicyBranchesCount = [](const Civ& civ) {
                return civ.getCompletedPolicyBranchesCount();
            };
        }
        if (!h.getCivAdoptedPoliciesMatchingCount) {
            h.getCivAdoptedPoliciesMatchingCount =
                [](const Civ& civ, std::string_view filter, const GameContext& state) {
                    return static_cast<int>(
                        civ.policies.getAdoptedPoliciesMatching(filter, state).size());
                };
        }
        if (!h.getCivResearchedTechNames) {
            h.getCivResearchedTechNames = [](const Civ& civ) {
                return std::vector<std::string>(
                    civ.tech.techsResearched.begin(), civ.tech.techsResearched.end());
            };
        }
        if (!h.getCivKnownCivs) {
            h.getCivKnownCivs = [](const Civ& civ) {
                const auto known = civ.getKnownCivs();
                return std::vector<const Civ*>(known.begin(), known.end());
            };
        }
        if (!h.getCivEraNumber) h.getCivEraNumber = [](const Civ& civ) { return civ.getEraNumber(); };
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) -> const Civ* { return c.civ; };
        if (!h.cityMatchesFilter) {
            h.cityMatchesFilter = [](const city::City& c, std::string_view f, const Civ* viewer) {
                return c.matchesFilter(f, viewer);
            };
        }
        if (!h.tileMatchesFilter) {
            h.tileMatchesFilter = [](const map::tile::Tile& t, std::string_view f, const Civ* viewer) {
                return t.matchesFilter(f, viewer);
            };
        }
        if (!h.getBuildingName) {
            h.getBuildingName = [](const models::ruleset::Building& b) { return b.name; };
        }
        if (!h.buildingMatchesFilter) {
            h.buildingMatchesFilter = [](const models::ruleset::Building& b,
                                         std::string_view filter,
                                         const GameContext* state) {
                return b.matchesFilter(filter, state);
            };
        }
        if (!h.getTileResourceName) {
            h.getTileResourceName = [](const models::ruleset::tile::TileResource& r) {
                return r.name;
            };
        }
        if (!h.tileResourceMatchesFilter) {
            h.tileResourceMatchesFilter = [](const models::ruleset::tile::TileResource& r,
                                             std::string_view filter,
                                             const GameContext* state) {
                return r.matchesFilter(filter, state);
            };
        }
        if (!h.getCityCurrentStatPerTurn) {
            h.getCityCurrentStatPerTurn = [](const city::City& c, Stat stat) {
                return c.cityStats.currentCityStats.get(stat);
            };
        }
        if (!h.getCityResourceGeneratedPerTurn) {
            h.getCityResourceGeneratedPerTurn = [](const city::City& c,
                                                   std::string_view resName) -> int {
                const auto list = c.getResourcesGeneratedByCity();
                for (const auto& entry : list.entries()) {
                    if (entry.resource.name == resName) return entry.amount;
                }
                return 0;
            };
        }
        if (!h.getCityBuiltBuildingNames) {
            h.getCityBuiltBuildingNames = [](const city::City& c) -> std::unordered_set<std::string> {
                return std::unordered_set<std::string>(c.cityConstructions.builtBuildings.begin(),
                                                       c.cityConstructions.builtBuildings.end());
            };
        }
        if (!h.hasTileResource) {
            h.hasTileResource = [](const models::ruleset::Ruleset& rs, std::string_view key) {
                return rs.tileResources.contains(std::string(key));
            };
        }
        if (!h.getTileResourceKeys) {
            h.getTileResourceKeys = [](const models::ruleset::Ruleset& rs) {
                gdx::OrderedSet<std::string> out;
                for (const auto& [k, _] : rs.tileResources) out.add(k);
                return out;
            };
        }
        if (!h.getUnitTypeKeys) {
            h.getUnitTypeKeys = [](const models::ruleset::Ruleset& rs) {
                gdx::OrderedSet<std::string> out;
                for (const auto& [k, _] : rs.unitTypes) out.add(k);
                return out;
            };
        }
        if (!h.getUnitKeys) {
            h.getUnitKeys = [](const models::ruleset::Ruleset& rs) {
                gdx::OrderedSet<std::string> out;
                for (const auto& [k, _] : rs.units) out.add(k);
                return out;
            };
        }
        if (!h.getRulesetBuildings) {
            h.getRulesetBuildings = [](const models::ruleset::Ruleset& rs) {
                std::vector<const models::ruleset::Building*> out;
                out.reserve(rs.buildings.size());
                for (const auto& [_, b] : rs.buildings) out.push_back(&b);
                return out;
            };
        }
        if (!h.getRulesetTechnology) {
            h.getRulesetTechnology = [](const models::ruleset::Ruleset& rs, std::string_view techName)
                -> const models::ruleset::tech::Technology* {
                const auto* p = rs.technologies.getPtr(std::string(techName));
                return p ? p->get() : nullptr;
            };
        }
        if (!h.technologyMatchesFilter) {
            h.technologyMatchesFilter = [](const models::ruleset::tech::Technology& t,
                                           std::string_view filter,
                                           const models::ruleset::unique::GameContext* state) {
                return state ? t.matchesFilter(filter, *state) : t.matchesFilter(filter);
            };
        }
        if (!h.getRulesetTileResources) {
            h.getRulesetTileResources = [](const models::ruleset::Ruleset& rs) {
                std::vector<const models::ruleset::tile::TileResource*> out;
                out.reserve(rs.tileResources.size());
                for (const auto& [_, r] : rs.tileResources) out.push_back(&r);
                return out;
            };
        }
        if (!h.getTileAirUnits) {
            h.getTileAirUnits = [](const map::tile::Tile& t)
                -> std::vector<const map::mapunit::MapUnit*> {
                std::vector<const map::mapunit::MapUnit*> out;
                for (const auto& u : t.airUnits) {
                    if (u != nullptr) out.push_back(u.get());
                }
                return out;
            };
        }
        if (!h.getCityStatReserve) {
            h.getCityStatReserve = [](const city::City& c, Stat stat) {
                return c.getStatReserve(stat);
            };
        }
        if (!h.getCityAvailableResourceAmount) {
            h.getCityAvailableResourceAmount = [](const city::City& c, std::string_view resName) {
                return c.getAvailableResourceAmount(std::string(resName));
            };
        }
        if (!h.getCityBuiltBuildings) {
            h.getCityBuiltBuildings = [](const city::City& c) {
                return c.cityConstructions.getBuiltBuildings();
            };
        }
        if (!h.getCityPopulationFilterAmount) {
            h.getCityPopulationFilterAmount = [](const city::City& c, std::string_view filter) {
                return c.population.getPopulationFilterAmount(filter);
            };
        }
        if (!h.getCityWorkedTiles) {
            h.getCityWorkedTiles = [](const city::City& c) {
                const auto tiles = c.getWorkedTiles();
                return std::vector<const map::tile::Tile*>(tiles.begin(), tiles.end());
            };
        }
        if (!h.getCityTiles) {
            h.getCityTiles = [](const city::City& c) {
                const auto tiles = c.getTiles();
                return std::vector<const map::tile::Tile*>(tiles.begin(), tiles.end());
            };
        }
        if (!h.unitMatchesFilter) {
            h.unitMatchesFilter = [](const map::mapunit::MapUnit& u, std::string_view filter) {
                return u.matchesFilter(filter);
            };
        }
        if (!h.isUnitTransported) {
            h.isUnitTransported = [](const map::mapunit::MapUnit& u) {
                return u.isTransported;
            };
        }
        if (!h.getUnitTile) {
            h.getUnitTile = [](const map::mapunit::MapUnit& u) -> const map::tile::Tile* {
                return u.currentTile;
            };
        }
        models::ruleset::unique::CountablesUtil::setRuntimeHooks(std::move(h));
    }

    // 8. UniqueTriggerActivation::RuntimeHooks & UniqueTriggerExecutors::RuntimeHooks
    {
        auto h = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ* c) { return c ? c->gameInfo : nullptr; };
        if (!h.getGameInfoRuleset) {
            h.getGameInfoRuleset = [](const GameInfo* gi) -> models::ruleset::Ruleset* {
                return gi ? const_cast<models::ruleset::Ruleset*>(&gi->ruleset) : nullptr;
            };
        }
        if (!h.getCivilizations) {
            h.getCivilizations = [](const GameInfo* gi) {
                return gi ? gi->getCivilizationPointers() : std::vector<Civ*>{};
            };
        }
        if (!h.getCivilizationOrNull) {
            h.getCivilizationOrNull = [](const GameInfo* gi, const std::string& id) -> Civ* {
                return gi ? const_cast<GameInfo*>(gi)->getCivilizationOrNull(id) : nullptr;
            };
        }
        if (!h.getAliveMajorCivs) {
            h.getAliveMajorCivs = [](const GameInfo* gi) {
                return gi ? gi->getAliveMajorCivs() : std::vector<Civ*>{};
            };
        }
        if (!h.isEspionageEnabled) {
            h.isEspionageEnabled = [](const GameInfo* gi) { return gi && gi->isEspionageEnabled(); };
        }
        if (!h.getAllMapTiles) {
            h.getAllMapTiles = [](const GameInfo* gi) {
                std::vector<map::tile::Tile*> out;
                if (!gi) return out;
                out.reserve(gi->tileMap.tileList.size());
                for (const auto& t : gi->tileMap.tileList) if (t) out.push_back(t.get());
                return out;
            };
        }
        if (!h.placeUnitNearTileOnMap) {
            h.placeUnitNearTileOnMap =
                [](GameInfo* gi, models::ruleset::unique::TriggerHexCoord pos,
                   const models::ruleset::unit::BaseUnit* baseUnit, Civ* civ) -> map::mapunit::MapUnit* {
                if (!gi || !baseUnit || !civ) return nullptr;
                return civ->units.placeUnitNearTile(map::HexCoord(pos.x, pos.y), *baseUnit);
            };
        }
        if (!h.isUnitNameTaken) {
            h.isUnitNameTaken = [](const GameInfo* gi, const std::string& unitName) {
                if (!gi) return false;
                return std::find(gi->unitNamesTaken.begin(), gi->unitNamesTaken.end(), unitName) !=
                       gi->unitNamesTaken.end();
            };
        }
        if (!h.addUnitNameTaken) {
            h.addUnitNameTaken = [](GameInfo* gi, const std::string& unitName) {
                if (gi) gi->unitNamesTaken.push_back(unitName);
            };
        }
        if (!h.triggerEventChoice) {
            h.triggerEventChoice = [](const models::ruleset::EventChoice* choice,
                                      Civ* civ,
                                      map::mapunit::MapUnit* unit) {
                return (choice && civ) ? choice->triggerChoice(*civ, unit) : false;
            };
        }
        if (!h.getCivId) h.getCivId = [](const Civ* c) { return c ? c->civID : std::string{}; };
        if (!h.getCivName) h.getCivName = [](const Civ* c) { return c ? c->civName : std::string{}; };
        if (!h.getCivState) h.getCivState = [](const Civ* c) { return c ? c->state : GameContext::EmptyState; };
        if (!h.isMajorCiv) h.isMajorCiv = [](const Civ* c) { return c && c->isMajorCiv; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ* c) { return c && c->isCityState; };
        if (!h.isCivBarbarian) h.isCivBarbarian = [](const Civ* c) { return c && c->isBarbarian; };
        if (!h.isCivSpectator) h.isCivSpectator = [](const Civ* c) { return c && c->isSpectator; };
        if (!h.isCivAI) h.isCivAI = [](const Civ* c) { return c && c->isAI(); };
        if (!h.isCivAIOrAutoPlaying) {
            h.isCivAIOrAutoPlaying = [](const Civ* c) { return c && c->isAIOrAutoPlaying(); };
        }
        if (!h.isCivOneCityChallenger) {
            h.isCivOneCityChallenger = [](const Civ* c) { return c && c->isOneCityChallenger(); };
        }
        if (!h.getCivCities) {
            h.getCivCities = [](const Civ* c) {
                return c ? c->getCityPointers() : std::vector<city::City*>{};
            };
        }
        if (!h.getCivUnits) {
            h.getCivUnits = [](const Civ* c) {
                return c ? c->units.getCivUnits() : std::vector<map::mapunit::MapUnit*>{};
            };
        }
        if (!h.getCivKnownCivs) {
            h.getCivKnownCivs = [](const Civ* c) {
                return c ? c->getKnownCivs() : std::vector<Civ*>{};
            };
        }
        if (!h.civKnowsCiv) {
            h.civKnowsCiv = [](const Civ* a, const Civ* b) { return a && b && a->knows(*b); };
        }
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ* a, const Civ* b) { return a && b && a->isAtWarWith(*b); };
        }
        if (!h.getCivEraName) {
            h.getCivEraName = [](const Civ* c) { return c ? c->getEra().name : std::string{}; };
        }
        if (!h.setCivLeaderTitle) {
            h.setCivLeaderTitle = [](Civ* c, const std::string& title) {
                if (c) c->leaderTitle = title;
            };
        }
        if (!h.addCivTemporaryUnique) {
            h.addCivTemporaryUnique = [](Civ* c, models::ruleset::unique::TemporaryUnique tu) {
                if (c) c->temporaryUniques.push_back(std::move(tu));
            };
        }
        if (!h.updateCivResources) {
            h.updateCivResources = [](Civ* c) { if (c) c->cache.updateCivResources(); };
        }
        if (!h.updateCivViewableTiles) {
            h.updateCivViewableTiles = [](Civ* c) { if (c) c->cache.updateViewableTiles(); };
        }
        if (!h.discoverNaturalWonders) {
            h.discoverNaturalWonders = [](Civ* c, const std::vector<map::tile::Tile*>& tiles) {
                if (c) c->cache.discoverNaturalWonders(tiles);
            };
        }
        if (!h.setCivLastSeenImprovement) {
            h.setCivLastSeenImprovement =
                [](Civ* c, models::ruleset::unique::TriggerHexCoord pos,
                   const std::optional<std::string>& imp) {
                if (c) c->setLastSeenImprovement(map::HexCoord(pos.x, pos.y), imp);
            };
        }
        if (!h.addCivPopupAlert) {
            h.addCivPopupAlert = [](Civ* c, models::ruleset::unique::TriggerAlertType at,
                                    const std::string& val) {
                if (!c) return;
                const auto& name = models::ruleset::unique::triggerAlertTypeName(at);
                if (auto parsed = civilization::AlertTypeUtil::safeValueOf(name)) {
                    c->popupAlerts.emplace_back(*parsed, val);
                }
            };
        }
        if (!h.addNotification) {
            h.addNotification =
                [](Civ* c, const std::string& text,
                   const std::vector<models::ruleset::unique::TriggerNotificationAction>& actions,
                   models::ruleset::unique::TriggerNotificationCategory cat,
                   const std::vector<std::string>& icons) {
                if (!c) return;
                c->addNotification(
                    text,
                    convertTriggerActions(actions),
                    civilization::NotificationCategoryUtil::fromTriggerCategory(cat),
                    icons);
            };
        }
        if (!h.addCivFlag) {
            h.addCivFlag = [](Civ* c, const std::string& flagName, int count) {
                if (c) c->addFlag(flagName, count);
            };
        }
        if (!h.getTurnsForGreatPersonFromCityState) {
            h.getTurnsForGreatPersonFromCityState = [](const Civ* c) {
                return c ? c->cityStateFunctions.turnsForGreatPersonFromCityState() : 0;
            };
        }
        if (!h.getTurnsBetweenDiplomaticVotes) {
            h.getTurnsBetweenDiplomaticVotes = [](const Civ* c) {
                return c ? c->getTurnsBetweenDiplomaticVotes() : 15;
            };
        }
        if (!h.getCivEquivalentUnit) {
            h.getCivEquivalentUnit = [](const Civ* c, const models::ruleset::unit::BaseUnit* u) {
                return (c && u) ? &c->getEquivalentUnit(*u) : u;
            };
        }
        if (!h.getCivEquivalentUnitByName) {
            h.getCivEquivalentUnitByName = [](const Civ* c, const std::string& name)
                -> const models::ruleset::unit::BaseUnit* {
                return c ? &c->getEquivalentUnit(name) : nullptr;
            };
        }
        if (!h.getCivEquivalentBuilding) {
            h.getCivEquivalentBuilding = [](const Civ* c, const std::string& name)
                -> const models::ruleset::Building* {
                return c ? &c->getEquivalentBuilding(name) : nullptr;
            };
        }
        if (!h.addUnitToCiv) {
            h.addUnitToCiv = [](Civ* c, const models::ruleset::unit::BaseUnit* u, city::City* city)
                -> map::mapunit::MapUnit* {
                return (c && u) ? c->units.addUnit(*u, city) : nullptr;
            };
        }
        if (!h.placeUnitNearTileForCiv) {
            h.placeUnitNearTileForCiv =
                [](Civ* c, models::ruleset::unique::TriggerHexCoord pos,
                   const models::ruleset::unit::BaseUnit* u) -> map::mapunit::MapUnit* {
                return (c && u) ? c->units.placeUnitNearTile(map::HexCoord(pos.x, pos.y), *u)
                                : nullptr;
            };
        }
        if (!h.placeUnitNearTileByNameForCiv) {
            h.placeUnitNearTileByNameForCiv =
                [](Civ* c, models::ruleset::unique::TriggerHexCoord pos,
                   const std::string& name) -> map::mapunit::MapUnit* {
                return c ? c->units.placeUnitNearTile(map::HexCoord(pos.x, pos.y), name) : nullptr;
            };
        }
        if (!h.addCivFreePolicies) {
            h.addCivFreePolicies = [](Civ* c, int amt) { if (c) c->policies.freePolicies += amt; };
        }
        if (!h.isPolicyAdopted) {
            h.isPolicyAdopted = [](const Civ* c, const std::string& name) {
                return c && c->policies.isAdopted(name);
            };
        }
        if (!h.adoptPolicy) {
            h.adoptPolicy = [](Civ* c, const models::ruleset::Policy* p) {
                if (c && p) c->policies.adopt(*p);
            };
        }
        if (!h.getAdoptedPoliciesMatching) {
            h.getAdoptedPoliciesMatching =
                [](const Civ* c, const std::string& filter, const GameContext& ctx, bool forRemoval) {
                    return c ? c->policies.getAdoptedPoliciesMatching(filter, ctx, forRemoval)
                             : std::vector<const models::ruleset::Policy*>{};
                };
        }
        if (!h.removePolicy) {
            h.removePolicy = [](Civ* c, const models::ruleset::Policy* p, bool assumeWasFree) {
                if (c && p) c->policies.removePolicy(*p, /*branchCompletion=*/false, assumeWasFree);
            };
        }
        if (!h.getCultureRefundMap) {
            h.getCultureRefundMap = [](const Civ* c,
                                       const std::vector<const models::ruleset::Policy*>& policies,
                                       int refundPct) {
                std::vector<std::pair<const models::ruleset::Policy*, int>> out;
                if (!c) return out;
                const auto mapRef = c->policies.getCultureRefundMap(policies, refundPct);
                out.reserve(mapRef.size());
                for (const auto& [pol, amount] : mapRef) out.emplace_back(pol, amount);
                return out;
            };
        }
        if (!h.addCivCulture) {
            h.addCivCulture = [](Civ* c, int amt) { if (c) c->policies.addCulture(amt); };
        }
        if (!h.enterGoldenAge) {
            h.enterGoldenAge = [](Civ* c, std::optional<int> turnsOpt) {
                if (!c) return;
                if (turnsOpt.has_value()) c->goldenAges.enterGoldenAge(*turnsOpt);
                else c->goldenAges.enterGoldenAge();
            };
        }
        if (!h.addCivFreeGreatPeople) {
            h.addCivFreeGreatPeople = [](Civ* c, int amt) {
                if (c) c->greatPeople.freeGreatPeople += amt;
            };
        }
        if (!h.addCivFreeTechs) {
            h.addCivFreeTechs = [](Civ* c, int amt) { if (c) c->tech.freeTechs += amt; };
        }
        if (!h.canCivResearchTech) {
            h.canCivResearchTech = [](const Civ* c, const std::string& techName) {
                return c && c->tech.canBeResearched(techName);
            };
        }
        if (!h.isTechResearched) {
            h.isTechResearched = [](const Civ* c, const std::string& techName) {
                return c && c->tech.isResearched(techName);
            };
        }
        if (!h.addCivTechnology) {
            h.addCivTechnology = [](Civ* c, const std::string& techName) {
                if (c) c->tech.addTechnology(techName);
            };
        }
        if (!h.getTechCost) {
            h.getTechCost = [](const Civ* c, const std::string& techName) {
                return c ? c->tech.costOfTech(techName) : 0;
            };
        }
        if (!h.addCivTechProgress) {
            h.addCivTechProgress = [](Civ* c, const std::string& techName, int scienceGain) {
                if (!c) return;
                c->tech.techsInProgress.insertOrAssign(
                    techName, c->tech.researchOfTech(techName) + scienceGain);
                c->tech.updateResearchProgress();
            };
        }
        if (!h.civGainStockpiledResource) {
            h.civGainStockpiledResource =
                [](Civ* c, const models::ruleset::tile::TileResource* r, int amt) {
                    if (c && r) c->gainStockpiledResource(*r, amt);
                };
        }
        if (!h.civGetGameResource) {
            h.civGetGameResource = [](const Civ* c, const models::stats::GameResource* r) {
                return (c && r) ? c->getGameResource(*r) : 0;
            };
        }
        if (!h.civAddGameResource) {
            h.civAddGameResource = [](Civ* c, const models::stats::GameResource* r, int amt) {
                if (c && r) c->addGameResource(*r, amt);
            };
        }
        if (!h.getSpeedStatCostModifier) {
            h.getSpeedStatCostModifier = [](const Civ* c, Stat stat) {
                if (!c || !c->gameInfo) return 1.0f;
                const auto& mods = c->gameInfo->speed.statCostModifiers();
                if (const auto* val = mods.getPtr(stat)) return *val;
                return 1.0f;
            };
        }
        if (!h.getSpeedModifier) {
            h.getSpeedModifier = [](const Civ* c) {
                return (c && c->gameInfo) ? c->gameInfo->speed.modifier : 1.0f;
            };
        }
        if (!h.addCivStats) {
            h.addCivStats = [](Civ* c, const models::stats::Stats& s) { if (c) c->addStats(s); };
        }
        if (!h.addCivStat) {
            h.addCivStat = [](Civ* c, Stat s, int amt) { if (c) c->addStat(s, amt); };
        }
        if (!h.getCivReligionState) {
            h.getCivReligionState = [](const Civ* c) {
                return c ? toTriggerReligionState(c->religionManager.religionState())
                         : models::ruleset::unique::TriggerReligionState::None;
            };
        }
        if (!h.civReligionDoesNotHaveBelief) {
            h.civReligionDoesNotHaveBelief = [](const Civ* c, const std::string& beliefName) {
                if (!c || !c->religionManager.religion) return true;
                return !c->religionManager.religion->hasBelief(beliefName);
            };
        }
        if (!h.chooseReligionBeliefs) {
            h.chooseReligionBeliefs =
                [](Civ* c, const std::vector<const models::ruleset::Belief*>& beliefs) {
                    if (c) c->religionManager.chooseBeliefs(beliefs);
                };
        }
        if (!h.getFaithForPantheon) {
            h.getFaithForPantheon = [](const Civ* c, int additionalCivs) {
                return c ? c->religionManager.faithForPantheon(additionalCivs) : 0;
            };
        }
        if (!h.hasGreatProphetEquivalent) {
            h.hasGreatProphetEquivalent = [](const Civ* c) {
                return c && c->religionManager.getGreatProphetEquivalent() != nullptr;
            };
        }
        if (!h.getFaithForNextGreatProphet) {
            h.getFaithForNextGreatProphet = [](const Civ* c) {
                return c ? c->religionManager.faithForNextGreatProphet() : 0;
            };
        }
        if (!h.getNumberOfBeliefsAvailable) {
            h.getNumberOfBeliefsAvailable =
                [](const Civ* c, models::ruleset::unique::TriggerBeliefType bt) {
                    return c ? c->religionManager.numberOfBeliefsAvailable(
                                   fromTriggerBeliefType(bt))
                             : 0;
                };
        }
        if (!h.addFreeBeliefs) {
            h.addFreeBeliefs = [](Civ* c, const std::string& beliefTypeName, int amt) {
                if (c) c->religionManager.freeBeliefs.add(beliefTypeName, amt);
            };
        }
        if (!h.hasEraSpyEarnedFor) {
            h.hasEraSpyEarnedFor = [](const Civ* c, const std::string& eraName) {
                return c && c->espionageManager.erasSpyEarnedFor.contains(eraName);
            };
        }
        if (!h.markEraSpyEarnedFor) {
            h.markEraSpyEarnedFor = [](Civ* c, const std::string& eraName) {
                if (c) c->espionageManager.erasSpyEarnedFor.insert(eraName);
            };
        }
        if (!h.addCivSpy) {
            h.addCivSpy = [](Civ* c) -> models::Spy* {
                return c ? &c->espionageManager.addSpy() : nullptr;
            };
        }
        if (!h.getCivSpies) {
            h.getCivSpies = [](const Civ* c) {
                std::vector<models::Spy*> out;
                if (!c) return out;
                for (const auto& s : c->espionageManager.spyList) if (s) out.push_back(s.get());
                return out;
            };
        }
        if (!h.addCivFreeStatBuildings) {
            h.addCivFreeStatBuildings = [](Civ* c, Stat s, int amt) {
                if (c) c->civConstructions.addFreeStatBuildings(s, amt);
            };
        }
        if (!h.addCivFreeBuildings) {
            h.addCivFreeBuildings = [](Civ* c, const models::ruleset::Building* b, int amt) {
                if (c && b) c->civConstructions.addFreeBuildings(*b, amt);
            };
        }
        if (!h.addDiplomaticModifierOrMeet) {
            h.addDiplomaticModifierOrMeet =
                [](Civ* otherCiv, Civ* civInfo, const std::string& modName, float amount) {
                    if (!otherCiv || !civInfo) return;
                    if (auto mod = civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(modName)) {
                        otherCiv->getDiplomacyManagerOrMeet(*civInfo).addModifier(*mod, amount);
                    }
                };
        }
        if (!h.addCityStateInfluenceOrMeet) {
            h.addCityStateInfluenceOrMeet = [](Civ* cityState, Civ* civInfo, float amount) {
                if (cityState && civInfo) {
                    cityState->getDiplomacyManagerOrMeet(*civInfo).addInfluence(amount);
                }
            };
        }
        if (!h.diplomacyHasFlagOrMeet) {
            h.diplomacyHasFlagOrMeet =
                [](Civ* otherCiv, Civ* civInfo, const std::string& flagName) {
                    if (!otherCiv || !civInfo) return false;
                    if (auto fl = civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(flagName)) {
                        return otherCiv->getDiplomacyManagerOrMeet(*civInfo).hasFlag(*fl);
                    }
                    return false;
                };
        }
        if (!h.diplomacySetFlagOrMeet) {
            h.diplomacySetFlagOrMeet =
                [](Civ* otherCiv, Civ* civInfo, const std::string& flagName, int turns) {
                    if (!otherCiv || !civInfo) return;
                    if (auto fl = civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(flagName)) {
                        otherCiv->getDiplomacyManagerOrMeet(*civInfo).setFlag(*fl, turns);
                    }
                };
        }
        if (!h.hostileTakeoverCityState) {
            h.hostileTakeoverCityState = [](Civ* victimCS, Civ* takingCiv) {
                if (victimCS && takingCiv) {
                    victimCS->cityStateFunctions.hostileTakeover(*takingCiv);
                }
            };
        }
        if (!h.getCityCiv) h.getCityCiv = [](const city::City* c) -> Civ* { return c ? c->civ : nullptr; };
        if (!h.getTileOwner) {
            h.getTileOwner = [](const map::tile::Tile* t) -> Civ* {
                return t ? t->getOwner() : nullptr;
            };
        }
        if (!h.isTileExplored) {
            h.isTileExplored = [](const map::tile::Tile* t, const Civ* c) {
                return t && c && t->isExplored(*c);
            };
        }
        if (!h.setTileExplored) {
            h.setTileExplored = [](map::tile::Tile* t, Civ* c, bool explored) {
                if (t && c) t->setExplored(*c, explored);
            };
        }
        if (!h.tileMatchesFilter) {
            h.tileMatchesFilter = [](const map::tile::Tile* t, const std::string& f, const Civ* c) {
                return t && t->matchesFilter(f, c);
            };
        }
        if (!h.getUnitCiv) {
            h.getUnitCiv = [](const map::mapunit::MapUnit* u) -> Civ* { return u ? u->civ : nullptr; };
        }
        if (!h.getRulesetEvent) {
            h.getRulesetEvent = [](const models::ruleset::Ruleset* rs,
                                   const std::string& name) -> const models::ruleset::Event* {
                return rs ? rs->events.getPtr(name) : nullptr;
            };
        }
        if (!h.getRulesetPolicy) {
            h.getRulesetPolicy = [](const models::ruleset::Ruleset* rs,
                                    const std::string& name) -> const models::ruleset::Policy* {
                if (!rs) return nullptr;
                const auto* p = rs->policies.getPtr(name);
                return (p != nullptr && *p != nullptr) ? p->get() : nullptr;
            };
        }
        if (!h.getRulesetBelief) {
            h.getRulesetBelief = [](const models::ruleset::Ruleset* rs,
                                    const std::string& name) -> const models::ruleset::Belief* {
                return rs ? rs->beliefs.getPtr(name) : nullptr;
            };
        }
        if (!h.hasRulesetTechnology) {
            h.hasRulesetTechnology = [](const models::ruleset::Ruleset* rs,
                                        const std::string& techName) {
                return rs != nullptr && rs->technologies.contains(techName);
            };
        }
        if (!h.getRulesetTileResource) {
            h.getRulesetTileResource =
                [](const models::ruleset::Ruleset* rs,
                   const std::string& name) -> const models::ruleset::tile::TileResource* {
                return rs ? rs->tileResources.getPtr(name) : nullptr;
            };
        }
        if (!h.getRulesetGameResource) {
            h.getRulesetGameResource =
                [](const models::ruleset::Ruleset* rs,
                   const std::string& name) -> const models::stats::GameResource* {
                return rs ? rs->getGameResource(name) : nullptr;
            };
        }
        if (!h.hasRulesetPromotion) {
            h.hasRulesetPromotion = [](const models::ruleset::Ruleset* rs,
                                       const std::string& promotionName) {
                return rs != nullptr && rs->unitPromotions.contains(promotionName);
            };
        }
        if (!h.getRulesetUnitNameGroups) {
            h.getRulesetUnitNameGroups =
                [](const models::ruleset::Ruleset* rs)
                -> std::vector<const models::ruleset::unit::UnitNameGroup*> {
                std::vector<const models::ruleset::unit::UnitNameGroup*> out;
                if (rs) {
                    for (const auto& [k, g] : rs->unitNameGroups) {
                        (void)k;
                        out.push_back(&g);
                    }
                }
                return out;
            };
        }
        if (!h.getBaseUnitName) {
            h.getBaseUnitName = [](const models::ruleset::unit::BaseUnit* u) -> std::string {
                return u ? u->name : std::string{};
            };
        }
        if (!h.isBaseUnitCityFounder) {
            h.isBaseUnitCityFounder = [](const models::ruleset::unit::BaseUnit* u) {
                return u != nullptr && u->isCityFounder();
            };
        }
        if (!h.getPolicyName) {
            h.getPolicyName = [](const models::ruleset::Policy* p) -> std::string {
                return p ? p->name : std::string{};
            };
        }
        if (!h.getTechName) {
            h.getTechName = [](const models::ruleset::tech::Technology* t) -> std::string {
                return t ? t->name : std::string{};
            };
        }
        if (!h.techEraMatchesFilter) {
            h.techEraMatchesFilter =
                [](const models::ruleset::tech::Technology* t,
                   const models::ruleset::Ruleset* rs,
                   const std::string& eraFilter,
                   const GameContext& state) {
                if (!t || !rs) return false;
                const auto* era = t->era(*rs);
                return era != nullptr && era->matchesFilter(eraFilter, state, true);
            };
        }
        if (!h.isTileResourceStockpiled) {
            h.isTileResourceStockpiled = [](const models::ruleset::tile::TileResource* r) {
                return r != nullptr && r->isStockpiled();
            };
        }
        if (!h.isGameResourceStockpiled) {
            h.isGameResourceStockpiled = [](const models::stats::GameResource* r) {
                if (!r) return false;
                if (!r->isTileResource()) return true;
                return static_cast<const models::ruleset::tile::TileResource*>(r)->isStockpiled();
            };
        }
        if (!h.tileResourceMatchesFilter) {
            h.tileResourceMatchesFilter =
                [](const models::ruleset::tile::TileResource* r, const std::string& filter) {
                return r != nullptr && r->matchesFilter(filter, nullptr);
            };
        }
        if (!h.getTileResourceTerrainsCanBeFoundOn) {
            h.getTileResourceTerrainsCanBeFoundOn =
                [](const models::ruleset::tile::TileResource* r) -> std::vector<std::string> {
                return r ? r->terrainsCanBeFoundOn : std::vector<std::string>{};
            };
        }
        if (!h.tileImprovementMatchesFilter) {
            h.tileImprovementMatchesFilter =
                [](const models::ruleset::tile::TileImprovement* imp, const std::string& filter) {
                return imp != nullptr && imp->matchesFilter(filter, nullptr);
            };
        }
        if (!h.getPromotionUnitTypes) {
            h.getPromotionUnitTypes =
                [](const models::ruleset::unit::Promotion* p) -> std::vector<std::string> {
                return p ? p->unitTypes : std::vector<std::string>{};
            };
        }
        if (!h.getBuildingName) {
            h.getBuildingName = [](const models::ruleset::Building* b) -> std::string {
                return b ? b->name : std::string{};
            };
        }
        if (!h.buildingMatchesFilter) {
            h.buildingMatchesFilter = [](const models::ruleset::Building* b,
                                         const std::string& filter,
                                         const GameContext& state) {
                return b != nullptr && b->matchesFilter(filter, &state);
            };
        }
        if (!h.isBuildingSellable) {
            h.isBuildingSellable = [](const models::ruleset::Building* b) {
                return b != nullptr && b->isSellable();
            };
        }
        if (!h.getTerrainName) {
            h.getTerrainName = [](const models::ruleset::tile::Terrain* t) -> std::string {
                return t ? t->name : std::string{};
            };
        }
        if (!h.terrainOccursOn) {
            h.terrainOccursOn = [](const models::ruleset::tile::Terrain* t,
                                   const std::string& terrainName) {
                return t != nullptr &&
                       std::find(t->occursOn.begin(), t->occursOn.end(), terrainName) !=
                           t->occursOn.end();
            };
        }
        if (!h.getUnitNameGroupName) {
            h.getUnitNameGroupName =
                [](const models::ruleset::unit::UnitNameGroup* g) -> std::string {
                return g ? g->name : std::string{};
            };
        }
        if (!h.unitNameGroupHasTagUnique) {
            h.unitNameGroupHasTagUnique = [](const models::ruleset::unit::UnitNameGroup* g,
                                             const std::string& tag,
                                             const GameContext& state) {
                return g != nullptr && g->hasTagUnique(tag, state);
            };
        }
        if (!h.getUnitNameGroupMatchingUniques) {
            h.getUnitNameGroupMatchingUniques =
                [](const models::ruleset::unit::UnitNameGroup* g,
                   UniqueType ut,
                   const GameContext& state) -> std::vector<Unique> {
                std::vector<Unique> out;
                if (g) {
                    for (const Unique* u : g->getMatchingUniques(ut, state)) {
                        if (u != nullptr) out.push_back(*u);
                    }
                }
                return out;
            };
        }
        if (!h.getUnitNameGroupNames) {
            h.getUnitNameGroupNames =
                [](const models::ruleset::unit::UnitNameGroup* g) -> std::vector<std::string> {
                return g ? g->unitNames : std::vector<std::string>{};
            };
        }
        if (!h.getUnitNameGroupUniqueObjects) {
            h.getUnitNameGroupUniqueObjects =
                [](const models::ruleset::unit::UnitNameGroup* g) -> std::vector<Unique> {
                return g ? g->uniqueObjects() : std::vector<Unique>{};
            };
        }
        if (!h.getEventName) {
            h.getEventName = [](const models::ruleset::Event* e) -> std::string {
                return e ? e->name : std::string{};
            };
        }
        if (!h.getEventPresentation) {
            h.getEventPresentation =
                [](const models::ruleset::Event* e) -> models::ruleset::unique::TriggerEventPresentation {
                using P = models::ruleset::Event::Presentation;
                using TP = models::ruleset::unique::TriggerEventPresentation;
                if (!e) return TP::None;
                switch (e->presentation) {
                    case P::None: return TP::None;
                    case P::Alert: return TP::Alert;
                    case P::Floating: return TP::Floating;
                }
                return TP::None;
            };
        }
        if (!h.getEventMatchingChoices) {
            h.getEventMatchingChoices =
                [](const models::ruleset::Event* e,
                   const GameContext& ctx) -> std::optional<std::vector<const models::ruleset::EventChoice*>> {
                return e ? e->getMatchingChoices(ctx) : std::nullopt;
            };
        }
        if (!h.getEventChoiceWeightForAiDecision) {
            h.getEventChoiceWeightForAiDecision =
                [](const models::ruleset::EventChoice* c, const GameContext& ctx) -> float {
                return c ? c->getWeightForAiDecision(ctx) : 1.0f;
            };
        }
        if (!h.addCompletedTutorialTask) {
            h.addCompletedTutorialTask = [](const std::string& tutorialTask) {
                if (UncivGame::isCurrentInitialized()) {
                    UncivGame::current().settings.addCompletedTutorialTask(tutorialTask);
                }
            };
        }
        if (!h.hasSound) {
            h.hasSound = [](const models::UncivSound& sound) {
                return ui::audio::SoundPlayer::get(sound).has_value();
            };
        }
        if (!h.playSound) {
            h.playSound = [](const models::UncivSound& sound) {
                ui::audio::SoundPlayer::play(sound);
            };
        }
        if (!h.chooseMusicTrack) {
            h.chooseMusicTrack = [](const std::string& prefix,
                                    const std::vector<std::string>& suffixes,
                                    const gdx::OrderedSet<models::ruleset::unique::TriggerMusicTrackChooserFlag>& flags) {
                ui::audio::MusicTrackChooserFlagSet chooserFlags;
                for (const auto flag : flags) {
                    switch (flag) {
                        case models::ruleset::unique::TriggerMusicTrackChooserFlag::PrefixMustMatch:
                            chooserFlags = chooserFlags | ui::audio::MusicTrackChooserFlags::PrefixMustMatch;
                            break;
                        case models::ruleset::unique::TriggerMusicTrackChooserFlag::SuffixMustMatch:
                            chooserFlags = chooserFlags | ui::audio::MusicTrackChooserFlags::SuffixMustMatch;
                            break;
                        case models::ruleset::unique::TriggerMusicTrackChooserFlag::SlowFade:
                            chooserFlags = chooserFlags | ui::audio::MusicTrackChooserFlags::SlowFade;
                            break;
                        case models::ruleset::unique::TriggerMusicTrackChooserFlag::PlaySingle:
                            chooserFlags = chooserFlags | ui::audio::MusicTrackChooserFlags::PlaySingle;
                            break;
                        case models::ruleset::unique::TriggerMusicTrackChooserFlag::PlayDefaultFile:
                            chooserFlags = chooserFlags | ui::audio::MusicTrackChooserFlags::PlayDefaultFile;
                            break;
                    }
                }
                if (UncivGame::isCurrentInitialized()) {
                    if (auto* g = UncivGame::currentOrNull();
                        g != nullptr && g->musicController != nullptr) {
                        g->musicController->chooseTrack(prefix, suffixes, chooserFlags);
                    }
                }
            };
        }
        if (!h.triggerNotificationEffectBeforeCause) {
            h.triggerNotificationEffectBeforeCause = []() {
                return models::translations::Translations::current()
                    .triggerNotificationEffectBeforeCause(
                        models::translations::TranslationCache::language());
            };
        }
        if (!h.chooseGreatPersonForAI) {
            h.chooseGreatPersonForAI = [](Civ* civ) {
                if (civ != nullptr) {
                    automation::civilization::NextTurnAutomation::chooseGreatPerson(*civ);
                }
            };
        }
        models::ruleset::unique::UniqueTriggerActivation::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::unique::UniqueTriggerExecutors::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ* c) { return c ? c->gameInfo : nullptr; };
        if (!h.getCivilizations) {
            h.getCivilizations = [](const GameInfo* gi) {
                return gi ? gi->getCivilizationPointers() : std::vector<Civ*>{};
            };
        }
        if (!h.isMajorCiv) h.isMajorCiv = [](const Civ* c) { return c && c->isMajorCiv; };
        if (!h.getKnownCivs) {
            h.getKnownCivs = [](const Civ* c) { return c ? c->getKnownCivs() : std::vector<Civ*>{}; };
        }
        if (!h.knowsCiv) h.knowsCiv = [](const Civ* a, const Civ* b) { return a && b && a->knows(*b); };
        if (!h.getCivName) h.getCivName = [](const Civ* c) { return c ? c->civName : std::string{}; };
        if (!h.addNotification) {
            h.addNotification =
                [](Civ* c, const std::string& text,
                   const std::vector<models::ruleset::unique::TriggerNotificationAction>& actions,
                   models::ruleset::unique::TriggerNotificationCategory cat,
                   const std::vector<std::string>& icons) {
                if (!c) return;
                c->addNotification(
                    text,
                    convertTriggerActions(actions),
                    civilization::NotificationCategoryUtil::fromTriggerCategory(cat),
                    icons);
            };
        }
        models::ruleset::unique::UniqueTriggerExecutors::setRuntimeHooks(std::move(h));
    }

    // 9. Ruleset object hooks (Building, BaseUnit, BaseUnitCost, IConstruction, PerpetualConstruction,
    //    EventChoice, RuinReward, Victory/Milestone, Era, Technology, TileImprovement, TileResource)
    {
        auto h = models::ruleset::Building::getRuntimeHooks();
        if (!h.getGameInfoParameters) h.getGameInfoParameters = [](const GameInfo& gi) { return &gi.gameParameters; };
        if (!h.isWonderObsoleteInStartingEra) {
            h.isWonderObsoleteInStartingEra = [](const GameInfo& gi, const std::string& bName) {
                const auto* era = gi.ruleset.eras.getPtr(gi.gameParameters.startingEra);
                if (!era) return false;
                return std::find(era->startingObsoleteWonders.begin(),
                                 era->startingObsoleteWonders.end(),
                                 bName) != era->startingObsoleteWonders.end();
            };
        }
        if (!h.isUnavailableBySettingsCached) {
            h.isUnavailableBySettingsCached =
                [](const GameInfo& gi, const models::ruleset::INonPerpetualConstruction& c) {
                    return gi.isUnavailableBySettingsCached(c);
                };
        }
        if (!h.getInternationalProjectCost) {
            h.getInternationalProjectCost =
                [](const GameInfo& gi, const std::string& name) -> std::optional<int> {
                    if (const auto* p = gi.getInternationalProject(std::string_view(name))) return p->getCost();
                    return std::nullopt;
                };
        }
        if (!h.isInternationalProjectCompletedAndClaimed) {
            h.isInternationalProjectCompletedAndClaimed =
                [](const GameInfo& gi, const std::string& name) {
                    const auto* p = gi.getInternationalProject(std::string_view(name));
                    return p != nullptr && p->isConstructed() && p->isClaimed;
                };
        }
        if (!h.getGameInfoSpeedProductionCostModifier) {
            h.getGameInfoSpeedProductionCostModifier = [](const GameInfo& gi) {
                return gi.speed.productionCostModifier;
            };
        }
        if (!h.getGameInfoAiWonderCostModifier) {
            h.getGameInfoAiWonderCostModifier = [](const GameInfo& gi) {
                return gi.getDifficulty().aiWonderCostModifier;
            };
        }
        if (!h.getGameInfoAiBuildingCostModifier) {
            h.getGameInfoAiBuildingCostModifier = [](const GameInfo& gi) {
                return gi.getDifficulty().aiBuildingCostModifier;
            };
        }
        if (!h.getGameInfoCities) {
            h.getGameInfoCities = [](const GameInfo& gi) {
                std::vector<const city::City*> out;
                for (auto* c : gi.getCities()) out.push_back(c);
                return out;
            };
        }
        if (!h.gameInfoSpaceResourcesContains) {
            h.gameInfoSpaceResourcesContains = [](const GameInfo& gi, const std::string& r) {
                return gi.spaceResources.contains(r);
            };
        }
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) -> const GameInfo* { return c.gameInfo; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivBuiltItemsWithIncreasingCost) {
            h.getCivBuiltItemsWithIncreasingCost = [](const Civ& c, const std::string& name) {
                return c.civConstructions.builtItemsWithIncreasingCost.get(name);
            };
        }
        if (!h.getCivBoughtItemsWithIncreasingPrice) {
            h.getCivBoughtItemsWithIncreasingPrice = [](const Civ& c, const std::string& name) {
                return c.civConstructions.boughtItemsWithIncreasingPrice.get(name);
            };
        }
        if (!h.countCivConstructedObjects) {
            h.countCivConstructedObjects = [](const Civ& civ,
                                              const models::ruleset::Building& b,
                                              const city::City& city,
                                              const std::vector<std::string>& queue) {
                return civ.civConstructions.countConstructedObjects(b, &city, &queue);
            };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.getCivDifficultyBuildingCostModifier) {
            h.getCivDifficultyBuildingCostModifier = [](const Civ& c) {
                return c.getDifficulty().buildingCostModifier;
            };
        }
        if (!h.civMatchesFilter) {
            h.civMatchesFilter = [](const Civ& c, std::string_view f, const GameContext& s) {
                return c.matchesFilter(f, s);
            };
        }
        if (!h.civHasUniqueBuildingReplacing) {
            h.civHasUniqueBuildingReplacing = [](const Civ& c, const std::string& bName) {
                for (const auto* b : c.cache.uniqueBuildings) {
                    if (b != nullptr && b->replaces.has_value() && *b->replaces == bName) return true;
                }
                return false;
            };
        }
        if (!h.civIsTechResearched) {
            h.civIsTechResearched = [](const Civ& c, std::string_view tech) {
                return c.tech.isResearched(std::string(tech));
            };
        }
        if (!h.civHasUnique) {
            h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        }
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut, const GameContext& s) {
                return c.getMatchingUniques(ut, s);
            };
        }
        if (!h.getCivEquivalentBuildingName) {
            h.getCivEquivalentBuildingName = [](const Civ& c, const std::string& bName) {
                return c.getEquivalentBuilding(bName).name;
            };
        }
        if (!h.getCivEquivalentTileImprovement) {
            h.getCivEquivalentTileImprovement =
                [](const Civ& c, const models::ruleset::tile::TileImprovement& imp) {
                    return &c.getEquivalentTileImprovement(imp);
                };
        }
        if (!h.addCivSpaceshipPart) {
            h.addCivSpaceshipPart = [](Civ& c, const std::string& partName, int amt) {
                c.victoryManager.currentsSpaceshipParts.add(partName, amt);
            };
        }
        if (!h.civHasFreeBuilding) {
            h.civHasFreeBuilding = [](const Civ& c, const city::City& city,
                                      const models::ruleset::Building& b) {
                return c.civConstructions.hasFreeBuilding(city, b);
            };
        }
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.tileMatchesTerrainFilter) {
            h.tileMatchesTerrainFilter = [](const map::tile::Tile& t, std::string_view f, const Civ* c) {
                return t.matchesTerrainFilter(f, c);
            };
        }
        if (!h.tileMatchesFilter) {
            h.tileMatchesFilter = [](const map::tile::Tile& t, std::string_view f, const Civ* c) {
                return t.matchesFilter(f, c);
            };
        }
        if (!h.tileIsAdjacentTo) {
            h.tileIsAdjacentTo = [](const map::tile::Tile& t, std::string_view f, const Civ* c) {
                return t.isAdjacentTo(f, c);
            };
        }
        if (!h.getTileOwner) {
            h.getTileOwner = [](const map::tile::Tile& t) -> const Civ* { return t.getOwner(); };
        }
        if (!h.tileCanBuildImprovement) {
            h.tileCanBuildImprovement = [](const map::tile::Tile& t,
                                           const models::ruleset::tile::TileImprovement& imp,
                                           const GameContext& ctx) {
                return const_cast<map::tile::Tile&>(t)
                    .improvementFunctions.canBuildImprovement(imp, ctx);
            };
        }
        if (!h.getTileNearbyResourceInfo) {
            h.getTileNearbyResourceInfo =
                [](const map::tile::Tile& t) -> std::optional<models::ruleset::Building::TileNearbyResourceInfo> {
                const auto* res = t.getTileResource();
                if (!res) return std::nullopt;
                const auto* imp = t.getUnpillagedTileImprovement();
                models::ruleset::Building::TileNearbyResourceInfo info;
                info.resourceName = res->name;
                info.resourceType = res->resourceType;
                info.hasUnpillagedImprovement = (imp != nullptr);
                info.isCityCenter = t.isCityCenter();
                info.isGreatImprovement = (imp != nullptr && imp->isGreatImprovement());
                info.resourceImprovedByImprovement = (imp != nullptr && res->isImprovedBy(*imp));
                info.owner = t.getOwner();
                return info;
            };
        }
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        models::ruleset::Building::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::unit::BaseUnit::getRuntimeHooks();
        if (!h.isGameInfoNuclearWeaponsEnabled) {
            h.isGameInfoNuclearWeaponsEnabled = [](const GameInfo& gi) {
                return gi.gameParameters.nuclearWeaponsEnabled;
            };
        }
        if (!h.isUnavailableBySettingsCached) {
            h.isUnavailableBySettingsCached =
                [](const Civ& civ, const models::ruleset::unit::BaseUnit& u) {
                    return civ.gameInfo && civ.gameInfo->isUnavailableBySettingsCached(u);
                };
        }
        if (!h.isCivGodMode) {
            h.isCivGodMode = [](const Civ& c) { return c.gameInfo && c.gameInfo->gameParameters.godMode; };
        }
        if (!h.getCivRuleset) {
            h.getCivRuleset = [](const Civ& c) -> const models::ruleset::Ruleset* {
                return c.gameInfo ? &c.gameInfo->ruleset : nullptr;
            };
        }
        if (!h.getCityCivMutable) h.getCityCivMutable = [](city::City& c) { return c.civ; };
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) -> const Civ* { return c.civ; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.isCivTechResearched) {
            h.isCivTechResearched = [](const Civ& c, const std::string& t) {
                return c.tech.isResearched(t);
            };
        }
        if (!h.civMatchesFilter) {
            h.civMatchesFilter = [](const Civ& c, std::string_view f, const GameContext& s) {
                return c.matchesFilter(f, s);
            };
        }
        if (!h.getCivUniqueUnits) {
            h.getCivUniqueUnits = [](const Civ& c) {
                return std::vector<const models::ruleset::unit::BaseUnit*>(
                    c.cache.uniqueUnits.begin(), c.cache.uniqueUnits.end());
            };
        }
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivOneCityChallenger) {
            h.isCivOneCityChallenger = [](const Civ& c) { return c.isOneCityChallenger(); };
        }
        if (!h.isCivBarbarian) h.isCivBarbarian = [](const Civ& c) { return c.isBarbarian; };
        if (!h.countConstructedObjects) {
            h.countConstructedObjects = [](const Civ& c, const models::ruleset::unit::BaseUnit& u,
                                           const city::City* city,
                                           const std::vector<std::string>* ownQueue) {
                return c.civConstructions.countConstructedObjects(u, city, ownQueue);
            };
        }
        if (!h.getCivResourcesByName) {
            h.getCivResourcesByName = [](const Civ& c) { return c.getCivResourcesByName(); };
        }
        if (!h.getCivResourceAmount) {
            h.getCivResourceAmount = [](const Civ& c, const std::string& name) {
                return c.getResourceAmount(name);
            };
        }
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut, const GameContext& s) {
                return c.getMatchingUniques(ut, s);
            };
        }
        if (!h.getCivEquivalentBuildingName) {
            h.getCivEquivalentBuildingName = [](const Civ& c, const std::string& name) {
                return c.getEquivalentBuilding(name).name;
            };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.createMapUnit) {
            h.createMapUnit = [](const models::ruleset::unit::BaseUnit& u, Civ& civ,
                                 std::optional<int> unitId) {
                return createMapUnitForCiv(u, civ, unitId);
            };
        }
        if (!h.addUnitToCity) {
            h.addUnitToCity = [](const models::ruleset::unit::BaseUnit& u, Civ& civ,
                                 city::City& city) {
                return civ.units.addUnit(u, &city);
            };
        }
        if (!h.canUnitEnterTile) {
            h.canUnitEnterTile = [](const models::ruleset::unit::BaseUnit& baseUnit,
                                    const city::City& city) {
                auto bh = models::ruleset::unit::BaseUnit::getRuntimeHooks();
                if (bh.createMapUnit && bh.canMapUnitMoveToCityCenter && city.civ != nullptr) {
                    const auto fakeUnit = bh.createMapUnit(
                        baseUnit, *city.civ, models::ruleset::unit::BaseUnit::NO_ID);
                    if (fakeUnit != nullptr) {
                        return bh.canMapUnitMoveToCityCenter(*fakeUnit, city);
                    }
                }
                return true;
            };
        }
        if (!h.getSubCategory) {
            h.getSubCategory = [](const models::ruleset::Ruleset& rs,
                                  const models::ruleset::unit::BaseUnit& baseUnit)
                -> models::ruleset::unit::BaseUnitSubCategory {
                if (baseUnit.requiredTech.has_value()) {
                    const auto* ptr = rs.technologies.getPtr(*baseUnit.requiredTech);
                    if (ptr != nullptr && *ptr != nullptr) {
                        if (const auto* era = (*ptr)->era(rs); era != nullptr) {
                            return models::ruleset::unit::BaseUnitSubCategory{era->eraNumber, era->name};
                        }
                    }
                }
                if (baseUnit.hasUnique(UniqueType::ReligiousUnit)) {
                    return models::ruleset::unit::BaseUnitSubCategory{1001, "Religious"};
                }
                const auto onlyAvail =
                    baseUnit.getMatchingUniques(UniqueType::OnlyAvailable,
                                                GameContext::ignoreConditionalsContext());
                if (!onlyAvail.empty() && onlyAvail.front() != nullptr &&
                    onlyAvail.front()->hasModifier(UniqueType::ConditionalReligionEnabled)) {
                    return models::ruleset::unit::BaseUnitSubCategory{1001, "Religious"};
                }
                if (baseUnit.isGreatPerson()) {
                    return models::ruleset::unit::BaseUnitSubCategory{1000, "Great People"};
                }
                const bool limited =
                    baseUnit.hasUnique(UniqueType::Unavailable,
                                       GameContext::ignoreConditionalsContext()) ||
                    baseUnit.hasUnique(UniqueType::OnlyAvailable,
                                       GameContext::ignoreConditionalsContext());
                if (limited || baseUnit.hasUnique(UniqueType::IndicatesCapital)) {
                    return models::ruleset::unit::BaseUnitSubCategory{2000, "Other"};
                }
                if (!rs.eras.empty()) {
                    const auto& firstEra = rs.eras.begin()->second;
                    return models::ruleset::unit::BaseUnitSubCategory{firstEra.eraNumber, firstEra.name};
                }
                return models::ruleset::unit::BaseUnitSubCategory{0, ""};
            };
        }
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        if (!h.getGameSettings) {
            h.getGameSettings = []() -> const models::metadata::GameSettings* {
                return UncivGame::isCurrentInitialized() ? &UncivGame::current().settings
                                                        : nullptr;
            };
        }
        models::ruleset::unit::BaseUnit::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::unit::BaseUnitCost::getRuntimeHooks();
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivCityCount) {
            h.getCivCityCount = [](const Civ& c) { return static_cast<int>(c.cities.size()); };
        }
        if (!h.getCivBuiltItemsWithIncreasingCost) {
            h.getCivBuiltItemsWithIncreasingCost = [](const Civ& c, const std::string& name) {
                return c.civConstructions.builtItemsWithIncreasingCost.get(name);
            };
        }
        if (!h.getCivBoughtItemsWithIncreasingPrice) {
            h.getCivBoughtItemsWithIncreasingPrice = [](const Civ& c, const std::string& name) {
                return c.civConstructions.boughtItemsWithIncreasingPrice.get(name);
            };
        }
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.getCivDifficultyUnitCostModifier) {
            h.getCivDifficultyUnitCostModifier = [](const Civ& c) {
                return c.getDifficulty().unitCostModifier;
            };
        }
        if (!h.getGameInfoAiUnitCostModifier) {
            h.getGameInfoAiUnitCostModifier = [](const Civ& c) {
                return c.gameInfo ? c.gameInfo->getDifficulty().aiUnitCostModifier : 1.0f;
            };
        }
        if (!h.getCivSpeedProductionCostModifier) {
            h.getCivSpeedProductionCostModifier = [](const Civ& c) {
                return c.gameInfo ? c.gameInfo->speed.productionCostModifier : 1.0f;
            };
        }
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) -> const Civ* { return c.civ; };
        if (!h.getCityEraBaseUnitBuyCost) {
            h.getCityEraBaseUnitBuyCost = [](const city::City& c) -> int {
                return c.civ ? c.civ->getEra().baseUnitBuyCost : 200;
            };
        }
        models::ruleset::unit::BaseUnitCost::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::IConstruction::getRuntimeHooks();
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) -> const Civ* { return c.civ; };
        if (!h.getGameInfoSpeedModifier) {
            h.getGameInfoSpeedModifier = [](const GameInfo& gi) { return gi.speed.modifier; };
        }
        if (!h.getCityEraBaseUnitBuyCost) {
            h.getCityEraBaseUnitBuyCost = [](const city::City& c) -> int {
                return c.civ ? c.civ->getEra().baseUnitBuyCost : 200;
            };
        }
        models::ruleset::IConstruction::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::PerpetualConstruction::getRuntimeHooks();
        if (!h.getCityCivMatchingUniques) {
            h.getCityCivMatchingUniques = [](const city::City& c, UniqueType ut, const GameContext& ctx) {
                return c.civ ? c.civ->getMatchingUniques(ut, ctx)
                             : std::vector<const Unique*>{};
            };
        }
        models::ruleset::PerpetualConstruction::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::EventChoice::getRuntimeHooks();
        if (!h.triggerUnique) {
            h.triggerUnique = [](const Unique& u, Civ& civ, map::mapunit::MapUnit* unit) {
                return models::ruleset::unique::UniqueTriggerActivation::triggerUnique(
                    u, &civ, nullptr, unit);
            };
        }
        models::ruleset::EventChoice::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::RuinReward::getRuntimeHooks();
        if (!h.getGameInfoDifficulty) {
            h.getGameInfoDifficulty = [](const GameInfo& gi) { return gi.difficulty; };
        }
        models::ruleset::RuinReward::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::tech::Era::getRuntimeHooks();
        if (!h.getCurrentGameInfo) {
            h.getCurrentGameInfo = []() -> const GameInfo* {
                auto gi = UncivGame::getGameInfoOrNull();
                return gi.get();
            };
        }
        if (!h.getGameInfoStartingEra) {
            h.getGameInfoStartingEra = [](const GameInfo& gi) { return gi.gameParameters.startingEra; };
        }
        if (!h.getGameInfoRuleset) {
            h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        }
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        models::ruleset::tech::Era::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::tech::Technology::getRuntimeHooks();
        if (!h.getGameInfoRuleset) {
            h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        }
        models::ruleset::tech::Technology::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::tile::TileImprovement::getRuntimeHooks();
        if (!h.getCivImprovementBuildLengthModifier) {
            h.getCivImprovementBuildLengthModifier = [](const Civ& c) {
                return c.gameInfo ? c.gameInfo->speed.improvementBuildLengthModifier : 1.0f;
            };
        }
        if (!h.getGameInfoSpeedModifier) {
            h.getGameInfoSpeedModifier = [](const GameInfo& gi) { return gi.speed.modifier; };
        }
        models::ruleset::tile::TileImprovement::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::tile::TileResource::getRuntimeHooks();
        if (!h.getCivRulesetTileImprovement) {
            h.getCivRulesetTileImprovement = [](const Civ& c, std::string_view impName)
                -> const models::ruleset::tile::TileImprovement* {
                return c.gameInfo ? c.gameInfo->ruleset.tileImprovements.getPtr(std::string(impName))
                                  : nullptr;
            };
        }
        models::ruleset::tile::TileResource::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::Milestone::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) -> const GameInfo* { return c.gameInfo; };
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) {
                std::vector<const Civ*> out;
                for (const auto& c : gi.civilizations) if (c) out.push_back(c.get());
                return out;
            };
        }
        if (!h.getGameInfoAliveMajorCivs) {
            h.getGameInfoAliveMajorCivs = [](const GameInfo& gi) {
                const auto alive = gi.getAliveMajorCivs();
                return std::vector<const Civ*>(alive.begin(), alive.end());
            };
        }
        if (!h.getGameInfoCities) {
            h.getGameInfoCities = [](const GameInfo& gi) {
                const auto cities = gi.getCities();
                return std::vector<const city::City*>(cities.begin(), cities.end());
            };
        }
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.getGameInfoMaxTurns) {
            h.getGameInfoMaxTurns = [](const GameInfo& gi) { return gi.gameParameters.maxTurns; };
        }
        if (!h.isGameInfoReligionEnabled) {
            h.isGameInfoReligionEnabled = [](const GameInfo& gi) { return gi.isReligionEnabled(); };
        }
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivAlive) h.isCivAlive = [](const Civ& c) { return c.isAlive(); };
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.shouldCivHideCivCount) {
            h.shouldCivHideCivCount = [](const Civ& c) { return c.shouldHideCivCount(); };
        }
        if (!h.civKnows) h.civKnows = [](const Civ& a, const Civ& b) { return a.knows(b); };
        if (!h.civHasExploredTile) {
            h.civHasExploredTile = [](const Civ& c, const map::tile::Tile& t) {
                return c.hasExplored(t);
            };
        }
        if (!h.getCivCities) {
            h.getCivCities = [](const Civ& c) {
                std::vector<const city::City*> out;
                for (const auto& ct : c.cities) if (ct) out.push_back(ct.get());
                return out;
            };
        }
        if (!h.getCivCurrentSpaceshipParts) {
            h.getCivCurrentSpaceshipParts = [](const Civ& c) {
                return c.victoryManager.currentsSpaceshipParts;
            };
        }
        if (!h.hasCivEverWonDiplomaticVote) {
            h.hasCivEverWonDiplomaticVote = [](const Civ& c) {
                return c.victoryManager.hasEverWonDiplomaticVote;
            };
        }
        if (!h.getCivCompletedPolicyBranchesCount) {
            h.getCivCompletedPolicyBranchesCount = [](const Civ& c) {
                return c.getCompletedPolicyBranchesCount();
            };
        }
        if (!h.isPolicyAdoptedByCiv) {
            h.isPolicyAdoptedByCiv = [](const Civ& c, const std::string& pName) {
                return c.policies.isAdopted(pName);
            };
        }
        if (!h.calculateCivTotalScore) {
            h.calculateCivTotalScore = [](const Civ& c) {
                return static_cast<int>(c.calculateTotalScore());
            };
        }
        if (!h.getCivReligion) {
            h.getCivReligion = [](const Civ& c) -> const models::Religion* {
                return c.religionManager.religion;
            };
        }
        if (!h.isMajorityReligionForCiv) {
            h.isMajorityReligionForCiv = [](const Civ& c, const models::Religion& rel) {
                return c.religionManager.isMajorityReligionForCiv(rel);
            };
        }
        if (!h.isBuildingResearched) {
            h.isBuildingResearched = [](const Civ& c, const models::ruleset::Building& b) {
                return c.tech.isResearched(b);
            };
        }
        if (!h.isUnitResearched) {
            h.isUnitResearched = [](const Civ& c, const models::ruleset::unit::BaseUnit& u) {
                return c.tech.isResearched(u);
            };
        }
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) -> const Civ* { return c.civ; };
        if (!h.getCityFoundingCiv) {
            h.getCityFoundingCiv = [](const city::City& c) -> const Civ* {
                return c.getFoundingCivObject();
            };
        }
        if (!h.isCityOriginalCapital) {
            h.isCityOriginalCapital = [](const city::City& c) { return c.isOriginalCapital; };
        }
        if (!h.isBuildingBuiltInCity) {
            h.isBuildingBuiltInCity = [](const city::City& c, const std::string& buildingName) {
                return c.cityConstructions.isBuilt(buildingName);
            };
        }
        if (!h.createTextButton) {
            h.createTextButton = [](const std::string& t, bool hideIcons) -> std::shared_ptr<gdx::TextButton> {
                return std::make_shared<gdx::TextButton>(models::translations::tr(t, hideIcons));
            };
        }
        models::ruleset::Milestone::setRuntimeHooks(std::move(h));
    }

    // 10. Models hooks (Religion, InternationalProject, Spy)
    {
        auto h = models::Religion::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoCivilization) {
            h.getGameInfoCivilization = [](GameInfo& gi, const std::string& id) {
                return gi.getCivilizationOrNull(id);
            };
        }
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.civKnowsCiv) h.civKnowsCiv = [](const Civ& a, const Civ& b) { return a.knows(b); };
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        models::Religion::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::InternationalProject::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getGameInfoSpeedProductionCostModifier) {
            h.getGameInfoSpeedProductionCostModifier = [](const GameInfo& gi) {
                return gi.speed.productionCostModifier;
            };
        }
        if (!h.isUnavailableBySettingsCached) {
            h.isUnavailableBySettingsCached =
                [](const GameInfo& gi, const models::ruleset::Building& b) {
                    return gi.isUnavailableBySettingsCached(b);
                };
        }
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) -> const GameInfo* { return c.gameInfo; };
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.civIsTechResearched) {
            h.civIsTechResearched = [](const Civ& c, std::string_view tech) {
                return c.tech.isResearched(std::string(tech));
            };
        }
        if (!h.civMatchesFilter) {
            h.civMatchesFilter = [](const Civ& c, std::string_view f, const GameContext& s) {
                return c.matchesFilter(f, s);
            };
        }
        if (!h.civHasUniqueBuildingReplacing) {
            h.civHasUniqueBuildingReplacing = [](const Civ& c, const std::string& bName) {
                for (const auto* b : c.cache.uniqueBuildings) {
                    if (b != nullptr && b->replaces.has_value() && *b->replaces == bName) return true;
                }
                return false;
            };
        }
        if (!h.addCivCivilopediaNotification) {
            h.addCivCivilopediaNotification =
                [](Civ& c, const std::string& text, const std::string& link,
                   models::ruleset::unique::TriggerNotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(
                        text,
                        std::make_shared<civilization::CivilopediaAction>(link),
                        civilization::NotificationCategoryUtil::fromTriggerCategory(cat),
                        icons);
                };
        }
        models::InternationalProject::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::Spy::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoTileMap) {
            h.getGameInfoTileMap = [](const GameInfo& gi) {
                return const_cast<map::TileMap*>(&gi.tileMap);
            };
        }
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.getGameInfoSpeedScienceCostModifier) {
            h.getGameInfoSpeedScienceCostModifier = [](const GameInfo& gi) {
                return gi.speed.scienceCostModifier;
            };
        }
        if (!h.getCityAtLocation) {
            h.getCityAtLocation = [](const GameInfo& gi, const map::HexCoord& pos) -> city::City* {
                if (!gi.tileMap.contains(pos)) return nullptr;
                return gi.tileMap[pos].getCity();
            };
        }
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.getCivAllyCiv) h.getCivAllyCiv = [](const Civ& c) { return c.getAllyCiv(); };
        if (!h.getCivKnownCivs) h.getCivKnownCivs = [](const Civ& c) { return c.getKnownCivs(); };
        if (!h.getCivKnownCivsWithSpectators) {
            h.getCivKnownCivsWithSpectators = [](const Civ& c) { return c.getKnownCivsWithSpectators(); };
        }
        if (!h.getCivFlagCountdown) {
            h.getCivFlagCountdown = [](const Civ& c, const std::string& f) -> std::optional<int> {
                if (const auto* val = c.flagsCountdown.getPtr(f)) return *val;
                return std::nullopt;
            };
        }
        if (!h.getCivResearchedTechCount) {
            h.getCivResearchedTechCount = [](const Civ& c) {
                return static_cast<int>(c.tech.techsResearched.size());
            };
        }
        if (!h.addCivTechnology) {
            h.addCivTechnology = [](Civ& c, const std::string& tech) { c.tech.addTechnology(tech); };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut, const GameContext& s) {
                return c.getMatchingUniques(ut, s);
            };
        }
        if (!h.updateAllyCivForCityState) {
            h.updateAllyCivForCityState = [](Civ& cs) {
                cs.cityStateFunctions.updateAllyCivForCityState();
            };
        }
        if (!h.getCivEspionageManager) {
            h.getCivEspionageManager = [](Civ& c) { return &c.espionageManager; };
        }
        if (!h.getEspionageTechsToSteal) {
            h.getEspionageTechsToSteal = [](const civilization::managers::EspionageManager& em,
                                            const Civ& target) {
                const auto techs = em.getTechsToSteal(target);
                return std::vector<std::string>(techs.begin(), techs.end());
            };
        }
        if (!h.getCivSpyAssignedToCity) {
            h.getCivSpyAssignedToCity = [](const Civ& c, const city::City& city) {
                return c.espionageManager.getSpyAssignedToCity(city);
            };
        }
        if (!h.hasDiplomacyManager) {
            h.hasDiplomacyManager = [](const Civ& a, const Civ& b) {
                return a.getDiplomacyManager(b) != nullptr;
            };
        }
        if (!h.diplomacyHasFlag) {
            h.diplomacyHasFlag = [](const Civ& a, const Civ& b, const std::string& flag) {
                const auto* dm = a.getDiplomacyManager(b);
                auto fl = civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(flag);
                return dm != nullptr && fl.has_value() && dm->hasFlag(*fl);
            };
        }
        if (!h.diplomacySetFlag) {
            h.diplomacySetFlag = [](Civ& a, const Civ& b, const std::string& flag,
                                    int turns, bool adjust) {
                auto* dm = a.getDiplomacyManager(b);
                auto fl = civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(flag);
                if (dm != nullptr && fl.has_value()) dm->setFlag(*fl, turns, adjust);
            };
        }
        if (!h.addDiplomacyModifier) {
            h.addDiplomacyModifier = [](Civ& a, const Civ& b, const std::string& modName, float amt) {
                auto* dm = a.getDiplomacyManager(b);
                auto mod = civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(modName);
                if (dm != nullptr && mod.has_value()) dm->addModifier(*mod, amt);
            };
        }
        if (!h.addDiplomacyModifierOrMeet) {
            h.addDiplomacyModifierOrMeet = [](Civ& a, const Civ& b, const std::string& modName,
                                              float amt) {
                auto mod = civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(modName);
                if (mod.has_value()) {
                    a.getDiplomacyManagerOrMeet(const_cast<Civ&>(b)).addModifier(*mod, amt);
                }
            };
        }
        if (!h.getDiplomacyInfluence) {
            h.getDiplomacyInfluence = [](const Civ& cs, const Civ& other) {
                const auto* dm = cs.getDiplomacyManager(other);
                return dm != nullptr ? dm->getInfluence() : 0.0f;
            };
        }
        if (!h.setDiplomacyInfluence) {
            h.setDiplomacyInfluence = [](Civ& cs, const Civ& other, float amt) {
                if (auto* dm = cs.getDiplomacyManager(other)) dm->setInfluence(amt);
            };
        }
        if (!h.setDiplomacyInfluenceOrMeet) {
            h.setDiplomacyInfluenceOrMeet = [](Civ& cs, const Civ& other, float amt) {
                cs.getDiplomacyManagerOrMeet(const_cast<Civ&>(other)).setInfluence(amt);
            };
        }
        if (!h.reduceDiplomacyInfluence) {
            h.reduceDiplomacyInfluence = [](Civ& cs, const Civ& other, float amt) {
                if (auto* dm = cs.getDiplomacyManager(other)) dm->reduceInfluence(amt);
            };
        }
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.cityMatchesFilter) {
            h.cityMatchesFilter = [](const city::City& c, std::string_view f, const Civ* viewer) {
                return c.matchesFilter(f, viewer);
            };
        }
        if (!h.cityMatchesInFilter) {
            h.cityMatchesInFilter = [](const city::City& c, std::string_view f, const Civ* viewer) {
                return c.matchesInFilter(f, viewer);
            };
        }
        if (!h.addCivLocationNotification) {
            h.addCivLocationNotification =
                [](Civ& c, const std::string& text, const map::HexCoord& loc,
                   models::ruleset::unique::TriggerNotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(
                        text,
                        loc,
                        civilization::NotificationCategoryUtil::fromTriggerCategory(cat),
                        icons);
                };
        }
        if (!h.addCivEspionageNotification) {
            h.addCivEspionageNotification =
                [](Civ& c, const std::string& text, const std::optional<map::HexCoord>& loc,
                   models::ruleset::unique::TriggerNotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(
                        text,
                        civilization::EspionageAction::withLocation(loc),
                        civilization::NotificationCategoryUtil::fromTriggerCategory(cat),
                        icons);
                };
        }
        if (!h.getCityScience) {
            h.getCityScience = [](const city::City& c) {
                return c.cityStats.currentCityStats.science;
            };
        }
        models::Spy::setRuntimeHooks(std::move(h));
    }

    // 11. Map layer hooks (Tile, TileHistory, TileMap, MapPathing, MapVisualization,
    //     MapUnit, MovementCost, UnitMovement, PathingMap, MapGenerator, MapRegions,
    //     MinorCivPlacer, Resource placement)
    {
        auto h = map::tile::Tile::getRuntimeHooks();
        if (!h.tileMapHasGameInfo) h.tileMapHasGameInfo = [](const map::TileMap& tm) { return tm.hasGameInfo(); };
        if (!h.getTileMapGameInfo) h.getTileMapGameInfo = [](const map::TileMap& tm) { return tm.gameInfo; };
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoCivilization) {
            h.getGameInfoCivilization = [](GameInfo& gi, const std::string& id) {
                return gi.getCivilizationOrNull(id);
            };
        }
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getGameInfoAliveCityStates) {
            h.getGameInfoAliveCityStates = [](const GameInfo& gi) { return gi.getAliveCityStates(); };
        }
        if (!h.isGameInfoGodMode) {
            h.isGameInfoGodMode = [](const GameInfo& gi) { return gi.gameParameters.godMode; };
        }
        if (!h.getGameInfoSpeedModifier) {
            h.getGameInfoSpeedModifier = [](const GameInfo& gi) { return gi.speed.modifier; };
        }
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.civViewableTilesContains) {
            h.civViewableTilesContains = [](const Civ& c, const map::tile::Tile& t) {
                return c.viewableTiles.contains(const_cast<map::tile::Tile*>(&t));
            };
        }
        if (!h.isCivSpectator) h.isCivSpectator = [](const Civ& c) { return c.isSpectator; };
        if (!h.getCivPlayerType) {
            h.getCivPlayerType = [](const Civ& c) {
                return civilization::PlayerTypeUtil::toMetadataPlayerType(c.playerType);
            };
        }
        if (!h.getCivLastSeenImprovement) {
            h.getCivLastSeenImprovement = [](const Civ& c, const map::HexCoord& pos) {
                return c.getLastSeenImprovement(pos);
            };
        }
        if (!h.setCivLastSeenImprovement) {
            h.setCivLastSeenImprovement = [](Civ& c, const map::HexCoord& pos,
                                             const std::optional<std::string>& imp) {
                c.setLastSeenImprovement(pos, imp);
            };
        }
        if (!h.civKnowsCiv) h.civKnowsCiv = [](const Civ& a, const Civ& b) { return a.knows(b); };
        if (!h.isDiplomacyFriendlyTerritory) {
            h.isDiplomacyFriendlyTerritory = [](const Civ& owner, const Civ& other) {
                const auto* dm = owner.getDiplomacyManager(other);
                return dm != nullptr && dm->isConsideredFriendlyTerritory();
            };
        }
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.canCivSeeResource) {
            h.canCivSeeResource = [](const Civ& c, const models::ruleset::tile::TileResource* r) {
                return c.canSeeResource(r);
            };
        }
        if (!h.civIsTechResearched) {
            h.civIsTechResearched = [](const Civ& c, std::string_view tech) {
                return c.tech.isResearched(std::string(tech));
            };
        }
        if (!h.civMatchesFilter) {
            h.civMatchesFilter = [](const Civ& c, std::string_view f, const GameContext& s, bool mf) {
                return c.matchesFilter(f, s, mf);
            };
        }
        if (!h.canCivPassThroughTiles) {
            h.canCivPassThroughTiles = [](const Civ& passing, const Civ& owner) {
                return passing.diplomacyFunctions.canPassThroughTiles(owner);
            };
        }
        if (!h.civForestsAndJunglesAreRoads) {
            h.civForestsAndJunglesAreRoads = [](const Civ& c) {
                return c.isNationInitialized() && c.nation().forestsAndJunglesAreRoads;
            };
        }
        if (!h.addCivNeutralRoad) {
            h.addCivNeutralRoad = [](Civ& c, const map::HexCoord& pos) {
                c.neutralRoads.insert(pos);
            };
        }
        if (!h.removeCivNeutralRoad) {
            h.removeCivNeutralRoad = [](Civ& c, const map::HexCoord& pos) {
                c.neutralRoads.erase(pos);
            };
        }
        if (!h.getCivResourceAmount) {
            h.getCivResourceAmount = [](const Civ& c, const std::string& name) {
                return c.getResourceAmount(name);
            };
        }
        if (!h.civGainStockpiledResource) {
            h.civGainStockpiledResource =
                [](Civ& c, const models::ruleset::tile::TileResource& r, int amt) {
                    c.gainStockpiledResource(r, amt);
                };
        }
        if (!h.isCivCurrentPlayer) h.isCivCurrentPlayer = [](const Civ& c) { return c.isCurrentPlayer(); };
        if (!h.updateCivResources) h.updateCivResources = [](Civ& c) { c.cache.updateCivResources(); };
        if (!h.isCivAlive) h.isCivAlive = [](const Civ& c) { return c.isAlive(); };
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.getCivUnits) h.getCivUnits = [](const Civ& c) { return c.units.getCivUnits(); };
        if (!h.expandCivExploredRegion) {
            h.expandCivExploredRegion = [](Civ& c, const map::HexCoord& pos,
                                           const std::optional<map::HexCoord>& explorerPos) {
                if (c.isHuman()) {
                    c.exploredRegion.expandToInclude(pos, explorerPos);
                }
            };
        }
        if (!h.isCivInGoldenAge) {
            h.isCivInGoldenAge = [](const Civ& c) { return c.goldenAges.isGoldenAge(); };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.getCivUniqueImprovements) {
            h.getCivUniqueImprovements = [](const Civ& c) {
                return std::vector<const models::ruleset::tile::TileImprovement*>(
                    c.cache.uniqueImprovements.begin(), c.cache.uniqueImprovements.end());
            };
        }
        if (!h.handleCityStateObsoleteGlobalQuests) {
            h.handleCityStateObsoleteGlobalQuests = [](Civ& cs) {
                cs.questManager.handleObsoleteGlobalQuests();
            };
        }
        if (!h.getCivTriggeredUniques) {
            h.getCivTriggeredUniques = [](const Civ& c, UniqueType ut, const GameContext& s,
                                          const std::function<bool(const Unique&)>& filter) {
                return c.getTriggeredUniques(ut, s, filter);
            };
        }
        if (!h.addCivNotification) {
            h.addCivNotification = [](Civ& c, const std::string& text,
                                      const std::vector<map::HexCoord>& locs,
                                      models::ruleset::unique::TriggerNotificationCategory cat,
                                      const std::vector<std::string>& icons) {
                std::vector<std::shared_ptr<civilization::NotificationAction>> actions;
                actions.reserve(locs.size());
                for (const auto& loc : locs) {
                    actions.push_back(std::make_shared<civilization::LocationAction>(loc));
                }
                c.addNotification(
                    text,
                    std::move(actions),
                    civilization::NotificationCategoryUtil::fromTriggerCategory(cat),
                    icons);
            };
        }
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.getUnitCiv) h.getUnitCiv = [](const map::mapunit::MapUnit& u) { return u.civ; };
        if (!h.assignUnitOwner) {
            h.assignUnitOwner = [](map::mapunit::MapUnit& u, Civ& civ, bool update) {
                u.assignOwner(civ, update);
            };
        }
        if (!h.clearUndoCheckpoints) {
            h.clearUndoCheckpoints = []() { GUI::clearUndoCheckpoints(); };
        }
        if (!h.addCompletedTutorialTask) {
            h.addCompletedTutorialTask = [](const std::string& tutorialTask) {
                if (UncivGame::isCurrentInitialized()) {
                    UncivGame::current().settings.addCompletedTutorialTask(tutorialTask);
                }
            };
        }
        map::tile::Tile::setRuntimeHooks(std::move(h));
    }

    {
        auto h = map::tile::TileHistory::getRuntimeHooks();
        if (!h.getTileOwnerCivId) {
            h.getTileOwnerCivId = [](const map::tile::Tile& t) -> std::optional<std::string> {
                const Civ* owner = t.getOwner();
                return owner != nullptr ? std::optional<std::string>(owner->civID) : std::nullopt;
            };
        }
        map::tile::TileHistory::setRuntimeHooks(std::move(h));
    }

    {
        auto h = map::TileMap::getRuntimeHooks();
        if (!h.getGameInfoPlayerCount) {
            h.getGameInfoPlayerCount = [](const GameInfo& gi) {
                return static_cast<int>(gi.gameParameters.players.size());
            };
        }
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.createMapUnit) {
            h.createMapUnit = [](const models::ruleset::unit::BaseUnit& u, Civ& civ,
                                 std::optional<int> unitId) {
                return createMapUnitForCiv(u, civ, unitId);
            };
        }
        if (!h.assignUnitOwner) {
            h.assignUnitOwner = [](map::mapunit::MapUnit& u, Civ& civ, bool update) {
                u.assignOwner(civ, update);
            };
        }
        if (!h.setUnitOriginalOwner) {
            h.setUnitOriginalOwner = [](map::mapunit::MapUnit& u, const Civ& civ) {
                u.originalOwner = civ.civID;
            };
        }
        if (!h.removeUnitFromCiv) {
            h.removeUnitFromCiv = [](Civ& civ, map::mapunit::MapUnit& u, bool update) {
                civ.units.removeUnit(u, update);
            };
        }
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& civ, UniqueType ut) {
                return civ.getMatchingUniques(ut);
            };
        }
        if (!h.updateCivStatsForNextTurn) {
            h.updateCivStatsForNextTurn = [](Civ& civ) { civ.updateStatsForNextTurn(); };
        }
        if (!h.updateCivResources) {
            h.updateCivResources = [](Civ& civ) { civ.cache.updateCivResources(); };
        }
        if (!h.createCivilizationForNation) {
            h.createCivilizationForNation = [](const models::ruleset::nation::Nation& n) {
                return std::make_shared<Civ>(n);
            };
        }
        if (!h.getCivId) h.getCivId = [](const Civ& civ) { return civ.civID; };
        if (!h.reassignUnitToCivilization) {
            h.reassignUnitToCivilization = [](map::mapunit::MapUnit& u, Civ& newCiv) {
                u.owner = newCiv.civID;
                u.civ = &newCiv;
                if (newCiv.gameInfo != nullptr) {
                    u.setTransients(newCiv.gameInfo->ruleset);
                }
            };
        }
        if (!h.setTileOwnerTransients) {
            h.setTileOwnerTransients = [](map::tile::Tile& tile) { tile.setOwnerTransients(); };
        }
        map::TileMap::setRuntimeHooks(std::move(h));
    }

    {
        auto h = map::pathingmap::RouteNode::getRuntimeHooks();
        if (!h.tileToString) {
            h.tileToString = [](const map::tile::Tile& tile) { return tile.toString(); };
        }
        if (!h.getRelationshipLevelCount) {
            h.getRelationshipLevelCount = []() -> std::int32_t {
                return static_cast<std::int32_t>(
                    civilization::diplomacy::RELATIONSHIP_LEVEL_COUNT);
            };
        }
        map::pathingmap::RouteNode::setRuntimeHooks(std::move(h));
    }

    {
        auto h = map::MapPathing::getRuntimeHooks();
        if (!h.civHasExplored) {
            h.civHasExplored = [](const Civ& c, const map::tile::Tile& t) { return c.hasExplored(t); };
        }
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.hasRoadConnection) {
            h.hasRoadConnection = [](const map::tile::Tile& t, const Civ& c, bool mustBeUnpillaged) {
                return t.hasRoadConnection(c, mustBeUnpillaged);
            };
        }
        if (!h.hasRailroadConnection) {
            h.hasRailroadConnection = [](const map::tile::Tile& t, bool mustBeUnpillaged) {
                return t.hasRailroadConnection(mustBeUnpillaged);
            };
        }
        if (!h.canCivPassThrough) {
            h.canCivPassThrough = [](const map::tile::Tile& t, const Civ& c) {
                return t.canCivPassThrough(c);
            };
        }
        if (!h.canBuildImprovement) {
            h.canBuildImprovement = [](const map::tile::Tile& t,
                                       const models::ruleset::tile::TileImprovement& imp,
                                       const GameContext& state) {
                return const_cast<map::tile::Tile&>(t)
                    .improvementFunctions.canBuildImprovement(imp, state);
            };
        }
        map::MapPathing::setRuntimeHooks(std::move(h));
    }
    {
        auto h = map::MapVisualization::getRuntimeHooks();
        if (!h.getUnitCiv) h.getUnitCiv = [](const map::mapunit::MapUnit& u) -> const Civ* { return u.civ; };
        if (!h.isUnitVisibleTo) {
            h.isUnitVisibleTo = [](const map::mapunit::MapUnit& u, const Civ& v) {
                return u.isVisibleTo(v);
            };
        }
        if (!h.isTileViewable) {
            h.isTileViewable = [](const GameInfo& gi, const Civ& viewer, const map::HexCoord& pos) {
                if (!gi.tileMap.contains(pos)) return false;
                return viewer.viewableTiles.contains(
                    const_cast<map::tile::Tile*>(&gi.tileMap[pos]));
            };
        }
        if (!h.areCivilizationsEqual) {
            h.areCivilizationsEqual = [](const Civ& a, const Civ& b) { return &a == &b; };
        }
        map::MapVisualization::setRuntimeHooks(std::move(h));
    }

    {
        auto h = map::mapunit::MapUnit::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoCivilization) {
            h.getGameInfoCivilization = [](GameInfo& gi, const std::string& id) {
                return gi.getCivilizationOrNull(id);
            };
        }
        if (!h.getGameInfoAliveCityStates) {
            h.getGameInfoAliveCityStates = [](const GameInfo& gi) { return gi.getAliveCityStates(); };
        }
        if (!h.getGameInfoReligionDisplayName) {
            h.getGameInfoReligionDisplayName =
                [](const GameInfo& gi, const std::string& relName) -> std::optional<std::string> {
                    if (const auto* r = gi.religions.getPtr(relName)) return r->getReligionDisplayName();
                    return std::nullopt;
                };
        }
        if (!h.getGameInfoNextUnitId) {
            h.getGameInfoNextUnitId = [](GameInfo& gi) { return gi.getNextUnitId(); };
        }
        if (!h.getGameInfoSpeedModifier) {
            h.getGameInfoSpeedModifier = [](const GameInfo& gi) { return gi.speed.modifier; };
        }
        if (!h.getGameInfoSpeedGoldCostModifier) {
            h.getGameInfoSpeedGoldCostModifier = [](const GameInfo& gi) {
                return gi.speed.goldCostModifier;
            };
        }
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivNation) h.getCivNation = [](const Civ& c) { return c.getNationOrNull(); };
        if (!h.civIgnoreHillMovementCost) {
            h.civIgnoreHillMovementCost = [](const Civ& c) {
                return c.isNationInitialized() && c.nation().ignoreHillMovementCost;
            };
        }
        if (!h.isCivSpectator) h.isCivSpectator = [](const Civ& c) { return c.isSpectator; };
        if (!h.isCivBarbarian) h.isCivBarbarian = [](const Civ& c) { return c.isBarbarian; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.destroyCiv) h.destroyCiv = [](Civ& c) { c.destroy(); };
        if (!h.getCivAllyCiv) h.getCivAllyCiv = [](const Civ& c) -> const Civ* { return c.getAllyCiv(); };
        if (!h.getCivGold) h.getCivGold = [](const Civ& c) { return c.gold; };
        if (!h.addCivGold) h.addCivGold = [](Civ& c, int amt) { c.addGold(amt); };
        if (!h.getCivDifficultyClearBarbarianCampReward) {
            h.getCivDifficultyClearBarbarianCampReward = [](const Civ& c) {
                return c.getDifficulty().clearBarbarianCampReward;
            };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.canCivPassThroughTiles) {
            h.canCivPassThroughTiles = [](const Civ& passing, const Civ& owner) {
                return passing.diplomacyFunctions.canPassThroughTiles(owner);
            };
        }
        if (!h.civMatchesFilter) {
            h.civMatchesFilter = [](const Civ& c, std::string_view f, const GameContext& s, bool mf) {
                return c.matchesFilter(f, s, mf);
            };
        }
        if (!h.civViewableTilesContains) {
            h.civViewableTilesContains = [](const Civ& c, const map::tile::Tile& t) {
                return c.viewableTiles.contains(const_cast<map::tile::Tile*>(&t));
            };
        }
        if (!h.getCivViewableInvisibleUnitFilters) {
            h.getCivViewableInvisibleUnitFilters = [](const Civ& c, const map::tile::Tile& t) {
                std::vector<std::string> out;
                if (const auto* setPtr =
                        c.viewableInvisibleUnitsTiles.getPtr(const_cast<map::tile::Tile*>(&t))) {
                    out.assign(setPtr->begin(), setPtr->end());
                }
                return out;
            };
        }
        if (!h.civOurTilesAndNeighboringTilesContains) {
            h.civOurTilesAndNeighboringTilesContains = [](const Civ& c, const map::tile::Tile& t) {
                return c.cache.ourTilesAndNeighboringTiles.count(
                           const_cast<map::tile::Tile*>(&t)) > 0U;
            };
        }
        if (!h.updateCivViewableTiles) {
            h.updateCivViewableTiles = [](Civ& c, const std::optional<map::HexCoord>& pos) {
                c.cache.updateViewableTiles(pos);
            };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.forEachCivTriggeredUnique) {
            h.forEachCivTriggeredUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                             const std::function<bool(const Unique&)>& tf,
                                             const std::function<void(const Unique&)>& op) {
                c.forEachTriggeredUnique(ut, s, tf, op);
            };
        }
        if (!h.getCivEquivalentUnit) {
            h.getCivEquivalentUnit = [](const Civ& c, const std::string& name) {
                return &c.getEquivalentUnit(name);
            };
        }
        if (!h.addUnitToCiv) {
            h.addUnitToCiv = [](Civ& c, map::mapunit::MapUnit& u, bool update) {
                c.units.addUnit(u, update);
            };
        }
        if (!h.removeUnitFromCiv) {
            h.removeUnitFromCiv = [](Civ& c, map::mapunit::MapUnit& u, bool update) {
                c.units.removeUnit(u, update);
            };
        }
        if (!h.placeUnitNearTile) {
            h.placeUnitNearTile = [](Civ& c, const map::HexCoord& loc,
                                     const models::ruleset::unit::BaseUnit& bu,
                                     std::optional<int> unitId, map::mapunit::MapUnit* copiedFrom) {
                return c.units.placeUnitNearTile(loc, bu, unitId, copiedFrom);
            };
        }
        if (!h.addCivHistoricalAttackMemory) {
            h.addCivHistoricalAttackMemory = [](Civ& c, const std::string& unitName,
                                                const map::HexCoord& src, const map::HexCoord& dst) {
                c.attacksSinceTurnStart.emplace_back(unitName, src, dst);
            };
        }
        if (!h.selectNextRuinsReward) {
            h.selectNextRuinsReward = [](Civ& c, map::mapunit::MapUnit& u) {
                c.ruinsManager.selectNextRuinsReward(u);
            };
        }
        if (!h.notifyCityStateBarbarianCampCleared) {
            h.notifyCityStateBarbarianCampCleared = [](Civ& cs, Civ& clearingCiv,
                                                       const map::HexCoord& pos) {
                cs.questManager.barbarianCampCleared(clearingCiv, pos);
            };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<models::ruleset::unique::TriggerNotificationAction>& actions,
                   models::ruleset::unique::TriggerNotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(
                        text,
                        convertTriggerActions(actions),
                        civilization::NotificationCategoryUtil::fromTriggerCategory(cat),
                        icons);
                };
        }
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.getGameSettings) {
            h.getGameSettings = []() -> const models::metadata::GameSettings* {
                return UncivGame::isCurrentInitialized() ? &UncivGame::current().settings
                                                        : nullptr;
            };
        }
        map::mapunit::MapUnit::setRuntimeHooks(std::move(h));
    }

    {
        auto h = map::mapunit::movement::MovementCost::getRuntimeHooks();
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.civHasActiveEnemyMovementPenalty) {
            h.civHasActiveEnemyMovementPenalty = [](const Civ& c) {
                return c.hasActiveEnemyMovementPenalty;
            };
        }
        if (!h.getCivEnemyMovementPenaltyUniques) {
            h.getCivEnemyMovementPenaltyUniques = [](const Civ& c) {
                return c.enemyMovementPenaltyUniques.value_or(std::vector<const Unique*>{});
            };
        }
        if (!h.civTechRoadsConnectAcrossRivers) {
            h.civTechRoadsConnectAcrossRivers = [](const Civ& c) {
                return c.tech.roadsConnectAcrossRivers;
            };
        }
        if (!h.civTechMovementSpeedOnRoads) {
            h.civTechMovementSpeedOnRoads = [](const Civ& c) {
                return c.tech.movementSpeedOnRoads;
            };
        }
        if (!h.civIgnoreHillMovementCost) {
            h.civIgnoreHillMovementCost = [](const Civ& c) {
                return c.isNationInitialized() && c.nation().ignoreHillMovementCost;
            };
        }
        map::mapunit::movement::MovementCost::setRuntimeHooks(std::move(h));
    }

    {
        auto h = map::mapunit::movement::UnitMovement::getRuntimeHooks();
        if (!h.civHasExplored) {
            h.civHasExplored = [](const Civ& c, const map::tile::Tile& t) { return c.hasExplored(t); };
        }
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.isCivGodMode) {
            h.isCivGodMode = [](const Civ& c) { return c.gameInfo && c.gameInfo->gameParameters.godMode; };
        }
        if (!h.civPassThroughImpassableUnlocked) {
            h.civPassThroughImpassableUnlocked = [](const Civ& c) {
                return c.passThroughImpassableUnlocked;
            };
        }
        if (!h.civPassableImpassablesContains) {
            h.civPassableImpassablesContains = [](const Civ& c, std::string_view terrainName) {
                return c.passableImpassables.contains(std::string(terrainName));
            };
        }
        if (!h.civTechUnitsCanEmbark) {
            h.civTechUnitsCanEmbark = [](const Civ& c) { return c.tech.unitsCanEmbark; };
        }
        if (!h.civTechEmbarkedUnitsCanEnterOcean) {
            h.civTechEmbarkedUnitsCanEnterOcean = [](const Civ& c) {
                return c.tech.embarkedUnitsCanEnterOcean;
            };
        }
        if (!h.civTechAllUnitsCanEnterOcean) {
            h.civTechAllUnitsCanEnterOcean = [](const Civ& c) {
                return c.tech.allUnitsCanEnterOcean;
            };
        }
        if (!h.civTechSpecificUnitsCanEnterOcean) {
            h.civTechSpecificUnitsCanEnterOcean = [](const Civ& c) {
                return c.tech.specificUnitsCanEnterOcean;
            };
        }
        if (!h.civViewableTilesContains) {
            h.civViewableTilesContains = [](const Civ& c, const map::tile::Tile& t) {
                return c.viewableTiles.contains(const_cast<map::tile::Tile*>(&t));
            };
        }
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.updateCivStatsForNextTurn) {
            h.updateCivStatsForNextTurn = [](Civ& c) { c.updateStatsForNextTurn(); };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.isDiplomacyRelationshipLevelLT) {
            h.isDiplomacyRelationshipLevelLT =
                [](const Civ& owner, const Civ& other,
                   civilization::diplomacy::RelationshipLevel level) -> std::optional<bool> {
                    const auto* dm = owner.getDiplomacyManager(other);
                    if (!dm) return std::nullopt;
                    return dm->isRelationshipLevelLT(level);
                };
        }
        if (!h.getGameSettings) {
            h.getGameSettings = []() -> const models::metadata::GameSettings* {
                return UncivGame::isCurrentInitialized() ? &UncivGame::current().settings
                                                        : nullptr;
            };
        }
        map::mapunit::movement::UnitMovement::setRuntimeHooks(std::move(h));
    }

    {
        auto h = map::pathingmap::PathingMap::getRuntimeHooks();
        if (!h.getUnitCiv) h.getUnitCiv = [](const map::mapunit::MapUnit& u) { return u.civ; };
        if (!h.getCivTileMap) {
            h.getCivTileMap = [](const Civ& c) { return c.gameInfo ? &c.gameInfo->tileMap : nullptr; };
        }
        if (!h.civToString) h.civToString = [](const Civ& c) { return c.toString(); };
        if (!h.getRelationshipIgnoreAfraid) {
            h.getRelationshipIgnoreAfraid =
                [](const Civ& owner, const Civ& other)
                -> std::optional<civilization::diplomacy::RelationshipLevel> {
                const auto* dm = owner.getDiplomacyManager(other);
                if (!dm) return std::nullopt;
                return dm->relationshipIgnoreAfraid();
            };
        }
        if (!h.canCivPassThroughTiles) {
            h.canCivPassThroughTiles = [](const Civ& passing, const Civ& owner) {
                return passing.diplomacyFunctions.canPassThroughTiles(owner);
            };
        }
        map::pathingmap::PathingMap::setRuntimeHooks(std::move(h));
    }

    {
        auto h = map::mapgenerator::MapGenerator::getRuntimeHooks();
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.isMajorCiv) h.isMajorCiv = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCityState) h.isCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.getCreatedWithVersion) {
            h.getCreatedWithVersion = []() -> std::string {
                return UncivGame::version().toSerializeString();
            };
        }
        map::mapgenerator::MapGenerator::setRuntimeHooks(std::move(h));
    }
    {
        auto h = map::mapgenerator::mapregions::MapRegions::getRuntimeHooks();
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivGameContextForStartBias) {
            h.getCivGameContextForStartBias = [](const Civ& c) {
                return c.getGameContextForStartBias();
            };
        }
        map::mapgenerator::mapregions::MapRegions::setRuntimeHooks(std::move(h));
    }
    {
        auto h = map::mapgenerator::mapregions::MinorCivPlacer::getRuntimeHooks();
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.getCivNation) h.getCivNation = [](const Civ& c) { return c.getNationOrNull(); };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivGameContextForStartBias) {
            h.getCivGameContextForStartBias = [](const Civ& c) {
                return c.getGameContextForStartBias();
            };
        }
        map::mapgenerator::mapregions::MinorCivPlacer::setRuntimeHooks(std::move(h));
    }
    {
        auto h = map::mapgenerator::resourceplacement::LuxuryResourcePlacementLogic::getRuntimeHooks();
        if (!h.isCityState) {
            h.isCityState = [](const GameInfo& gi, const std::string& civName) {
                const auto* c = gi.getCivilizationOrNull(civName);
                return c != nullptr && c->isCityState;
            };
        }
        map::mapgenerator::resourceplacement::LuxuryResourcePlacementLogic::setRuntimeHooks(std::move(h));
    }
    {
        auto h = map::mapgenerator::resourceplacement::StrategicBonusResourcePlacementLogic::getRuntimeHooks();
        if (!h.isCityState) {
            h.isCityState = [](const GameInfo& gi, const std::string& civName) {
                const auto* c = gi.getCivilizationOrNull(civName);
                return c != nullptr && c->isCityState;
            };
        }
        map::mapgenerator::resourceplacement::StrategicBonusResourcePlacementLogic::setRuntimeHooks(
            std::move(h));
    }

    // 12. Battle::RuntimeHooks
    {
        auto h = battle::Battle::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.getGameInfoDifficulty) {
            h.getGameInfoDifficulty = [](const GameInfo& gi) { return &gi.getDifficulty(); };
        }
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getGameInfoAliveCityStates) {
            h.getGameInfoAliveCityStates = [](const GameInfo& gi) { return gi.getAliveCityStates(); };
        }
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.getCivPlayerType) h.getCivPlayerType = [](const Civ& c) { return c.playerType; };
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.isCivCurrentPlayer) h.isCivCurrentPlayer = [](const Civ& c) { return c.isCurrentPlayer(); };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivBarbarian) h.isCivBarbarian = [](const Civ& c) { return c.isBarbarian; };
        if (!h.isCivAlive) h.isCivAlive = [](const Civ& c) { return c.isAlive(); };
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.isCivOneCityChallenger) {
            h.isCivOneCityChallenger = [](const Civ& c) { return c.isOneCityChallenger(); };
        }
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.civKnowsCiv) h.civKnowsCiv = [](const Civ& a, const Civ& b) { return a.knows(b); };
        if (!h.civViewableTilesContains) {
            h.civViewableTilesContains = [](const Civ& c, const map::tile::Tile& t) {
                return c.viewableTiles.contains(const_cast<map::tile::Tile*>(&t));
            };
        }
        if (!h.getCivUnits) h.getCivUnits = [](const Civ& c) { return c.units.getCivUnits(); };
        if (!h.getCivUnitManager) h.getCivUnitManager = [](Civ& c) { return &c.units; };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivCapital) h.getCivCapital = [](const Civ& c) { return c.getCapital(); };
        if (!h.getCivResourcesByName) {
            h.getCivResourcesByName = [](const Civ& c) { return c.getCivResourcesByName(); };
        }
        if (!h.getCivGold) h.getCivGold = [](const Civ& c) { return c.gold; };
        if (!h.getCivHappiness) h.getCivHappiness = [](const Civ& c) { return c.getHappiness(); };
        if (!h.civTechUnitsCanEmbark) {
            h.civTechUnitsCanEmbark = [](const Civ& c) { return c.tech.unitsCanEmbark; };
        }
        if (!h.civTechRoadsConnectAcrossRivers) {
            h.civTechRoadsConnectAcrossRivers = [](const Civ& c) {
                return c.tech.roadsConnectAcrossRivers;
            };
        }
        if (!h.getCivTechManager) h.getCivTechManager = [](const Civ& c) { return &c.tech; };
        if (!h.getCivDiplomacyManager) {
            h.getCivDiplomacyManager = [](const Civ& a, const Civ& b) {
                return const_cast<civilization::diplomacy::DiplomacyManager*>(
                    a.getDiplomacyManager(b));
            };
        }
        if (!h.getCivCityStateFunctions) {
            h.getCivCityStateFunctions = [](Civ& c) { return &c.cityStateFunctions; };
        }
        if (!h.getCivQuestManager) h.getCivQuestManager = [](Civ& c) { return &c.questManager; };
        if (!h.getCivGreatPersonManager) {
            h.getCivGreatPersonManager = [](Civ& c) { return &c.greatPeople; };
        }
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.getCivTriggeredUniques) {
            h.getCivTriggeredUniques = [](const Civ& c, UniqueType ut, const GameContext& s) {
                return c.getTriggeredUniques(ut, s);
            };
        }
        if (!h.addCivGold) h.addCivGold = [](Civ& c, int amt) { c.addGold(amt); };
        if (!h.addCivStat) h.addCivStat = [](Civ& c, Stat s, int amt) { c.addStat(s, amt); };
        if (!h.addCivGameResource) {
            h.addCivGameResource = [](Civ& c, const models::stats::GameResource& r, int amt) {
                c.addGameResource(r, amt);
            };
        }
        if (!h.addCivGreatGeneralPoints) {
            h.addCivGreatGeneralPoints = [](Civ& c, const std::string& unitName, int amt) {
                c.greatPeople.greatGeneralPointsCounter.add(unitName, amt);
            };
        }
        if (!h.addCivHistoricalAttackMemory) {
            h.addCivHistoricalAttackMemory = [](Civ& c, const std::optional<std::string>& unitName,
                                                const map::HexCoord& src, const map::HexCoord& dst) {
                c.attacksSinceTurnStart.emplace_back(unitName, src, dst);
            };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.removeCivNotificationByText) {
            h.removeCivNotificationByText = [](Civ& c, std::string_view exactText) {
                c.notifications.erase(
                    std::remove_if(c.notifications.begin(),
                                   c.notifications.end(),
                                   [exactText](const civilization::Notification& n) {
                                       return n.text() == exactText;
                                   }),
                    c.notifications.end());
            };
        }
        if (!h.addCivPopupAlert) {
            h.addCivPopupAlert = [](Civ& c, const civilization::PopupAlert& alert) {
                c.popupAlerts.push_back(alert);
            };
        }
        if (!h.placeUnitNearTileByName) {
            h.placeUnitNearTileByName = [](Civ& c, const map::HexCoord& pos, const std::string& name) {
                return c.units.placeUnitNearTile(pos, name);
            };
        }
        if (!h.placeUnitNearTileByBaseUnit) {
            h.placeUnitNearTileByBaseUnit =
                [](Civ& c, const map::HexCoord& pos, const models::ruleset::unit::BaseUnit& bu,
                   std::optional<int> unitId) {
                    return c.units.placeUnitNearTile(pos, bu, unitId);
                };
        }
        if (!h.destroyCiv) {
            h.destroyCiv = [](Civ& c, const std::optional<map::HexCoord>& loc) { c.destroy(loc); };
        }
        if (!h.cityStateThreateningBarbarianKilledBy) {
            h.cityStateThreateningBarbarianKilledBy = [](Civ& cs, Civ& killer) {
                cs.cityStateFunctions.threateningBarbarianKilledBy(killer);
            };
        }
        if (!h.cityStateDestroyed) {
            h.cityStateDestroyed = [](Civ& cs, Civ& attacker) {
                cs.cityStateFunctions.cityStateDestroyed(attacker);
            };
        }
        if (!h.questManagerMilitaryUnitKilledBy) {
            h.questManagerMilitaryUnitKilledBy = [](Civ& cs, Civ& killer, const Civ& killed) {
                cs.questManager.militaryUnitKilledBy(killer, killed);
            };
        }
        if (!h.getGameSettings) {
            h.getGameSettings = []() -> const models::metadata::GameSettings* {
                return UncivGame::isCurrentInitialized() ? &UncivGame::current().settings
                                                        : nullptr;
            };
        }
        if (!h.addCompletedTutorialTask) {
            h.addCompletedTutorialTask = [](const std::string& tutorialTask) {
                if (UncivGame::isCurrentInitialized()) {
                    UncivGame::current().settings.addCompletedTutorialTask(tutorialTask);
                }
            };
        }
        battle::Battle::setRuntimeHooks(std::move(h));
    }

    // 12b. ICombatant BattleRuntimeHooks
    {
        auto h = battle::ICombatant::getRuntimeHooks();
        if (!h.getCivTechsResearchedCount) {
            h.getCivTechsResearchedCount = [](const Civ& civ) -> std::size_t {
                return civ.tech.techsResearched.size();
            };
        }
        if (!h.getCivUnitById) {
            h.getCivUnitById = [](const Civ& civ, int unitId) -> map::mapunit::MapUnit* {
                return const_cast<Civ&>(civ).units.getUnitById(unitId);
            };
        }
        battle::ICombatant::setRuntimeHooks(std::move(h));
    }

    // 13. City & city sub-manager RuntimeHooks
    {
        auto h = city::City::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoTileMap) h.getGameInfoTileMap = [](GameInfo& gi) { return &gi.tileMap; };
        if (!h.getGameInfoParameters) {
            h.getGameInfoParameters = [](const GameInfo& gi) { return &gi.gameParameters; };
        }
        if (!h.getGameInfoSpeed) h.getGameInfoSpeed = [](const GameInfo& gi) { return &gi.speed; };
        if (!h.getGameInfoDifficulty) {
            h.getGameInfoDifficulty = [](const GameInfo& gi) { return &gi.getDifficulty(); };
        }
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.isGameInfoReligionEnabled) {
            h.isGameInfoReligionEnabled = [](const GameInfo& gi) { return gi.isReligionEnabled(); };
        }
        if (!h.isGameInfoUsersTurn) {
            h.isGameInfoUsersTurn = [](const GameInfo& gi) {
                return UncivGame::isCurrentInitialized() && GUI::isWorldLoaded()
                           ? GUI::isMyTurn()
                           : (gi.currentPlayerCiv != nullptr && gi.currentPlayerCiv->isHuman());
            };
        }
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getGameInfoCivilization) {
            h.getGameInfoCivilization = [](GameInfo& gi, const std::string& id) {
                return gi.getCivilizationOrNull(id);
            };
        }
        if (!h.getGameInfoAliveMajorCivs) {
            h.getGameInfoAliveMajorCivs = [](const GameInfo& gi) { return gi.getAliveMajorCivs(); };
        }
        if (!h.getGameInfoAliveCityStates) {
            h.getGameInfoAliveCityStates = [](const GameInfo& gi) { return gi.getAliveCityStates(); };
        }
        if (!h.getGameInfoCities) h.getGameInfoCities = [](const GameInfo& gi) { return gi.getCities(); };
        if (!h.getGameInfoInternationalProject) {
            h.getGameInfoInternationalProject = [](GameInfo& gi, const std::string& name) {
                return gi.getInternationalProject(std::string_view(name));
            };
        }
        if (!h.getOrCreateGameInfoInternationalProject) {
            h.getOrCreateGameInfoInternationalProject = [](GameInfo& gi, const std::string& name) {
                return &gi.getOrCreateInternationalProject(name);
            };
        }
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.getCivPlayerId) h.getCivPlayerId = [](const Civ& c) { return c.playerId; };
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivNation) h.getCivNation = [](const Civ& c) { return c.getNationOrNull(); };
        if (!h.getCivDifficulty) h.getCivDifficulty = [](const Civ& c) { return &c.getDifficulty(); };
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.isCivAI) h.isCivAI = [](const Civ& c) { return c.isAI(); };
        if (!h.isCivCurrentPlayer) h.isCivCurrentPlayer = [](const Civ& c) { return c.isCurrentPlayer(); };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivAlive) h.isCivAlive = [](const Civ& c) { return c.isAlive(); };
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivCapital) h.getCivCapital = [](const Civ& c) { return c.getCapital(); };
        if (!h.getCivDisabledCityConstructions) {
            h.getCivDisabledCityConstructions = [](const Civ& c) {
                return c.disabledCityConstructions;
            };
        }
        if (!h.getCivCityCapitalConnectionMediums) {
            h.getCivCityCapitalConnectionMediums =
                [](const Civ& c, const city::City& city)
                -> std::optional<gdx::OrderedSet<city::CapitalConnectionMedium>> {
                if (const auto* setPtr =
                        c.cache.citiesConnectedToCapitalToMediums.getPtr(
                            const_cast<city::City*>(&city))) {
                    return *setPtr;
                }
                return std::nullopt;
            };
        }
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.civKnowsCiv) h.civKnowsCiv = [](const Civ& a, const Civ& b) { return a.knows(b); };
        if (!h.getCivKnownCivs) h.getCivKnownCivs = [](const Civ& c) { return c.getKnownCivs(); };
        if (!h.civHasExplored) {
            h.civHasExplored = [](const Civ& c, const map::tile::Tile& t) { return c.hasExplored(t); };
        }
        if (!h.civMatchesFilter) {
            h.civMatchesFilter = [](const Civ& c, std::string_view f, const GameContext& s, bool mf) {
                return c.matchesFilter(f, s, mf);
            };
        }
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut, const GameContext& s) {
                return c.getMatchingUniques(ut, s);
            };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.getCivTriggeredUniques) {
            h.getCivTriggeredUniques = [](const Civ& c, UniqueType ut, const GameContext& s,
                                          const std::function<bool(const Unique&)>& tf) {
                return c.getTriggeredUniques(ut, s, tf);
            };
        }
        if (!h.forEachCivTriggeredUnique) {
            h.forEachCivTriggeredUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                             const std::function<bool(const Unique&)>& tf,
                                             bool ignoreCities,
                                             const std::function<void(const Unique&)>& op) {
                c.forEachTriggeredUnique(ut, s, tf, ignoreCities, op);
            };
        }
        if (!h.getCivReligion) {
            h.getCivReligion = [](const Civ& c) -> const models::Religion* {
                return c.religionManager.religion;
            };
        }
        if (!h.getCivReligionState) {
            h.getCivReligionState = [](const Civ& c) {
                return toTriggerReligionState(c.religionManager.religionState());
            };
        }
        if (!h.getCivHappiness) h.getCivHappiness = [](const Civ& c) { return c.getHappiness(); };
        if (!h.isCivInGoldenAge) {
            h.isCivInGoldenAge = [](const Civ& c) { return c.goldenAges.isGoldenAge(); };
        }
        if (!h.getCivUnitSupplyDeficit) {
            h.getCivUnitSupplyDeficit = [](const Civ& c) { return c.stats.getUnitSupplyDeficit(); };
        }
        if (!h.getCivUnitSupplyProductionPenalty) {
            h.getCivUnitSupplyProductionPenalty = [](const Civ& c) {
                return c.stats.getUnitSupplyProductionPenalty();
            };
        }
        if (!h.getCivGoldPercentConvertedToScience) {
            h.getCivGoldPercentConvertedToScience = [](const Civ& c) {
                return c.tech.goldPercentConvertedToScience;
            };
        }
        if (!h.getCivStatReserve) {
            h.getCivStatReserve = [](const Civ& c, Stat s) { return c.getStatReserve(s); };
        }
        if (!h.getCivGameResource) {
            h.getCivGameResource = [](const Civ& c, const models::stats::GameResource& r) {
                return c.getGameResource(r);
            };
        }
        if (!h.civHasResource) {
            h.civHasResource = [](const Civ& c, const models::ruleset::tile::TileResource& r) {
                return c.hasResource(r);
            };
        }
        if (!h.getCivResourcesByName) {
            h.getCivResourcesByName = [](const Civ& c) { return c.getCivResourcesByName(); };
        }
        if (!h.getCivFreeBuildingNames) {
            h.getCivFreeBuildingNames = [](const Civ& c, const city::City& city) {
                return c.civConstructions.getFreeBuildingNames(city);
            };
        }
        if (!h.getCivCapitalCityIndicator) {
            h.getCivCapitalCityIndicator = [](const Civ& c, const city::City* city) {
                return c.capitalCityIndicator(city);
            };
        }
        if (!h.getCivEquivalentBuilding) {
            h.getCivEquivalentBuilding = [](const Civ& c, const models::ruleset::Building& b) {
                return &c.getEquivalentBuilding(b);
            };
        }
        if (!h.getCivEquivalentUnit) {
            h.getCivEquivalentUnit = [](const Civ& c, const models::ruleset::unit::BaseUnit& u) {
                return &c.getEquivalentUnit(u);
            };
        }
        if (!h.civIsTechResearched) {
            h.civIsTechResearched = [](const Civ& c, std::string_view tech) {
                return c.tech.isResearched(std::string(tech));
            };
        }
        if (!h.civCanResearchTech) {
            h.civCanResearchTech = [](const Civ& c, const std::string& tech) {
                return c.tech.canBeResearched(tech);
            };
        }
        if (!h.civCostOfTech) {
            h.civCostOfTech = [](const Civ& c, const std::string& tech) {
                return c.tech.costOfTech(tech);
            };
        }
        if (!h.getCivCitiesCreated) h.getCivCitiesCreated = [](const Civ& c) { return c.citiesCreated; };
        if (!h.isCivProximityNeighbors) {
            h.isCivProximityNeighbors = [](const Civ& a, const Civ& b) {
                return a.getProximity(b) == civilization::Proximity::Neighbors;
            };
        }
        if (!h.addCivCity) {
            h.addCivCity = [](Civ& c, const std::shared_ptr<city::City>& cityPtr) {
                c.cities.push_back(cityPtr);
            };
        }
        if (!h.removeCivCity) {
            h.removeCivCity = [](Civ& c, city::City& cityRef) {
                c.cities.erase(
                    std::remove_if(c.cities.begin(),
                                   c.cities.end(),
                                   [&cityRef](const std::shared_ptr<city::City>& p) {
                                       return p.get() == &cityRef;
                                   }),
                    c.cities.end());
            };
        }
        if (!h.incrementCivCitiesCreated) {
            h.incrementCivCitiesCreated = [](Civ& c) { ++c.citiesCreated; };
        }
        if (!h.setCivHasEverOwnedOriginalCapital) {
            h.setCivHasEverOwnedOriginalCapital = [](Civ& c, bool val) {
                c.hasEverOwnedOriginalCapital = val;
            };
        }
        if (!h.setCivShouldOpenPolicyPicker) {
            h.setCivShouldOpenPolicyPicker = [](Civ& c, bool val) {
                c.policies.shouldOpenPolicyPicker = val;
            };
        }
        if (!h.civGainStockpiledResource) {
            h.civGainStockpiledResource =
                [](Civ& c, const models::ruleset::tile::TileResource& r, int amt) {
                    c.gainStockpiledResource(r, amt);
                };
        }
        if (!h.addCivStat) h.addCivStat = [](Civ& c, Stat s, int amt) { c.addStat(s, amt); };
        if (!h.addCivGameResource) {
            h.addCivGameResource = [](Civ& c, const models::stats::GameResource& r, int amt) {
                c.addGameResource(r, amt);
            };
        }
        if (!h.addCivGold) h.addCivGold = [](Civ& c, int amt) { c.addGold(amt); };
        if (!h.addCivScience) h.addCivScience = [](Civ& c, int amt) { c.tech.addScience(amt); };
        if (!h.moveCivCapitalToNextLargest) {
            h.moveCivCapitalToNextLargest = [](Civ& c, const city::City* oldCap) {
                c.moveCapitalToNextLargest(const_cast<city::City*>(oldCap));
            };
        }
        if (!h.moveCivCapitalTo) {
            h.moveCivCapitalTo = [](Civ& c, city::City& newCap, const city::City* oldCap) {
                c.moveCapitalTo(&newCap, const_cast<city::City*>(oldCap));
            };
        }
        if (!h.updateCivStatsForNextTurn) {
            h.updateCivStatsForNextTurn = [](Civ& c) { c.updateStatsForNextTurn(); };
        }
        if (!h.updateCivResources) h.updateCivResources = [](Civ& c) { c.cache.updateCivResources(); };
        if (!h.updateCivOurTiles) h.updateCivOurTiles = [](Civ& c) { c.cache.updateOurTiles(); };
        if (!h.updateCivCitiesConnectedToCapital) {
            h.updateCivCitiesConnectedToCapital = [](Civ& c, bool initial) {
                c.cache.updateCitiesConnectedToCapital(initial);
            };
        }
        if (!h.updateCivHasActiveEnemyMovementPenalty) {
            h.updateCivHasActiveEnemyMovementPenalty = [](Civ& c) {
                c.cache.updateHasActiveEnemyMovementPenalty();
            };
        }
        if (!h.updateCivProximityBothWays) {
            h.updateCivProximityBothWays = [](Civ& a, Civ& b) {
                a.updateProximity(b);
                b.updateProximity(a);
            };
        }
        if (!h.civTryAddFreeBuildings) {
            h.civTryAddFreeBuildings = [](Civ& c) { c.civConstructions.tryAddFreeBuildings(); };
        }
        if (!h.incrementCivBuiltItemsWithIncreasingCost) {
            h.incrementCivBuiltItemsWithIncreasingCost = [](Civ& c, const std::string& name, int delta) {
                c.civConstructions.builtItemsWithIncreasingCost.add(name, delta);
            };
        }
        if (!h.incrementCivBoughtItemsWithIncreasingPrice) {
            h.incrementCivBoughtItemsWithIncreasingPrice =
                [](Civ& c, const std::string& name, int delta) {
                    c.civConstructions.boughtItemsWithIncreasingPrice.add(name, delta);
                };
        }
        if (!h.addCivPopupAlert) {
            h.addCivPopupAlert = [](Civ& c, const civilization::PopupAlert& alert) {
                c.popupAlerts.push_back(alert);
            };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.makeCivilizationsMeet) {
            h.makeCivilizationsMeet = [](Civ& a, Civ& b) {
                a.diplomacyFunctions.makeCivilizationsMeet(b);
            };
        }
        if (!h.setDiplomacyFlag) {
            h.setDiplomacyFlag = [](Civ& a, Civ& b, std::string_view flag, int amt, bool adjust) {
                if (auto fl = civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(flag)) {
                    if (auto* dm = a.getDiplomacyManager(b)) dm->setFlag(*fl, amt, adjust);
                }
            };
        }
        if (!h.addDiplomacyModifier) {
            h.addDiplomacyModifier = [](Civ& a, Civ& b, std::string_view modName, float amt) {
                if (auto mod = civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(modName)) {
                    if (auto* dm = a.getDiplomacyManager(b)) dm->addModifier(*mod, amt);
                }
            };
        }
        if (!h.addDiplomacyModifierOrMeet) {
            h.addDiplomacyModifierOrMeet = [](Civ& a, Civ& b, std::string_view modName, float amt) {
                if (auto mod = civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(modName)) {
                    a.getDiplomacyManagerOrMeet(b).addModifier(*mod, amt);
                }
            };
        }
        if (!h.resetResurrectedCivDiplomacy) {
            h.resetResurrectedCivDiplomacy = [](Civ& resurrectedCiv) {
                for (auto& [key, dm] : resurrectedCiv.diplomacy) {
                    if (dm.diplomaticStatus == civilization::diplomacy::DiplomaticStatus::War) {
                        dm.makePeace();
                    }
                    dm.flagsCountdown.clear();
                    dm.diplomaticModifiers.clear();
                    auto& otherDm = dm.otherCivDiplomacy();
                    otherDm.flagsCountdown.clear();
                    otherDm.diplomaticModifiers.clear();
                }
            };
        }
        if (!h.getCityStateOtherAliveMajorInfluences) {
            h.getCityStateOtherAliveMajorInfluences = [](const Civ& cs, const Civ& excluding) {
                std::vector<float> out;
                for (const auto& [key, dm] : cs.diplomacy) {
                    const Civ& other = dm.otherCiv();
                    if (&other != &excluding && other.isMajorCiv && other.isAlive()) {
                        out.push_back(dm.getInfluence());
                    }
                }
                return out;
            };
        }
        if (!h.getCityStateDiplomacyInfluenceOrMeet) {
            h.getCityStateDiplomacyInfluenceOrMeet = [](Civ& cs, Civ& majorCiv) {
                return cs.getDiplomacyManagerOrMeet(majorCiv).getInfluence();
            };
        }
        if (!h.setCityStateDiplomacyInfluenceOrMeet) {
            h.setCityStateDiplomacyInfluenceOrMeet = [](Civ& cs, Civ& majorCiv, float influence) {
                cs.getDiplomacyManagerOrMeet(majorCiv).setInfluence(influence);
            };
        }
        if (!h.getCivAliveWarOpponents) {
            h.getCivAliveWarOpponents = [](const Civ& c) { return c.getCivsAtWarWith(); };
        }
        if (!h.battleDestroyIfDefeated) {
            h.battleDestroyIfDefeated = [](Civ& conquered, Civ& conquering, const map::HexCoord& loc) {
                battle::Battle::destroyIfDefeated(conquered, conquering, loc);
            };
        }
        if (!h.getGameSettings) {
            h.getGameSettings = []() -> const models::metadata::GameSettings* {
                return UncivGame::isCurrentInitialized() ? &UncivGame::current().settings
                                                        : nullptr;
            };
        }
        if (!h.setUpdateWorldOnNextRender) {
            h.setUpdateWorldOnNextRender = []() { GUI::setUpdateWorldOnNextRender(); };
        }
        city::City::setRuntimeHooks(std::move(h));
    }

    {
        auto h = city::CityResources::getRuntimeHooks();
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.getCivCityStateResource) {
            h.getCivCityStateResource = [](const Civ& c) { return c.cityStateResource; };
        }
        if (!h.getCivResourceAmount) {
            h.getCivResourceAmount = [](const Civ& c, const models::ruleset::tile::TileResource& r) {
                return c.getResourceAmount(r);
            };
        }
        if (!h.getCivFreeBuildingNames) {
            h.getCivFreeBuildingNames = [](const Civ& c, const city::City& city) {
                return c.civConstructions.getFreeBuildingNames(city);
            };
        }
        city::CityResources::setRuntimeHooks(std::move(h));
    }
    {
        auto h = city::GreatPersonPointsBreakdown::getRuntimeHooks();
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.getCivKnownCivs) {
            h.getCivKnownCivs = [](const Civ& c) {
                const auto known = c.getKnownCivs();
                return std::vector<const Civ*>(known.begin(), known.end());
            };
        }
        if (!h.civHasDeclarationOfFriendship) {
            h.civHasDeclarationOfFriendship = [](const Civ& a, const Civ& b) {
                const auto* dm = a.getDiplomacyManager(b);
                return dm != nullptr &&
                       dm->hasFlag(civilization::diplomacy::DiplomacyFlags::DeclarationOfFriendship);
            };
        }
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut) {
                return c.getMatchingUniques(ut);
            };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        city::GreatPersonPointsBreakdown::setRuntimeHooks(std::move(h));
    }
    {
        auto h = city::managers::CityEspionageManager::getRuntimeHooks();
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getCivSpyList) {
            h.getCivSpyList = [](const Civ& c) {
                std::vector<models::Spy*> out;
                for (const auto& s : c.espionageManager.spyList) if (s) out.push_back(s.get());
                return out;
            };
        }
        if (!h.getCivSpiesInCity) {
            h.getCivSpiesInCity = [](const Civ& c, const city::City& city) {
                std::vector<models::Spy*> out;
                for (const auto& s : c.espionageManager.spyList) {
                    if (s && s->getCityOrNull() == &city) out.push_back(s.get());
                }
                return out;
            };
        }
        if (!h.getSpyCityOrNull) {
            h.getSpyCityOrNull = [](const models::Spy& spy) { return spy.getCityOrNull(); };
        }
        if (!h.moveSpyTo) {
            h.moveSpyTo = [](models::Spy& spy, city::City* dest) { spy.moveTo(dest); };
        }
        city::managers::CityEspionageManager::setRuntimeHooks(std::move(h));
    }
    {
        auto h = city::managers::CityExpansionManager::getRuntimeHooks();
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getGameInfoSpeedCultureCostModifier) {
            h.getGameInfoSpeedCultureCostModifier = [](const GameInfo& gi) {
                return gi.speed.cultureCostModifier;
            };
        }
        if (!h.getGameInfoSpeedGoldCostModifier) {
            h.getGameInfoSpeedGoldCostModifier = [](const GameInfo& gi) {
                return gi.speed.goldCostModifier;
            };
        }
        if (!h.isGameInfoGodMode) {
            h.isGameInfoGodMode = [](const GameInfo& gi) { return gi.gameParameters.godMode; };
        }
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.getCivGold) h.getCivGold = [](const Civ& c) { return c.gold; };
        if (!h.addCivGold) h.addCivGold = [](Civ& c, int amt) { c.addGold(amt); };
        if (!h.canCivSeeResource) {
            h.canCivSeeResource = [](const Civ& c, const models::ruleset::tile::TileResource* r) {
                return c.canSeeResource(r);
            };
        }
        if (!h.civHasExplored) {
            h.civHasExplored = [](const Civ& c, const map::tile::Tile& t) { return c.hasExplored(t); };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.updateCivOurTiles) h.updateCivOurTiles = [](Civ& c) { c.cache.updateOurTiles(); };
        if (!h.canCivPassThroughTiles) {
            h.canCivPassThroughTiles = [](const Civ& passing, const Civ& owner) {
                return passing.diplomacyFunctions.canPassThroughTiles(owner);
            };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<models::ruleset::unique::TriggerNotificationAction>& actions,
                   models::ruleset::unique::TriggerNotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(
                        text,
                        convertTriggerActions(actions),
                        civilization::NotificationCategoryUtil::fromTriggerCategory(cat),
                        icons);
                };
        }
        city::managers::CityExpansionManager::setRuntimeHooks(std::move(h));
    }
    {
        auto h = city::managers::CityPopulationManager::getRuntimeHooks();
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getGameInfoSpeedModifier) {
            h.getGameInfoSpeedModifier = [](const GameInfo& gi) { return gi.speed.modifier; };
        }
        if (!h.getGameInfoAiCityGrowthModifier) {
            h.getGameInfoAiCityGrowthModifier = [](const GameInfo& gi) {
                return gi.getDifficulty().aiCityGrowthModifier;
            };
        }
        if (!h.isGameInfoReligionEnabled) {
            h.isGameInfoReligionEnabled = [](const GameInfo& gi) { return gi.isReligionEnabled(); };
        }
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<models::ruleset::unique::TriggerNotificationAction>& actions,
                   models::ruleset::unique::TriggerNotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(
                        text,
                        convertTriggerActions(actions),
                        civilization::NotificationCategoryUtil::fromTriggerCategory(cat),
                        icons);
                };
        }
        city::managers::CityPopulationManager::setRuntimeHooks(std::move(h));
    }
    {
        auto h = city::managers::CityReligionManager::getRuntimeHooks();
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.isGameInfoReligionEnabled) {
            h.isGameInfoReligionEnabled = [](const GameInfo& gi) { return gi.isReligionEnabled(); };
        }
        if (!h.getGameInfoReligiousPressureAdjacentCity) {
            h.getGameInfoReligiousPressureAdjacentCity = [](const GameInfo& gi) {
                return gi.speed.religiousPressureAdjacentCity;
            };
        }
        if (!h.getGameInfoSpeedModifier) {
            h.getGameInfoSpeedModifier = [](const GameInfo& gi) { return gi.speed.modifier; };
        }
        if (!h.getGameInfoReligion) {
            h.getGameInfoReligion = [](const GameInfo& gi, const std::string& name) {
                return gi.religions.getPtr(name);
            };
        }
        if (!h.getGameInfoCities) {
            h.getGameInfoCities = [](const GameInfo& gi) {
                const auto cities = gi.getCities();
                return std::vector<const city::City*>(cities.begin(), cities.end());
            };
        }
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut) {
                return c.getMatchingUniques(ut);
            };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.addCivStat) h.addCivStat = [](Civ& c, Stat s, int amt) { c.addStat(s, amt); };
        if (!h.civHasExplored) {
            h.civHasExplored = [](const Civ& c, const map::tile::Tile& t) { return c.hasExplored(t); };
        }
        if (!h.updateCivResources) h.updateCivResources = [](Civ& c) { c.cache.updateCivResources(); };
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<models::ruleset::unique::TriggerNotificationAction>& actions,
                   models::ruleset::unique::TriggerNotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(
                        text,
                        convertTriggerActions(actions),
                        civilization::NotificationCategoryUtil::fromTriggerCategory(cat),
                        icons);
                };
        }
        if (!h.getReligionFoundingCiv) {
            h.getReligionFoundingCiv = [](const models::Religion& rel) -> Civ* {
                return rel.foundingCivPtr();
            };
        }
        if (!h.getReligionName) {
            h.getReligionName = [](const models::Religion& r) -> std::string { return r.name; };
        }
        if (!h.isReligionMajorReligion) {
            h.isReligionMajorReligion = [](const models::Religion& r) { return r.isMajorReligion(); };
        }
        if (!h.getReligionFollowerBeliefUniqueMap) {
            h.getReligionFollowerBeliefUniqueMap =
                [](const models::Religion& r) -> const models::ruleset::unique::UniqueMap* {
                return &r.followerBeliefUniqueMap;
            };
        }
        city::managers::CityReligionManager::setRuntimeHooks(std::move(h));
    }

    // 14. Civilization core, transients, diplomacy & managers RuntimeHooks
    {
        auto h = civilization::CivConstructions::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivRuleset) {
            h.getCivRuleset = [](const Civ& c) -> const models::ruleset::Ruleset* {
                return c.gameInfo ? &c.gameInfo->ruleset : nullptr;
            };
        }
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivUnits) h.getCivUnits = [](const Civ& c) { return c.units.getCivUnits(); };
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut, const GameContext& s) {
                return c.getMatchingUniques(ut, s);
            };
        }
        if (!h.getCivEquivalentBuildingByName) {
            h.getCivEquivalentBuildingByName = [](const Civ& c, const std::string& name) {
                return &c.getEquivalentBuilding(name);
            };
        }
        if (!h.getCivEquivalentBuilding) {
            h.getCivEquivalentBuilding = [](const Civ& c, const models::ruleset::Building& b) {
                return &c.getEquivalentBuilding(b);
            };
        }
        if (!h.getCivVictoryManager) {
            h.getCivVictoryManager = [](const Civ& c) { return &c.victoryManager; };
        }
        if (!h.getCivSpaceshipPartCount) {
            h.getCivSpaceshipPartCount = [](const Civ& c, const std::string& name) {
                return c.victoryManager.currentsSpaceshipParts.get(name);
            };
        }
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.getCityLocalMatchingUniques) {
            h.getCityLocalMatchingUniques = [](const city::City& c, UniqueType ut, const GameContext& ctx) {
                return c.getLocalMatchingUniques(ut, ctx);
            };
        }
        if (!h.getCityConstructionQueue) {
            h.getCityConstructionQueue = [](const city::City& c) {
                return c.cityConstructions.getConstructionQueue();
            };
        }
        if (!h.getCityFreeBuildingsProvidedFromThisCity) {
            h.getCityFreeBuildingsProvidedFromThisCity =
                [](const city::City& c, const std::string& targetCityId) -> gdx::OrderedSet<std::string> {
                const auto* p = c.cityConstructions.freeBuildingsProvidedFromThisCity.getPtr(targetCityId);
                return p ? *p : gdx::OrderedSet<std::string>{};
            };
        }
        if (!h.getCityCheapestStatBuilding) {
            h.getCityCheapestStatBuilding = [](const city::City& c, Stat stat) {
                return c.cityConstructions.cheapestStatBuilding(stat);
            };
        }
        if (!h.isBuildingBuildableInCity) {
            h.isBuildingBuildableInCity = [](const city::City& c, const models::ruleset::Building& b) {
                return b.isBuildable(c.cityConstructions);
            };
        }
        civilization::CivConstructions::setRuntimeHooks(std::move(h));
    }
    {
        auto h = civilization::CivRankingHistory::getRuntimeHooks();
        if (!h.getCivTurn) h.getCivTurn = [](const Civ& c) { return c.gameInfo ? c.gameInfo->turns : 0; };
        if (!h.getStatForRanking) {
            h.getStatForRanking = [](const Civ& c, civilization::RankingType rt) {
                return c.getStatForRanking(rt);
            };
        }
        civilization::CivRankingHistory::setRuntimeHooks(std::move(h));
    }
    {
        auto h = civilization::ExploredRegion::getRuntimeHooks();
        if (!h.civHasExplored) {
            h.civHasExplored = [](const Civ& c, const map::tile::Tile& t) { return c.hasExplored(t); };
        }
        civilization::ExploredRegion::setRuntimeHooks(std::move(h));
    }
    {
        auto h = civilization::NotificationAction::getRuntimeHooks();
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.openCityScreen) {
            h.openCityScreen = [](ui::screens::worldscreen::WorldScreen& ws, const map::HexCoord& cityLocation) {
                if (!ws.gameInfo || !ws.selectedGameView) return;
                const map::tile::Tile* tile = ws.gameInfo->tileMap.getOrNull(cityLocation);
                if (!tile || !tile->getCity()) return;
                auto cityView = ws.selectedGameView->getCityView(*tile->getCity());
                if (cityView.isOwnedByViewer()) {
                    GUI::pushScreen([cv = std::move(cityView)]() -> std::shared_ptr<ui::screens::basescreen::BaseScreen> {
                        return std::make_shared<ui::screens::cityscreen::CityScreen>(cv);
                    });
                }
            };
        }
        if (!h.getWorldScreenCivByName) {
            h.getWorldScreenCivByName = [](ui::screens::worldscreen::WorldScreen& ws,
                                           const std::string& name) -> Civ* {
                return ws.gameInfo ? ws.gameInfo->getCivilizationOrNull(name) : nullptr;
            };
        }
        if (!h.openDiplomacyScreen) {
            h.openDiplomacyScreen = [](ui::screens::worldscreen::WorldScreen& ws,
                                       civilization::Civilization& otherCiv,
                                       bool showTrade) {
                if (!ws.selectedGameView || !ws.selectedCiv) return;
                auto civView = ws.selectedGameView->getCivView(*ws.selectedCiv);
                const view::ForeignCivView foreignViewCopy =
                    ws.selectedGameView->getForeignCivView(otherCiv);
                GUI::pushScreen([cv = std::move(civView), fv = foreignViewCopy, showTrade]()
                    -> std::shared_ptr<ui::screens::basescreen::BaseScreen> {
                    return std::make_shared<ui::screens::diplomacyscreen::DiplomacyScreen>(
                        cv, fv, std::nullopt, showTrade);
                });
            };
        }
        if (!h.openMayaLongCountPopup) {
            h.openMayaLongCountPopup = [](ui::screens::worldscreen::WorldScreen& ws) {
                if (ws.selectedCiv && ws.gameInfo) {
                    ui::components::MayaCalendar::openPopup(ws, *ws.selectedCiv,
                                                            ws.gameInfo->getYear());
                }
            };
        }
        if (!h.getWorldScreenSelectedCivUnitById) {
            h.getWorldScreenSelectedCivUnitById =
                [](ui::screens::worldscreen::WorldScreen& ws, int unitId) -> map::mapunit::MapUnit* {
                return ws.selectedCiv ? ws.selectedCiv->units.getUnitById(unitId) : nullptr;
            };
        }
        if (!h.getWorldScreenTileMap) {
            h.getWorldScreenTileMap = [](ui::screens::worldscreen::WorldScreen& ws) -> map::TileMap* {
                return ws.gameInfo ? &ws.gameInfo->tileMap : nullptr;
            };
        }
        if (!h.openPromotionPicker) {
            h.openPromotionPicker = [](ui::screens::worldscreen::WorldScreen& ws,
                                       map::mapunit::MapUnit& unit) {
                if (!ws.selectedGameView) return;
                auto unitView = ws.selectedGameView->getMapUnitView(unit);
                GUI::pushScreen([uv = std::move(unitView)]()
                    -> std::shared_ptr<ui::screens::basescreen::BaseScreen> {
                    return std::make_shared<ui::screens::pickerscreens::PromotionPickerScreen>(uv);
                });
            };
        }
        if (!h.openPolicyPicker) {
            h.openPolicyPicker = [](ui::screens::worldscreen::WorldScreen& ws,
                                    const std::optional<std::string>& select) {
                if (!ws.selectedCiv) return;
                Civ* civ = ws.selectedCiv;
                const bool canChange = ws.canChangeState();
                GUI::pushScreen([civ, canChange, select]()
                    -> std::shared_ptr<ui::screens::basescreen::BaseScreen> {
                    return std::make_shared<ui::screens::pickerscreens::PolicyPickerScreen>(
                        *civ, canChange, select);
                });
            };
        }
        if (!h.openURI) {
            h.openURI = [](const std::string& url) -> bool {
                return gdx::Gdx::net().openURI(url);
            };
        }
        civilization::NotificationAction::setRuntimeHooks(std::move(h));
    }
    {
        auto h = civilization::NotificationIcon::getRuntimeHooks();
        if (!h.getTechIconPortrait) {
            h.getTechIconPortrait = [](const std::string& techName,
                                       float circleSize) -> std::shared_ptr<gdx::Actor> {
                return ui::images::ImageGetter::getTechIconPortrait(techName, circleSize);
            };
        }
        if (!h.getNationPortrait) {
            h.getNationPortrait = [](const models::ruleset::nation::Nation& nation,
                                     float size) -> std::shared_ptr<gdx::Actor> {
                return ui::images::ImageGetter::getNationPortrait(nation, size);
            };
        }
        if (!h.getUnitIcon) {
            h.getUnitIcon = [](const models::ruleset::unit::BaseUnit& unit) -> std::shared_ptr<gdx::Actor> {
                return ui::images::ImageGetter::getUnitIcon(unit);
            };
        }
        if (!h.getPromotionPortrait) {
            h.getPromotionPortrait = [](const std::string& promotionName,
                                        float size) -> std::shared_ptr<gdx::Actor> {
                return ui::images::ImageGetter::getPromotionPortrait(promotionName, size);
            };
        }
        if (!h.getResourcePortrait) {
            h.getResourcePortrait = [](const std::string& resourceName,
                                       float size) -> std::shared_ptr<gdx::Actor> {
                return ui::images::ImageGetter::getResourcePortrait(resourceName, size);
            };
        }
        civilization::NotificationIcon::setRuntimeHooks(std::move(h));
    }
    {
        auto h = civilization::PopupAlert::getRuntimeHooks();
        if (!h.getCivilizationByName) {
            h.getCivilizationByName = [](Civ& c, const std::string& name) -> Civ* {
                return c.gameInfo ? c.gameInfo->getCivilizationOrNull(name) : nullptr;
            };
        }
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.isCityState) h.isCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isMajorCiv) h.isMajorCiv = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isOneCityChallenger) {
            h.isOneCityChallenger = [](const Civ& c) { return c.isOneCityChallenger(); };
        }
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.getSpeedDealDuration) {
            h.getSpeedDealDuration = [](const Civ& c) {
                return c.gameInfo ? c.gameInfo->speed.dealDuration : 30;
            };
        }
        if (!h.getCivTileMap) {
            h.getCivTileMap = [](Civ& c) { return c.gameInfo ? &c.gameInfo->tileMap : nullptr; };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.getCityById) {
            h.getCityById = [](Civ& c, const std::string& cityId) -> city::City* {
                for (auto& cityPtr : c.cities) {
                    if (cityPtr && cityPtr->id == cityId) return cityPtr.get();
                }
                return nullptr;
            };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCityFoundingCiv) {
            h.getCityFoundingCiv = [](const city::City& c) { return c.getFoundingCivObject(); };
        }
        if (!h.puppetCity) h.puppetCity = [](city::City& c, Civ& newCiv) { c.puppetCity(newCiv); };
        if (!h.liberateCity) {
            h.liberateCity = [](city::City& c, Civ& conqueringCiv) { c.liberateCity(conqueringCiv); };
        }
        if (!h.getDiplomacyManager) {
            h.getDiplomacyManager = [](Civ& a, Civ& b) { return a.getDiplomacyManager(b); };
        }
        if (!h.setOtherCivDiplomacyFlag) {
            h.setOtherCivDiplomacyFlag = [](civilization::diplomacy::DiplomacyManager& dm,
                                            const std::string& flagName, int duration) {
                if (auto fl = civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(flagName)) {
                    dm.otherCivDiplomacy().setFlag(*fl, duration);
                }
            };
        }
        if (!h.declareWarForCityState) {
            h.declareWarForCityState = [](civilization::diplomacy::DiplomacyManager& dm,
                                          Civ& cs, const std::string& warTypeName) {
                dm.declareWarForCityState(
                    cs, civilization::diplomacy::WarTypeUtil::valueOf(warTypeName));
            };
        }
        if (!h.getCityStateNotificationActions) {
            h.getCityStateNotificationActions = [](const Civ& cs) {
                return cs.cityStateFunctions.getNotificationActions();
            };
        }
        if (!h.removeCityStateProtector) {
            h.removeCityStateProtector = [](Civ& cs, Civ& protector, bool forced) {
                cs.cityStateFunctions.removeProtectorCiv(protector, forced);
            };
        }
        if (!h.placeUnitNearTile) {
            h.placeUnitNearTile = [](Civ& owner, const map::HexCoord& loc, const std::string& name) {
                owner.units.placeUnitNearTile(loc, name);
            };
        }
        if (!h.addInfluenceToDiplomacyOrMeet) {
            h.addInfluenceToDiplomacyOrMeet = [](Civ& cs, Civ& other, float amt) {
                cs.getDiplomacyManagerOrMeet(other).addInfluence(amt);
            };
        }
        if (!h.setModifierOnDiplomacyOrMeet) {
            h.setModifierOnDiplomacyOrMeet = [](Civ& owner, Civ& other, const std::string& modName,
                                                float val) {
                if (auto mod = civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(modName)) {
                    owner.getDiplomacyManagerOrMeet(other).setModifier(*mod, val);
                }
            };
        }
        if (!h.captureOrConvertToWorker) {
            h.captureOrConvertToWorker = [](map::mapunit::MapUnit& captured, Civ& civ) {
                battle::BattleUnitCapture::captureOrConvertToWorker(captured, civ);
            };
        }
        civilization::PopupAlert::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::diplomacy::DiplomacyManager::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoSpeed) h.getGameInfoSpeed = [](const GameInfo& gi) { return &gi.speed; };
        if (!h.getGameInfoDifficulty) {
            h.getGameInfoDifficulty = [](const GameInfo& gi) { return &gi.getDifficulty(); };
        }
        if (!h.getGameInfoParameters) {
            h.getGameInfoParameters = [](const GameInfo& gi) { return &gi.gameParameters; };
        }
        if (!h.getGameInfoTileMap) {
            h.getGameInfoTileMap = [](const GameInfo& gi) {
                return const_cast<map::TileMap*>(&gi.tileMap);
            };
        }
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.isGameInfoEspionageEnabled) {
            h.isGameInfoEspionageEnabled = [](const GameInfo& gi) { return gi.isEspionageEnabled(); };
        }
        if (!h.isGameInfoReligionEnabled) {
            h.isGameInfoReligionEnabled = [](const GameInfo& gi) { return gi.isReligionEnabled(); };
        }
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getGameInfoCivilization) {
            h.getGameInfoCivilization = [](GameInfo& gi, const std::string& id) {
                return gi.getCivilizationOrNull(id);
            };
        }
        if (!h.getGameInfoCivsSorted) {
            h.getGameInfoCivsSorted = [](const GameInfo& gi, bool includeCS, bool includeDefeated,
                                         const std::function<bool(const Civ&)>& filter) {
                return gi.getCivsSorted(includeCS, includeDefeated, nullptr, filter);
            };
        }
        if (!h.getGameInfoAliveMajorCivs) {
            h.getGameInfoAliveMajorCivs = [](const GameInfo& gi) { return gi.getAliveMajorCivs(); };
        }
        if (!h.getGameInfoAliveCityStates) {
            h.getGameInfoAliveCityStates = [](const GameInfo& gi) { return gi.getAliveCityStates(); };
        }
        if (!h.getGameInfoCities) h.getGameInfoCities = [](const GameInfo& gi) { return gi.getCities(); };
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivNation) h.getCivNation = [](const Civ& c) { return c.getNationOrNull(); };
        if (!h.getCivPersonality) h.getCivPersonality = [](const Civ& c) { return &c.getPersonality(); };
        if (!h.getCivEra) h.getCivEra = [](const Civ& c) { return &c.getEra(); };
        if (!h.getCivPlayerType) h.getCivPlayerType = [](const Civ& c) { return c.playerType; };
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.isCivAIOrAutoPlaying) {
            h.isCivAIOrAutoPlaying = [](const Civ& c) { return c.isAIOrAutoPlaying(); };
        }
        if (!h.isCivCurrentPlayer) h.isCivCurrentPlayer = [](const Civ& c) { return c.isCurrentPlayer(); };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivBarbarian) h.isCivBarbarian = [](const Civ& c) { return c.isBarbarian; };
        if (!h.isCivSpectator) h.isCivSpectator = [](const Civ& c) { return c.isSpectator; };
        if (!h.isCivAlive) h.isCivAlive = [](const Civ& c) { return c.isAlive(); };
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.civKnowsCiv) h.civKnowsCiv = [](const Civ& a, const Civ& b) { return a.knows(b); };
        if (!h.getCivKnownCivs) h.getCivKnownCivs = [](const Civ& c) { return c.getKnownCivs(); };
        if (!h.getCivKnownCivsWithSpectators) {
            h.getCivKnownCivsWithSpectators = [](const Civ& c) { return c.getKnownCivsWithSpectators(); };
        }
        if (!h.getCivGold) h.getCivGold = [](const Civ& c) { return c.gold; };
        if (!h.getCivScienceForNextTurn) {
            h.getCivScienceForNextTurn = [](const Civ& c) { return c.stats.statsForNextTurn.science; };
        }
        if (!h.getCivResourceSupply) {
            h.getCivResourceSupply = [](const Civ& c) { return c.getCivResourceSupply(); };
        }
        if (!h.getCivResourceAmount) {
            h.getCivResourceAmount = [](const Civ& c, const std::string& name) {
                return c.getResourceAmount(name);
            };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivCapital) h.getCivCapital = [](const Civ& c) { return c.getCapital(); };
        if (!h.getCivUnitManager) h.getCivUnitManager = [](Civ& c) { return &c.units; };
        if (!h.getCivUnits) h.getCivUnits = [](const Civ& c) { return c.units.getCivUnits(); };
        if (!h.getCivTechManager) h.getCivTechManager = [](Civ& c) { return &c.tech; };
        if (!h.getCivTechManagerConst) h.getCivTechManagerConst = [](const Civ& c) { return &c.tech; };
        if (!h.getCivReligionManager) {
            h.getCivReligionManager = [](const Civ& c) { return &c.religionManager; };
        }
        if (!h.getCivDiplomacyFunctions) {
            h.getCivDiplomacyFunctions = [](Civ& c) { return &c.diplomacyFunctions; };
        }
        if (!h.getCivDiplomacyFunctionsConst) {
            h.getCivDiplomacyFunctionsConst = [](const Civ& c) { return &c.diplomacyFunctions; };
        }
        if (!h.getCivCityStateFunctions) {
            h.getCivCityStateFunctions = [](Civ& c) { return &c.cityStateFunctions; };
        }
        if (!h.getCivCityStateFunctionsConst) {
            h.getCivCityStateFunctionsConst = [](const Civ& c) { return &c.cityStateFunctions; };
        }
        if (!h.getCivDiplomacyValues) {
            h.getCivDiplomacyValues = [](const Civ& c) {
                std::vector<civilization::diplomacy::DiplomacyManager*> out;
                out.reserve(c.diplomacy.size());
                for (const auto& [k, dm] : c.diplomacy) {
                    out.push_back(const_cast<civilization::diplomacy::DiplomacyManager*>(&dm));
                }
                return out;
            };
        }
        if (!h.getCivDiplomacyManager) {
            h.getCivDiplomacyManager = [](const Civ& a, const Civ& b) {
                return const_cast<civilization::diplomacy::DiplomacyManager*>(
                    a.getDiplomacyManager(b));
            };
        }
        if (!h.getCivDiplomacyManagerOrMeet) {
            h.getCivDiplomacyManagerOrMeet = [](Civ& a, Civ& b) {
                return &a.getDiplomacyManagerOrMeet(b);
            };
        }
        if (!h.putCivDiplomacyManager) {
            h.putCivDiplomacyManager = [](Civ& c, const std::string& otherId,
                                          civilization::diplomacy::DiplomacyManager dm) {
                c.diplomacy.insertOrAssign(otherId, std::move(dm));
                return c.diplomacy.getPtr(otherId);
            };
        }
        if (!h.getCivCityStatePersonality) {
            h.getCivCityStatePersonality = [](const Civ& c) { return c.cityStatePersonality; };
        }
        if (!h.setCivCityStatePersonality) {
            h.setCivCityStatePersonality =
                [](Civ& c, civilization::diplomacy::CityStatePersonality p) {
                    c.cityStatePersonality = p;
                };
        }
        if (!h.setCivCityStateResource) {
            h.setCivCityStateResource = [](Civ& c, const std::optional<std::string>& r) {
                c.cityStateResource = r;
            };
        }
        if (!h.getCivCityStateUniqueUnit) {
            h.getCivCityStateUniqueUnit = [](const Civ& c) { return c.cityStateUniqueUnit; };
        }
        if (!h.setCivCityStateUniqueUnit) {
            h.setCivCityStateUniqueUnit = [](Civ& c, const std::optional<std::string>& u) {
                c.cityStateUniqueUnit = u;
            };
        }
        if (!h.getCivCityStateType) {
            h.getCivCityStateType = [](const Civ& c) { return &c.cityStateType(); };
        }
        if (!h.getCivAllyCiv) h.getCivAllyCiv = [](const Civ& c) { return c.getAllyCiv(); };
        if (!h.setCivAllyCiv) h.setCivAllyCiv = [](Civ& c, Civ* ally) { c.setAllyCiv(ally); };
        if (!h.isCivMinorCivAggressor) {
            h.isCivMinorCivAggressor = [](const Civ& c) { return c.isMinorCivAggressor(); };
        }
        if (!h.isCivMinorCivWarmonger) {
            h.isCivMinorCivWarmonger = [](const Civ& c) { return c.isMinorCivWarmonger(); };
        }
        if (!h.incrementCivNumMinorCivsAttacked) {
            h.incrementCivNumMinorCivsAttacked = [](Civ& c, int delta) {
                c.numMinorCivsAttacked += delta;
            };
        }
        if (!h.getCivRecentBullyingCountdown) {
            h.getCivRecentBullyingCountdown = [](const Civ& c) {
                return c.getRecentBullyingCountdown();
            };
        }
        if (!h.getCivStatForRanking) {
            h.getCivStatForRanking = [](const Civ& c, civilization::RankingType rt) {
                return c.getStatForRanking(rt);
            };
        }
        if (!h.getCivProximity) {
            h.getCivProximity = [](const Civ& a, const Civ& b) {
                return static_cast<civilization::diplomacy::DiplomacyProximity>(
                    static_cast<int>(a.getProximity(b)));
            };
        }
        if (!h.getCivCityStateBonusUniqueMaps) {
            h.getCivCityStateBonusUniqueMaps = [](const Civ& c) {
                std::vector<const models::ruleset::unique::UniqueMap*> out;
                for (const auto& m : c.cache.cityStateBonusUniqueMaps()) {
                    if (m) out.push_back(m.get());
                }
                return out;
            };
        }
        if (!h.civMatchesFilter) {
            h.civMatchesFilter = [](const Civ& c, std::string_view f, const GameContext& s, bool mf) {
                return c.matchesFilter(f, s, mf);
            };
        }
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut, const GameContext& s) {
                return c.getMatchingUniques(ut, s);
            };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.getCivTriggeredUniques) {
            h.getCivTriggeredUniques = [](const Civ& c, UniqueType ut, const GameContext& s,
                                          const std::function<bool(const Unique&)>& tf) {
                return c.getTriggeredUniques(ut, s, tf);
            };
        }
        if (!h.forEachCivTriggeredUnique) {
            h.forEachCivTriggeredUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                             const std::function<bool(const Unique&)>& tf,
                                             bool ignoreCities,
                                             const std::function<void(const Unique&)>& op) {
                c.forEachTriggeredUnique(ut, s, tf, ignoreCities, op);
            };
        }
        if (!h.addCivPopupAlert) {
            h.addCivPopupAlert = [](Civ& c, const civilization::PopupAlert& alert) {
                c.popupAlerts.push_back(alert);
            };
        }
        if (!h.hasCivPopupAlert) {
            h.hasCivPopupAlert = [](const Civ& c, civilization::AlertType type, std::string_view val) {
                for (const auto& a : c.popupAlerts) {
                    if (a.type == type && a.value == val) return true;
                }
                return false;
            };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.removeCivTradeRequestsFrom) {
            h.removeCivTradeRequestsFrom = [](Civ& c, std::string_view reqId) {
                c.tradeRequests.erase(
                    std::remove_if(c.tradeRequests.begin(),
                                   c.tradeRequests.end(),
                                   [reqId](const trade::TradeRequest& req) {
                                       return req.requestingCiv == reqId;
                                   }),
                    c.tradeRequests.end());
            };
        }
        if (!h.addCivGold) h.addCivGold = [](Civ& c, int amt) { c.addGold(amt); };
        if (!h.addCivStat) h.addCivStat = [](Civ& c, Stat s, int amt) { c.addStat(s, amt); };
        if (!h.addCivFlag) {
            h.addCivFlag = [](Civ& c, const std::string& flag, int count) { c.addFlag(flag, count); };
        }
        if (!h.updateCivResources) h.updateCivResources = [](Civ& c) { c.cache.updateCivResources(); };
        if (!h.updateCivViewableTiles) {
            h.updateCivViewableTiles = [](Civ& c) { c.cache.updateViewableTiles(); };
        }
        if (!h.updateCivStatsForNextTurn) {
            h.updateCivStatsForNextTurn = [](Civ& c) { c.updateStatsForNextTurn(); };
        }
        if (!h.destroyCiv) {
            h.destroyCiv = [](Civ& c, const std::optional<map::HexCoord>& loc) { c.destroy(loc); };
        }
        if (!h.questManagerJustMet) {
            h.questManagerJustMet = [](Civ& cs, Civ& other) { cs.questManager.justMet(other); };
        }
        if (!h.questManagerGetInvestmentMultiplier) {
            h.questManagerGetInvestmentMultiplier = [](const Civ& cs, const Civ& donor) {
                return cs.questManager.getInvestmentMultiplier(donor);
            };
        }
        if (!h.questManagerReceivedGoldGift) {
            h.questManagerReceivedGoldGift = [](Civ& cs, Civ& donor) {
                cs.questManager.receivedGoldGift(donor);
            };
        }
        if (!h.questManagerCityStateBullied) {
            h.questManagerCityStateBullied = [](Civ& obs, Civ& bullied, Civ& bully) {
                obs.questManager.cityStateBullied(bullied, bully);
            };
        }
        if (!h.questManagerWasAttackedBy) {
            h.questManagerWasAttackedBy = [](Civ& cs, Civ& attacker) {
                cs.questManager.wasAttackedBy(attacker);
            };
        }
        if (!h.questManagerWantsDead) {
            h.questManagerWantsDead = [](const Civ& cs, const std::string& targetId) {
                return cs.questManager.wantsDead(targetId);
            };
        }
        if (!h.questManagerCityStateConquered) {
            h.questManagerCityStateConquered = [](Civ& obs, Civ& conquered, Civ& attacker) {
                obs.questManager.cityStateConquered(conquered, attacker);
            };
        }
        if (!h.addCompletedTutorialTask) {
            h.addCompletedTutorialTask = [](const std::string& tutorialTask) {
                if (UncivGame::isCurrentInitialized()) {
                    UncivGame::current().settings.addCompletedTutorialTask(tutorialTask);
                }
            };
        }
        civilization::diplomacy::DiplomacyManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::managers::EspionageManager::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivNation) h.getCivNation = [](const Civ& c) { return c.getNationOrNull(); };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.civHasExplored) {
            h.civHasExplored = [](const Civ& c, const map::tile::Tile& t) { return c.hasExplored(t); };
        }
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut, const GameContext& s) {
                return c.getMatchingUniques(ut, s);
            };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.getCivTechsResearched) {
            h.getCivTechsResearched = [](const Civ& c) {
                return std::vector<std::string>(
                    c.tech.techsResearched.begin(), c.tech.techsResearched.end());
            };
        }
        if (!h.isCivTechResearched) {
            h.isCivTechResearched = [](const Civ& c, std::string_view tech) {
                return c.tech.isResearched(std::string(tech));
            };
        }
        if (!h.canCivResearchTech) {
            h.canCivResearchTech = [](const Civ& c, std::string_view tech) {
                return c.tech.canBeResearched(std::string(tech));
            };
        }
        if (!h.getGameInfoCities) {
            h.getGameInfoCities = [](const GameInfo& gi) {
                const auto cities = gi.getCities();
                return std::vector<const city::City*>(cities.begin(), cities.end());
            };
        }
        civilization::managers::EspionageManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::managers::GoldenAgeManager::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getGameInfoSpeed) h.getGameInfoSpeed = [](const GameInfo& gi) { return &gi.speed; };
        if (!h.getGameInfoSpeedModifier) {
            h.getGameInfoSpeedModifier = [](const GameInfo& gi) { return gi.speed.modifier; };
        }
        if (!h.getGameInfoSpeedGoldenAgeLengthModifier) {
            h.getGameInfoSpeedGoldenAgeLengthModifier = [](const GameInfo& gi) {
                return gi.speed.goldenAgeLengthModifier;
            };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.forEachCivTriggeredUnique) {
            h.forEachCivTriggeredUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                             bool ignoreCities,
                                             const std::function<void(const Unique&)>& op) {
                c.forEachTriggeredUnique(ut, s, {}, ignoreCities, op);
            };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.addCivPopupAlert) {
            h.addCivPopupAlert = [](Civ& c, const civilization::PopupAlert& alert) {
                c.popupAlerts.push_back(alert);
            };
        }
        civilization::managers::GoldenAgeManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::managers::GreatPersonManager::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivRuleset) {
            h.getCivRuleset = [](const Civ& c) -> const models::ruleset::Ruleset* {
                return c.gameInfo ? &c.gameInfo->ruleset : nullptr;
            };
        }
        if (!h.getGameInfoSpeedModifier) {
            h.getGameInfoSpeedModifier = [](const GameInfo& gi) { return gi.speed.modifier; };
        }
        if (!h.isCivSpectator) h.isCivSpectator = [](const Civ& c) { return c.isSpectator; };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivCapital) h.getCivCapital = [](const Civ& c) { return c.getCapital(); };
        if (!h.getCivEquivalentUnit) {
            h.getCivEquivalentUnit = [](const Civ& c, const std::string& name) {
                return &c.getEquivalentUnit(name);
            };
        }
        if (!h.addUnitToCiv) {
            h.addUnitToCiv = [](Civ& c, const models::ruleset::unit::BaseUnit& bu, city::City* city) {
                return c.units.addUnit(bu, city);
            };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.getCityGreatPersonPoints) {
            h.getCityGreatPersonPoints = [](const city::City& c) { return c.getGreatPersonPoints(); };
        }
        civilization::managers::GreatPersonManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::managers::PolicyManager::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.isCivSpectator) h.isCivSpectator = [](const Civ& c) { return c.isSpectator; };
        if (!h.getCivEraNumber) h.getCivEraNumber = [](const Civ& c) { return c.getEraNumber(); };
        if (!h.getCivPreferredVictoryTypes) {
            h.getCivPreferredVictoryTypes = [](const Civ& c) { return c.getPreferredVictoryTypes(); };
        }
        if (!h.getCivPersonality) h.getCivPersonality = [](const Civ& c) { return &c.getPersonality(); };
        if (!h.getCivDifficulty) h.getCivDifficulty = [](const Civ& c) { return &c.getDifficulty(); };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.forEachCivTriggeredUnique) {
            h.forEachCivTriggeredUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                             const std::function<bool(const Unique&)>& tf,
                                             const std::function<void(const Unique&)>& op) {
                c.forEachTriggeredUnique(ut, s, tf, op);
            };
        }
        if (!h.updateCivResources) h.updateCivResources = [](Civ& c) { c.cache.updateCivResources(); };
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.isGameInfoGodMode) {
            h.isGameInfoGodMode = [](const GameInfo& gi) { return gi.gameParameters.godMode; };
        }
        if (!h.getGameInfoSpeed) h.getGameInfoSpeed = [](const GameInfo& gi) { return &gi.speed; };
        if (!h.getGameInfoSpeedCultureCostModifier) {
            h.getGameInfoSpeedCultureCostModifier = [](const GameInfo& gi) {
                return gi.speed.cultureCostModifier;
            };
        }
        if (!h.getGameInfoTileMap) {
            h.getGameInfoTileMap = [](const GameInfo& gi) { return &gi.tileMap; };
        }
        civilization::managers::PolicyManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::managers::ReligionManager::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.isGameInfoReligionEnabled) {
            h.isGameInfoReligionEnabled = [](const GameInfo& gi) { return gi.isReligionEnabled(); };
        }
        if (!h.getGameInfoSpeed) h.getGameInfoSpeed = [](const GameInfo& gi) { return &gi.speed; };
        if (!h.getGameInfoSpeedFaithCostModifier) {
            h.getGameInfoSpeedFaithCostModifier = [](const GameInfo& gi) {
                return gi.speed.faithCostModifier;
            };
        }
        if (!h.getGameInfoParameters) {
            h.getGameInfoParameters = [](const GameInfo& gi) { return &gi.gameParameters; };
        }
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getGameInfoCities) h.getGameInfoCities = [](const GameInfo& gi) { return gi.getCities(); };
        if (!h.getGameInfoReligions) {
            h.getGameInfoReligions = [](const GameInfo& gi) {
                std::vector<models::Religion*> out;
                out.reserve(gi.religions.size());
                for (const auto& [k, r] : gi.religions) {
                    out.push_back(const_cast<models::Religion*>(&r));
                }
                return out;
            };
        }
        if (!h.getGameInfoReligionByName) {
            h.getGameInfoReligionByName = [](const GameInfo& gi, const std::string& name) {
                return const_cast<models::Religion*>(gi.religions.getPtr(name));
            };
        }
        if (!h.putGameInfoReligion) {
            h.putGameInfoReligion = [](GameInfo& gi, const std::string& name, models::Religion rel) {
                gi.religions.insertOrAssign(name, std::move(rel));
                return gi.religions.getPtr(name);
            };
        }
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.shouldCivHideCivCount) {
            h.shouldCivHideCivCount = [](const Civ& c) { return c.shouldHideCivCount(); };
        }
        if (!h.getCivKnownCivs) h.getCivKnownCivs = [](const Civ& c) { return c.getKnownCivs(); };
        if (!h.civKnowsCiv) h.civKnowsCiv = [](const Civ& a, const Civ& b) { return a.knows(b); };
        if (!h.civHasExplored) {
            h.civHasExplored = [](const Civ& c, const map::tile::Tile& t) { return c.hasExplored(t); };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivCapital) h.getCivCapital = [](const Civ& c) { return c.getCapital(); };
        if (!h.getCivUnits) h.getCivUnits = [](const Civ& c) { return c.units.getCivUnits(); };
        if (!h.getCivReligionManager) {
            h.getCivReligionManager = [](const Civ& c) { return &c.religionManager; };
        }
        if (!h.getCivEquivalentUnit) {
            h.getCivEquivalentUnit = [](const Civ& c, const models::ruleset::unit::BaseUnit& u) {
                return &c.getEquivalentUnit(u);
            };
        }
        if (!h.addUnitToCiv) {
            h.addUnitToCiv = [](Civ& c, const models::ruleset::unit::BaseUnit& u, city::City* city) {
                return c.units.addUnit(u, city);
            };
        }
        if (!h.getCivBoughtItemsWithIncreasingPrice) {
            h.getCivBoughtItemsWithIncreasingPrice = [](const Civ& c, const std::string& name) {
                return c.civConstructions.boughtItemsWithIncreasingPrice.get(name);
            };
        }
        if (!h.addCivBoughtItemWithIncreasingPrice) {
            h.addCivBoughtItemWithIncreasingPrice = [](Civ& c, const std::string& name, int amt) {
                c.civConstructions.boughtItemsWithIncreasingPrice.add(name, amt);
            };
        }
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.forEachCivTriggeredUnique) {
            h.forEachCivTriggeredUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                             bool ignoreCities,
                                             const std::function<void(const Unique&)>& op) {
                c.forEachTriggeredUnique(ut, s, {}, ignoreCities, op);
            };
        }
        if (!h.updateCivStatsForNextTurn) {
            h.updateCivStatsForNextTurn = [](Civ& c) { c.updateStatsForNextTurn(); };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.getCityCiv) h.getCityCiv = [](const city::City& c) { return c.civ; };
        if (!h.cityMatchesInFilter) {
            h.cityMatchesInFilter = [](const city::City& c, std::string_view f, const Civ& viewer) {
                return c.matchesInFilter(f, &viewer);
            };
        }
        if (!h.isCityHolyCityOf) {
            h.isCityHolyCityOf = [](const city::City& c, std::string_view relName) {
                return c.isHolyCityOf(relName);
            };
        }
        if (!h.addUnitConstructionBonuses) {
            h.addUnitConstructionBonuses = [](const models::ruleset::unit::BaseUnit& bu,
                                              map::mapunit::MapUnit& unit,
                                              const city::City& c) {
                bu.addConstructionBonuses(unit, c.cityConstructions);
            };
        }
        civilization::managers::ReligionManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::managers::RuinsManager::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivRuleset) {
            h.getCivRuleset = [](const Civ& c) -> const models::ruleset::Ruleset* {
                return c.gameInfo ? &c.gameInfo->ruleset : nullptr;
            };
        }
        civilization::managers::RuinsManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::managers::TechManager::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.getGameInfoSpeed) h.getGameInfoSpeed = [](const GameInfo& gi) { return &gi.speed; };
        if (!h.getGameInfoSpeedScienceCostModifier) {
            h.getGameInfoSpeedScienceCostModifier = [](const GameInfo& gi) {
                return gi.speed.scienceCostModifier;
            };
        }
        if (!h.getGameInfoTileMap) {
            h.getGameInfoTileMap = [](const GameInfo& gi) { return &gi.tileMap; };
        }
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.notifyExploredResources) {
            h.notifyExploredResources =
                [](GameInfo& gi, Civ& civ, const models::ruleset::tile::TileResource& res,
                   int maxDist) { gi.notifyExploredResources(civ, res, maxDist); };
        }
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivPlayerType) h.getCivPlayerType = [](const Civ& c) { return c.playerType; };
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivSpectator) h.isCivSpectator = [](const Civ& c) { return c.isSpectator; };
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.getCivDifficulty) h.getCivDifficulty = [](const Civ& c) { return &c.getDifficulty(); };
        if (!h.getCivScienceForNextTurn) {
            h.getCivScienceForNextTurn = [](const Civ& c) { return c.stats.statsForNextTurn.science; };
        }
        if (!h.getCivKnownCivs) h.getCivKnownCivs = [](const Civ& c) { return c.getKnownCivs(); };
        if (!h.getCivKnownCivsWithSpectators) {
            h.getCivKnownCivsWithSpectators = [](const Civ& c) { return c.getKnownCivsWithSpectators(); };
        }
        if (!h.isCivTechResearched) {
            h.isCivTechResearched = [](const Civ& c, std::string_view tech) {
                return c.tech.isResearched(std::string(tech));
            };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivEquivalentUnitByName) {
            h.getCivEquivalentUnitByName = [](const Civ& c, const std::string& name) {
                return &c.getEquivalentUnit(name);
            };
        }
        if (!h.isCivPolicyAdoptable) {
            h.isCivPolicyAdoptable = [](const Civ& c, const models::ruleset::Policy& p) {
                return c.policies.isAdoptable(p);
            };
        }
        if (!h.getCivPolicyManager) h.getCivPolicyManager = [](const Civ& c) { return &c.policies; };
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut, const GameContext& s) {
                return c.getMatchingUniques(ut, s);
            };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.forEachCivTriggeredUnique) {
            h.forEachCivTriggeredUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                             bool ignoreCities,
                                             const std::function<bool(const Unique&)>& tf,
                                             const std::function<void(const Unique&)>& op) {
                c.forEachTriggeredUnique(ut, s, tf, ignoreCities, op);
            };
        }
        if (!h.updateCivResources) h.updateCivResources = [](Civ& c) { c.cache.updateCivResources(); };
        if (!h.addCivPopupAlert) {
            h.addCivPopupAlert = [](Civ& c, civilization::PopupAlert alert) {
                c.popupAlerts.push_back(std::move(alert));
            };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.editCityConstructionQueue) {
            h.editCityConstructionQueue = [](city::City& c, const std::function<void(std::vector<std::string>&)>& fn) {
                c.cityConstructions.editQueue(fn);
            };
        }
        if (!h.validateCityInProgressConstructions) {
            h.validateCityInProgressConstructions = [](city::City& c) {
                c.cityConstructions.validateInProgressConstructions();
            };
        }
        civilization::managers::TechManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::managers::TurnManager::getRuntimeHooks();
        if (!h.setCivLastTurnProcessedWithCurrentVersion) {
            h.setCivLastTurnProcessedWithCurrentVersion = [](Civ& c) {
                c.lastTurnProcessedWithVersion = UncivGame::version();
            };
        }
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoSpeed) h.getGameInfoSpeed = [](const GameInfo& gi) { return &gi.speed; };
        if (!h.getGameInfoParameters) {
            h.getGameInfoParameters = [](const GameInfo& gi) { return &gi.gameParameters; };
        }
        if (!h.getGameInfoTileMap) h.getGameInfoTileMap = [](GameInfo& gi) { return &gi.tileMap; };
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.isGameInfoEspionageEnabled) {
            h.isGameInfoEspionageEnabled = [](const GameInfo& gi) { return gi.isEspionageEnabled(); };
        }
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getGameInfoCivilization) {
            h.getGameInfoCivilization = [](GameInfo& gi, const std::string& id) {
                return gi.getCivilizationOrNull(id);
            };
        }
        if (!h.getGameInfoBarbarianCivilization) {
            h.getGameInfoBarbarianCivilization = [](GameInfo& gi) {
                return gi.getCivilizationOrNull(std::string(Constants::barbarians));
            };
        }
        if (!h.resetDiplomaticVotes) {
            h.resetDiplomaticVotes = [](GameInfo& gi) {
                gi.diplomaticVictoryVotesCast.clear();
                gi.diplomaticVictoryVotesProcessed = false;
            };
        }
        if (!h.processDiplomaticVictory) {
            h.processDiplomaticVictory = [](GameInfo& gi) { gi.processDiplomaticVictory(); };
        }
        if (!h.hasGameInfoVictoryData) {
            h.hasGameInfoVictoryData = [](const GameInfo& gi) { return gi.victoryData.has_value(); };
        }
        if (!h.setGameInfoVictoryData) {
            h.setGameInfoVictoryData = [](GameInfo& gi, Civ& winningCiv,
                                          const std::string& victoryType, int turn) {
                gi.victoryData = VictoryData(winningCiv, victoryType, turn);
            };
        }
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivPlayerType) h.getCivPlayerType = [](const Civ& c) { return c.playerType; };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivBarbarian) h.isCivBarbarian = [](const Civ& c) { return c.isBarbarian; };
        if (!h.isCivSpectator) h.isCivSpectator = [](const Civ& c) { return c.isSpectator; };
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.isCivLongCountActive) {
            h.isCivLongCountActive = [](const Civ& c) { return c.isLongCountActive(); };
        }
        if (!h.setCivHasMovedAutomatedUnits) {
            h.setCivHasMovedAutomatedUnits = [](Civ& c, bool v) { c.hasMovedAutomatedUnits = v; };
        }
        if (!h.clearCivAttacksSinceTurnStart) {
            h.clearCivAttacksSinceTurnStart = [](Civ& c) { c.attacksSinceTurnStart.clear(); };
        }
        if (!h.resetCivMilitaryMightCache) {
            h.resetCivMilitaryMightCache = [](Civ& c) { c.resetMilitaryMightCache(); };
        }
        if (!h.getCivTechManager) h.getCivTechManager = [](Civ& c) { return &c.tech; };
        if (!h.getCivPolicyManager) h.getCivPolicyManager = [](Civ& c) { return &c.policies; };
        if (!h.getCivConstructions) h.getCivConstructions = [](Civ& c) { return &c.civConstructions; };
        if (!h.getCivReligionManager) h.getCivReligionManager = [](Civ& c) { return &c.religionManager; };
        if (!h.getCivGoldenAgeManager) h.getCivGoldenAgeManager = [](Civ& c) { return &c.goldenAges; };
        if (!h.getCivGreatPersonManager) h.getCivGreatPersonManager = [](Civ& c) { return &c.greatPeople; };
        if (!h.getCivEspionageManager) h.getCivEspionageManager = [](Civ& c) { return &c.espionageManager; };
        if (!h.getCivVictoryManager) h.getCivVictoryManager = [](Civ& c) { return &c.victoryManager; };
        if (!h.getCivUnitManager) h.getCivUnitManager = [](Civ& c) { return &c.units; };
        if (!h.getCivCache) h.getCivCache = [](Civ& c) { return &c.cache; };
        if (!h.getCivStats) h.getCivStats = [](Civ& c) { return &c.stats; };
        if (!h.getCivTemporaryUniques) {
            h.getCivTemporaryUniques = [](Civ& c) { return &c.temporaryUniques; };
        }
        if (!h.endTurnQuestManager) {
            h.endTurnQuestManager = [](Civ& c) { c.questManager.endTurn(); };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivKnownCivs) h.getCivKnownCivs = [](const Civ& c) { return c.getKnownCivs(); };
        if (!h.getCivAllyCiv) h.getCivAllyCiv = [](const Civ& c) -> const Civ* { return c.getAllyCiv(); };
        if (!h.getCivResourceSupply) {
            h.getCivResourceSupply = [](const Civ& c) { return c.getCivResourceSupply(); };
        }
        if (!h.civGainStockpiledResource) {
            h.civGainStockpiledResource =
                [](Civ& c, const models::ruleset::tile::TileResource& r, int amt) {
                    c.gainStockpiledResource(r, amt);
                };
        }
        if (!h.updateCivStatsForNextTurn) {
            h.updateCivStatsForNextTurn = [](Civ& c) { c.updateStatsForNextTurn(); };
        }
        if (!h.getCivStatsForNextTurn) {
            h.getCivStatsForNextTurn = [](const Civ& c) { return c.stats.statsForNextTurn; };
        }
        if (!h.getCivGold) h.getCivGold = [](const Civ& c) { return c.gold; };
        if (!h.addCivGold) h.addCivGold = [](Civ& c, int amt) { c.addGold(amt); };
        if (!h.getCivHappiness) h.getCivHappiness = [](const Civ& c) { return c.getHappiness(); };
        if (!h.addCivTotalCultureForContests) {
            h.addCivTotalCultureForContests = [](Civ& c, int d) { c.totalCultureForContests += d; };
        }
        if (!h.addCivTotalFaithForContests) {
            h.addCivTotalFaithForContests = [](Civ& c, int d) { c.totalFaithForContests += d; };
        }
        if (!h.getCivFlagsCountdown) {
            h.getCivFlagsCountdown = [](Civ& c) { return &c.flagsCountdown; };
        }
        if (!h.addCivFlag) {
            h.addCivFlag = [](Civ& c, const std::string& f, int cnt) { c.addFlag(f, cnt); };
        }
        if (!h.removeCivFlag) h.removeCivFlag = [](Civ& c, const std::string& f) { c.removeFlag(f); };
        if (!h.hasCivFlag) h.hasCivFlag = [](const Civ& c, const std::string& f) { return c.hasFlag(f); };
        if (!h.giveGreatPersonToPatron) {
            h.giveGreatPersonToPatron = [](Civ& cs, Civ& patron) {
                cs.cityStateFunctions.giveGreatPersonToPatron(patron);
            };
        }
        if (!h.getTurnsForGreatPersonFromCityState) {
            h.getTurnsForGreatPersonFromCityState = [](const Civ& c) {
                return c.cityStateFunctions.turnsForGreatPersonFromCityState();
            };
        }
        if (!h.cityStateHoldElections) {
            h.cityStateHoldElections = [](Civ& cs) { cs.cityStateFunctions.holdElections(); };
        }
        if (!h.getTurnsBetweenDiplomaticVotes) {
            h.getTurnsBetweenDiplomaticVotes = [](const Civ& c) {
                return c.getTurnsBetweenDiplomaticVotes();
            };
        }
        if (!h.diplomacyNextTurnForAll) {
            h.diplomacyNextTurnForAll = [](Civ& c) {
                for (auto& [k, dm] : c.diplomacy) {
                    civilization::diplomacy::DiplomacyTurnManager::nextTurn(dm);
                }
            };
        }
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.forEachCivTriggeredUnique) {
            h.forEachCivTriggeredUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                             bool ignoreCities,
                                             const std::function<void(const Unique&)>& op) {
                c.forEachTriggeredUnique(ut, s, {}, ignoreCities, op);
            };
        }
        if (!h.getCivTradeRequests) {
            h.getCivTradeRequests = [](Civ& c) { return &c.tradeRequests; };
        }
        if (!h.getCivNotifications) {
            h.getCivNotifications = [](Civ& c) { return &c.notifications; };
        }
        if (!h.archiveCivNotificationsForEndTurn) {
            h.archiveCivNotificationsForEndTurn = [](Civ& c, int currentTurn, int maxTurns) {
                while (maxTurns > 0 && static_cast<int>(c.notificationsLog.size()) >= maxTurns) {
                    c.notificationsLog.erase(c.notificationsLog.begin());
                }
                if (!c.notifications.empty()) {
                    c.notificationsLog.emplace_back(currentTurn, std::move(c.notifications));
                    c.notifications.clear();
                }
                c.notificationCountAtStartTurn.reset();
            };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.addCivPopupAlert) {
            h.addCivPopupAlert = [](Civ& c, const civilization::PopupAlert& alert) {
                c.popupAlerts.push_back(alert);
            };
        }
        if (!h.getGameSettings) {
            h.getGameSettings = []() -> const models::metadata::GameSettings* {
                return UncivGame::isCurrentInitialized() ? &UncivGame::current().settings
                                                        : nullptr;
            };
        }
        if (!h.startTurnForMaya) {
            h.startTurnForMaya = [](civilization::Civilization& civ) {
                ui::components::MayaCalendar::startTurnForMaya(civ);
            };
        }
        civilization::managers::TurnManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::managers::UnitManager::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoTileMap) h.getGameInfoTileMap = [](GameInfo& gi) { return &gi.tileMap; };
        if (!h.isGameInfoReligionEnabled) {
            h.isGameInfoReligionEnabled = [](const GameInfo& gi) { return gi.isReligionEnabled(); };
        }
        if (!h.getGameInfoAliveCityStates) {
            h.getGameInfoAliveCityStates = [](const GameInfo& gi) { return gi.getAliveCityStates(); };
        }
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivEquivalentUnit) {
            h.getCivEquivalentUnit = [](const Civ& c, const models::ruleset::unit::BaseUnit& u) {
                return &c.getEquivalentUnit(u);
            };
        }
        if (!h.getCivReligion) {
            h.getCivReligion = [](const Civ& c) -> const models::Religion* {
                return c.religionManager.religion;
            };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.forEachCivTriggeredUnique) {
            h.forEachCivTriggeredUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                             const std::function<bool(const Unique&)>& tf,
                                             const std::function<void(const Unique&)>& op) {
                c.forEachTriggeredUnique(ut, s, tf, op);
            };
        }
        if (!h.updateCivResources) h.updateCivResources = [](Civ& c) { c.cache.updateCivResources(); };
        if (!h.updateCivStatsForNextTurn) {
            h.updateCivStatsForNextTurn = [](Civ& c) { c.updateStatsForNextTurn(); };
        }
        if (!h.unlockCivPassableImpassable) {
            h.unlockCivPassableImpassable = [](Civ& c, const std::string& terrain) {
                c.passableImpassables.insert(terrain);
                c.passThroughImpassableUnlocked = true;
            };
        }
        if (!h.handleCityStateIndividualQuests) {
            h.handleCityStateIndividualQuests = [](Civ& cs) {
                cs.questManager.handleIndividualQuests();
            };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.getCityMajorityReligionName) {
            h.getCityMajorityReligionName = [](const city::City& c) -> std::optional<std::string> {
                return c.religion.getMajorityReligionName();
            };
        }
        civilization::managers::UnitManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::managers::VictoryManager::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoParameters) {
            h.getGameInfoParameters = [](const GameInfo& gi) { return &gi.gameParameters; };
        }
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getGameInfoCivilization) {
            h.getGameInfoCivilization = [](const GameInfo& gi, const std::string& id) {
                return const_cast<GameInfo&>(gi).getCivilizationOrNull(id);
            };
        }
        if (!h.getDiplomaticVictoryVotesCast) {
            h.getDiplomaticVictoryVotesCast = [](const GameInfo& gi) {
                return gi.diplomaticVictoryVotesCast;
            };
        }
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.isCivBarbarian) h.isCivBarbarian = [](const Civ& c) { return c.isBarbarian; };
        if (!h.isCivSpectator) h.isCivSpectator = [](const Civ& c) { return c.isSpectator; };
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivNation) h.getCivNation = [](const Civ& c) { return c.getNationOrNull(); };
        if (!h.getCivLeaderDisplayName) {
            h.getCivLeaderDisplayName = [](const Civ& c) { return c.getLeaderDisplayName(); };
        }
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        civilization::managers::VictoryManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::managers::quests::QuestManager::getRuntimeHooks();
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.getGameInfoSpeed) h.getGameInfoSpeed = [](const GameInfo& gi) { return &gi.speed; };
        if (!h.getGameInfoSpeedModifier) {
            h.getGameInfoSpeedModifier = [](const GameInfo& gi) { return gi.speed.modifier; };
        }
        if (!h.getGameInfoTileMap) {
            h.getGameInfoTileMap = [](const GameInfo& gi) {
                return const_cast<map::TileMap*>(&gi.tileMap);
            };
        }
        if (!h.isGameInfoReligionEnabled) {
            h.isGameInfoReligionEnabled = [](const GameInfo& gi) { return gi.isReligionEnabled(); };
        }
        if (!h.getGameInfoCivilization) {
            h.getGameInfoCivilization = [](const GameInfo& gi, const std::string& id) {
                return const_cast<GameInfo&>(gi).getCivilizationOrNull(id);
            };
        }
        if (!h.getGameInfoCivilizationOrNull) {
            h.getGameInfoCivilizationOrNull = [](const GameInfo& gi, const std::string& id) {
                return const_cast<GameInfo&>(gi).getCivilizationOrNull(id);
            };
        }
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getGameInfoAliveCityStates) {
            h.getGameInfoAliveCityStates = [](const GameInfo& gi) { return gi.getAliveCityStates(); };
        }
        if (!h.getGameInfoAliveMajorCivs) {
            h.getGameInfoAliveMajorCivs = [](const GameInfo& gi) { return gi.getAliveMajorCivs(); };
        }
        if (!h.getGameInfoCities) h.getGameInfoCities = [](const GameInfo& gi) { return gi.getCities(); };
        if (!h.getGameInfoReligions) {
            h.getGameInfoReligions = [](const GameInfo& gi) {
                std::vector<models::Religion*> out;
                for (const auto& [k, r] : gi.religions) {
                    out.push_back(const_cast<models::Religion*>(&r));
                }
                return out;
            };
        }
        if (!h.getGameInfoReligionByName) {
            h.getGameInfoReligionByName = [](const GameInfo& gi, const std::string& name) {
                return gi.religions.getPtr(name);
            };
        }
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.getCivNation) h.getCivNation = [](const Civ& c) { return c.getNationOrNull(); };
        if (!h.getCivPlayerType) h.getCivPlayerType = [](const Civ& c) { return c.playerType; };
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.isCivAlive) h.isCivAlive = [](const Civ& c) { return c.isAlive(); };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.civKnowsCiv) h.civKnowsCiv = [](const Civ& a, const Civ& b) { return a.knows(b); };
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.getCivKnownCivs) h.getCivKnownCivs = [](const Civ& c) { return c.getKnownCivs(); };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivCapital) {
            h.getCivCapital = [](const Civ& c, bool firstIfNone) {
                return c.getCapital(firstIfNone);
            };
        }
        if (!h.isCivCapitalConnectedToCity) {
            h.isCivCapitalConnectedToCity = [](const Civ& c, const city::City& city) {
                return c.isCapitalConnectedToCity(city);
            };
        }
        if (!h.getCivDetailedResources) {
            h.getCivDetailedResources = [](const Civ& c) { return c.detailedCivResources; };
        }
        if (!h.canCivSeeResource) {
            h.canCivSeeResource = [](const Civ& c, const models::ruleset::tile::TileResource* r) {
                return c.canSeeResource(r);
            };
        }
        if (!h.getCivNaturalWonders) {
            h.getCivNaturalWonders = [](const Civ& c) { return c.naturalWonders; };
        }
        if (!h.civHasMetCivTerritory) {
            h.civHasMetCivTerritory = [](const Civ& a, const Civ& b) {
                return a.hasMetCivTerritory(b);
            };
        }
        if (!h.getCivProximity) {
            h.getCivProximity = [](const Civ& c, const std::string& otherId)
                -> std::optional<civilization::managers::quests::QuestProximity> {
                return static_cast<civilization::managers::quests::QuestProximity>(
                    static_cast<int>(c.getProximity(otherId)));
            };
        }
        if (!h.getCivCityStatePersonality) {
            h.getCivCityStatePersonality = [](const Civ& c) { return c.cityStatePersonality; };
        }
        if (!h.getCivCityStateType) {
            h.getCivCityStateType = [](const Civ& c) { return &c.cityStateType(); };
        }
        if (!h.getCivCityStateTypeName) {
            h.getCivCityStateTypeName = [](const Civ& c) { return c.cityStateType().name; };
        }
        if (!h.getCivTotalCultureForContests) {
            h.getCivTotalCultureForContests = [](const Civ& c) { return c.totalCultureForContests; };
        }
        if (!h.getCivTotalFaithForContests) {
            h.getCivTotalFaithForContests = [](const Civ& c) { return c.totalFaithForContests; };
        }
        if (!h.getCivTechManager) h.getCivTechManager = [](const Civ& c) { return &c.tech; };
        if (!h.isCivConstructionResearched) {
            h.isCivConstructionResearched =
                [](const Civ& c, const models::ruleset::INonPerpetualConstruction& item) {
                    return c.tech.isResearched(item);
                };
        }
        if (!h.isCivTechResearched) {
            h.isCivTechResearched = [](const Civ& c, std::string_view tech) {
                return c.tech.isResearched(std::string(tech));
            };
        }
        if (!h.getCivNumberOfTechsResearched) {
            h.getCivNumberOfTechsResearched = [](const Civ& c) {
                return c.tech.getNumberOfTechsResearched();
            };
        }
        if (!h.getCivUnitManager) h.getCivUnitManager = [](const Civ& c) { return &c.units; };
        if (!h.getCivUnits) h.getCivUnits = [](const Civ& c) { return c.units.getCivUnits(); };
        if (!h.getCivGreatPeopleUnits) {
            h.getCivGreatPeopleUnits = [](const Civ& c) { return c.units.getCivGreatPeople(); };
        }
        if (!h.getCivGreatPersonManager) {
            h.getCivGreatPersonManager = [](const Civ& c) { return &c.greatPeople; };
        }
        if (!h.getCivGreatPeopleTypes) {
            h.getCivGreatPeopleTypes = [](const Civ& c) {
                const auto set = c.greatPeople.getGreatPeople();
                return std::vector<const models::ruleset::unit::BaseUnit*>(set.begin(), set.end());
            };
        }
        if (!h.getCivTurnsTillCallForBarbHelp) {
            h.getCivTurnsTillCallForBarbHelp = [](const Civ& c) {
                return c.getTurnsTillCallForBarbHelp();
            };
        }
        if (!h.addCivFlag) {
            h.addCivFlag = [](Civ& c, const std::string& f, int cnt) { c.addFlag(f, cnt); };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.getCivDiplomacyManagers) {
            h.getCivDiplomacyManagers = [](const Civ& c) {
                std::vector<civilization::diplomacy::DiplomacyManager*> out;
                for (const auto& [k, dm] : c.diplomacy) {
                    out.push_back(const_cast<civilization::diplomacy::DiplomacyManager*>(&dm));
                }
                return out;
            };
        }
        if (!h.getCivDiplomacyManager) {
            h.getCivDiplomacyManager = [](const Civ& a, const Civ& b) {
                return const_cast<civilization::diplomacy::DiplomacyManager*>(
                    a.getDiplomacyManager(b));
            };
        }
        if (!h.getCivDiplomacyManagerById) {
            h.getCivDiplomacyManagerById = [](const Civ& a, const std::string& id) {
                return const_cast<civilization::diplomacy::DiplomacyManager*>(
                    a.getDiplomacyManager(id));
            };
        }
        if (!h.getCityStateProtectorCivs) {
            h.getCityStateProtectorCivs = [](const Civ& cs) {
                return cs.cityStateFunctions.getProtectorCivs();
            };
        }
        if (!h.getCityStateNumThreateningBarbarians) {
            h.getCityStateNumThreateningBarbarians = [](const Civ& cs) {
                return cs.cityStateFunctions.getNumThreateningBarbarians();
            };
        }
        if (!h.guiResetToWorldScreen) {
            h.guiResetToWorldScreen = []() { GUI::resetToWorldScreen(); };
        }
        if (!h.guiMapSetCenterPosition) {
            h.guiMapSetCenterPosition = [](const map::HexCoord& pos, bool selectUnit) {
                GUI::getMap().setCenterPosition(pos, false, selectUnit);
            };
        }
        if (!h.getDiplomacyState) {
            h.getDiplomacyState = [](const civilization::diplomacy::DiplomacyManager& dm) {
                return dm.state();
            };
        }
        if (!h.getDiplomacyOtherCivName) {
            h.getDiplomacyOtherCivName = [](const civilization::diplomacy::DiplomacyManager& dm) {
                return dm.otherCivName;
            };
        }
        if (!h.getDiplomacyStatus) {
            h.getDiplomacyStatus = [](const civilization::diplomacy::DiplomacyManager& dm) {
                return dm.diplomaticStatus;
            };
        }
        if (!h.diplomacyGetFlag) {
            h.diplomacyGetFlag = [](const civilization::diplomacy::DiplomacyManager& dm,
                                    std::string_view flagName) -> int {
                if (auto fl = civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(flagName)) {
                    return dm.getFlag(*fl);
                }
                return 0;
            };
        }
        if (!h.addDiplomacyInfluence) {
            h.addDiplomacyInfluence = [](civilization::diplomacy::DiplomacyManager& dm, float amount) {
                dm.addInfluence(amount);
            };
        }
        civilization::managers::quests::QuestManager::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::transients::CapitalConnectionsFinder::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoCities) h.getGameInfoCities = [](const GameInfo& gi) { return gi.getCities(); };
        if (!h.getCivCapital) h.getCivCapital = [](const Civ& c) { return c.getCapital(); };
        if (!h.isCivTechResearched) {
            h.isCivTechResearched = [](const Civ& c, std::string_view tech) {
                return c.tech.isResearched(std::string(tech));
            };
        }
        if (!h.isCivBarbarian) h.isCivBarbarian = [](const Civ& c) { return c.isBarbarian; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.getDiplomacyBorderInfo) {
            h.getDiplomacyBorderInfo =
                [](const Civ& a, const Civ& b)
                -> std::optional<civilization::transients::CapitalConnectionsFinder::DiplomacyBorderInfo> {
                const auto* dm = a.getDiplomacyManager(b);
                if (!dm) return std::nullopt;
                civilization::transients::CapitalConnectionsFinder::DiplomacyBorderInfo info;
                info.diplomaticStatus = dm->diplomaticStatus;
                info.hasOpenBorders = dm->hasOpenBorders;
                return info;
            };
        }
        if (!h.civKnowsCiv) h.civKnowsCiv = [](const Civ& a, const Civ& b) { return a.knows(b); };
        if (!h.getDiplomaticStatus) {
            h.getDiplomaticStatus = [](const Civ& a, const Civ& b) {
                const auto* dm = a.getDiplomacyManager(b);
                return dm ? dm->diplomaticStatus : civilization::diplomacy::DiplomaticStatus::War;
            };
        }
        if (!h.hasOpenBorders) {
            h.hasOpenBorders = [](const Civ& a, const Civ& b) {
                const auto* dm = a.getDiplomacyManager(b);
                return dm != nullptr && dm->hasOpenBorders;
            };
        }
        civilization::transients::CapitalConnectionsFinder::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::transients::CivInfoStatsForNextTurn::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoSpeed) h.getGameInfoSpeed = [](const GameInfo& gi) { return &gi.speed; };
        if (!h.getGameInfoTurns) h.getGameInfoTurns = [](const GameInfo& gi) { return gi.turns; };
        if (!h.getGameInfoDifficulty) {
            h.getGameInfoDifficulty = [](const GameInfo& gi) { return &gi.getDifficulty(); };
        }
        if (!h.getGameInfoTileMap) h.getGameInfoTileMap = [](const GameInfo& gi) { return &gi.tileMap; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.getCivPlayerType) h.getCivPlayerType = [](const Civ& c) { return c.playerType; };
        if (!h.getCivDifficulty) h.getCivDifficulty = [](const Civ& c) { return &c.getDifficulty(); };
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivUnits) h.getCivUnits = [](const Civ& c) { return c.units.getCivUnits(); };
        if (!h.getCivUnitsSize) h.getCivUnitsSize = [](const Civ& c) { return c.units.getCivUnitsSize(); };
        if (!h.getCivNeutralRoads) {
            h.getCivNeutralRoads = [](const Civ& c) {
                return std::vector<map::HexCoord>(c.neutralRoads.begin(), c.neutralRoads.end());
            };
        }
        if (!h.getCivKnownCivs) h.getCivKnownCivs = [](const Civ& c) { return c.getKnownCivs(); };
        if (!h.getCivAllyCiv) h.getCivAllyCiv = [](const Civ& c) -> const Civ* { return c.getAllyCiv(); };
        if (!h.getCivGold) h.getCivGold = [](const Civ& c) { return c.gold; };
        if (!h.getCivHappiness) h.getCivHappiness = [](const Civ& c) { return c.getHappiness(); };
        if (!h.getCivStatsForNextTurn) {
            h.getCivStatsForNextTurn = [](const Civ& c) { return c.stats.statsForNextTurn; };
        }
        if (!h.getCivStatReserve) {
            h.getCivStatReserve = [](const Civ& c, Stat s) { return c.getStatReserve(s); };
        }
        if (!h.getCivResourceSupply) {
            h.getCivResourceSupply = [](const Civ& c) { return c.getCivResourceSupply(); };
        }
        if (!h.getCivDetailedResources) {
            h.getCivDetailedResources = [](const Civ& c) { return c.detailedCivResources; };
        }
        if (!h.isCivTechResearched) {
            h.isCivTechResearched = [](const Civ& c, std::string_view tech) {
                return c.tech.isResearched(std::string(tech));
            };
        }
        if (!h.getCivReligionManager) {
            h.getCivReligionManager = [](const Civ& c) { return &c.religionManager; };
        }
        if (!h.getCivPolicyManager) h.getCivPolicyManager = [](const Civ& c) { return &c.policies; };
        if (!h.getCivAdoptedPolicies) {
            h.getCivAdoptedPolicies = [](const Civ& c) { return c.policies.adoptedPolicies; };
        }
        if (!h.getCivNaturalWondersCount) {
            h.getCivNaturalWondersCount = [](const Civ& c) {
                return static_cast<int>(c.naturalWonders.size());
            };
        }
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut, const GameContext& s) {
                return c.getMatchingUniques(ut, s);
            };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.diploRelationshipIgnoreAfraid) {
            h.diploRelationshipIgnoreAfraid = [](const Civ& other, const Civ& c) {
                const auto* dm = other.getDiplomacyManager(c);
                return dm ? dm->relationshipIgnoreAfraid()
                          : civilization::diplomacy::RelationshipLevel::Neutral;
            };
        }
        if (!h.getCivTotalTradeGoldPerTurn) {
            h.getCivTotalTradeGoldPerTurn = [](const Civ& c) {
                int total = 0;
                for (const auto& [k, dm] : c.diplomacy) total += dm.goldPerTurn();
                return total;
            };
        }
        civilization::transients::CivInfoStatsForNextTurn::setRuntimeHooks(std::move(h));
    }

    {
        auto h = civilization::transients::CivInfoTransientCache::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getGameInfoRuleset) h.getGameInfoRuleset = [](const GameInfo& gi) { return &gi.ruleset; };
        if (!h.getGameInfoTileMap) h.getGameInfoTileMap = [](GameInfo& gi) { return &gi.tileMap; };
        if (!h.getGameInfoCivilizations) {
            h.getGameInfoCivilizations = [](const GameInfo& gi) { return gi.getCivilizationPointers(); };
        }
        if (!h.getGameInfoAliveMajorCivs) {
            h.getGameInfoAliveMajorCivs = [](const GameInfo& gi) { return gi.getAliveMajorCivs(); };
        }
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.getCivName) h.getCivName = [](const Civ& c) { return c.civName; };
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.setCivState) h.setCivState = [](Civ& c, GameContext s) { c.state = std::move(s); };
        if (!h.getCivPlayerType) h.getCivPlayerType = [](const Civ& c) { return c.playerType; };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivBarbarian) h.isCivBarbarian = [](const Civ& c) { return c.isBarbarian; };
        if (!h.isCivSpectator) h.isCivSpectator = [](const Civ& c) { return c.isSpectator; };
        if (!h.civHasSpectatorVision) {
            h.civHasSpectatorVision = [](const Civ& c) { return c.hasSpectatorVision(); };
        }
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.civMatchesFilter) {
            h.civMatchesFilter = [](const Civ& c, std::string_view f, const GameContext& s) {
                return c.matchesFilter(f, s);
            };
        }
        if (!h.getCivEquivalentBuilding) {
            h.getCivEquivalentBuilding = [](const Civ& c, const models::ruleset::Building& b) {
                return &c.getEquivalentBuilding(b);
            };
        }
        if (!h.getCivEquivalentUnit) {
            h.getCivEquivalentUnit = [](const Civ& c, const models::ruleset::unit::BaseUnit& u) {
                return &c.getEquivalentUnit(u);
            };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivCapital) h.getCivCapital = [](const Civ& c) { return c.getCapital(); };
        if (!h.getCivUnits) h.getCivUnits = [](const Civ& c) { return c.units.getCivUnits(); };
        if (!h.getCivViewableTiles) {
            h.getCivViewableTiles = [](const Civ& c) {
                return std::unordered_set<map::tile::Tile*>(
                    c.viewableTiles.begin(), c.viewableTiles.end());
            };
        }
        if (!h.setCivViewableTiles) {
            h.setCivViewableTiles = [](Civ& c, std::unordered_set<map::tile::Tile*> tiles) {
                c.viewableTiles.clear();
                for (auto* t : tiles) c.viewableTiles.insert(t);
            };
        }
        if (!h.setCivViewableInvisibleUnitsTiles) {
            h.setCivViewableInvisibleUnitsTiles =
                [](Civ& c,
                   std::unordered_map<map::tile::Tile*, std::unordered_set<std::string>> tiles) {
                    c.viewableInvisibleUnitsTiles.clear();
                    for (auto& [t, filters] : tiles) {
                        gdx::OrderedSet<std::string> set;
                        for (const auto& f : filters) set.insert(f);
                        c.viewableInvisibleUnitsTiles.insertOrAssign(t, std::move(set));
                    }
                };
        }
        if (!h.setCivLastSeenImprovement) {
            h.setCivLastSeenImprovement = [](Civ& c, const map::HexCoord& pos,
                                             const std::optional<std::string>& imp) {
                c.setLastSeenImprovement(pos, imp);
            };
        }
        if (!h.getCivTilesVisibleViaSpies) {
            h.getCivTilesVisibleViaSpies = [](const Civ& c) {
                return c.espionageManager.getTilesVisibleViaSpies();
            };
        }
        if (!h.getCivNaturalWonders) {
            h.getCivNaturalWonders = [](const Civ& c) { return c.naturalWonders; };
        }
        if (!h.civHasDiscoveredNaturalWonder) {
            h.civHasDiscoveredNaturalWonder = [](const Civ& c, std::string_view wName) {
                return std::find(c.naturalWonders.begin(), c.naturalWonders.end(), wName) !=
                       c.naturalWonders.end();
            };
        }
        if (!h.addCivNaturalWonder) {
            h.addCivNaturalWonder = [](Civ& c, const std::string& wName) {
                c.naturalWonders.push_back(wName);
            };
        }
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut, const GameContext& s) {
                return c.getMatchingUniques(ut, s);
            };
        }
        if (!h.forEachCivMatchingUnique) {
            h.forEachCivMatchingUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                            const std::function<void(const Unique&)>& op) {
                c.forEachMatchingUnique(ut, s, op);
            };
        }
        if (!h.forEachCivTriggeredUnique) {
            h.forEachCivTriggeredUnique = [](const Civ& c, UniqueType ut, const GameContext& s,
                                             bool ignoreCities,
                                             const std::function<void(const Unique&)>& op) {
                c.forEachTriggeredUnique(ut, s, {}, ignoreCities, op);
            };
        }
        if (!h.setCivHasActiveEnemyMovementPenalty) {
            h.setCivHasActiveEnemyMovementPenalty = [](Civ& c, bool v) {
                c.hasActiveEnemyMovementPenalty = v;
            };
        }
        if (!h.setCivEnemyMovementPenaltyUniques) {
            h.setCivEnemyMovementPenaltyUniques =
                [](Civ& c, std::vector<const Unique*> uniques) {
                    c.enemyMovementPenaltyUniques = std::move(uniques);
                };
        }
        if (!h.addCivStats) {
            h.addCivStats = [](Civ& c, const models::stats::Stats& s) { c.addStats(s); };
        }
        if (!h.updateCivStatsForNextTurn) {
            h.updateCivStatsForNextTurn = [](Civ& c) { c.updateStatsForNextTurn(); };
        }
        if (!h.addCivNotification) {
            h.addCivNotification =
                [](Civ& c, const std::string& text,
                   const std::vector<std::shared_ptr<civilization::NotificationAction>>& actions,
                   civilization::NotificationCategory cat,
                   const std::vector<std::string>& icons) {
                    c.addNotification(text, actions, cat, icons);
                };
        }
        if (!h.getCivKnownCivs) h.getCivKnownCivs = [](const Civ& c) { return c.getKnownCivs(); };
        if (!h.getCivAllyCiv) h.getCivAllyCiv = [](const Civ& c) { return c.getAllyCiv(); };
        if (!h.civDiplomacyContainsKey) {
            h.civDiplomacyContainsKey = [](const Civ& c, const std::string& id) {
                return c.diplomacy.contains(id);
            };
        }
        if (!h.getCivDiplomacyOtherCivs) {
            h.getCivDiplomacyOtherCivs = [](const Civ& c) {
                std::vector<Civ*> out;
                for (const auto& [k, dm] : c.diplomacy) out.push_back(&dm.otherCiv());
                return out;
            };
        }
        if (!h.makeCivilizationsMeet) {
            h.makeCivilizationsMeet = [](Civ& a, Civ& b) {
                a.diplomacyFunctions.makeCivilizationsMeet(b);
            };
        }
        if (!h.getCityStateInfluence) {
            h.getCityStateInfluence = [](const Civ& cs, const Civ& other) {
                const auto* dm = cs.getDiplomacyManager(other);
                return dm ? dm->getInfluence() : 0.0f;
            };
        }
        if (!h.getCivCityStateType) {
            h.getCivCityStateType = [](const Civ& cs) { return &cs.cityStateType(); };
        }
        if (!h.getCityStateResourcesForAlly) {
            h.getCityStateResourcesForAlly = [](const Civ& cs) {
                return cs.cityStateFunctions.getCityStateResourcesForAlly();
            };
        }
        if (!h.getCivResourceModifier) {
            h.getCivResourceModifier = [](const Civ& c, const models::ruleset::tile::TileResource& r) {
                return c.getResourceModifier(r);
            };
        }
        if (!h.getCivResourcesFromAllTrades) {
            h.getCivResourcesFromAllTrades = [](const Civ& c) {
                models::ruleset::tile::ResourceSupplyList list;
                for (const auto& [k, dm] : c.diplomacy) {
                    list.add(dm.resourcesFromTrade());
                }
                return list;
            };
        }
        if (!h.getCivDetailedResources) {
            h.getCivDetailedResources = [](const Civ& c) { return c.detailedCivResources; };
        }
        if (!h.setCivResourceCaches) {
            h.setCivResourceCaches = [](Civ& c,
                                        models::ruleset::tile::ResourceSupplyList detailed,
                                        models::ruleset::tile::ResourceSupplyList summarized,
                                        models::ruleset::unique::UniqueMap resourceUniqueMap) {
                c.detailedCivResources = std::move(detailed);
                c.summarizedCivResourceSupply = std::move(summarized);
                c.civResourcesUniqueMap = std::move(resourceUniqueMap);
            };
        }
        if (!h.setCivProximity) {
            h.setCivProximity = [](Civ& c, const std::string& otherId, civilization::Proximity prox) {
                c.proximity.insertOrAssign(otherId, prox);
            };
        }
        civilization::transients::CivInfoTransientCache::setRuntimeHooks(std::move(h));
    }

    // 15. Trade RuntimeHooks (TradeRequest, TradeEvaluation, TradeLogic)
    {
        auto h = trade::TradeRequest::getRuntimeHooks();
        if (!h.getRequestingCiv) {
            h.getRequestingCiv = [](const Civ& declining, const std::string& reqId) -> Civ* {
                return declining.gameInfo ? declining.gameInfo->getCivilizationOrNull(reqId) : nullptr;
            };
        }
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getGameInfoCivilization) {
            h.getGameInfoCivilization = [](GameInfo& gi, const std::string& id) {
                return gi.getCivilizationOrNull(id);
            };
        }
        if (!h.isCivAI) h.isCivAI = [](const Civ& c) { return c.isAI(); };
        if (!h.getCivPersonality) h.getCivPersonality = [](const Civ& c) { return &c.getPersonality(); };
        if (!h.setDiplomacyFlag) {
            h.setDiplomacyFlag = [](Civ& a, const Civ& b, std::string_view flag, int dur) {
                if (auto fl = civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(flag)) {
                    if (auto* dm = a.getDiplomacyManager(b)) dm->setFlag(*fl, dur);
                }
            };
        }
        trade::TradeRequest::setRuntimeHooks(std::move(h));
    }
    {
        auto h = trade::TradeEvaluation::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivSpeed) {
            h.getCivSpeed = [](const Civ& c) -> const models::ruleset::Speed* {
                return c.gameInfo ? &c.gameInfo->speed : nullptr;
            };
        }
        if (!h.getCivRuleset) {
            h.getCivRuleset = [](const Civ& c) -> const models::ruleset::Ruleset* {
                return c.gameInfo ? &c.gameInfo->ruleset : nullptr;
            };
        }
        if (!h.getGameInfoCivilization) {
            h.getGameInfoCivilization = [](GameInfo& gi, const std::string& id) {
                return gi.getCivilizationOrNull(id);
            };
        }
        if (!h.gameInfoSpaceResourcesContains) {
            h.gameInfoSpaceResourcesContains = [](const GameInfo& gi, const std::string& r) {
                return gi.spaceResources.contains(r);
            };
        }
        if (!h.hasCivEverOwnedOriginalCapital) {
            h.hasCivEverOwnedOriginalCapital = [](const Civ& c) { return c.hasEverOwnedOriginalCapital; };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivCapital) h.getCivCapital = [](const Civ& c) { return c.getCapital(); };
        if (!h.getCivResourcesByName) {
            h.getCivResourcesByName = [](const Civ& c) { return c.getCivResourcesByName(); };
        }
        if (!h.civHasResource) {
            h.civHasResource = [](const Civ& c, const std::string& r) { return c.hasResource(r); };
        }
        if (!h.getCivResourceAmount) {
            h.getCivResourceAmount = [](const Civ& c, const std::string& r) {
                return c.getResourceAmount(r);
            };
        }
        if (!h.getCivGold) h.getCivGold = [](const Civ& c) { return c.gold; };
        if (!h.getCivGoldPerTurn) {
            h.getCivGoldPerTurn = [](const Civ& c) { return c.stats.statsForNextTurn.gold; };
        }
        if (!h.getCivHappiness) h.getCivHappiness = [](const Civ& c) { return c.getHappiness(); };
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.isCivAtWar) h.isCivAtWar = [](const Civ& c) { return c.isAtWar(); };
        if (!h.civKnowsCivName) {
            h.civKnowsCivName = [](const Civ& c, const std::string& id) { return c.knows(id); };
        }
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.getCivAllyCiv) h.getCivAllyCiv = [](const Civ& c) -> const Civ* { return c.getAllyCiv(); };
        if (!h.getCivEraNumber) h.getCivEraNumber = [](const Civ& c) { return c.getEraNumber(); };
        if (!h.getCivStatForRanking) {
            h.getCivStatForRanking = [](const Civ& c, std::string_view rtName) {
                if (auto rt = civilization::RankingTypeUtil::safeValueOf(rtName)) {
                    return c.getStatForRanking(*rt);
                }
                return 0;
            };
        }
        if (!h.getCivState) h.getCivState = [](const Civ& c) { return c.state; };
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.getCivMatchingUniques) {
            h.getCivMatchingUniques = [](const Civ& c, UniqueType ut) {
                return c.getMatchingUniques(ut);
            };
        }
        if (!h.diploHasModifier) {
            h.diploHasModifier = [](const Civ& a, const Civ& b, std::string_view modName) {
                const auto* dm = a.getDiplomacyManager(b);
                auto mod = civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(modName);
                return dm != nullptr && mod.has_value() && dm->hasModifier(*mod);
            };
        }
        if (!h.diploHasFlag) {
            h.diploHasFlag = [](const Civ& a, const Civ& b, std::string_view flag) {
                const auto* dm = a.getDiplomacyManager(b);
                auto fl = civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(flag);
                return dm != nullptr && fl.has_value() && dm->hasFlag(*fl);
            };
        }
        if (!h.diploGetFlag) {
            h.diploGetFlag = [](const Civ& a, const Civ& b, std::string_view flag) {
                const auto* dm = a.getDiplomacyManager(b);
                auto fl = civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(flag);
                return (dm != nullptr && fl.has_value()) ? dm->getFlag(*fl) : 0;
            };
        }
        if (!h.diploCanDeclareWarByName) {
            h.diploCanDeclareWarByName = [](const Civ& c, const std::string& target) {
                const auto* dm = c.getDiplomacyManager(target);
                return dm != nullptr && dm->canDeclareWar();
            };
        }
        if (!h.diploRelationshipIgnoreAfraid) {
            h.diploRelationshipIgnoreAfraid = [](const Civ& a, const Civ& b) {
                const auto* dm = a.getDiplomacyManager(b);
                return dm ? dm->relationshipIgnoreAfraid()
                          : civilization::diplomacy::RelationshipLevel::Neutral;
            };
        }
        if (!h.diploIsRelationshipLevelLT) {
            h.diploIsRelationshipLevelLT =
                [](const Civ& a, const Civ& b, civilization::diplomacy::RelationshipLevel lvl) {
                    const auto* dm = a.getDiplomacyManager(b);
                    return dm != nullptr && dm->isRelationshipLevelLT(lvl);
                };
        }
        if (!h.diploIsRelationshipLevelLE) {
            h.diploIsRelationshipLevelLE =
                [](const Civ& a, const Civ& b, civilization::diplomacy::RelationshipLevel lvl) {
                    const auto* dm = a.getDiplomacyManager(b);
                    return dm != nullptr && dm->isRelationshipLevelLE(lvl);
                };
        }
        if (!h.diploGetGoldGifts) {
            h.diploGetGoldGifts = [](const Civ& a, const Civ& b) {
                const auto* dm = a.getDiplomacyManager(b);
                return dm ? dm->getGoldGifts() : 0;
            };
        }
        if (!h.diploGetInfluence) {
            h.diploGetInfluence = [](const Civ& cs, const Civ& major) {
                const auto* dm = cs.getDiplomacyManager(major);
                return dm ? dm->getInfluence() : 0.0f;
            };
        }
        if (!h.getCityDemandedResource) {
            h.getCityDemandedResource = [](const city::City& c) { return c.demandedResource; };
        }
        if (!h.getCityHappinessSum) {
            h.getCityHappinessSum = [](const city::City& c) -> float {
                float sum = 0.0f;
                for (const auto& [k, v] : c.cityStats.happinessList) {
                    (void)k;
                    sum += v;
                }
                return sum;
            };
        }
        if (!h.getCityBuiltBuildingsCount) {
            h.getCityBuiltBuildingsCount = [](const city::City& c) -> int {
                return static_cast<int>(c.cityConstructions.builtBuildings.size());
            };
        }
        if (!h.getCityBuildableBuildings) {
            h.getCityBuildableBuildings = [](const city::City& c) {
                return c.cityConstructions.getBuildableBuildings();
            };
        }
        if (!h.getCityConstructableUnits) {
            h.getCityConstructableUnits = [](const city::City& c) {
                return c.cityConstructions.getConstructableUnits();
            };
        }
        trade::TradeEvaluation::setRuntimeHooks(std::move(h));
    }

    {
        auto h = trade::TradeLogic::getRuntimeHooks();
        if (!h.getCivGameInfo) h.getCivGameInfo = [](const Civ& c) { return c.gameInfo; };
        if (!h.getCivSpeed) {
            h.getCivSpeed = [](const Civ& c) -> const models::ruleset::Speed* {
                return c.gameInfo ? &c.gameInfo->speed : nullptr;
            };
        }
        if (!h.getCivRuleset) {
            h.getCivRuleset = [](const Civ& c) -> const models::ruleset::Ruleset* {
                return c.gameInfo ? &c.gameInfo->ruleset : nullptr;
            };
        }
        if (!h.getGameInfoCivilization) {
            h.getGameInfoCivilization = [](GameInfo& gi, const std::string& id) {
                return gi.getCivilizationOrNull(id);
            };
        }
        if (!h.getCivId) h.getCivId = [](const Civ& c) { return c.civID; };
        if (!h.isCivCityState) h.isCivCityState = [](const Civ& c) { return c.isCityState; };
        if (!h.isCivMajor) h.isCivMajor = [](const Civ& c) { return c.isMajorCiv; };
        if (!h.isCivDefeated) h.isCivDefeated = [](const Civ& c) { return c.isDefeated(); };
        if (!h.isCivHuman) h.isCivHuman = [](const Civ& c) { return c.isHuman(); };
        if (!h.isCivOneCityChallenger) {
            h.isCivOneCityChallenger = [](const Civ& c) { return c.isOneCityChallenger(); };
        }
        if (!h.isCivAtWarWith) {
            h.isCivAtWarWith = [](const Civ& a, const Civ& b) { return a.isAtWarWith(b); };
        }
        if (!h.civHasUnique) h.civHasUnique = [](const Civ& c, UniqueType ut) { return c.hasUnique(ut); };
        if (!h.getCivGold) h.getCivGold = [](const Civ& c) { return c.gold; };
        if (!h.getCivGoldPerTurn) {
            h.getCivGoldPerTurn = [](const Civ& c) { return c.stats.statsForNextTurn.gold; };
        }
        if (!h.getCivKnownCivs) h.getCivKnownCivs = [](const Civ& c) { return c.getKnownCivs(); };
        if (!h.civKnowsCiv) h.civKnowsCiv = [](const Civ& a, const Civ& b) { return a.knows(b); };
        if (!h.getCivPerTurnResourcesWithOriginsForTrade) {
            h.getCivPerTurnResourcesWithOriginsForTrade = [](const Civ& c) {
                return c.getPerTurnResourcesWithOriginsForTrade();
            };
        }
        if (!h.getCivStockpiledResourcesForTrade) {
            h.getCivStockpiledResourcesForTrade = [](const Civ& c) {
                return c.getStockpiledResourcesForTrade();
            };
        }
        if (!h.getCivCities) h.getCivCities = [](const Civ& c) { return c.getCityPointers(); };
        if (!h.getCivCapital) h.getCivCapital = [](const Civ& c) { return c.getCapital(); };
        if (!h.canEstablishEmbassyWith) {
            h.canEstablishEmbassyWith = [](const Civ& a, const Civ& b) {
                return a.diplomacyFunctions.canEstablishEmbassyWith(b);
            };
        }
        if (!h.canOfferEmbassyTo) {
            h.canOfferEmbassyTo = [](const Civ& a, const Civ& b) {
                return a.diplomacyFunctions.canOfferEmbassyTo(b);
            };
        }
        if (!h.meetsEmbassyRequirementFor) {
            h.meetsEmbassyRequirementFor = [](const Civ& a, const Civ& b) {
                return a.diplomacyFunctions.meetsEmbassyRequirementFor(b);
            };
        }
        if (!h.diploHasOpenBorders) {
            h.diploHasOpenBorders = [](const Civ& a, const Civ& b) {
                const auto* dm = a.getDiplomacyManager(b);
                return dm != nullptr && dm->hasOpenBorders;
            };
        }
        if (!h.canSignResearchAgreementNoCostWith) {
            h.canSignResearchAgreementNoCostWith = [](const Civ& a, const Civ& b) {
                return a.diplomacyFunctions.canSignResearchAgreementNoCostWith(b);
            };
        }
        if (!h.getResearchAgreementCost) {
            h.getResearchAgreementCost = [](const Civ& a, const Civ& b) {
                return a.diplomacyFunctions.getResearchAgreementCost(b);
            };
        }
        if (!h.canSignDefensivePactWith) {
            h.canSignDefensivePactWith = [](const Civ& a, const Civ& b) {
                return a.diplomacyFunctions.canSignDefensivePactWith(b);
            };
        }
        if (!h.diploCanDeclareWar) {
            h.diploCanDeclareWar = [](const Civ& a, const Civ& b) {
                const auto* dm = a.getDiplomacyManager(b);
                return dm != nullptr && dm->canDeclareWar();
            };
        }
        if (!h.canCivPassThroughTiles) {
            h.canCivPassThroughTiles = [](const Civ& passing, const Civ& owner) {
                return passing.diplomacyFunctions.canPassThroughTiles(owner);
            };
        }
        if (!h.diploHasModifier) {
            h.diploHasModifier = [](const Civ& a, const Civ& b, std::string_view modName) {
                const auto* dm = a.getDiplomacyManager(b);
                auto mod = civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(modName);
                return dm != nullptr && mod.has_value() && dm->hasModifier(*mod);
            };
        }
        if (!h.getCityFoundingCiv) {
            h.getCityFoundingCiv = [](const city::City& c) -> const Civ* {
                return c.getFoundingCivObject();
            };
        }
        if (!h.moveCityToCiv) {
            h.moveCityToCiv = [](city::City& c, Civ& newOwner) { c.moveToCiv(newOwner); };
        }
        if (!h.addDiplomacyTrade) {
            h.addDiplomacyTrade = [](Civ& a, const Civ& b, const trade::Trade& t) {
                if (auto* dm = a.getDiplomacyManager(b)) dm->trades.push_back(t);
            };
        }
        if (!h.updateDiplomacyHasOpenBorders) {
            h.updateDiplomacyHasOpenBorders = [](Civ& a, const Civ& b) {
                if (auto* dm = a.getDiplomacyManager(b)) dm->updateHasOpenBorders();
            };
        }
        if (!h.diploGiftGold) {
            h.diploGiftGold = [](Civ& a, const Civ& b, int goldVal, bool pureGift) {
                if (auto* dm = a.getDiplomacyManager(b)) dm->giftGold(goldVal, pureGift);
            };
        }
        if (!h.addCivGold) h.addCivGold = [](Civ& c, int amt) { c.addGold(amt); };
        if (!h.civGainStockpiledResource) {
            h.civGainStockpiledResource =
                [](Civ& c, const models::ruleset::tile::TileResource& r, int amt) {
                    c.gainStockpiledResource(r, amt);
                };
        }
        if (!h.civAddTechnology) {
            h.civAddTechnology = [](Civ& c, const std::string& tech) { c.tech.addTechnology(tech); };
        }
        if (!h.updateCivOurTiles) h.updateCivOurTiles = [](Civ& c) { c.cache.updateOurTiles(); };
        if (!h.addCivPopupAlert) {
            h.addCivPopupAlert = [](Civ& c, std::string_view alertName, const std::string& val) {
                if (auto at = civilization::AlertTypeUtil::safeValueOf(alertName)) {
                    c.popupAlerts.emplace_back(*at, val);
                }
            };
        }
        if (!h.diploMakePeace) {
            h.diploMakePeace = [](Civ& a, const Civ& b) {
                if (auto* dm = a.getDiplomacyManager(b)) dm->makePeace();
            };
        }
        if (!h.diploSetFlag) {
            h.diploSetFlag = [](Civ& a, const Civ& b, std::string_view flag, int dur) {
                if (auto fl = civilization::diplomacy::DiplomacyFlagsUtil::safeValueOf(flag)) {
                    if (auto* dm = a.getDiplomacyManager(b)) dm->setFlag(*fl, dur);
                }
            };
        }
        if (!h.diploSignDefensivePact) {
            h.diploSignDefensivePact = [](Civ& a, const Civ& b, int dur) {
                if (auto* dm = a.getDiplomacyManager(b)) dm->signDefensivePact(dur);
            };
        }
        if (!h.makeCivilizationsMeet) {
            h.makeCivilizationsMeet = [](Civ& a, Civ& b) {
                a.diplomacyFunctions.makeCivilizationsMeet(b);
            };
        }
        if (!h.diploDeclareWar) {
            h.diploDeclareWar = [](Civ& declaring, const std::string& targetName,
                                   trade::TradeWarType wt, Civ* ally) {
                if (auto* dm = declaring.getDiplomacyManager(targetName)) {
                    const auto warType = civilization::diplomacy::WarTypeUtil::valueOf(
                        trade::tradeWarTypeName(wt));
                    dm->declareWar(civilization::diplomacy::DeclareWarReason(warType, ally));
                }
            };
        }
        if (!h.diploReplaceModifier) {
            h.diploReplaceModifier = [](Civ& a, const Civ& b, std::string_view oldMod,
                                        std::string_view newMod, float val) {
                auto* dm = a.getDiplomacyManager(b);
                auto o = civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(oldMod);
                auto n = civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(newMod);
                if (dm && o.has_value() && n.has_value()) dm->replaceModifier(*o, *n, val);
            };
        }
        if (!h.diploAddModifier) {
            h.diploAddModifier = [](Civ& a, const Civ& b, std::string_view modName, float val) {
                auto* dm = a.getDiplomacyManager(b);
                auto m = civilization::diplomacy::DiplomaticModifiersUtil::safeValueOf(modName);
                if (dm && m.has_value()) dm->addModifier(*m, val);
            };
        }
        if (!h.updateCivResources) h.updateCivResources = [](Civ& c) { c.cache.updateCivResources(); };
        if (!h.updateCivStatsForNextTurn) {
            h.updateCivStatsForNextTurn = [](Civ& c) { c.updateStatsForNextTurn(); };
        }
        trade::TradeLogic::setRuntimeHooks(std::move(h));
    }

    // 16. Additional unassigned model hooks (GlobalUniques, ResourceSupplyList, Belief, Speed,
    //     Policy, Victory, Nation, UnitNameGroup, Difficulty, Terrain, Promotion)
    //     and TemporaryUnique::UniqueHooks, RulesetCache::RuntimeHooks, TradeOffer::RuntimeHooks
    {
        auto h = models::ruleset::unique::TemporaryUnique::getUniqueHooks();
        if (!h.createUnique) {
            h.createUnique = [](const std::string& text,
                                std::optional<models::ruleset::unique::UniqueTarget> sourceObjectType,
                                std::optional<std::string> sourceObjectName) -> std::shared_ptr<Unique> {
                return std::make_shared<Unique>(text, sourceObjectType, std::move(sourceObjectName));
            };
        }
        if (!h.extractConditionalTimedUniqueText) {
            h.extractConditionalTimedUniqueText = [](const Unique& u) -> std::optional<std::string> {
                const auto& mods = u.getModifiers(UniqueType::ConditionalTimedUnique);
                if (mods.empty()) return std::nullopt;
                return mods.front().text;
            };
        }
        if (!h.getUniqueText) {
            h.getUniqueText = [](const Unique& u) { return u.text; };
        }
        if (!h.getUniqueSourceObjectType) {
            h.getUniqueSourceObjectType = [](const Unique& u) { return u.sourceObjectType; };
        }
        if (!h.getUniqueSourceObjectName) {
            h.getUniqueSourceObjectName = [](const Unique& u) { return u.sourceObjectName; };
        }
        if (!h.getUniqueType) {
            h.getUniqueType = [](const Unique& u) { return u.type; };
        }
        if (!h.conditionalsApply) {
            h.conditionalsApply = [](const Unique& u, const GameContext& ctx) {
                return u.conditionalsApply(ctx);
            };
        }
        if (!h.getUniqueMultiplier) {
            h.getUniqueMultiplier = [](const Unique& u, const GameContext& ctx) {
                return u.getUniqueMultiplier(ctx);
            };
        }
        if (!h.forEachMultiplied) {
            h.forEachMultiplied = [](const Unique& u,
                                     const GameContext& ctx,
                                     const std::function<void(const Unique&)>& op) {
                u.forEachMultiplied(ctx, [&](const Unique& item) {
                    if (op) op(item);
                });
            };
        }
        if (!h.uniqueTargetToString) {
            h.uniqueTargetToString = [](models::ruleset::unique::UniqueTarget t) -> std::string {
                return models::ruleset::unique::UniqueTargetUtil::name(t);
            };
        }
        if (!h.uniqueTargetFromString) {
            h.uniqueTargetFromString = [](std::string_view s) -> std::optional<models::ruleset::unique::UniqueTarget> {
                return models::ruleset::unique::UniqueTargetUtil::safeValueOf(s);
            };
        }
        models::ruleset::unique::TemporaryUnique::setUniqueHooks(std::move(h));
    }

    {
        auto h = models::ruleset::GlobalUniques::getRuntimeHooks();
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        models::ruleset::GlobalUniques::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::tile::ResourceSupplyList::getRuntimeHooks();
        if (!h.getRulesetTileResource) {
            h.getRulesetTileResource =
                [](const models::ruleset::Ruleset& rs, std::string_view name)
                -> const models::ruleset::tile::TileResource* {
                return rs.tileResources.getPtr(std::string(name));
            };
        }
        models::ruleset::tile::ResourceSupplyList::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::Belief::getRuntimeHooks();
        if (!h.getGameSettings) {
            h.getGameSettings = []() -> models::metadata::GameSettings* {
                return UncivGame::isCurrentInitialized() ? &UncivGame::current().settings
                                                        : nullptr;
            };
        }
        if (!h.compareLocaleStrings) {
            h.compareLocaleStrings = [](std::string_view a, std::string_view b) -> bool {
                if (UncivGame::isCurrentInitialized()) {
                    return GUI::getSettings().getCollatorFromLocale().compare(a, b) < 0;
                }
                return a < b;
            };
        }
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink =
                [](const models::ruleset::Ruleset* rs, const Unique& u) -> std::string {
                return rs ? resolveUniqueLinkForRuleset(*rs, u) : std::string{};
            };
        }
        models::ruleset::Belief::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::Speed::getRuntimeHooks();
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        models::ruleset::Speed::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::Policy::getRuntimeHooks();
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        models::ruleset::Policy::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::Victory::getRuntimeHooks();
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        models::ruleset::Victory::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::nation::Nation::getRuntimeHooks();
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        if (!h.getUniqueBuildingLines) {
            h.getUniqueBuildingLines = [](const models::ruleset::nation::Nation& nation,
                                          const models::ruleset::Ruleset& rs) {
                return buildNationUniqueBuildingLines(nation, rs);
            };
        }
        if (!h.getUniqueUnitLines) {
            h.getUniqueUnitLines = [](const models::ruleset::nation::Nation& nation,
                                      const models::ruleset::Ruleset& rs) {
                return buildNationUniqueUnitLines(nation, rs);
            };
        }
        if (!h.getUniqueImprovementLines) {
            h.getUniqueImprovementLines = [](const models::ruleset::nation::Nation& nation,
                                             const models::ruleset::Ruleset& rs) {
                return buildNationUniqueImprovementLines(nation, rs);
            };
        }
        models::ruleset::nation::Nation::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::nation::Difficulty::getRuntimeHooks();
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        models::ruleset::nation::Difficulty::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::tile::Terrain::getRuntimeHooks();
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        models::ruleset::tile::Terrain::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::unit::Promotion::getRuntimeHooks();
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        models::ruleset::unit::Promotion::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::unit::UnitNameGroup::getRuntimeHooks();
        if (!h.resolveUniqueLink) {
            h.resolveUniqueLink = [](const models::ruleset::Ruleset& rs, const Unique& u) {
                return resolveUniqueLinkForRuleset(rs, u);
            };
        }
        if (!h.getGameSettings) {
            h.getGameSettings = []() -> models::metadata::GameSettings* {
                return UncivGame::isCurrentInitialized() ? &UncivGame::current().settings
                                                        : nullptr;
            };
        }
        if (!h.getCollatorAndLanguage) {
            h.getCollatorAndLanguage = []() -> std::pair<models::metadata::LocaleCollator, std::string> {
                if (UncivGame::isCurrentInitialized()) {
                    auto& settings = UncivGame::current().settings;
                    models::metadata::LocaleCollator coll = settings.getCollatorFromLocale();
                    std::string lang = coll.getLocale().language;
                    if (lang.empty() && settings.locale.has_value()) {
                        lang = settings.locale->language;
                    }
                    if (lang.empty()) {
                        lang = "en";
                    }
                    return {std::move(coll), std::move(lang)};
                }
                const models::metadata::Locale def = models::metadata::Locale::getDefault();
                std::string lang = def.language.empty() ? std::string("en") : def.language;
                return {models::metadata::LocaleCollator(def), std::move(lang)};
            };
        }
        if (!h.getSubCategory) {
            h.getSubCategory = [](const models::ruleset::Ruleset& rs,
                                  const models::ruleset::unit::UnitNameGroup& group)
                -> models::ruleset::unit::UnitNameGroupSubCategory {
                const auto units = group.getUnits(rs);
                if (units.empty() || units.front() == nullptr) {
                    return models::ruleset::unit::UnitNameGroupSubCategory{2000, "Other"};
                }
                const auto sub = units.front()->getSubCategory(rs);
                return models::ruleset::unit::UnitNameGroupSubCategory{sub.sortGroup, sub.label};
            };
        }
        models::ruleset::unit::UnitNameGroup::setRuntimeHooks(std::move(h));
    }

    {
        auto h = models::ruleset::RulesetCache::getRuntimeHooks();
        if (!h.logOutput) {
            h.logOutput = [](const std::string& line) { std::cout << line << '\n'; };
        }
        models::ruleset::RulesetCache::setRuntimeHooks(std::move(h));
    }

    {
        auto h = trade::TradeOffer::getRuntimeHooks();
        if (!h.findCityById) {
            h.findCityById = [](std::string_view cityId)
                -> std::optional<trade::TradeOffer::CityDisplayInfo> {
                auto gi = UncivGame::getGameInfoOrNull();
                if (!gi) return std::nullopt;
                for (auto* c : gi->getCities()) {
                    if (c != nullptr && c->id == cityId) {
                        return trade::TradeOffer::CityDisplayInfo{c->name,
                                                                  c->population.population};
                    }
                }
                return std::nullopt;
            };
        }
        trade::TradeOffer::setRuntimeHooks(std::move(h));
    }

    // 17. GameStarter, Simulation, FileChooser, Multiplayer, Storage, ChatWebSocket, ApiVersion
    {
        auto h = GameStarter::getRuntimeHooks();
        if (!h.saveLastGameSetup) {
            h.saveLastGameSetup = [](const models::metadata::GameSetupInfo& setupInfo) {
                if (UncivGame::isCurrentInitialized()) {
                    auto& settings = UncivGame::current().settings;
                    settings.lastGameSetup =
                        std::make_shared<models::metadata::GameSetupInfo>(setupInfo);
                    settings.save();
                }
            };
        }
        GameStarter::setRuntimeHooks(std::move(h));
    }

    {
        auto h = simulation::Simulation::getRuntimeHooks();
        if (!h.startTimersTiming) {
            h.startTimersTiming = []() { automation::Timers::getSingleton().startTiming(); };
        }
        if (!h.endTimersTiming) {
            h.endTimersTiming = []() { automation::Timers::getSingleton().endTiming(); };
        }
        if (!h.printLine) {
            h.printLine = [](const std::string& line) { std::cout << line << '\n'; };
        }
        simulation::Simulation::setRuntimeHooks(std::move(h));
    }

    {
        auto h = files::FileChooser::getRuntimeHooks();
        if (!h.showConfirmPopup) {
            h.showConfirmPopup = [](gdx::Stage& stage,
                                    const std::string& question,
                                    const std::string& confirmText,
                                    std::function<void()> restoreDefault,
                                    std::function<void()> action,
                                    bool force) {
                auto popup = std::make_shared<ui::popups::ConfirmPopup>(
                    stage, question, confirmText, false, std::move(restoreDefault),
                    std::move(action));
                popup->open(force);
            };
        }
        if (!h.playSound) {
            h.playSound = [](const models::UncivSound& sound) {
                ui::audio::SoundPlayer::play(sound);
            };
        }
        files::FileChooser::setRuntimeHooks(std::move(h));
    }

    {
        auto h = multiplayer::ApiVersionUtil::getRuntimeHooks();
        if (!h.throwNetworkException) {
            h.throwNetworkException = [](std::exception_ptr cause) {
                throw multiplayer::apiv2::UncivNetworkException(cause);
            };
        }
        multiplayer::ApiVersionUtil::setRuntimeHooks(std::move(h));
    }

    {
        auto h = multiplayer::Multiplayer::getRuntimeHooks();
        if (!h.loadGame) {
            h.loadGame = [](std::shared_ptr<GameInfo> gameInfo) {
                if (UncivGame::isCurrentInitialized()) {
                    UncivGame::current().loadGame(std::move(gameInfo));
                }
            };
        }
        multiplayer::Multiplayer::setRuntimeHooks(std::move(h));
    }

    {
        auto h = multiplayer::MultiplayerFiles::getRuntimeHooks();
        if (!h.getMultiplayerSaves) {
            h.getMultiplayerSaves = []() -> std::vector<gdx::FileHandle> {
                if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
                    return UncivGame::current().files->getMultiplayerSaves();
                }
                std::vector<gdx::FileHandle> saves;
                const gdx::FileHandle folder =
                    (UncivGame::isCurrentInitialized() &&
                     UncivGame::current().customDataDirectory.has_value())
                        ? gdx::Gdx::files()
                              .absolute(*UncivGame::current().customDataDirectory)
                              .child("MultiplayerGames")
                        : gdx::Gdx::files().local("MultiplayerGames");
                for (const gdx::FileHandle& file : folder.list()) {
                    if (file.extension() != "tmp") {
                        saves.push_back(file);
                    }
                }
                return saves;
            };
        }
        if (!h.deleteSave) {
            h.deleteSave = [](const gdx::FileHandle& fileHandle) -> bool {
                if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
                    return UncivGame::current().files->deleteSave(fileHandle);
                }
                return fileHandle.deleteFile();
            };
        }
        if (!h.saveMultiplayerGamePreview) {
            h.saveMultiplayerGamePreview =
                [](const GameInfoPreview& preview,
                   const std::string& saveFileName,
                   const std::function<void(std::exception_ptr)>& onException) -> gdx::FileHandle {
                if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
                    const files::UncivFiles::SaveCompletionCallback callback =
                        onException ? onException
                                    : files::UncivFiles::SaveCompletionCallback(
                                          &files::UncivFiles::rethrowIfNotNull);
                    return UncivGame::current().files->saveMultiplayerGamePreview(
                        preview, saveFileName, callback);
                }
                const gdx::FileHandle file =
                    gdx::Gdx::files().local("MultiplayerGames").child(saveFileName);
                file.parent().mkdirs();
                try {
                    file.writeString(unciv::json::json().toJson(preview), false, "UTF-8");
                    if (onException) onException(nullptr);
                } catch (...) {
                    if (onException) onException(std::current_exception());
                    else throw;
                }
                return file;
            };
        }
        multiplayer::MultiplayerFiles::setRuntimeHooks(std::move(h));
    }

    {
        auto h = multiplayer::MultiplayerGamePreview::getRuntimeHooks();
        if (!h.loadGamePreviewFromFile) {
            h.loadGamePreviewFromFile = [](const gdx::FileHandle& fileHandle) -> GameInfoPreview {
                if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
                    return UncivGame::current().files->loadGamePreviewFromFile(fileHandle);
                }
                const std::string raw = fileHandle.readString("UTF-8");
                if (gdx::str::isBlank(raw)) {
                    throw unciv::json::SerializationException(
                        "The file for the game " + fileHandle.name() + " is empty");
                }
                const std::string decoded =
                    multiplayer::storage::MultiplayerServer::decodeTransparently(raw);
                if (gdx::str::isBlank(decoded)) {
                    throw unciv::json::SerializationException(
                        "The file for the game " + fileHandle.name() + " is empty");
                }
                GameInfoPreview preview = unciv::json::json().fromJson<GameInfoPreview>(decoded);
                BackwardCompatibility::migrateCivID(preview);
                return preview;
            };
        }
        if (!h.saveMultiplayerGamePreview) {
            h.saveMultiplayerGamePreview =
                [](const GameInfoPreview& gamePreview, const gdx::FileHandle& fileHandle) {
                if (UncivGame::isCurrentInitialized() && UncivGame::current().files != nullptr) {
                    UncivGame::current().files->saveMultiplayerGamePreview(gamePreview, fileHandle);
                    return;
                }
                fileHandle.writeString(unciv::json::json().toJson(gamePreview), false, "UTF-8");
            };
        }
        if (!h.playSound) {
            h.playSound = [](const models::UncivSound& sound) {
                ui::audio::SoundPlayer::play(sound);
            };
        }
        multiplayer::MultiplayerGamePreview::setRuntimeHooks(std::move(h));
    }

    {
        auto h = multiplayer::storage::ApiV2FileStorageEmulator::getRuntimeHooks();
        if (!h.uploadGame) {
            h.uploadGame = [](multiplayer::apiv2::ApiV2& api,
                              const std::string& uuid,
                              const std::string& data) {
                api.game.upload(utils::UUID::fromString(gdx::str::toLower(uuid)), data);
            };
        }
        if (!h.getGameData) {
            h.getGameData = [](multiplayer::apiv2::ApiV2& api,
                               const std::string& uuid,
                               bool cache) -> std::optional<std::string> {
                const auto response = api.game.get(
                    utils::UUID::fromString(gdx::str::toLower(uuid)), cache);
                if (!response.has_value()) return std::nullopt;
                return response->gameData;
            };
        }
        if (!h.loginOnly) {
            h.loginOnly = [](multiplayer::apiv2::ApiV2& api,
                             const std::string& userId,
                             const std::string& password) -> bool {
                return api.auth.loginOnly(userId, password);
            };
        }
        if (!h.setPassword) {
            h.setPassword = [](multiplayer::apiv2::ApiV2& api,
                               const std::string& newPassword,
                               bool suppress) -> bool {
                return api.account.setPassword(newPassword, std::nullopt, suppress);
            };
        }
        if (!h.gameInfoFromString) {
            h.gameInfoFromString = [](const std::string& gameData) {
                return files::UncivFiles::gameInfoFromString(gameData);
            };
        }
        if (!h.gameInfoPreviewToString) {
            h.gameInfoPreviewToString = [](const GameInfoPreview& preview) {
                return files::UncivFiles::gameInfoToString(preview);
            };
        }
        multiplayer::storage::ApiV2FileStorageEmulator::setRuntimeHooks(std::move(h));
    }

    {
        auto h = multiplayer::storage::MultiplayerServer::getRuntimeHooks();
        if (!h.gameInfoToString) {
            h.gameInfoToString = [](GameInfo& gameInfo,
                                    std::optional<bool> forceZip,
                                    bool updateChecksum) {
                return files::UncivFiles::gameInfoToString(gameInfo, forceZip, updateChecksum);
            };
        }
        if (!h.gameInfoPreviewToString) {
            h.gameInfoPreviewToString = [](const GameInfoPreview& preview) {
                return files::UncivFiles::gameInfoToString(preview);
            };
        }
        if (!h.gameInfoFromStream) {
            h.gameInfoFromStream =
                [](const std::function<std::unique_ptr<std::istream>()>& openInput) {
                return files::UncivFiles::gameInfoFromStream(openInput);
            };
        }
        if (!h.readGameInfoPreviewFromStream) {
            h.readGameInfoPreviewFromStream =
                [](std::unique_ptr<std::istream> input) -> std::optional<GameInfoPreview> {
                if (!input) return std::nullopt;
                return files::FileConversions::readJson<GameInfoPreview>(*input);
            };
        }
        if (!h.fileStorageOverride) {
            h.fileStorageOverride =
                [](const std::string&,
                   const std::optional<multiplayer::storage::MultiplayerServer::HeaderMap>&)
                -> multiplayer::storage::FileStorage* { return nullptr; };
        }
        multiplayer::storage::MultiplayerServer::setRuntimeHooks(std::move(h));
    }

    {
        auto h = multiplayer::chat::ChatWebSocket::getRuntimeHooks();
        if (!h.getServerUrl) {
            h.getServerUrl = []() -> std::string {
                if (UncivGame::isCurrentInitialized()) {
                    if (auto* g = UncivGame::currentOrNull();
                        g != nullptr && g->onlineMultiplayer != nullptr) {
                        return g->onlineMultiplayer->multiplayerServer.getServerUrl();
                    }
                    return UncivGame::current().settings.multiplayer.getServer();
                }
                return {};
            };
        }
        if (!h.getOnlineMultiplayerGameIds) {
            h.getOnlineMultiplayerGameIds = []() -> std::vector<std::string> {
                std::vector<std::string> ids;
                if (UncivGame::isCurrentInitialized()) {
                    if (auto* g = UncivGame::currentOrNull();
                        g != nullptr && g->onlineMultiplayer != nullptr) {
                        for (const auto& game : g->onlineMultiplayer->games()) {
                            if (game != nullptr && game->preview.has_value() &&
                                !game->preview->gameId.empty()) {
                                ids.push_back(game->preview->gameId);
                            }
                        }
                    }
                }
                return ids;
            };
        }
        if (!h.openWebSocketSession) {
            h.openWebSocketSession =
                [](const HttpRequestBuilder& req)
                -> std::shared_ptr<multiplayer::apiv2::ClientWebSocketSession> {
                auto transport = multiplayer::apiv2::getRawWebSocketTransport();
                return transport ? transport(req) : nullptr;
            };
        }
        multiplayer::chat::ChatWebSocket::setRuntimeHooks(std::move(h));
    }

    // 18. UnitActionRuntimeHooks (20 unassigned fields)
    {
        auto h = map::mapunit::actions::getUnitActionRuntimeHooks();
        if (!h.getRulesetObjectIconChar) {
            h.getRulesetObjectIconChar = [](std::string_view objectName) -> std::optional<std::string> {
                return ui::components::fonts::FontRulesetIcons::getUtf8ForRulesetObject(
                    std::string(objectName));
            };
        }
        if (!h.addCompletedTutorialTask) {
            h.addCompletedTutorialTask = [](const std::string& tutorialTask) {
                if (UncivGame::isCurrentInitialized()) {
                    UncivGame::current().settings.addCompletedTutorialTask(tutorialTask);
                }
            };
        }
        if (!h.getGameInfoSpeedStatCostModifier) {
            h.getGameInfoSpeedStatCostModifier = [](const GameInfo& gi, Stat stat) -> std::optional<float> {
                const auto& mods = gi.speed.statCostModifiers();
                if (const float* p = mods.getPtr(stat)) return *p;
                return std::nullopt;
            };
        }
        if (!h.civHasEverOwnedOriginalCapital) {
            h.civHasEverOwnedOriginalCapital = [](const Civ& civ) {
                return civ.hasEverOwnedOriginalCapital;
            };
        }
        if (!h.hasCivStatToBuy) {
            h.hasCivStatToBuy = [](const Civ& civ, Stat stat, int amount) {
                return civ.hasStatToBuy(stat, amount);
            };
        }
        if (!h.getCivCurrentTechnologyName) {
            h.getCivCurrentTechnologyName = [](const Civ& civ) {
                return civ.tech.currentTechnologyName();
            };
        }
        if (!h.getCivScienceFromGreatScientist) {
            h.getCivScienceFromGreatScientist = [](const Civ& civ) {
                return civ.tech.getScienceFromGreatScientist();
            };
        }
        if (!h.getCivCultureFromGreatWriter) {
            h.getCivCultureFromGreatWriter = [](const Civ& civ) {
                return civ.policies.getCultureFromGreatWriter();
            };
        }
        if (!h.calculateCivGoldenAgeLength) {
            h.calculateCivGoldenAgeLength = [](const Civ& civ, int unmodifiedLength) {
                return civ.goldenAges.calculateGoldenAgeLength(unmodifiedLength);
            };
        }
        if (!h.addDiplomacyInfluence) {
            h.addDiplomacyInfluence = [](Civ& civ, const Civ& otherCiv, float amount) {
                if (auto* dm = civ.getDiplomacyManager(otherCiv)) dm->addInfluence(amount);
            };
        }
        if (!h.mayFoundReligionAtAll) {
            h.mayFoundReligionAtAll = [](const Civ& civ) {
                return civ.religionManager.mayFoundReligionAtAll();
            };
        }
        if (!h.mayFoundReligionHere) {
            h.mayFoundReligionHere = [](const Civ& civ, const map::tile::Tile& tile) {
                return civ.religionManager.mayFoundReligionHere(tile);
            };
        }
        if (!h.foundReligion) {
            h.foundReligion = [](Civ& civ, map::mapunit::MapUnit& unit) {
                civ.religionManager.foundReligion(unit);
            };
        }
        if (!h.mayEnhanceReligionAtAll) {
            h.mayEnhanceReligionAtAll = [](const Civ& civ) {
                return civ.religionManager.mayEnhanceReligionAtAll();
            };
        }
        if (!h.mayEnhanceReligionHere) {
            h.mayEnhanceReligionHere = [](const Civ& civ, const map::tile::Tile& tile) {
                return civ.religionManager.mayEnhanceReligionHere(tile);
            };
        }
        if (!h.useProphetForEnhancingReligion) {
            h.useProphetForEnhancingReligion = [](Civ& civ, map::mapunit::MapUnit& unit) {
                civ.religionManager.useProphetForEnhancingReligion(unit);
            };
        }
        if (!h.maySpreadReligionAtAll) {
            h.maySpreadReligionAtAll = [](const Civ& civ, const map::mapunit::MapUnit& unit) {
                return civ.religionManager.maySpreadReligionAtAll(unit);
            };
        }
        if (!h.maySpreadReligionNow) {
            h.maySpreadReligionNow = [](const Civ& civ, const map::mapunit::MapUnit& unit) {
                return civ.religionManager.maySpreadReligionNow(unit);
            };
        }
        if (!h.remainingFoundableReligions) {
            h.remainingFoundableReligions = [](const Civ& civ) {
                return civ.religionManager.remainingFoundableReligions();
            };
        }
        if (!h.teleportTransportedUnitsTo) {
            h.teleportTransportedUnitsTo = [](map::mapunit::MapUnit& unit,
                                              map::tile::Tile& origin,
                                              map::tile::Tile& destination) {
                std::vector<std::shared_ptr<map::mapunit::MapUnit>> payloadUnits;
                for (const std::shared_ptr<map::mapunit::MapUnit>& candidate :
                     origin.getUnitsShared()) {
                    if (candidate != nullptr && candidate->isTransported &&
                        candidate->owner == unit.owner && unit.isTransportTypeOf(*candidate)) {
                        payloadUnits.push_back(candidate);
                    }
                }
                for (const std::shared_ptr<map::mapunit::MapUnit>& payload : payloadUnits) {
                    payload->removeFromTile();
                    payload->putInTile(destination);
                    payload->isTransported = true;
                    payload->mostRecentMoveType = map::mapunit::UnitMovementMemoryType::UnitTeleported;
                }
            };
        }
        map::mapunit::actions::setUnitActionRuntimeHooks(std::move(h));
    }

    // --- Wire remaining per-struct engine/model RuntimeHooks (complete parity) ---
    {
        auto h = map::AStar::getRuntimeHooks();
        if (!h.getTileNeighbors) {
            h.getTileNeighbors = [](const map::tile::Tile& t) {
                return t.getNeighbors();
            };
        }
        map::AStar::setRuntimeHooks(std::move(h));
    }
    {
        auto h = map::BFS::getRuntimeHooks();
        if (!h.getTileNeighbors) {
            h.getTileNeighbors = [](const map::tile::Tile& t) {
                return t.getNeighbors();
            };
        }
        map::BFS::setRuntimeHooks(std::move(h));
    }
    {
        auto h = map::mapunit::actions::getUnitActionRuntimeHooks();
        if (!h.automateUnitMoves) {
            h.automateUnitMoves = [](map::mapunit::MapUnit& u) {
                automation::unit::UnitAutomation::automateUnitMoves(u);
            };
        }
        if (!h.automatedExplore) {
            h.automatedExplore = [](map::mapunit::MapUnit& u) {
                automation::unit::UnitAutomation::automatedExplore(u);
            };
        }
        map::mapunit::actions::setUnitActionRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
        if (!h.getRulesetUnit) {
            h.getRulesetUnit = [](const models::ruleset::Ruleset* rs, const std::string& name)
                -> const models::ruleset::unit::BaseUnit* {
                return rs ? rs->units.getPtr(name) : nullptr;
            };
        }
        if (!h.getRulesetUnits) {
            h.getRulesetUnits = [](const models::ruleset::Ruleset* rs) {
                std::vector<const models::ruleset::unit::BaseUnit*> out;
                if (!rs) return out;
                out.reserve(rs->units.size());
                for (const auto& [_, u] : rs->units) out.push_back(&u);
                return out;
            };
        }
        if (!h.getRulesetTechnologies) {
            h.getRulesetTechnologies = [](const models::ruleset::Ruleset* rs) {
                std::vector<const models::ruleset::tech::Technology*> out;
                if (!rs) return out;
                out.reserve(rs->technologies.size());
                for (const auto& [_, t] : rs->technologies) {
                    if (t) out.push_back(t.get());
                }
                return out;
            };
        }
        if (!h.getRulesetPromotion) {
            h.getRulesetPromotion = [](const models::ruleset::Ruleset* rs, const std::string& name)
                -> const models::ruleset::unit::Promotion* {
                return rs ? rs->unitPromotions.getPtr(name) : nullptr;
            };
        }
        if (!h.getRulesetBuilding) {
            h.getRulesetBuilding = [](const models::ruleset::Ruleset* rs, const std::string& name)
                -> const models::ruleset::Building* {
                return rs ? rs->buildings.getPtr(name) : nullptr;
            };
        }
        if (!h.getRulesetTerrain) {
            h.getRulesetTerrain = [](const models::ruleset::Ruleset* rs, const std::string& name)
                -> const models::ruleset::tile::Terrain* {
                return rs ? rs->terrains.getPtr(name) : nullptr;
            };
        }
        if (!h.getBaseUnitMatchingUniques) {
            h.getBaseUnitMatchingUniques = [](const models::ruleset::unit::BaseUnit* u,
                                              models::ruleset::unique::UniqueType ut,
                                              const models::ruleset::unique::GameContext& ctx) {
                if (!u) return std::vector<models::ruleset::unique::Unique>{};
                auto ptrs = u->getMatchingUniques(ut, ctx);
                std::vector<models::ruleset::unique::Unique> out;
                out.reserve(ptrs.size());
                for (const auto* p : ptrs) {
                    if (p) out.push_back(*p);
                }
                return out;
            };
        }
        if (!h.getTerrainType) {
            h.getTerrainType = [](const models::ruleset::tile::Terrain* t) {
                return t ? t->type : models::ruleset::tile::TerrainType::Land;
            };
        }
        if (!h.isFullAutoPlayAI) {
            h.isFullAutoPlayAI = []() { return false; };
        }
        if (!h.getCountableAmount) {
            h.getCountableAmount = [](std::string_view param,
                                      const models::ruleset::unique::GameContext& ctx) {
                return models::ruleset::unique::CountablesUtil::getCountableAmount(param, ctx);
            };
        }
        models::ruleset::unique::UniqueTriggerActivation::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::unique::IHasUniques::getRuntimeHooks();
        if (!h.conditionalApplies) {
            h.conditionalApplies = [](const models::ruleset::unique::Unique* unique,
                                      const models::ruleset::unique::Unique& conditional,
                                      const models::ruleset::unique::GameContext& ctx) {
                return models::ruleset::unique::Conditionals::conditionalApplies(unique, conditional, ctx);
            };
        }
        models::ruleset::unique::IHasUniques::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::unique::LocalUniqueCache::getRuntimeHooks();
        if (!h.getCityId) {
            h.getCityId = [](const city::City& c) { return c.id; };
        }
        if (!h.getCityState) {
            h.getCityState = [](const city::City& c) { return c.state; };
        }
        models::ruleset::unique::LocalUniqueCache::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::Building::getRuntimeHooks();
        if (!h.getTilesInDistance) {
            h.getTilesInDistance = [](const map::tile::Tile& t, int distance) {
                auto tiles = t.getTilesInDistance(distance);
                std::vector<const map::tile::Tile*> out;
                out.reserve(tiles.size());
                for (auto* ptr : tiles) out.push_back(ptr);
                return out;
            };
        }
        models::ruleset::Building::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::unit::BaseUnitCost::getRuntimeHooks();
        if (!h.getCityState) {
            h.getCityState = [](const city::City& c) { return c.state; };
        }
        if (!h.getCityMatchingUniques) {
            h.getCityMatchingUniques = [](const city::City& c,
                                          models::ruleset::unique::UniqueType ut,
                                          const models::ruleset::unique::GameContext& ctx) {
                return c.getMatchingUniques(ut, ctx);
            };
        }
        if (!h.getCitySpeedStatCostModifier) {
            h.getCitySpeedStatCostModifier = [](const city::City& c, models::stats::Stat stat) {
                if (!c.civ || !c.civ->gameInfo) return 1.0f;
                const auto* val = c.civ->gameInfo->speed.statCostModifiers().getPtr(stat);
                return val ? *val : 1.0f;
            };
        }
        models::ruleset::unit::BaseUnitCost::setRuntimeHooks(std::move(h));
    }
    {
        auto h = civilization::CivConstructions::getRuntimeHooks();
        if (!h.getCityId) {
            h.getCityId = [](const city::City& c) { return c.id; };
        }
        if (!h.getCityState) {
            h.getCityState = [](const city::City& c) { return c.state; };
        }
        if (!h.getCityConstructions) {
            h.getCityConstructions = [](const city::City& c) { return &c.cityConstructions; };
        }
        if (!h.addFreeBuildingProvidedFromCity) {
            h.addFreeBuildingProvidedFromCity = [](city::City& provider,
                                                   const std::string& targetCityId,
                                                   const std::string& buildingName) {
                provider.cityConstructions.freeBuildingsProvidedFromThisCity[targetCityId].add(buildingName);
            };
        }
        if (!h.cityContainsBuildingOrEquivalent) {
            h.cityContainsBuildingOrEquivalent = [](const city::City& c, const std::string& name) {
                return c.cityConstructions.containsBuildingOrEquivalent(name);
            };
        }
        if (!h.completeCityConstruction) {
            h.completeCityConstruction = [](city::City& c, const models::ruleset::Building& b) {
                return c.cityConstructions.completeConstruction(b);
            };
        }
        civilization::CivConstructions::setRuntimeHooks(std::move(h));
    }
    {
        auto h = civilization::managers::PolicyManager::getRuntimeHooks();
        if (!h.isCityPuppet) {
            h.isCityPuppet = [](const city::City& c) { return c.isPuppet; };
        }
        if (!h.updateCityStats) {
            h.updateCityStats = [](city::City& c) { c.cityStats.update(); };
        }
        if (!h.cityReassignPopulationDeferred) {
            h.cityReassignPopulationDeferred = [](city::City& c) { c.reassignPopulationDeferred(); };
        }
        civilization::managers::PolicyManager::setRuntimeHooks(std::move(h));
    }
    {
        auto h = civilization::managers::TechManager::getRuntimeHooks();
        if (!h.getCityName) {
            h.getCityName = [](const city::City& c) { return c.name; };
        }
        if (!h.getCityLocation) {
            h.getCityLocation = [](const city::City& c) { return c.location; };
        }
        if (!h.isCityPuppet) {
            h.isCityPuppet = [](const city::City& c) { return c.isPuppet; };
        }
        if (!h.cityReassignPopulationDeferred) {
            h.cityReassignPopulationDeferred = [](city::City& c) { c.reassignPopulationDeferred(); };
        }
        civilization::managers::TechManager::setRuntimeHooks(std::move(h));
    }
    {
        auto h = civilization::managers::GoldenAgeManager::getRuntimeHooks();
        if (!h.updateCityStats) {
            h.updateCityStats = [](city::City& c) { c.cityStats.update(); };
        }
        civilization::managers::GoldenAgeManager::setRuntimeHooks(std::move(h));
    }
    {
        auto h = civilization::managers::UnitManager::getRuntimeHooks();
        if (!h.getCityName) {
            h.getCityName = [](const city::City& c) { return c.name; };
        }
        if (!h.getCityLocation) {
            h.getCityLocation = [](const city::City& c) { return c.location; };
        }
        if (!h.getCityState) {
            h.getCityState = [](const city::City& c) { return c.state; };
        }
        if (!h.isCityInResistance) {
            h.isCityInResistance = [](const city::City& c) { return c.isInResistance(); };
        }
        if (!h.isCityNaval) {
            h.isCityNaval = [](const city::City& c) { return c.isNaval(); };
        }
        civilization::managers::UnitManager::setRuntimeHooks(std::move(h));
    }
    {
        auto h = map::mapunit::movement::UnitMovement::getRuntimeHooks();
        if (!h.getCityMaxAirUnits) {
            h.getCityMaxAirUnits = [](const city::City& c) { return c.getMaxAirUnits(); };
        }
        if (!h.cityHasJustBeenConquered) {
            h.cityHasJustBeenConquered = [](const city::City& c) { return c.hasJustBeenConquered; };
        }
        map::mapunit::movement::UnitMovement::setRuntimeHooks(std::move(h));
    }
    {
        auto h = trade::TradeEvaluation::getRuntimeHooks();
        if (!h.getCityId) {
            h.getCityId = [](const city::City& c) { return c.id; };
        }
        if (!h.getCityPopulation) {
            h.getCityPopulation = [](const city::City& c) { return c.population.population; };
        }
        if (!h.getCityState) {
            h.getCityState = [](const city::City& c) { return c.state; };
        }
        if (!h.getCityCenterTile) {
            h.getCityCenterTile = [](const city::City& c) { return &c.getCenterTile(); };
        }
        trade::TradeEvaluation::setRuntimeHooks(std::move(h));
    }
    {
        auto h = city::managers::CityEspionageManager::getRuntimeHooks();
        if (!h.getSpyName) {
            h.getSpyName = [](const models::Spy& s) { return s.name(); };
        }
        if (!h.addSpyNotification) {
            h.addSpyNotification = [](models::Spy& s, const std::string& msg) {
                s.addNotification(msg);
            };
        }
        city::managers::CityEspionageManager::setRuntimeHooks(std::move(h));
    }
    {
        auto h = city::managers::CityReligionManager::getRuntimeHooks();
        if (!h.getReligionDisplayName) {
            h.getReligionDisplayName = [](const models::Religion& r) { return r.getReligionDisplayName(); };
        }
        if (!h.isReligionPantheon) {
            h.isReligionPantheon = [](const models::Religion& r) { return r.isPantheon(); };
        }
        city::managers::CityReligionManager::setRuntimeHooks(std::move(h));
    }
    {
        auto h = models::ruleset::Milestone::getRuntimeHooks();
        if (!h.isReligionPantheon) {
            h.isReligionPantheon = [](const models::Religion& r) { return r.isPantheon(); };
        }
        if (!h.getCityName) {
            h.getCityName = [](const city::City& c) { return c.name; };
        }
        if (!h.getCityCenterTile) {
            h.getCityCenterTile = [](const city::City& c) -> const map::tile::Tile* {
                return &c.getCenterTile();
            };
        }
        models::ruleset::Milestone::setRuntimeHooks(std::move(h));
    }
}

// ============================================================================
// GameInfoPreview
// ============================================================================

GameInfoPreview::GameInfoPreview()
    : currentTurnStartTime(nowEpochMillis()) {}

GameInfoPreview::GameInfoPreview(const GameInfo& gameInfo)
    : civilizations(gameInfo.getCivilizationsAsPreviews()),
      difficulty(gameInfo.difficulty),
      gameParameters(gameInfo.gameParameters.clone()),
      turns(gameInfo.turns),
      gameId(gameInfo.gameId),
      currentPlayer(gameInfo.currentPlayer),
      currentTurnStartTime(gameInfo.currentTurnStartTime) {}

civilization::CivilizationInfoPreview& GameInfoPreview::getCivilization(
    const std::string& civID) {
    for (auto& civ : civilizations) {
        if (civ.civID == civID) {
            return civ;
        }
    }
    throw std::out_of_range("CivilizationInfoPreview not found: " + civID);
}

const civilization::CivilizationInfoPreview& GameInfoPreview::getCivilization(
    const std::string& civID) const {
    for (const auto& civ : civilizations) {
        if (civ.civID == civID) {
            return civ;
        }
    }
    throw std::out_of_range("CivilizationInfoPreview not found: " + civID);
}

civilization::CivilizationInfoPreview* GameInfoPreview::getPlayerCiv(
    const std::string& playerId) {
    for (auto& civ : civilizations) {
        if (civ.playerId == playerId) {
            return &civ;
        }
    }
    return nullptr;
}

const civilization::CivilizationInfoPreview* GameInfoPreview::getPlayerCiv(
    const std::string& playerId) const {
    for (const auto& civ : civilizations) {
        if (civ.playerId == playerId) {
            return &civ;
        }
    }
    return nullptr;
}

std::string GameInfoPreview::randomGameId() {
    utils::SecureRandom rng;
    return utils::pseudoRandomUuid(rng).toString();
}

nlohmann::json GameInfoPreview::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!civilizations.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& civ : civilizations) {
            arr.push_back(civ.toJson());
        }
        j["civilizations"] = std::move(arr);
    }
    if (difficulty != "Chieftain") {
        j["difficulty"] = difficulty;
    }
    j["gameParameters"] = gameParameters.toJson();
    if (turns != 0) {
        j["turns"] = turns;
    }
    if (!gameId.empty()) {
        j["gameId"] = gameId;
    }
    if (!currentPlayer.empty()) {
        j["currentPlayer"] = currentPlayer;
    }
    j["currentTurnStartTime"] = currentTurnStartTime;
    return j;
}

GameInfoPreview GameInfoPreview::fromJson(const nlohmann::json& j) {
    GameInfoPreview preview;
    if (!j.is_object()) {
        return preview;
    }
    if (j.contains("civilizations") && j["civilizations"].is_array()) {
        preview.civilizations.reserve(j["civilizations"].size());
        for (const auto& elem : j["civilizations"]) {
            preview.civilizations.push_back(civilization::CivilizationInfoPreview::fromJson(elem));
        }
    }
    if (j.contains("difficulty") && j["difficulty"].is_string()) {
        preview.difficulty = j["difficulty"].get<std::string>();
    }
    if (j.contains("gameParameters") && !j["gameParameters"].is_null()) {
        preview.gameParameters = models::metadata::GameParameters::fromJson(j["gameParameters"]);
    }
    if (j.contains("turns") && j["turns"].is_number_integer()) {
        preview.turns = j["turns"].get<int>();
    }
    if (j.contains("gameId") && j["gameId"].is_string()) {
        preview.gameId = j["gameId"].get<std::string>();
    }
    if (j.contains("currentPlayer") && j["currentPlayer"].is_string()) {
        preview.currentPlayer = j["currentPlayer"].get<std::string>();
    }
    if (j.contains("currentTurnStartTime") && j["currentTurnStartTime"].is_number_integer()) {
        preview.currentTurnStartTime = j["currentTurnStartTime"].get<std::int64_t>();
    }
    return preview;
}

void to_json(nlohmann::json& j, const GameInfoPreview& preview) {
    j = preview.toJson();
}

void from_json(const nlohmann::json& j, GameInfoPreview& preview) {
    preview = GameInfoPreview::fromJson(j);
}

} // namespace unciv::logic
