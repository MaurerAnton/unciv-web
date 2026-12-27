#include "unciv/logic/GameStarter.hpp"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <random>
#include <stdexcept>
#include <unordered_set>
#include <utility>

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/MapGenerator.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/Log.hpp"

namespace unciv::logic {

namespace {

std::mutex& gameStarterHooksMutex() {
    static std::mutex mutex;
    return mutex;
}

GameStarter::RuntimeHooks& gameStarterHooksStorage() {
    static GameStarter::RuntimeHooks hooks;
    return hooks;
}

std::mt19937_64& defaultShuffleRng() {
    static thread_local std::mt19937_64 engine(std::random_device{}());
    return engine;
}

int randomInInclusiveRange(gdx::Random& rng, int minVal, int maxVal) {
    if (maxVal <= minVal) {
        return minVal;
    }
    return rng.nextInt(minVal, maxVal + 1);
}

template <typename T>
const T& pickRandom(const std::vector<T>& items, gdx::Random& rng) {
    if (items.empty()) {
        throw std::out_of_range("Cannot select random element from empty collection");
    }
    const int idx = rng.nextInt(static_cast<int>(items.size()));
    return items[static_cast<std::size_t>(idx)];
}

template <typename T>
std::optional<T> pickRandomOrNull(const std::vector<T>& items, gdx::Random& rng) {
    if (items.empty()) {
        return std::nullopt;
    }
    return pickRandom(items, rng);
}

} // namespace

// ============================================================================
// Static entry points & RuntimeHooks
// ============================================================================

GameInfo GameStarter::startNewGame(models::metadata::GameSetupInfo gameSetupInfo) {
    auto shared = startNewGameShared(std::move(gameSetupInfo));
    return std::move(*shared);
}

std::shared_ptr<GameInfo> GameStarter::startNewGameShared(
    models::metadata::GameSetupInfo gameSetupInfo) {
    GameStarter starter(std::move(gameSetupInfo));
    return starter.gameInfo_;
}

void GameStarter::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(gameStarterHooksMutex());
    gameStarterHooksStorage() = std::move(hooks);
}

GameStarter::RuntimeHooks GameStarter::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(gameStarterHooksMutex());
    return gameStarterHooksStorage();
}

void GameStarter::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(gameStarterHooksMutex());
    gameStarterHooksStorage() = RuntimeHooks{};
}

// ============================================================================
// GameStarter initialization pipeline
// ============================================================================

GameStarter::GameStarter(models::metadata::GameSetupInfo gameSetupInfo)
    : gameSetupInfo_(std::move(gameSetupInfo)),
      gameInfo_(std::make_shared<GameInfo>()) {
    GameInfo::registerRuntimeHooks();

    models::ruleset::unique::GameContext::Params rngCtxParams;
    rngCtxParams.gameInfo = gameInfo_.get();
    rng_ = models::ruleset::unique::GameContext(rngCtxParams).stateBasedRandom("GameStarter");

    // Resolve MapParameters (handling setups deserialized via mapParametersJson)
    if (!gameSetupInfo_.mapParameters) {
        if (!gameSetupInfo_.mapParametersJson.is_null() &&
            !gameSetupInfo_.mapParametersJson.empty()) {
            gameSetupInfo_.mapParameters = std::make_shared<map::MapParameters>(
                map::MapParameters::fromJson(gameSetupInfo_.mapParametersJson));
        } else {
            gameSetupInfo_.mapParameters = std::make_shared<map::MapParameters>();
        }
    }
    auto& mapParameters = *gameSetupInfo_.mapParameters;

    if (kConsoleTimings) {
        utils::debug("\nGameStarter run with map %s", mapParameters.name);
    }

    auto& rulesetCache = models::ruleset::RulesetCache::instance();

    // Remove dead extension mods that are no longer installed
    {
        gdx::OrderedSet<std::string> validMods;
        for (const auto& mod : gameSetupInfo_.gameParameters.mods) {
            if (rulesetCache.contains(mod)) {
                validMods.insert(mod);
            }
        }
        gameSetupInfo_.gameParameters.mods = std::move(validMods);
    }

    // If a base ruleset is still listed in mods, promote it to baseRuleset
    for (const auto& mod : gameSetupInfo_.gameParameters.mods) {
        const auto* rs = rulesetCache.getPtr(mod);
        if (rs != nullptr && rs->modOptions.isBaseRuleset) {
            gameSetupInfo_.gameParameters.baseRuleset = mod;
            break;
        }
    }

    if (!rulesetCache.contains(gameSetupInfo_.gameParameters.baseRuleset)) {
        gameSetupInfo_.gameParameters.baseRuleset = rulesetCache.getVanillaRuleset().name;
    }

    gameInfo_->gameParameters = gameSetupInfo_.gameParameters;
    ruleset_ = rulesetCache.getComplexRuleset(gameInfo_->gameParameters);
    map::mapgenerator::MapGenerator mapGen(ruleset_);

    // Ensure a valid game speed is selected
    if (!ruleset_.speeds.contains(gameSetupInfo_.gameParameters.speed) &&
        !ruleset_.speeds.empty()) {
        gameSetupInfo_.gameParameters.speed = ruleset_.speeds.begin()->first;
        gameInfo_->gameParameters.speed = gameSetupInfo_.gameParameters.speed;
    }

    std::vector<models::metadata::Player> phaseOneChosenCivs;
    if (!mapParameters.name.empty()) {
        runAndMeasure("loadMap", [&]() {
            if (!gameSetupInfo_.mapFile.has_value()) {
                throw std::runtime_error("GameSetupInfo::mapFile is required to load map '" +
                                         mapParameters.name + "'");
            }
            RuntimeHooks hooks = getRuntimeHooks();
            if (!hooks.loadMap) {
                throw std::runtime_error("GameStarter::RuntimeHooks::loadMap is not registered");
            }
            gameInfo_->tileMap = hooks.loadMap(*gameSetupInfo_.mapFile);
            phaseOneChosenCivs = chooseCivilizations(/*existingMap=*/true);
        });
    } else {
        runAndMeasure("generateMap", [&]() {
            phaseOneChosenCivs = chooseCivilizations(/*existingMap=*/false);
            addCivilizations(phaseOneChosenCivs);
            gameInfo_->tileMap = mapGen.generateMap(
                mapParameters, gameSetupInfo_.gameParameters, gameInfo_.get());
            gameInfo_->tileMap.mapParameters = mapParameters;
            gameInfo_->clearCivilizations();
        });
    }

    runAndMeasure("addCivilizations", [&]() {
        gameInfo_->tileMap.gameInfo = gameInfo_.get();
        addCivilizations(phaseOneChosenCivs);
    });

    runAndMeasure("Remove units", [&]() {
        // Remove pre-placed units for civs not participating in this game
        for (auto& tilePtr : gameInfo_->tileMap.values()) {
            if (!tilePtr) {
                continue;
            }
            const auto tileUnits = tilePtr->getUnits();
            for (auto* unit : tileUnits) {
                if (unit == nullptr) {
                    continue;
                }
                bool ownerInGame = false;
                for (const auto& civPtr : gameInfo_->civilizations) {
                    if (civPtr && civPtr->civID == unit->owner) {
                        ownerInGame = true;
                        break;
                    }
                }
                if (!ownerInGame) {
                    unit->currentTile = tilePtr.get();
                    unit->setTransients(ruleset_);
                    unit->removeFromTile();
                }
            }
        }
    });

    if (gameInfo_->tileMap.continentSizes.empty()) {
        runAndMeasure("assignContinents", [&]() {
            gameInfo_->tileMap.assignContinents(map::TileMap::AssignContinentsMode::Ensure);
        });
    }

    runAndMeasure("setTransients", [&]() {
        gameInfo_->historyStartTurn = 0;
        gameInfo_->tileMap.setTransients(ruleset_);
        gameInfo_->tileMap.setStartingLocationsTransients();

        gameInfo_->difficulty = gameSetupInfo_.gameParameters.difficulty;
        gameInfo_->setTransients();
    });

    runAndMeasure("addCivStartingUnits", [&]() { addCivStartingUnits(); });
    runAndMeasure("Policies", [&]() { addCivPolicies(); });
    runAndMeasure("Techs and Stats", [&]() { addCivTechs(); });
    runAndMeasure("Starting stats", [&]() { addCivStats(); });

    // Remove starting locations once placement is complete
    gameInfo_->tileMap.clearStartingLocations();

    // Set max starting movement for units loaded from map
    for (auto& tilePtr : gameInfo_->tileMap.values()) {
        if (!tilePtr) {
            continue;
        }
        for (auto* unit : tilePtr->getUnits()) {
            if (unit != nullptr) {
                unit->currentMovement = static_cast<float>(unit->getMaxMovement());
            }
        }
    }

    // Trigger one-time leader intro greeting
    addPlayerIntros();

    RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.saveLastGameSetup) {
        hooks.saveLastGameSetup(gameSetupInfo_);
    } else if (UncivGame::isCurrentInitialized()) {
        auto& settings = UncivGame::current().settings;
        settings.lastGameSetup =
            std::make_shared<models::metadata::GameSetupInfo>(gameSetupInfo_);
        settings.save();
    }
}

