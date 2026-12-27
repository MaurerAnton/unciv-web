#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/json/UncivJson.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::logic::map::tile {

/**
 * Records ownership and city-center events throughout the game related to a tile.
 *
 * Used for end of game replay (`ReplayMap`).
 *
 * Mirrors `com.unciv.logic.map.tile.TileHistory` 1:1 (including `TileHistoryState`,
 * `CityCenterType`, sorted turn map with `floorEntry` lookup, custom `Json.Serializable`
 * wire format `{"0":["Spain","C"],"12":["China","R"]}`, iteration, cloning, and equality).
 */
class TileHistory : public unciv::json::JsonSerializable {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Snapshot of a tile's ownership and city-center classification at a turn.
     *
     * Mirrors `com.unciv.logic.map.tile.TileHistory.TileHistoryState` 1:1.
     */
    class TileHistoryState {
    public:
        /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
        static constexpr bool isPartOfGameInfoSerialization = true;

        /**
         * Classification of whether a tile is a city center and of what type.
         *
         * Mirrors `TileHistory.TileHistoryState.CityCenterType` 1:1.
         */
        enum class CityCenterType {
            None = 0,
            Regular = 1,
            Capital = 2
        };

        static constexpr std::size_t CITY_CENTER_TYPE_COUNT = 3;

        /** The ID/name of the civilization owning this tile, or `std::nullopt` if unowned. */
        std::optional<std::string> owningCivName = std::nullopt;

        /** `CityCenterType::None` if this tile does not have a city center; otherwise its type. */
        CityCenterType cityCenterType = CityCenterType::None;

        TileHistoryState() = default;

        TileHistoryState(std::optional<std::string> owningCivNameValue,
                         CityCenterType cityCenterTypeValue = CityCenterType::None);

        /**
         * Captures ownership and city-center state from [tile].
         * Mirrors `constructor(tile: Tile)`.
         */
        explicit TileHistoryState(const Tile& tile);

        TileHistoryState(const TileHistoryState&) = default;
        TileHistoryState& operator=(const TileHistoryState&) = default;
        TileHistoryState(TileHistoryState&&) noexcept = default;
        TileHistoryState& operator=(TileHistoryState&&) noexcept = default;
        ~TileHistoryState() = default;

        bool equals(const TileHistoryState& other) const noexcept;
        bool operator==(const TileHistoryState& other) const noexcept { return equals(other); }
        bool operator!=(const TileHistoryState& other) const noexcept { return !equals(other); }

        /** All [CityCenterType] values in canonical declaration order (`CityCenterType.entries`). */
        static const std::array<CityCenterType, CITY_CENTER_TYPE_COUNT>& cityCenterTypeEntries();

        /** Compact single-character wire representation (`"N"`, `"R"`, `"C"`). */
        static const std::string& serializedRepresentation(CityCenterType type);

        /** Canonical enum constant name (`"None"`, `"Regular"`, `"Capital"`). */
        static const std::string& cityCenterTypeName(CityCenterType type);

        /**
         * Parses a serialized city-center code (`"N"`, `"R"`, `"C"`), defaulting to
         * [CityCenterType::None] for any unrecognized input.
         * Mirrors `CityCenterType.deserialize(s: String)`.
         */
        static CityCenterType deserializeCityCenterType(std::string_view s);

        nlohmann::json toJson() const;
        static TileHistoryState fromJson(const nlohmann::json& j);
    };

    /**
     * Optional runtime callbacks decoupling `TileHistory` from the complete `Tile`,
     * `TileMap`, `GameInfo`, `City`, and `Civilization` definitions so headers stay acyclic.
     *
     * When unset, `getTileOwnerCivId` and `getTileTurn` automatically fall back to
     * `GameContext::getRuntimeHooks()` if those callbacks are installed.
     */
    struct RuntimeHooks {
        /** Mirrors `tile.getOwner()?.civID`. */
        std::function<std::optional<std::string>(const Tile&)> getTileOwnerCivId;

        /** Mirrors `tile.isCityCenter()`. */
        std::function<bool(const Tile&)> isTileCityCenter;

        /** Mirrors `tile.getCity()?.isCapital() == true`. */
        std::function<bool(const Tile&)> isTileCityCapital;

        /** Mirrors `tile.tileMap.gameInfo.turns`. */
        std::function<int(const Tile&)> getTileTurn;
    };

    using MapType = std::map<int, TileHistoryState>;
    using key_type = MapType::key_type;
    using mapped_type = MapType::mapped_type;
    using value_type = MapType::value_type;
    using size_type = MapType::size_type;
    using iterator = MapType::iterator;
    using const_iterator = MapType::const_iterator;

