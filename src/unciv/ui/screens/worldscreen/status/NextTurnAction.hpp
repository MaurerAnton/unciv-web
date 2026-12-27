#pragma once

#include "gdx/Graphics.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace unciv::ui::screens::worldscreen::status {

/**
 * Priority-ordered actions surfaced on [NextTurnButton] (from retry upload and blocking
 * decisions down to next due unit, automated unit movement, and passing the turn).
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.status.NextTurnAction` 1:1.
 */
enum class NextTurnAction {
    Default = 0,
    RetryUpload,
    AutoPlay,
    Working,
    Waiting,
    ReviewTrade,
    PickGreatPerson,
    PickConstruction,
    PickTech,
    PickPolicy,
    MoveSpies,
    FoundPantheon,
    ExpandPantheon,
    FoundReligion,
    EnhanceReligion,
    ReformReligion,
    WorldCongressVote,
    NextUnit,
    MoveAutomatedUnits,
    NextTurn
};

inline constexpr std::size_t NEXT_TURN_ACTION_COUNT = 20;

/**
 * Companion utilities, per-entry behavior, and runtime screen factories for [NextTurnAction].
 */
class NextTurnActionUtil {
public:
    /**
     * Runtime callbacks decoupling [NextTurnAction] from picker screens translated in other
     * batches (`TechPickerScreen`, `PolicyPickerScreen`, `PantheonPickerScreen`,
     * `ReligiousBeliefsPickerScreen`, `DiplomaticVotePickerScreen`).
     */
    struct RuntimeHooks {
        /** Mirrors `TechPickerScreen(civ)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            logic::civilization::Civilization& civ)>
            createTechPickerScreen;

        /** Mirrors `PolicyPickerScreen(selectedCiv, canChangeState)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            logic::civilization::Civilization& selectedCiv, bool canChangeState)>
            createPolicyPickerScreen;

        /** Mirrors `PantheonPickerScreen(civ)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            logic::civilization::Civilization& civ)>
            createPantheonPickerScreen;

        /** Mirrors `ReligiousBeliefsPickerScreen(civ, beliefs, pickIconAndName)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            logic::civilization::Civilization& civ,
            const models::Counter<models::ruleset::BeliefType>& beliefs,
            bool pickIconAndName)>
            createReligiousBeliefsPickerScreen;

        /** Mirrors `DiplomaticVotePickerScreen(civ)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            logic::civilization::Civilization& civ)>
            createDiplomaticVotePickerScreen;
    };

    NextTurnActionUtil() = delete;

    /** All [NextTurnAction] entries in canonical declaration order (`NextTurnAction.entries`). */
    static const std::array<NextTurnAction, NEXT_TURN_ACTION_COUNT>& entries();

    /** Canonical Kotlin enum constant name (e.g. `"NextTurn"`, `"PickTech"`). */
    static const std::string& name(NextTurnAction action);

    /** Untranslated static text property of [action]. */
    static const std::string& baseText(NextTurnAction action);

    /** Display color associated with [action]. */
    static gdx::Color color(NextTurnAction action);

    /** Optional icon texture path (`NextTurnAction.icon`). */
    static std::optional<std::string> icon(NextTurnAction action);

    /** Context-aware untranslated label text (`NextTurnAction.getText(worldScreen)`). */
    static std::string getText(NextTurnAction action, const WorldScreen& worldScreen);

    /** Optional untranslated sub-label text (`NextTurnAction.getSubText(worldScreen)`). */
    static std::optional<std::string> getSubText(NextTurnAction action,
                                                 const WorldScreen& worldScreen);

    /** Returns `true` when [action] is currently the active choice for [worldScreen]. */
    static bool isChoice(NextTurnAction action, const WorldScreen& worldScreen);

    /** Executes the action associated with [action] on [worldScreen]. */
    static void action(NextTurnAction action, WorldScreen& worldScreen);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::ui::screens::worldscreen::status