void GameStarter::runAndMeasure(const std::string& text, const std::function<void()>& action) {
    if (!kConsoleTimings) {
        action();
        return;
    }
    const auto start = std::chrono::steady_clock::now();
    action();
    const auto deltaNanos =
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - start)
            .count();
    utils::debug("GameStarter.%s took %s.%sms",
                 text,
                 deltaNanos / 1000000LL,
                 (deltaNanos / 10000LL) % 100LL);
}

void GameStarter::addPlayerIntros() {
    for (auto& civPtr : gameInfo_->civilizations) {
        if (civPtr && civPtr->playerType == civilization::PlayerType::Human &&
            !civPtr->nation().startIntroPart1.empty()) {
            civPtr->popupAlerts.emplace_back(civilization::AlertType::StartIntro, "");
        }
    }
}

void GameStarter::addCivTechs() {
    auto addTechSilently = [this](civilization::Civilization& civ, const std::string& name) {
        if (!ruleset_.technologies.contains(name)) {
            return;
        }
        if (civ.tech.isResearched(name)) {
            return;
        }
        civ.tech.addTechnology(name, /*showNotification=*/false);
    };

    const auto* startingEraObj = ruleset_.eras.getPtr(gameSetupInfo_.gameParameters.startingEra);
    const int startingEraNumber = (startingEraObj != nullptr) ? startingEraObj->eraNumber : 0;

    for (auto& civPtr : gameInfo_->civilizations) {
        if (!civPtr || civPtr->isBarbarian) {
            continue;
        }
        auto& civInfo = *civPtr;

        for (const auto& [techName, techPtr] : ruleset_.technologies) {
            if (techPtr && techPtr->hasUnique(models::ruleset::unique::UniqueType::StartingTech)) {
                addTechSilently(civInfo, techPtr->name);
            }
        }

        if (!civInfo.isHuman()) {
            for (const auto& techName : gameInfo_->getDifficulty().aiFreeTechs) {
                addTechSilently(civInfo, techName);
            }
        }

        civInfo.forEachMatchingUnique(
            models::ruleset::unique::UniqueType::StartsWithTech,
            civInfo.state,
            [&](const models::ruleset::unique::Unique& unique) {
                if (!unique.params.empty()) {
                    addTechSilently(civInfo, unique.params[0]);
                }
            });

        if (civInfo.isSpectator) {
            for (const auto& [techName, techPtr] : ruleset_.technologies) {
                if (techPtr) {
                    addTechSilently(civInfo, techPtr->name);
                }
            }
        }

        for (const auto& [techName, techPtr] : ruleset_.technologies) {
            if (!techPtr) {
                continue;
            }
            const auto* techEra = ruleset_.eras.getPtr(techPtr->era());
            if (techEra == nullptr || techEra->eraNumber >= startingEraNumber) {
                continue;
            }
            if (civInfo.tech.isUnresearchable(*techPtr)) {
                continue;
            }
            addTechSilently(civInfo, techPtr->name);
        }

        civInfo.popupAlerts.clear();
    }
}

