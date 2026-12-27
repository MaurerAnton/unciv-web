#include "unciv/logic/civilization/CivRankingHistory.hpp"

#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::logic::civilization {

namespace {

std::mutex& civRankingHistoryHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CivRankingHistory::RuntimeHooks& civRankingHistoryHooksSlot() {
    static CivRankingHistory::RuntimeHooks hooks;
    return hooks;
}

CivRankingHistory::RuntimeHooks currentCivRankingHistoryHooks() {
    std::lock_guard<std::mutex> lock(civRankingHistoryHooksMutex());
    return civRankingHistoryHooksSlot();
}

std::size_t rankingTypeIndex(RankingType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(RANKING_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid RankingType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<RankingTypeMetadata, RANKING_TYPE_COUNT>& rankingMetadataTable() {
    static const std::array<RankingTypeMetadata, RANKING_TYPE_COUNT> kTable = {{
        {RankingType::Score, "Score", "Score", 'S', true},
        {RankingType::Population, "Population", "Population", 'N', true},
        {RankingType::Growth, "Growth", "Growth", 'C', true},
        {RankingType::Production, "Production", "Production", 'P', true},
        {RankingType::Gold, "Gold", "Gold", 'G', true},
        {RankingType::Territory, "Territory", "Territory", 'T', true},
        {RankingType::Force, "Force", "Force", 'F', true},
        {RankingType::Happiness, "Happiness", "Happiness", 'H', true},
        {RankingType::Technologies, "Technologies", "Technologies", 'W', true},
        {RankingType::Culture, "Culture", "Culture", 'A', true},
        {RankingType::TilesExplored, "TilesExplored", "Tiles Explored", 'E', false}
    }};
    return kTable;
}

const std::unordered_map<std::string, RankingType>& rankingValuesAsMap() {
    static const std::unordered_map<std::string, RankingType> kMap = [] {
        std::unordered_map<std::string, RankingType> map;
        map.reserve(RANKING_TYPE_COUNT);
        for (const auto& meta : rankingMetadataTable()) {
            map.emplace(meta.name, meta.type);
        }
        return map;
    }();
    return kMap;
}

std::optional<int> parseJsonInt(const nlohmann::json& value) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(value);
    if (unwrapped.is_number_integer()) {
        return unwrapped.get<int>();
    }
    if (unwrapped.is_number_float()) {
        return static_cast<int>(unwrapped.get<double>());
    }
    if (unwrapped.is_string()) {
        return gdx::str::toIntOrNull(unwrapped.get_ref<const std::string&>());
    }
    return std::nullopt;
}

} // namespace

// ============================================================================
// RankingTypeUtil
// ============================================================================

const std::array<RankingType, RANKING_TYPE_COUNT>& RankingTypeUtil::entries() {
    static const std::array<RankingType, RANKING_TYPE_COUNT> kEntries = {
        RankingType::Score,
        RankingType::Population,
        RankingType::Growth,
        RankingType::Production,
        RankingType::Gold,
        RankingType::Territory,
        RankingType::Force,
        RankingType::Happiness,
        RankingType::Technologies,
        RankingType::Culture,
        RankingType::TilesExplored
    };
    return kEntries;
}

const std::array<RankingType, RANKING_TYPE_COUNT>& RankingTypeUtil::values() {
    return entries();
}

const RankingTypeMetadata& RankingTypeUtil::metadata(RankingType type) {
    return rankingMetadataTable()[rankingTypeIndex(type)];
}

const std::string& RankingTypeUtil::name(RankingType type) {
    return metadata(type).name;
}

const std::string& RankingTypeUtil::label(RankingType type) {
    return metadata(type).label;
}

char RankingTypeUtil::idForSerialization(RankingType type) {
    return metadata(type).idForSerialization;
}

bool RankingTypeUtil::isVanilla(RankingType type) {
    return metadata(type).isVanilla;
}

int RankingTypeUtil::ordinal(RankingType type) {
    return static_cast<int>(rankingTypeIndex(type));
}

std::optional<RankingType> RankingTypeUtil::fromIdForSerialization(char id) noexcept {
    switch (id) {
        case 'S': return RankingType::Score;
        case 'N': return RankingType::Population;
        case 'C': return RankingType::Growth;
        case 'P': return RankingType::Production;
        case 'G': return RankingType::Gold;
        case 'T': return RankingType::Territory;
        case 'F': return RankingType::Force;
        case 'H': return RankingType::Happiness;
        case 'W': return RankingType::Technologies;
        case 'A': return RankingType::Culture;
        case 'E': return RankingType::TilesExplored;
        default: return std::nullopt;
    }
}

std::vector<RankingType> RankingTypeUtil::filteredEntries(
    const models::metadata::GameParameters& gameParameters) {
    std::vector<RankingType> out;
    out.reserve(RANKING_TYPE_COUNT);
    for (const auto& meta : rankingMetadataTable()) {
        if (meta.isVanilla || gameParameters.showAdditionalRankingTypes) {
            out.push_back(meta.type);
        }
    }
    return out;
}

RankingType RankingTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::civilization::RankingType." +
            std::string(typeName));
    }
    return *parsed;
}

