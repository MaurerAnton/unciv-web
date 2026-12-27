#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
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
 * Classifies how a war between two civilizations was initiated.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.WarType` 1:1.
 * Underlying type intentionally remains default `int` to match forward declarations.
 */
enum class WarType {
    /** One civ declared war on the other. */
    DirectWar,
    /** A city state has joined a war through its alliance. */
    CityStateAllianceWar,
    /** A civilization has joined a war through its defensive pact. */
    DefensivePactWar,
    /** A civilization has joined a war through a trade. */
    JoinWar,
    /** Two civilizations are starting a war through a trade. */
    TeamWar,
    /** Someone attacked our protected city-state. */
    ProtectedCityStateWar,
    /** Someone attacked our allied city-state. */
    AlliedCityStateWar
};

inline constexpr std::size_t WAR_TYPE_COUNT = 7;

/** Companion utilities, lookup helpers, and JSON serialization for [WarType]. */
class WarTypeUtil {
public:
    static const std::array<WarType, WAR_TYPE_COUNT>& entries();
    static const std::array<WarType, WAR_TYPE_COUNT>& values();

    static const std::string& name(WarType warType);
    static int ordinal(WarType warType);

    static WarType valueOf(std::string_view warTypeName);
    static std::optional<WarType> safeValueOf(std::string_view warTypeName);
    static bool isValid(std::string_view warTypeName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(WarType warType);
    static WarType fromJson(const nlohmann::json& j);
};

const std::string& warTypeName(WarType warType);
int warTypeOrdinal(WarType warType);
WarType warTypeValueOf(std::string_view warTypeName);
std::optional<WarType> warTypeSafeValueOf(std::string_view warTypeName);
std::ostream& operator<<(std::ostream& os, WarType warType);
void to_json(nlohmann::json& j, WarType warType);
void from_json(const nlohmann::json& j, WarType& warType);

/**
 * Stores the reason for a war declaration.
 *
 * For [WarType::CityStateAllianceWar], [WarType::DefensivePactWar], [WarType::JoinWar],
 * [WarType::TeamWar], [WarType::ProtectedCityStateWar], and [WarType::AlliedCityStateWar],
 * [allyCiv] must be non-null.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.DeclareWarReason` 1:1.
 */
class DeclareWarReason {
public:
    WarType warType = WarType::DirectWar;
    Civilization* allyCiv = nullptr;

    explicit DeclareWarReason(WarType type, Civilization* ally = nullptr) noexcept
        : warType(type), allyCiv(ally) {}
    DeclareWarReason(WarType type, Civilization& ally) noexcept
        : warType(type), allyCiv(&ally) {}

    DeclareWarReason(const DeclareWarReason&) = default;
    DeclareWarReason& operator=(const DeclareWarReason&) = default;
    DeclareWarReason(DeclareWarReason&&) noexcept = default;
    DeclareWarReason& operator=(DeclareWarReason&&) noexcept = default;
    ~DeclareWarReason() = default;

    bool operator==(const DeclareWarReason& other) const noexcept = default;
    bool operator!=(const DeclareWarReason& other) const noexcept = default;
};

/**
 * Executes war declarations, notifications, treaty breaking, defensive pact / city-state
 * alliance call-ins, diplomatic opinion updates, and war trigger uniques.
 *
 * Mirrors `com.unciv.logic.civilization.diplomacy.DeclareWar` 1:1.
 */
class DeclareWar {
public:
    /**
     * Declares war with the other civ in [diplomacyManager], handling all war effects,
     * diplomatic repercussions, treaty cancellations, and ally call-ins.
     */
    static void declareWar(DiplomacyManager& diplomacyManager,
                           const DeclareWarReason& declareWarReason);

private:
    static void triggerUniques(Civilization& otherCiv, Civilization& warDeclarerCiv);
    static void handleCityStateDirectAttack(DiplomacyManager& diplomacyManager);
    static void notifyOfWar(DiplomacyManager& diplomacyManager,
                            const DeclareWarReason& declareWarReason);
    static void onWarDeclared(DiplomacyManager& diplomacyManager,
                              bool isOffensiveWar,
                              WarType warType);
    static void changeOpinions(DiplomacyManager& diplomacyManager,
                               const DeclareWarReason& declareWarReason);
    static void addSharedEnemyInfluence(DiplomacyManager& cityStateDiplomacy);
    static void breakTreaties(DiplomacyManager& diplomacyManager);
    static void removeDefensivePacts(DiplomacyManager& diplomacyManager);
    static void callInDefensivePactAllies(DiplomacyManager& diplomacyManager);
    static void callInCityStateAllies(DiplomacyManager& diplomacyManager);
};

} // namespace unciv::logic::civilization::diplomacy