void GameStarter::addCivPolicies() {
    for (auto& civPtr : gameInfo_->civilizations) {
        if (!civPtr || civPtr->isBarbarian) {
            continue;
        }
        auto& civInfo = *civPtr;

        civInfo.forEachMatchingUnique(
            models::ruleset::unique::UniqueType::StartsWithPolicy,
            civInfo.state,
            [&](const models::ruleset::unique::Unique& unique) {
                if (unique.params.empty()) {
                    return;
                }
                const std::string& policyName = unique.params[0];
                const auto* policyShared = ruleset_.policies.getPtr(policyName);
                if (policyShared == nullptr || !(*policyShared) ||
                    civInfo.policies.isAdopted(policyName)) {
                    return;
                }
                ++civInfo.policies.freePolicies;
                civInfo.policies.adopt(**policyShared);
            });
    }
}

void GameStarter::addCivStats() {
    const auto& ruleSet = gameInfo_->ruleset;
    const std::string& startingEra = gameInfo_->gameParameters.startingEra;
    const auto* era = ruleSet.eras.getPtr(startingEra);
    if (era == nullptr) {
        return;
    }
    for (auto& civPtr : gameInfo_->civilizations) {
        if (!civPtr || civPtr->isBarbarian || civPtr->isSpectator) {
            continue;
        }
        civPtr->addGold(
            static_cast<int>(static_cast<float>(era->startingGold) *
                             gameInfo_->speed.goldCostModifier));
        civPtr->policies.addCulture(
            static_cast<int>(static_cast<float>(era->startingCulture) *
                             gameInfo_->speed.cultureCostModifier));
    }
}

// ============================================================================
// Civilization selection & instantiation
// ============================================================================

