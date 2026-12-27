#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/models/metadata/GameParameters.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization {

/**
 * Ranking metrics tracked per turn in [CivRankingHistory].
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.RankingType` in exact declaration order,
 * labels, compact single-character serialization IDs, and `isVanilla` flags without
 * introducing a logic -> UI header dependency or ODR conflict.
 */
enum class RankingType {
    Score,
    Population,
    Growth,
    Production,
    Gold,
    Territory,
    Force,
    Happiness,
    Technologies,
    Culture,
    TilesExplored
};

inline constexpr std::size_t RANKING_TYPE_COUNT = 11;

/** Static metadata describing a [RankingType] enumerator. */
struct RankingTypeMetadata {
    RankingType type;
    std::string name;
    std::string label;
    char idForSerialization;
    bool isVanilla;
};

/**
 * Companion utilities, lookup helpers, serialization-ID mapping, and JSON hooks
 * for [RankingType].
 */
class RankingTypeUtil {
public:
    static const std::array<RankingType, RANKING_TYPE_COUNT>& entries();
    static const std::array<RankingType, RANKING_TYPE_COUNT>& values();
    static const RankingTypeMetadata& metadata(RankingType type);

    static const std::string& name(RankingType type);
    static const std::string& label(RankingType type);
    static char idForSerialization(RankingType type);
    static bool isVanilla(RankingType type);
    static int ordinal(RankingType type);

    /** Mirrors `RankingType.fromIdForSerialization(char: Char): RankingType?`. */
    static std::optional<RankingType> fromIdForSerialization(char id) noexcept;

    /** Mirrors `RankingType.filteredEntries(gameParameters: GameParameters)`. */
    static std::vector<RankingType> filteredEntries(
        const models::metadata::GameParameters& gameParameters);

    static RankingType valueOf(std::string_view typeName);
    static std::optional<RankingType> safeValueOf(std::string_view typeName);
    static bool isValid(std::string_view typeName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(RankingType type);
    static RankingType fromJson(const nlohmann::json& j);
};

const RankingTypeMetadata& rankingTypeMetadata(RankingType type);
const std::string& rankingTypeName(RankingType type);
const std::string& rankingTypeLabel(RankingType type);
char rankingTypeIdForSerialization(RankingType type);
std::optional<RankingType> rankingTypeFromIdForSerialization(char id) noexcept;
RankingType rankingTypeValueOf(std::string_view typeName);
std::optional<RankingType> rankingTypeSafeValueOf(std::string_view typeName);

std::ostream& operator<<(std::ostream& os, RankingType type);
void to_json(nlohmann::json& j, RankingType type);
void from_json(const nlohmann::json& j, RankingType& type);

/**
 * Records for each turn (outer map key) what score (inner map value) was recorded
 * for each [RankingType].
 *
 * Mirrors `com.unciv.logic.civilization.CivRankingHistory : HashMap<Int, Map<RankingType, Int>>(),
 * IsPartOfGameInfoSerialization, Json.Serializable` 1:1, including both compact string
 * serialization (`"0": "S50G120H-5"`) and backward-compatible nested-object deserialization
 * (`"0": {"S": 50, "G": 120}`).
 */
class CivRankingHistory : public json::JsonSerializable {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    using RankingMap = gdx::OrderedMap<RankingType, int>;
    using StorageType = gdx::OrderedMap<int, RankingMap>;
    using iterator = StorageType::iterator;
    using const_iterator = StorageType::const_iterator;

    /**
     * Optional runtime callbacks decoupling `recordRankingStats` from incomplete
     * `Civilization` and `GameInfo` definitions.
     */
    struct RuntimeHooks {
        /** Mirrors `civilization.gameInfo.turns`. */
        std::function<int(const Civilization& civ)> getCivTurn;

        /** Mirrors `civilization.getStatForRanking(rankingType)`. */
        std::function<int(const Civilization& civ, RankingType rankingType)> getStatForRanking;
    };

    CivRankingHistory() = default;
    CivRankingHistory(const CivRankingHistory&) = default;
    CivRankingHistory& operator=(const CivRankingHistory&) = default;
    CivRankingHistory(CivRankingHistory&&) noexcept = default;
    CivRankingHistory& operator=(CivRankingHistory&&) noexcept = default;
    ~CivRankingHistory() override = default;

    /**
     * Returns a copy of this [CivRankingHistory] instance containing all recorded turns.
     * Mirrors `override fun clone(): CivRankingHistory`.
     */
    CivRankingHistory clone() const;

    /**
     * Snapshots every [RankingType] score for [civilization] at `civilization.gameInfo.turns`.
     * Mirrors `fun recordRankingStats(civilization: Civilization)`.
     */
    void recordRankingStats(const Civilization& civilization);

    // --- Map operations mirroring HashMap<Int, Map<RankingType, Int>> ---

    RankingMap& operator[](int turn) { return data_[turn]; }
    RankingMap& at(int turn) { return data_.at(turn); }
    const RankingMap& at(int turn) const { return data_.at(turn); }

    RankingMap* getPtr(int turn) { return data_.getPtr(turn); }
    const RankingMap* getPtr(int turn) const { return data_.getPtr(turn); }

    bool contains(int turn) const { return data_.contains(turn); }
    bool containsKey(int turn) const { return data_.contains(turn); }

    void put(int turn, RankingMap rankings) { data_.insertOrAssign(turn, std::move(rankings)); }
    void insertOrAssign(int turn, RankingMap rankings) {
        data_.insertOrAssign(turn, std::move(rankings));
    }
    void putAll(const CivRankingHistory& other);

    bool erase(int turn) { return data_.erase(turn); }
    bool remove(int turn) { return data_.erase(turn); }
    void clear() { data_.clear(); }

    bool empty() const { return data_.empty(); }
    bool isEmpty() const { return data_.empty(); }
    std::size_t size() const { return data_.size(); }

    iterator begin() { return data_.begin(); }
    iterator end() { return data_.end(); }
    const_iterator begin() const { return data_.begin(); }
    const_iterator end() const { return data_.end(); }
    const_iterator cbegin() const { return data_.cbegin(); }
    const_iterator cend() const { return data_.cend(); }

    std::vector<int> keys() const { return data_.keys(); }
    std::vector<RankingMap> values() const { return data_.values(); }
    const StorageType& entries() const noexcept { return data_; }

    bool operator==(const CivRankingHistory& other) const { return data_ == other.data_; }
    bool operator!=(const CivRankingHistory& other) const { return !(*this == other); }

    // --- Custom Json.Serializable implementation ---

    /**
     * Writes compact per-turn strings: `{"0": "S50G120...", "1": "S55G80..."}`.
     * Mirrors `override fun write(json: Json)`.
     */
    void write(json::UncivJson& json) const override;

    /**
     * Reads both the new compact string format (`"0": "S50G120H-5"`) and the legacy
     * nested object format (`"0": {"S": 50, "G": 120}`).
     * Mirrors `override fun read(json: Json, jsonData: JsonValue)`.
     */
    void read(const json::UncivJson& json, const nlohmann::json& jsonData) override;

    nlohmann::json toJson() const;
    static CivRankingHistory fromJson(const nlohmann::json& jsonData);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    StorageType data_;
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const CivRankingHistory& history);
void from_json(const nlohmann::json& j, CivRankingHistory& history);

} // namespace unciv::logic::civilization