    TileHistory() = default;
    explicit TileHistory(MapType history);
    TileHistory(const TileHistory&) = default;
    TileHistory& operator=(const TileHistory&) = default;
    TileHistory(TileHistory&&) noexcept = default;
    TileHistory& operator=(TileHistory&&) noexcept = default;
    ~TileHistory() override = default;

    /**
     * Records the current ownership and city-center state of [tile] at the current game turn.
     * Mirrors `fun recordTakeOwnership(tile: Tile)`.
     */
    void recordTakeOwnership(const Tile& tile);

    /**
     * Records that [tile] has relinquished ownership (unowned, no city center) at the current turn.
     * Mirrors `fun recordRelinquishOwnership(tile: Tile)`.
     */
    void recordRelinquishOwnership(const Tile& tile);

    /**
     * Returns the recorded state at the greatest turn `<= turn`, or a default empty
     * [TileHistoryState] if no entry exists at or before [turn].
     * Mirrors `fun getState(turn: Int): TileHistoryState` (`TreeMap.floorEntry`).
     */
    TileHistoryState getState(int turn) const;

    /** Returns an independent copy of this history. Mirrors `@Readonly fun clone(): TileHistory`. */
    TileHistory clone() const;

    /**
     * Implements `JsonSerializable::write` producing `"<turn>": [owningCivNameOrNull, "N"|"R"|"C"]`
     * entries in ascending turn order.
     */
    void write(unciv::json::UncivJson& json) const override;

    /**
     * Implements `JsonSerializable::read` parsing `"<turn>": [owningCivNameOrNull, code]` entries.
     */
    void read(const unciv::json::UncivJson& json, const nlohmann::json& jsonData) override;

    nlohmann::json toJson() const;
    static TileHistory fromJson(const nlohmann::json& jsonData);

    /** Testing helper inserting [entry] at [turn]. Mirrors `@VisibleForTesting fun addTestEntry`. */
    void addTestEntry(int turn, TileHistoryState entry);

    // Iteration & container inspection (mirrors Iterable<MutableEntry<Int, TileHistoryState>>)
    iterator begin() noexcept { return history_.begin(); }
    iterator end() noexcept { return history_.end(); }
    const_iterator begin() const noexcept { return history_.begin(); }
    const_iterator end() const noexcept { return history_.end(); }
    const_iterator cbegin() const noexcept { return history_.cbegin(); }
    const_iterator cend() const noexcept { return history_.cend(); }

    bool empty() const noexcept { return history_.empty(); }
    bool isEmpty() const noexcept { return history_.empty(); }
    size_type size() const noexcept { return history_.size(); }
    bool contains(int turn) const { return history_.find(turn) != history_.end(); }
    void clear() noexcept { history_.clear(); }

    const MapType& backingMap() const noexcept { return history_; }

    /**
     * Value equality used notably by JSON serialization to omit empty history objects.
     * Mirrors `override fun equals(other: Any?): Boolean`.
     */
    bool equals(const TileHistory& other) const noexcept;
    bool operator==(const TileHistory& other) const noexcept { return equals(other); }
    bool operator!=(const TileHistory& other) const noexcept { return !equals(other); }

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    MapType history_;
};

/**
 * Convenience utility mirroring `TileHistory.TileHistoryState.CityCenterType` companion operations.
 */
class CityCenterTypeUtil {
public:
    using CityCenterType = TileHistory::TileHistoryState::CityCenterType;

    static const std::array<CityCenterType, TileHistory::TileHistoryState::CITY_CENTER_TYPE_COUNT>&
    entries();
    static const std::string& serializedRepresentation(CityCenterType type);
    static const std::string& name(CityCenterType type);
    static int ordinal(CityCenterType type);
    static CityCenterType deserialize(std::string_view s);
    static nlohmann::json toJson(CityCenterType type);
    static CityCenterType fromJson(const nlohmann::json& j);
};

std::ostream& operator<<(std::ostream& os, TileHistory::TileHistoryState::CityCenterType type);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, TileHistory::TileHistoryState::CityCenterType type);
void from_json(const nlohmann::json& j, TileHistory::TileHistoryState::CityCenterType& type);
void to_json(nlohmann::json& j, const TileHistory::TileHistoryState& state);
void from_json(const nlohmann::json& j, TileHistory::TileHistoryState& state);
void to_json(nlohmann::json& j, const TileHistory& history);
void from_json(const nlohmann::json& j, TileHistory& history);

} // namespace unciv::logic::map::tile