std::vector<models::metadata::Player> GameStarter::chooseCivilizations(bool existingMap) {
    const auto& newGameParameters = gameSetupInfo_.gameParameters;
    std::unordered_set<std::string> selectedPlayerNames;
    for (const auto& player : newGameParameters.players) {
        selectedPlayerNames.insert(player.chosenCiv);
    }

    std::unordered_set<std::string> poolWhitelist(
        newGameParameters.randomNationsPool.begin(),
        newGameParameters.randomNationsPool.end());

    std::vector<const models::ruleset::nation::Nation*> randomNationsPool;
    for (const auto& [name, nation] : ruleset_.nations) {
        if (selectedPlayerNames.count(nation.name) > 0U) {
            continue;
        }
        if (newGameParameters.enableRandomNationsPool) {
            if (poolWhitelist.count(nation.name) > 0U) {
                randomNationsPool.push_back(&nation);
            }
        } else {
            if (nation.isMajorCiv() &&
                !nation.hasUnique(models::ruleset::unique::UniqueType::WillNotBeChosenForNewGames)) {
                randomNationsPool.push_back(&nation);
            }
        }
    }
    std::shuffle(randomNationsPool.begin(), randomNationsPool.end(), defaultShuffleRng());

    std::unordered_set<std::string> civNamesWithStartingLocations;
    if (existingMap) {
        for (const auto& loc : gameInfo_->tileMap.startingLocations) {
            civNamesWithStartingLocations.insert(loc.nation);
        }
    }

    std::vector<const models::ruleset::nation::Nation*> presetRandomNationsPool;
    for (const auto* nation : randomNationsPool) {
        if (civNamesWithStartingLocations.count(nation->name) > 0U) {
            presetRandomNationsPool.push_back(nation);
        }
    }
    std::shuffle(presetRandomNationsPool.begin(),
                 presetRandomNationsPool.end(),
                 defaultShuffleRng());

    std::unordered_set<const models::ruleset::nation::Nation*> presetSet(
        presetRandomNationsPool.begin(), presetRandomNationsPool.end());
    randomNationsPool.erase(
        std::remove_if(randomNationsPool.begin(),
                       randomNationsPool.end(),
                       [&presetSet](const models::ruleset::nation::Nation* n) {
                           return presetSet.count(n) > 0U;
                       }),
        randomNationsPool.end());

    int extraRandomAIPlayers = 0;
    std::unordered_set<std::size_t> skippedPlayerIndices;
    if (newGameParameters.randomNumberOfPlayers) {
        const int minPlayers =
            std::min(newGameParameters.minNumberOfPlayers, newGameParameters.maxNumberOfPlayers);
        const int maxPlayers =
            std::max(newGameParameters.minNumberOfPlayers, newGameParameters.maxNumberOfPlayers);

        int nonAICount = 0;
        int numberOfNonSpectatorPlayers = 0;
        for (const auto& p : newGameParameters.players) {
            if (p.playerType == models::metadata::PlayerType::Human ||
                p.chosenCiv == Constants::spectator) {
                ++nonAICount;
            }
            if (p.chosenCiv != Constants::spectator) {
                ++numberOfNonSpectatorPlayers;
            }
        }
        const int desiredNumberOfPlayers = randomInInclusiveRange(
            rng_, std::max(minPlayers, nonAICount), std::max(maxPlayers, nonAICount));

        if (desiredNumberOfPlayers > numberOfNonSpectatorPlayers) {
            extraRandomAIPlayers = desiredNumberOfPlayers - numberOfNonSpectatorPlayers;
        } else if (desiredNumberOfPlayers < numberOfNonSpectatorPlayers) {
            const int extraPlayers =
                static_cast<int>(newGameParameters.players.size()) - desiredNumberOfPlayers;
            std::vector<std::size_t> aiIndices;
            for (std::size_t i = 0; i < newGameParameters.players.size(); ++i) {
                if (newGameParameters.players[i].playerType == models::metadata::PlayerType::AI) {
                    aiIndices.push_back(i);
                }
            }
            std::shuffle(aiIndices.begin(), aiIndices.end(), defaultShuffleRng());
            std::stable_sort(
                aiIndices.begin(),
                aiIndices.end(),
                [&newGameParameters](std::size_t lhs, std::size_t rhs) {
                    const bool lhsRandom =
                        newGameParameters.players[lhs].chosenCiv == Constants::random;
                    const bool rhsRandom =
                        newGameParameters.players[rhs].chosenCiv == Constants::random;
                    return lhsRandom && !rhsRandom;
                });
            const std::size_t skipCount = std::min(
                aiIndices.size(),
                static_cast<std::size_t>(std::max(0, extraPlayers)));
            for (std::size_t i = 0; i < skipCount; ++i) {
                skippedPlayerIndices.insert(aiIndices[i]);
            }
        }
    }

    // Build ordered list of explicit + extra random players
    std::vector<models::metadata::Player> orderedInputs;
    orderedInputs.reserve(newGameParameters.players.size() +
                          static_cast<std::size_t>(std::max(0, extraRandomAIPlayers)));
    for (std::size_t i = 0; i < newGameParameters.players.size(); ++i) {
        if (skippedPlayerIndices.count(i) == 0U) {
            orderedInputs.push_back(newGameParameters.players[i]);
        }
    }
    std::stable_sort(
        orderedInputs.begin(),
        orderedInputs.end(),
        [](const models::metadata::Player& lhs, const models::metadata::Player& rhs) {
            const bool lhsRandom = (lhs.chosenCiv == Constants::random);
            const bool rhsRandom = (rhs.chosenCiv == Constants::random);
            if (lhsRandom != rhsRandom) {
                return !lhsRandom;
            }
            const bool lhsAI = (lhs.playerType == models::metadata::PlayerType::AI);
            const bool rhsAI = (rhs.playerType == models::metadata::PlayerType::AI);
            return !lhsAI && rhsAI;
        });
    for (int i = 0; i < extraRandomAIPlayers; ++i) {
        orderedInputs.emplace_back();
    }

    std::vector<models::metadata::Player> chosenPlayers;
    chosenPlayers.reserve(orderedInputs.size());
    for (const auto& p : orderedInputs) {
        if (p.chosenCiv != Constants::random) {
            const auto* nationPtr = ruleset_.nations.getPtr(p.chosenCiv);
            if (nationPtr == nullptr) {
                throw std::out_of_range("Nation not found in ruleset: " + p.chosenCiv);
            }
            chosenPlayers.emplace_back(
                std::make_shared<models::ruleset::nation::Nation>(*nationPtr),
                p.playerType,
                p.playerId);
        } else if (!presetRandomNationsPool.empty()) {
            const auto* nationPtr = presetRandomNationsPool.back();
            presetRandomNationsPool.pop_back();
            chosenPlayers.emplace_back(
                std::make_shared<models::ruleset::nation::Nation>(*nationPtr),
                p.playerType,
                p.playerId);
        } else if (!randomNationsPool.empty()) {
            const auto* nationPtr = randomNationsPool.back();
            randomNationsPool.pop_back();
            chosenPlayers.emplace_back(
                std::make_shared<models::ruleset::nation::Nation>(*nationPtr),
                p.playerType,
                p.playerId);
        }
    }

    // Ensure Spectators are always listed first
    std::vector<models::metadata::Player> spectators;
    std::vector<models::metadata::Player> otherPlayers;
    for (auto& p : chosenPlayers) {
        if (p.chosenCiv == Constants::spectator) {
            spectators.push_back(std::move(p));
        } else {
            otherPlayers.push_back(std::move(p));
        }
    }
    if (newGameParameters.shufflePlayerOrder) {
        std::shuffle(otherPlayers.begin(), otherPlayers.end(), defaultShuffleRng());
    }

    chosenPlayers.clear();
    for (auto& s : spectators) {
        chosenPlayers.push_back(std::move(s));
    }
    for (auto& o : otherPlayers) {
        chosenPlayers.push_back(std::move(o));
    }

    // Add City-States
    int numberOfCityStates = newGameParameters.numberOfCityStates;
    if (newGameParameters.randomNumberOfCityStates) {
        const int minCS = std::min(newGameParameters.minNumberOfCityStates,
                                   newGameParameters.maxNumberOfCityStates);
        const int maxCS = std::max(newGameParameters.minNumberOfCityStates,
                                   newGameParameters.maxNumberOfCityStates);
        numberOfCityStates = randomInInclusiveRange(rng_, minCS, maxCS);
    }

    std::vector<const models::ruleset::nation::Nation*> candidateCityStates;
    for (const auto& [name, nation] : ruleset_.nations) {
        if (nation.isCityState() &&
            !nation.hasUnique(models::ruleset::unique::UniqueType::WillNotBeChosenForNewGames)) {
            candidateCityStates.push_back(&nation);
        }
    }
    std::shuffle(candidateCityStates.begin(), candidateCityStates.end(), defaultShuffleRng());
    std::stable_sort(
        candidateCityStates.begin(),
        candidateCityStates.end(),
        [&civNamesWithStartingLocations](const models::ruleset::nation::Nation* lhs,
                                         const models::ruleset::nation::Nation* rhs) {
            const bool lhsHasLoc = civNamesWithStartingLocations.count(lhs->name) > 0U;
            const bool rhsHasLoc = civNamesWithStartingLocations.count(rhs->name) > 0U;
            return lhsHasLoc && !rhsHasLoc;
        });

    const std::size_t csTake = std::min(
        candidateCityStates.size(),
        static_cast<std::size_t>(std::max(0, numberOfCityStates)));
    for (std::size_t i = 0; i < csTake; ++i) {
        chosenPlayers.emplace_back(
            std::make_shared<models::ruleset::nation::Nation>(*candidateCityStates[i]));
    }

    return chosenPlayers;
}