std::optional<RankingType> RankingTypeUtil::safeValueOf(std::string_view typeName) {
    const auto& map = rankingValuesAsMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool RankingTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& RankingTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : rankingMetadataTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json RankingTypeUtil::toJson(RankingType type) {
    return nlohmann::json(name(type));
}

RankingType RankingTypeUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for RankingType");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const RankingTypeMetadata& rankingTypeMetadata(RankingType type) {
    return RankingTypeUtil::metadata(type);
}

const std::string& rankingTypeName(RankingType type) {
    return RankingTypeUtil::name(type);
}

const std::string& rankingTypeLabel(RankingType type) {
    return RankingTypeUtil::label(type);
}

char rankingTypeIdForSerialization(RankingType type) {
    return RankingTypeUtil::idForSerialization(type);
}

std::optional<RankingType> rankingTypeFromIdForSerialization(char id) noexcept {
    return RankingTypeUtil::fromIdForSerialization(id);
}

RankingType rankingTypeValueOf(std::string_view typeName) {
    return RankingTypeUtil::valueOf(typeName);
}

std::optional<RankingType> rankingTypeSafeValueOf(std::string_view typeName) {
    return RankingTypeUtil::safeValueOf(typeName);
}

std::ostream& operator<<(std::ostream& os, RankingType type) {
    return os << RankingTypeUtil::name(type);
}

void to_json(nlohmann::json& j, RankingType type) {
    j = RankingTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, RankingType& type) {
    type = RankingTypeUtil::fromJson(j);
}

// ============================================================================
// CivRankingHistory
// ============================================================================

CivRankingHistory CivRankingHistory::clone() const {
    CivRankingHistory toReturn;
    toReturn.putAll(*this);
    return toReturn;
}

void CivRankingHistory::recordRankingStats(const Civilization& civilization) {
    const RuntimeHooks hooks = currentCivRankingHistoryHooks();
    if (!hooks.getCivTurn || !hooks.getStatForRanking) {
        return;
    }
    const int turn = hooks.getCivTurn(civilization);
    RankingMap rankings;
    for (RankingType rankingType : RankingTypeUtil::entries()) {
        rankings.insertOrAssign(rankingType, hooks.getStatForRanking(civilization, rankingType));
    }
    data_.insertOrAssign(turn, std::move(rankings));
}

void CivRankingHistory::putAll(const CivRankingHistory& other) {
    for (const auto& [turn, rankings] : other.data_) {
        data_.insertOrAssign(turn, rankings);
    }
}

