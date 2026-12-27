#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::diplomacy {

/**
 * Diplomatic demands that can be issued to another civilization, binding together
 * promise/violation/ignore flags, diplomatic modifiers, popup alerts, and prompt texts.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.Demand` 1:1.
 * Underlying type intentionally remains default `int` to match forward declarations.
 */
enum class Demand {
    DontSpyOnUs,
    DoNotSpreadReligion,
    DoNotSettleNearUs,
    DoNotAttackUs
};

inline constexpr std::size_t DEMAND_COUNT = 4;

/**
 * Immutable metadata for a [Demand] enumerator.
 * All diplomacy flags are set on the promisee, not the promiser.
 */
struct DemandMetadata {
    Demand demand;
    std::string name;
    DiplomacyFlags agreedToDemand;
    DiplomacyFlags violationOccurred;
    DiplomacyFlags willIgnoreViolation;
    DiplomaticModifiers refusedDiplomaticModifier;
    DiplomaticModifiers betrayedPromiseDiplomacyModifier;
    DiplomaticModifiers fulfilledPromiseDiplomacyModifier;
    AlertType demandAlert;
    AlertType violationDiscoveredAlert;
    std::string demandText;
    std::string acceptDemandText;
    std::string refuseDemandText;
    std::string violationNoticedText;
    /** Must contain 1 parameter, to be replaced with civ name. */
    std::string agreedToDemandText;
    /** Must contain 1 parameter, to be replaced with civ name. */
    std::string refusedDemandText;
    /** Must contain 1 parameter, to be replaced with turns left. */
    std::string wePromisedText;
    /** Must contain 1 parameter, to be replaced with turns left. */
    std::string theyPromisedText;
};

/**
 * Companion utilities, metadata lookup, display visibility checks, and JSON serialization
 * for [Demand].
 */
class DemandUtil {
public:
    static const std::array<Demand, DEMAND_COUNT>& entries();
    static const std::array<Demand, DEMAND_COUNT>& values();

    static const DemandMetadata& metadata(Demand demand);
    static const std::string& name(Demand demand);
    static int ordinal(Demand demand);

    /**
     * Determines whether to offer [demand] to players on the diplomacy screen.
     * Mirrors `Demand.show(civ: Civilization): Boolean`.
     */
    static bool show(Demand demand, const Civilization& civ);

    /** Reverse lookup matching `Demand.entries.firstOrNull { it.demandAlert == alert }`. */
    static std::optional<Demand> fromDemandAlert(AlertType alert) noexcept;

    /** Reverse lookup matching `Demand.entries.firstOrNull { it.violationDiscoveredAlert == alert }`. */
    static std::optional<Demand> fromViolationAlert(AlertType alert) noexcept;

    static Demand valueOf(std::string_view demandName);
    static std::optional<Demand> safeValueOf(std::string_view demandName);
    static bool isValid(std::string_view demandName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(Demand demand);
    static Demand fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::logic::civilization::diplomacy` for ergonomic ADL access.
const DemandMetadata& demandMetadata(Demand demand);
const std::string& demandName(Demand demand);
int demandOrdinal(Demand demand);
bool demandShow(Demand demand, const Civilization& civ);
Demand demandValueOf(std::string_view demandName);
std::optional<Demand> demandSafeValueOf(std::string_view demandName);

std::ostream& operator<<(std::ostream& os, Demand demand);

// nlohmann::json ADL serialization hooks for Demand.
void to_json(nlohmann::json& j, Demand demand);
void from_json(const nlohmann::json& j, Demand& demand);

} // namespace unciv::logic::civilization::diplomacy