void GameStarter::addCivilizations(const std::vector<models::metadata::Player>& chosenPlayers) {
    const auto& newGameParameters = gameSetupInfo_.gameParameters;
    if (!newGameParameters.noBarbarians) {
        if (const auto* barbs = ruleset_.nations.getPtr(Constants::barbarians)) {
            gameInfo_->civilizations.push_back(
                std::make_shared<civilization::Civilization>(*barbs));
        }
    }

    std::unordered_set<std::string> usedCivNationNames;
    for (const auto& player : chosenPlayers) {
        if (player.chosenNation) {
            usedCivNationNames.insert(player.chosenNation->name);
        } else {
            usedCivNationNames.insert(player.chosenCiv);
        }
    }

    std::vector<const models::ruleset::nation::Nation*> usedMajorCivs;
    for (const auto& [name, nation] : ruleset_.nations) {
        if (nation.isMajorCiv() && usedCivNationNames.count(nation.name) > 0U) {
            usedMajorCivs.push_back(&nation);
        }
    }

    for (const auto& player : chosenPlayers) {
        const models::ruleset::nation::Nation* nationPtr = player.chosenNation.get();
        if (nationPtr == nullptr) {
            nationPtr = ruleset_.nations.getPtr(player.chosenCiv);
        }
        if (nationPtr == nullptr) {
            continue;
        }
        auto civ = std::make_shared<civilization::Civilization>(*nationPtr);
        if (civ->isMajorCiv || civ->isSpectator) {
            civ->playerType =
                civilization::PlayerTypeUtil::fromMetadataPlayerType(player.playerType);
            civ->playerId = player.playerId;
            civ->playerMinutesBeforeForceResign = newGameParameters.minutesUntilForceResign;
        } else if (!civ->cityStateFunctions.initCityState(
                       ruleset_, newGameParameters.startingEra, usedMajorCivs, rng_)) {
            continue;
        }
        gameInfo_->civilizations.push_back(std::move(civ));
    }

    if (newGameParameters.allowDuplicateCivs) {
        gdx::OrderedMap<std::string, std::vector<civilization::Civilization*>> civsByName;
        for (auto& civPtr : gameInfo_->civilizations) {
            if (civPtr) {
                civsByName[civPtr->civName].push_back(civPtr.get());
            }
        }
        for (auto& [name, civList] : civsByName) {
            if (civList.size() > 1U) {
                for (std::size_t i = 0; i < civList.size(); ++i) {
                    civList[i]->civID += std::to_string(i);
                }
            }
        }
    }
    gameInfo_->updateCivMap();
}

// ============================================================================
// Starting locations & starting units
// ============================================================================

void GameStarter::addCivStartingUnits() {
    const auto& ruleSet = gameInfo_->ruleset;
    auto& tileMap = gameInfo_->tileMap;

    models::stats::Stats cityCenterMinStats = models::stats::Stats::defaultCityCenterMinimum();
    if (const auto* cityCenterImp = ruleSet.tileImprovements.getPtr(Constants::cityCenter)) {
        const auto uniques = cityCenterImp->getMatchingUniques(
            models::ruleset::unique::UniqueType::EnsureMinimumStats,
            models::ruleset::unique::GameContext::IgnoreConditionals);
        if (!uniques.empty() && uniques.front() != nullptr) {
            cityCenterMinStats = uniques.front()->stats();
        }
    }

    std::unordered_map<map::tile::Tile*, float> startScores;
    startScores.reserve(tileMap.values().size());
    for (auto& tilePtr : tileMap.values()) {
        if (tilePtr) {
            startScores[tilePtr.get()] = tilePtr->stats.getTileStartScore(cityCenterMinStats);
        }
    }

    std::vector<civilization::Civilization*> allCivs;
    for (auto& civPtr : gameInfo_->civilizations) {
        if (civPtr && !civPtr->isBarbarian) {
            allCivs.push_back(civPtr.get());
        }
    }

    const auto landTilesInBigEnoughGroup =
        getCandidateLand(static_cast<int>(allCivs.size()), startScores);

    // First pass: major civs + city states with predetermined starts
    std::vector<civilization::Civilization*> bestCivs;
    for (auto* civ : allCivs) {
        const bool hasPresetStart =
            tileMap.startingLocationsByNation.find(civ->civID) !=
            tileMap.startingLocationsByNation.end();
        if ((!civ->isCityState || hasPresetStart) && !civ->isSpectator) {
            bestCivs.push_back(civ);
        }
    }

    const auto bestLocations =
        getStartingLocations(bestCivs, landTilesInBigEnoughGroup, startScores);
    for (const auto& [civ, tile] : bestLocations) {
        if (civ != nullptr && tile != nullptr) {
            tileMap.removeStartingLocations(civ->civID);
            tileMap.addStartingLocation(civ->civID, *tile);
        }
    }

    const auto startingLocations =
        getStartingLocations(allCivs, landTilesInBigEnoughGroup, startScores);

    determineStartingUnitsAndLocations(*gameInfo_, startingLocations, ruleSet);
}

void GameStarter::removeAncientRuinsNearStartingLocation(map::tile::Tile& startingLocation) {
    startingLocation.forEachTileAtDistance(3, [](map::tile::Tile& tile) {
        const auto* imp = tile.tileImprovement();
        if (imp != nullptr && imp->isAncientRuinsEquivalent()) {
            tile.removeImprovement();
        }
    });
}