void CivRankingHistory::write(json::UncivJson& jsonInstance) const {
    for (const auto& [turn, rankings] : data_) {
        std::string rankingsString;
        rankingsString.reserve(rankings.size() * 6U);
        for (const auto& [rankingType, score] : rankings) {
            rankingsString.push_back(RankingTypeUtil::idForSerialization(rankingType));
            rankingsString.append(std::to_string(score));
        }
        jsonInstance.writeValue(std::to_string(turn), rankingsString);
    }
}

void CivRankingHistory::read(const json::UncivJson&, const nlohmann::json& jsonData) {
    if (!jsonData.is_object()) {
        return;
    }

    for (const auto& [turnKey, entryValue] : jsonData.items()) {
        const auto parsedTurn = gdx::str::toIntOrNull(turnKey);
        if (!parsedTurn.has_value()) {
            throw json::SerializationException(
                "Invalid turn key in CivRankingHistory: " + turnKey);
        }
        const int turn = *parsedTurn;
        RankingMap rankings;

        const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(entryValue);
        if (unwrapped.is_string()) {
            // New compact format: e.g. "S50G120H-5"
            // Equivalent to Kotlin's `entry.asString().replace(Regex("[^\\d-]"), " $0").split(" ").filter { it.isNotEmpty() }`
            // Rankings can be negative, so '-' stays attached to the following digits.
            const std::string& raw = unwrapped.get_ref<const std::string&>();
            std::vector<std::string> pairs;
            std::string current;
            for (char ch : raw) {
                const bool isDigitOrMinus = (ch >= '0' && ch <= '9') || ch == '-';
                if (!isDigitOrMinus) {
                    if (!current.empty()) {
                        pairs.push_back(std::move(current));
                        current.clear();
                    }
                    if (ch != ' ') {
                        current.push_back(ch);
                    }
                } else {
                    current.push_back(ch);
                }
            }
            if (!current.empty()) {
                pairs.push_back(std::move(current));
            }

            for (const std::string& pair : pairs) {
                if (pair.size() < 2U) {
                    continue;
                }
                const auto rankingType = RankingTypeUtil::fromIdForSerialization(pair[0]);
                if (!rankingType.has_value()) {
                    continue;
                }
                const auto value = gdx::str::toIntOrNull(std::string_view(pair).substr(1));
                if (!value.has_value()) {
                    continue;
                }
                rankings.insertOrAssign(*rankingType, *value);
            }
        } else if (unwrapped.is_object()) {
            // Legacy object format: e.g. {"S": 50, "G": 120}
            for (const auto& [rankingKey, rankingVal] : unwrapped.items()) {
                if (rankingKey.size() != 1U) {
                    continue;
                }
                const auto rankingType = RankingTypeUtil::fromIdForSerialization(rankingKey[0]);
                if (!rankingType.has_value()) {
                    continue; // Silently drop unknown ranking types.
                }
                if (auto parsedVal = parseJsonInt(rankingVal)) {
                    rankings.insertOrAssign(*rankingType, *parsedVal);
                }
            }
        }

        data_.insertOrAssign(turn, std::move(rankings));
    }
}

nlohmann::json CivRankingHistory::toJson() const {
    json::UncivJson writer = json::json();
    writer.writeObjectStart();
    write(writer);
    writer.writeObjectEnd();
    return writer.takeWrittenValue();
}

CivRankingHistory CivRankingHistory::fromJson(const nlohmann::json& jsonData) {
    CivRankingHistory history;
    const json::UncivJson reader = json::json();
    history.read(reader, jsonData);
    return history;
}

void CivRankingHistory::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(civRankingHistoryHooksMutex());
    civRankingHistoryHooksSlot() = std::move(hooks);
}

CivRankingHistory::RuntimeHooks CivRankingHistory::getRuntimeHooks() {
    return currentCivRankingHistoryHooks();
}

void CivRankingHistory::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(civRankingHistoryHooksMutex());
    civRankingHistoryHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const CivRankingHistory& history) {
    j = history.toJson();
}

void from_json(const nlohmann::json& j, CivRankingHistory& history) {
    history = CivRankingHistory::fromJson(j);
}

} // namespace unciv::logic::civilization