void GameStarter::determineStartingUnitsAndLocations(
    GameInfo& targetGameInfo,
    const std::unordered_map<civilization::Civilization*, map::tile::Tile*>& startingLocations,
    const models::ruleset::Ruleset& targetRuleset) {
    const std::string& startingEra = targetGameInfo.gameParameters.startingEra;
    gdx::OrderedMap<std::string, const models::ruleset::unit::BaseUnit*> settlerLikeUnits;
    for (const auto& [name, unit] : targetRuleset.units) {
        if (unit.isCityFounder()) {
            settlerLikeUnits.insertOrAssign(name, &unit);
        }
    }

    const auto* eraObj = targetRuleset.eras.getPtr(startingEra);
    const std::string eraMilitaryUnit =
        (eraObj != nullptr) ? eraObj->startingMilitaryUnit : std::string("Warrior");

    for (auto& civPtr : targetGameInfo.civilizations) {
        if (!civPtr || civPtr->isBarbarian || civPtr->isSpectator) {
            continue;
        }
        auto& civ = *civPtr;
        const auto locIt = startingLocations.find(&civ);
        if (locIt == startingLocations.end() || locIt->second == nullptr) {
            throw std::runtime_error("Missing starting location for civ '" + civ.civID + "'");
        }
        map::tile::Tile& startingLocation = *locIt->second;

        removeAncientRuinsNearStartingLocation(startingLocation);
        auto startingUnits = getStartingUnitsForEraAndDifficulty(civ, startingEra);
        adjustStartingUnitsForCityStatesAndOneCityChallenge(civ, startingUnits, settlerLikeUnits);
        placeStartingUnits(civ, startingLocation, startingUnits, eraMilitaryUnit, settlerLikeUnits);

        // Trigger global & nation uniques that apply at game start
        auto triggerFromList = [&](const std::vector<models::ruleset::unique::Unique>& uniques) {
            for (const auto& unique : uniques) {
                if (unique.hasTriggerConditional() || !unique.conditionalsApply(civ.state)) {
                    continue;
                }
                const int mult = unique.getUniqueMultiplier(civ.state);
                for (int i = 0; i < mult; ++i) {
                    models::ruleset::unique::UniqueTriggerActivation::triggerUnique(
                        unique, civ, nullptr, nullptr, &startingLocation);
                }
            }
        };
        triggerFromList(targetGameInfo.getGlobalUniques().uniqueObjects());
        triggerFromList(civ.nation().uniqueObjects());
    }
}

std::vector<std::string> GameStarter::getStartingUnitsForEraAndDifficulty(
    const civilization::Civilization& civ,
    const std::string& startingEra) const {
    const auto* era = ruleset_.eras.getPtr(startingEra);
    if (era == nullptr) {
        throw std::runtime_error("Era " + startingEra + " does not exist in the ruleset!");
    }
    std::vector<std::string> startingUnits = era->getStartingUnits(ruleset_);

    const auto& diff = gameInfo_->getDifficulty();
    const std::vector<std::string>* bonus = nullptr;
    if (civ.isHuman()) {
        bonus = &diff.playerBonusStartingUnits;
    } else if (civ.isMajorCiv) {
        bonus = &diff.aiMajorCivBonusStartingUnits;
    } else {
        bonus = &diff.aiCityStateBonusStartingUnits;
    }
    startingUnits.insert(startingUnits.end(), bonus->begin(), bonus->end());
    return startingUnits;
}

const models::ruleset::unit::BaseUnit* GameStarter::getEquivalentUnit(
    const civilization::Civilization& civ,
    const std::string& unitParam,
    const std::string& eraUnitReplacement,
    const gdx::OrderedMap<std::string, const models::ruleset::unit::BaseUnit*>& settlerLikeUnits) {
    std::string unit = unitParam;
    if (unit == Constants::eraSpecificUnit) {
        unit = eraUnitReplacement;
    }
    if (unit == Constants::settler && !ruleset_.units.contains(Constants::settler)) {
        std::vector<std::string> buildableKeys;
        for (const auto& [name, baseUnit] : settlerLikeUnits) {
            if (baseUnit != nullptr && baseUnit->isBuildable(civ) && baseUnit->isCivilian()) {
                buildableKeys.push_back(name);
            }
        }
        if (buildableKeys.empty()) {
            return nullptr;
        }
        return &civ.getEquivalentUnit(pickRandom(buildableKeys, rng_));
    }
    if (unit == "Worker" && !ruleset_.units.contains("Worker")) {
        std::vector<std::string> buildableKeys;
        for (const auto& [name, baseUnit] : ruleset_.units) {
            if (baseUnit.hasUnique(models::ruleset::unique::UniqueType::BuildImprovements) &&
                baseUnit.isBuildable(civ) && baseUnit.isCivilian()) {
                buildableKeys.push_back(name);
            }
        }
        if (buildableKeys.empty()) {
            return nullptr;
        }
        return &civ.getEquivalentUnit(pickRandom(buildableKeys, rng_));
    }
    return &civ.getEquivalentUnit(unit);
}

void GameStarter::adjustStartingUnitsForCityStatesAndOneCityChallenge(
    const civilization::Civilization& civ,
    std::vector<std::string>& startingUnits,
    const gdx::OrderedMap<std::string, const models::ruleset::unit::BaseUnit*>& settlerLikeUnits) {
    // Adjust starting units for city-states
    if (civ.isCityState &&
        !gameInfo_->ruleset.modOptions.hasUnique(
            models::ruleset::unique::UniqueType::AllowCityStatesSpawnUnits)) {
        std::vector<std::string> startingSettlers;
        for (const auto& u : startingUnits) {
            if (settlerLikeUnits.contains(u)) {
                startingSettlers.push_back(u);
            }
        }
        startingUnits.clear();
        if (!startingSettlers.empty()) {
            startingUnits.push_back(pickRandom(startingSettlers, rng_));
        }
    }

    // Adjust starting units for One City Challenge
    if (civ.playerType == civilization::PlayerType::Human &&
        gameInfo_->gameParameters.oneCityChallenge) {
        std::vector<std::string> startingSettlers;
        for (const auto& u : startingUnits) {
            if (settlerLikeUnits.contains(u)) {
                startingSettlers.push_back(u);
            }
        }
        startingUnits.erase(
            std::remove_if(startingUnits.begin(),
                           startingUnits.end(),
                           [&settlerLikeUnits](const std::string& u) {
                               return settlerLikeUnits.contains(u);
                           }),
            startingUnits.end());
        if (!startingSettlers.empty()) {
            startingUnits.push_back(pickRandom(startingSettlers, rng_));
        }
    }
}

void GameStarter::placeStartingUnits(
    civilization::Civilization& civ,
    map::tile::Tile& startingLocation,
    const std::vector<std::string>& startingUnits,
    const std::string& eraUnitReplacement,
    const gdx::OrderedMap<std::string, const models::ruleset::unit::BaseUnit*>& settlerLikeUnits) {
    for (const auto& unitName : startingUnits) {
        const auto* unitToAdd =
            getEquivalentUnit(civ, unitName, eraUnitReplacement, settlerLikeUnits);
        if (unitToAdd != nullptr) {
            civ.units.placeUnitNearTile(startingLocation.position, *unitToAdd);
        }
    }
}

std::unordered_map<map::tile::Tile*, float> GameStarter::getCandidateLand(
    int civCount,
    const std::unordered_map<map::tile::Tile*, float>& startScores) {
    auto& tileMap = gameInfo_->tileMap;
    tileMap.assignContinents(map::TileMap::AssignContinentsMode::Ensure);

    int totalArea = 0;
    for (const auto& [contId, area] : tileMap.continentSizes) {
        totalArea += area;
    }

    int candidateArea = 0;
    std::unordered_set<int> candidateContinents;
    for (std::size_t index = 0; index < tileMap.continentsSortedBySize.size(); ++index) {
        const int continentId = tileMap.continentsSortedBySize[index];
        const auto it = tileMap.continentSizes.find(continentId);
        if (it != tileMap.continentSizes.end()) {
            candidateArea += it->second;
        }
        candidateContinents.insert(continentId);
        if (static_cast<float>(candidateArea) >= static_cast<float>(totalArea) * 0.9f) {
            break;
        }
        if (static_cast<int>(index) >= civCount) {
            break;
        }
    }

    std::unordered_map<map::tile::Tile*, float> filtered;
    for (const auto& [tile, score] : startScores) {
        if (tile != nullptr && candidateContinents.count(tile->getContinent()) > 0U) {
            filtered[tile] = score;
        }
    }
    return filtered;
}

std::unordered_map<civilization::Civilization*, map::tile::Tile*>
GameStarter::getStartingLocations(
    const std::vector<civilization::Civilization*>& civs,
    const std::unordered_map<map::tile::Tile*, float>& landTilesInBigEnoughGroup,
    const std::unordered_map<map::tile::Tile*, float>& startScores) {
    const auto civsOrdered = getCivsOrderedByAvailableLocations(civs);
    const int maxMinDist = static_cast<int>(gameInfo_->tileMap.tileMatrix.size()) / 6;

    for (int minDist = maxMinDist; minDist >= 0; --minDist) {
        auto freeTiles = getFreeTiles(landTilesInBigEnoughGroup, minDist);
        auto startingLocations =
            getStartingLocationsForCivs(civsOrdered, freeTiles, startScores, minDist);
        if (startingLocations.has_value()) {
            return std::move(*startingLocations);
        }
    }
    throw std::runtime_error("Didn't manage to get starting tiles even with distance of 1?");
}

std::vector<civilization::Civilization*> GameStarter::getCivsOrderedByAvailableLocations(
    const std::vector<civilization::Civilization*>& civs) {
    auto ordered = civs;
    std::shuffle(ordered.begin(), ordered.end(), defaultShuffleRng());

    const auto& tileMap = gameInfo_->tileMap;
    const auto& wonders = tileMap.naturalWonders();
    const bool noStartBias = gameSetupInfo_.gameParameters.noStartBias;

    auto priorityOf = [&](const civilization::Civilization* civ) -> int {
        if (civ == nullptr) {
            return 5;
        }
        if (tileMap.startingLocationsByNation.find(civ->civID) !=
            tileMap.startingLocationsByNation.end()) {
            return 1;
        }
        const auto startBias =
            civ->nation().getStartBiasIn(ruleset_, civ->getGameContextForStartBias());
        if (!noStartBias) {
            for (const auto& bias : startBias) {
                if (wonders.contains(bias)) {
                    return 2;
                }
            }
            if (startBias.contains(Constants::tundra)) {
                return 3;
            }
            if (!startBias.empty()) {
                return 4;
            }
        }
        return 5;
    };

    std::stable_sort(
        ordered.begin(),
        ordered.end(),
        [&priorityOf](const civilization::Civilization* lhs,
                      const civilization::Civilization* rhs) {
            return priorityOf(lhs) < priorityOf(rhs);
        });
    std::stable_sort(
        ordered.begin(),
        ordered.end(),
        [](const civilization::Civilization* lhs, const civilization::Civilization* rhs) {
            return (lhs != nullptr && lhs->isHuman()) && !(rhs != nullptr && rhs->isHuman());
        });

    return ordered;
}

std::vector<map::tile::Tile*> GameStarter::getFreeTiles(
    const std::unordered_map<map::tile::Tile*, float>& landTilesInBigEnoughGroup,
    int minimumDistanceBetweenStartingLocations) const {
    const int minEdgeDist = (minimumDistanceBetweenStartingLocations * 2) / 3;
    std::vector<std::pair<map::tile::Tile*, float>> entries;
    entries.reserve(landTilesInBigEnoughGroup.size());
    for (const auto& [tile, score] : landTilesInBigEnoughGroup) {
        if (tile != nullptr &&
            map::HexMath::getDistanceFromEdge(tile->position, gameInfo_->tileMap.mapParameters) >=
                minEdgeDist) {
            entries.emplace_back(tile, score);
        }
    }
    std::stable_sort(entries.begin(),
                     entries.end(),
                     [](const auto& a, const auto& b) { return a.second < b.second; });

    std::vector<map::tile::Tile*> result;
    result.reserve(entries.size());
    for (const auto& [tile, score] : entries) {
        result.push_back(tile);
    }
    return result;
}

std::optional<std::unordered_map<civilization::Civilization*, map::tile::Tile*>>
GameStarter::getStartingLocationsForCivs(
    const std::vector<civilization::Civilization*>& civsOrderedByAvailableLocations,
    std::vector<map::tile::Tile*>& freeTiles,
    const std::unordered_map<map::tile::Tile*, float>& startScores,
    int minimumDistanceBetweenStartingLocations) {
    std::unordered_map<civilization::Civilization*, map::tile::Tile*> startingLocations;
    auto& tileMap = gameInfo_->tileMap;

    for (auto* civ : civsOrderedByAvailableLocations) {
        if (civ == nullptr) {
            break;
        }
        map::tile::Tile* startingLocation = getCivStartingLocation(*civ, freeTiles, startScores);
        if (startingLocation == nullptr) {
            break;
        }

        startingLocations[civ] = startingLocation;

        const int distanceToNext =
            minimumDistanceBetweenStartingLocations / (civ->isCityState ? 2 : 1);
        const auto excludedVec =
            tileMap.getTilesInDistance(startingLocation->position, distanceToNext);
        std::unordered_set<map::tile::Tile*> excludedSet(excludedVec.begin(), excludedVec.end());

        freeTiles.erase(
            std::remove_if(freeTiles.begin(),
                           freeTiles.end(),
                           [&excludedSet](map::tile::Tile* t) {
                               return excludedSet.count(t) > 0U;
                           }),
            freeTiles.end());
    }

    if (startingLocations.size() < civsOrderedByAvailableLocations.size()) {
        return std::nullopt;
    }
    return startingLocations;
}

map::tile::Tile* GameStarter::getCivStartingLocation(
    const civilization::Civilization& civ,
    const std::vector<map::tile::Tile*>& freeTiles,
    const std::unordered_map<map::tile::Tile*, float>& startScores) {
    auto& tileMap = gameInfo_->tileMap;
    map::tile::Tile* startingLocation = nullptr;

    auto pickFromSet = [this](const std::unordered_set<map::tile::Tile*>& tiles)
        -> map::tile::Tile* {
        if (tiles.empty()) {
            return nullptr;
        }
        std::vector<map::tile::Tile*> vec(tiles.begin(), tiles.end());
        return pickRandom(vec, rng_);
    };

    if (const auto it = tileMap.startingLocationsByNation.find(civ.civID);
        it != tileMap.startingLocationsByNation.end()) {
        startingLocation = pickFromSet(it->second);
    }

    if (startingLocation == nullptr) {
        if (const auto it = tileMap.startingLocationsByNation.find(Constants::spectator);
            it != tileMap.startingLocationsByNation.end()) {
            startingLocation = pickFromSet(it->second);
            if (startingLocation != nullptr) {
                it->second.erase(startingLocation);
            }
        }
    }

    if (startingLocation == nullptr && !freeTiles.empty()) {
        startingLocation = getOneStartingLocation(civ, freeTiles, startScores);
    }
    return startingLocation;
}

map::tile::Tile* GameStarter::getOneStartingLocation(
    const civilization::Civilization& civ,
    const std::vector<map::tile::Tile*>& freeTiles,
    const std::unordered_map<map::tile::Tile*, float>& startScores) {
    if (gameSetupInfo_.gameParameters.noStartBias) {
        return pickRandom(freeTiles, rng_);
    }

    const auto& tileMap = gameInfo_->tileMap;
    const auto& wonders = tileMap.naturalWonders();
    const auto startBiases =
        civ.nation().getStartBiasIn(ruleset_, civ.getGameContextForStartBias());

    bool wantsWonder = false;
    for (const auto& bias : startBiases) {
        if (wonders.contains(bias)) {
            wantsWonder = true;
            break;
        }
    }
    if (wantsWonder) {
        map::tile::Tile* bestWonder = nullptr;
        float bestScore = -std::numeric_limits<float>::infinity();
        for (const auto& tilePtr : tileMap.values()) {
            if (!tilePtr || !tilePtr->isNaturalWonder() ||
                !tilePtr->naturalWonder.has_value() ||
                !startBiases.contains(*tilePtr->naturalWonder)) {
                continue;
            }
            const auto scoreIt = startScores.find(tilePtr.get());
            const float score = (scoreIt != startScores.end()) ? scoreIt->second : 0.0f;
            if (bestWonder == nullptr || score > bestScore) {
                bestWonder = tilePtr.get();
                bestScore = score;
            }
        }
        if (bestWonder != nullptr) {
            return bestWonder;
        }
    }

    std::vector<map::tile::Tile*> preferredTiles = freeTiles;
    for (const auto& startBias : startBiases) {
        if (models::translations::equalsPlaceholderText(startBias, "Avoid []")) {
            const auto params = models::translations::getPlaceholderParameters(startBias);
            if (params.empty()) {
                continue;
            }
            const std::string& tileToAvoid = params[0];
            std::vector<map::tile::Tile*> nextPreferred;
            for (auto* tile : preferredTiles) {
                if (tile == nullptr) {
                    continue;
                }
                bool anyMatch = false;
                for (const auto* nearTile : tile->getTilesInDistance(1)) {
                    if (nearTile != nullptr &&
                        nearTile->matchesTerrainFilter(tileToAvoid, nullptr)) {
                        anyMatch = true;
                        break;
                    }
                }
                if (!anyMatch) {
                    nextPreferred.push_back(tile);
                }
            }
            preferredTiles = std::move(nextPreferred);
        } else if (wonders.contains(startBias)) {
            // Passthrough: already attempted above
        } else {
            std::vector<map::tile::Tile*> nextPreferred;
            for (auto* tile : preferredTiles) {
                if (tile == nullptr) {
                    continue;
                }
                bool anyMatch = false;
                for (const auto* nearTile : tile->getTilesInDistance(1)) {
                    if (nearTile != nullptr &&
                        nearTile->matchesTerrainFilter(startBias, nullptr)) {
                        anyMatch = true;
                        break;
                    }
                }
                if (anyMatch) {
                    nextPreferred.push_back(tile);
                }
            }
            preferredTiles = std::move(nextPreferred);
        }
    }

    if (auto chosen = pickRandomOrNull(preferredTiles, rng_); chosen.has_value()) {
        return *chosen;
    }
    return pickRandom(freeTiles, rng_);
}

} // namespace unciv::logic
