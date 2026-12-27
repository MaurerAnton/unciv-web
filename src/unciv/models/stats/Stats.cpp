#include "unciv/models/stats/Stats.hpp"

#include <algorithm>
#include <atomic>
#include <initializer_list>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace unciv::models::stats {

namespace {

struct TranslationHooksState {
    std::mutex mutex;
    std::atomic<bool> installed{false};
    Stats::StatNameTranslator nameTranslator;
    Stats::IntNumberTranslator numberTranslator;
};

TranslationHooksState& translationHooks() {
    static TranslationHooksState state;
    return state;
}

bool parseSingleStatToken(std::string_view token, Stat& outStat, float& outAmount) {
    // Matches Kotlin regex: ([+-])(\d+) (Production|Food|Gold|Science|Culture|Happiness|Faith)
    if (token.size() < 4) {
        return false;
    }
    const char signChar = token[0];
    if (signChar != '+' && signChar != '-') {
        return false;
    }

    std::size_t pos = 1;
    double magnitude = 0.0;
    std::size_t digitCount = 0;
    while (pos < token.size() && token[pos] >= '0' && token[pos] <= '9') {
        magnitude = magnitude * 10.0 + static_cast<double>(token[pos] - '0');
        ++pos;
        ++digitCount;
    }
    if (digitCount == 0) {
        return false;
    }
    if (pos >= token.size() || token[pos] != ' ') {
        return false;
    }
    ++pos;

    const std::string_view parsedName = token.substr(pos);
    const std::optional<Stat> stat = StatUtil::safeValueOf(parsedName);
    if (!stat.has_value()) {
        return false;
    }

    outStat = *stat;
    outAmount = static_cast<float>(magnitude) * (signChar == '-' ? -1.0f : 1.0f);
    return true;
}

bool parseAllStatTokens(std::string_view input, Stats* outStats) {
    if (input.empty() || (input[0] != '+' && input[0] != '-')) {
        return false;
    }

    std::size_t start = 0;
    while (true) {
        const std::size_t sep = input.find(", ", start);
        const std::string_view token = (sep == std::string_view::npos)
            ? input.substr(start)
            : input.substr(start, sep - start);

        Stat stat = Stat::Production;
        float amount = 0.0f;
        if (!parseSingleStatToken(token, stat, amount)) {
            return false;
        }
        if (outStats != nullptr) {
            outStats->add(stat, amount);
        }

        if (sep == std::string_view::npos) {
            break;
        }
        start = sep + 2;
    }
    return true;
}

float readJsonFloat(const nlohmann::json& j, const char* key) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return 0.0f;
    }
    if (it->is_number()) {
        return it->get<float>();
    }
    if (it->is_string()) {
        const auto parsed = gdx::str::toFloatOrNull(it->get<std::string>());
        return parsed.value_or(0.0f);
    }
    return 0.0f;
}

} // namespace

// ============================================================================
// Stats::ConstIterator
// ============================================================================

Stats::ConstIterator::ConstIterator(const Stats* stats, std::size_t startIndex)
    : stats_(stats), index_(startIndex) {
    advanceToNonZero();
}

void Stats::ConstIterator::advanceToNonZero() {
    if (stats_ == nullptr) {
        index_ = STAT_COUNT;
        return;
    }
    const auto& entries = StatUtil::entries();
    while (index_ < STAT_COUNT) {
        const Stat stat = entries[index_];
        const float value = stats_->get(stat);
        if (value != 0.0f) {
            current_ = StatValuePair{stat, value};
            return;
        }
        ++index_;
    }
}

Stats::ConstIterator& Stats::ConstIterator::operator++() {
    if (index_ < STAT_COUNT) {
        ++index_;
        advanceToNonZero();
    }
    return *this;
}

Stats::ConstIterator Stats::ConstIterator::operator++(int) {
    ConstIterator copy = *this;
    ++(*this);
    return copy;
}

// ============================================================================
// Stats
// ============================================================================

const Stats Stats::ZERO{};
const Stats Stats::DefaultCityCenterMinimum{1.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};

const Stats& Stats::zero() {
    static const Stats kZero{};
    return kZero;
}

const Stats& Stats::defaultCityCenterMinimum() {
    static const Stats kDefaultMin{1.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    return kDefaultMin;
}

Stats::Stats(float productionVal)
    : production(productionVal) {}

Stats::Stats(float productionVal,
             float foodVal,
             float goldVal,
             float scienceVal,
             float cultureVal,
             float happinessVal,
             float faithVal)
    : production(productionVal),
      food(foodVal),
      gold(goldVal),
      science(scienceVal),
      culture(cultureVal),
      happiness(happinessVal),
      faith(faithVal) {}

Stats::Stats(const Values& values)
    : production(values.production),
      food(values.food),
      gold(values.gold),
      science(values.science),
      culture(values.culture),
      happiness(values.happiness),
      faith(values.faith) {}

float Stats::get(Stat stat) const {
    switch (stat) {
        case Stat::Production: return production;
        case Stat::Food: return food;
        case Stat::Gold: return gold;
        case Stat::Science: return science;
        case Stat::Culture: return culture;
        case Stat::Happiness: return happiness;
        case Stat::Faith: return faith;
    }
    throw std::invalid_argument("Invalid Stat value");
}

void Stats::set(Stat stat, float value) {
    switch (stat) {
        case Stat::Production: production = value; return;
        case Stat::Food: food = value; return;
        case Stat::Gold: gold = value; return;
        case Stat::Science: science = value; return;
        case Stat::Culture: culture = value; return;
        case Stat::Happiness: happiness = value; return;
        case Stat::Faith: faith = value; return;
    }
    throw std::invalid_argument("Invalid Stat value");
}

float& Stats::operator[](Stat stat) {
    switch (stat) {
        case Stat::Production: return production;
        case Stat::Food: return food;
        case Stat::Gold: return gold;
        case Stat::Science: return science;
        case Stat::Culture: return culture;
        case Stat::Happiness: return happiness;
        case Stat::Faith: return faith;
    }
    throw std::invalid_argument("Invalid Stat value");
}

float Stats::operator[](Stat stat) const {
    return get(stat);
}

bool Stats::equals(const Stats& otherStats) const {
    return production == otherStats.production
        && food == otherStats.food
        && gold == otherStats.gold
        && science == otherStats.science
        && culture == otherStats.culture
        && happiness == otherStats.happiness
        && faith == otherStats.faith;
}

Stats Stats::clone() const {
    return Stats(production, food, gold, science, culture, happiness, faith);
}

bool Stats::isEmpty() const {
    return production == 0.0f
        && food == 0.0f
        && gold == 0.0f
        && science == 0.0f
        && culture == 0.0f
        && happiness == 0.0f
        && faith == 0.0f;
}

void Stats::clear() {
    production = 0.0f;
    food = 0.0f;
    gold = 0.0f;
    science = 0.0f;
    culture = 0.0f;
    happiness = 0.0f;
    faith = 0.0f;
}

Stats& Stats::add(const Stats& other) {
    production += other.production;
    food += other.food;
    gold += other.gold;
    science += other.science;
    culture += other.culture;
    happiness += other.happiness;
    faith += other.faith;
    return *this;
}

Stats& Stats::add(Stat stat, float value) {
    set(stat, value + get(stat));
    return *this;
}

Stats Stats::plus(const Stats& other) const {
    Stats copy = clone();
    copy.add(other);
    return copy;
}

Stats Stats::minus(const Stats& other) const {
    Stats copy = clone();
    copy.add(other.times(-1.0f));
    return copy;
}

Stats& Stats::operator-=(const Stats& other) {
    return add(other.times(-1.0f));
}

Stats Stats::operator-() const {
    return times(-1.0f);
}

Stats Stats::times(float number) const {
    return Stats(
        production * number,
        food * number,
        gold * number,
        science * number,
        culture * number,
        happiness * number,
        faith * number
    );
}

void Stats::timesInPlace(float number) {
    production *= number;
    food *= number;
    gold *= number;
    science *= number;
    culture *= number;
    happiness *= number;
    faith *= number;
}

Stats& Stats::operator*=(float number) {
    timesInPlace(number);
    return *this;
}

Stats Stats::div(float number) const {
    return times(1.0f / number);
}

Stats& Stats::operator/=(float number) {
    timesInPlace(1.0f / number);
    return *this;
}

void Stats::applyRankingWeights() {
    food *= 14.0f;
    production *= 12.01f; // tie break Production vs gold
    gold *= 6.0f;         // 2 gold worth about 1 production
    science *= 9.01f;     // 4 Science better than 3 Production
    culture *= 8.0f;
    happiness *= 10.0f;   // base
    faith *= 7.0f;
}

gdx::OrderedMap<Stat, float> Stats::toHashMap() const {
    gdx::OrderedMap<Stat, float> map;
    map.put(Stat::Production, production);
    map.put(Stat::Food, food);
    map.put(Stat::Gold, gold);
    map.put(Stat::Science, science);
    map.put(Stat::Culture, culture);
    map.put(Stat::Happiness, happiness);
    map.put(Stat::Faith, faith);
    return map;
}

std::string Stats::stringify(bool showSign, bool showName, bool showIcon, bool translate) const {
    StatNameTranslator nameTranslator;
    IntNumberTranslator numberTranslator;
    if (translate && translationHooks().installed.load(std::memory_order_acquire)) {
        auto& state = translationHooks();
        std::lock_guard<std::mutex> lock(state.mutex);
        nameTranslator = state.nameTranslator;
        numberTranslator = state.numberTranslator;
    }

    std::string result;
    bool first = true;
    for (const auto& [stat, value] : *this) {
        if (!first) {
            result += ", ";
        }
        first = false;

        if (showSign && value > 0.0f) {
            result += '+';
        }

        const int intValue = static_cast<int>(value);
        if (translate && numberTranslator) {
            result += numberTranslator(intValue);
        } else {
            result += std::to_string(intValue);
        }

        result += ' ';

        if (!showName) {
            result += StatUtil::character(stat);
        } else if (translate && nameTranslator) {
            result += nameTranslator(StatUtil::name(stat), !showIcon);
        } else {
            if (showIcon) {
                result += StatUtil::character(stat);
            }
            result += StatUtil::name(stat);
        }
    }
    return result;
}

std::string Stats::toString() const {
    return stringify(true, true, true, true);
}

std::string Stats::toStringForNotifications() const {
    return stringify(true, true, false, false);
}

std::string Stats::toStringWithoutIcons() const {
    return stringify(true, true, false, true);
}

std::string Stats::toStringOnlyIcons(bool addPlusSign) const {
    return stringify(addPlusSign, false, true, false);
}

std::vector<Stats::StatValuePair> Stats::asSequence() const {
    std::vector<StatValuePair> pairs;
    pairs.reserve(STAT_COUNT);
    for (const auto& pair : *this) {
        pairs.push_back(pair);
    }
    return pairs;
}

float Stats::sum() const {
    return production + food + gold + science + culture + happiness + faith;
}

float Stats::min() const {
    return std::min({production, food, gold, science, culture, happiness, faith});
}

float Stats::max() const {
    return std::max({production, food, gold, science, culture, happiness, faith});
}

nlohmann::json Stats::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Stats::writeToJson(nlohmann::json& j) const {
    if (!j.is_object()) {
        j = nlohmann::json::object();
    }
    if (production != 0.0f) j["production"] = production;
    if (food != 0.0f) j["food"] = food;
    if (gold != 0.0f) j["gold"] = gold;
    if (science != 0.0f) j["science"] = science;
    if (culture != 0.0f) j["culture"] = culture;
    if (happiness != 0.0f) j["happiness"] = happiness;
    if (faith != 0.0f) j["faith"] = faith;
}

void Stats::loadFromJson(const nlohmann::json& j) {
    clear();
    if (j.is_string()) {
        const std::string raw = j.get<std::string>();
        if (isStats(raw)) {
            add(parse(raw));
        }
        return;
    }
    if (!j.is_object()) {
        return;
    }
    production = readJsonFloat(j, "production");
    food = readJsonFloat(j, "food");
    gold = readJsonFloat(j, "gold");
    science = readJsonFloat(j, "science");
    culture = readJsonFloat(j, "culture");
    happiness = readJsonFloat(j, "happiness");
    faith = readJsonFloat(j, "faith");
}

Stats Stats::fromJson(const nlohmann::json& j) {
    Stats result;
    result.loadFromJson(j);
    return result;
}

bool Stats::isStats(std::string_view input) {
    return parseAllStatTokens(input, nullptr);
}

Stats Stats::parse(std::string_view input) {
    Stats toReturn;
    if (!parseAllStatTokens(input, &toReturn)) {
        throw std::invalid_argument("Invalid Stats string: '" + std::string(input) + "'");
    }
    return toReturn;
}

void Stats::setTranslationHooks(StatNameTranslator nameTranslator,
                                IntNumberTranslator numberTranslator) {
    auto& state = translationHooks();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.nameTranslator = std::move(nameTranslator);
    state.numberTranslator = std::move(numberTranslator);
    state.installed.store(static_cast<bool>(state.nameTranslator) ||
                              static_cast<bool>(state.numberTranslator),
                          std::memory_order_release);
}

void Stats::clearTranslationHooks() {
    setTranslationHooks(nullptr, nullptr);
}

Stats operator*(float number, const Stats& stats) {
    return stats.times(number);
}

std::ostream& operator<<(std::ostream& os, const Stats& stats) {
    return os << stats.toStringForNotifications();
}

void to_json(nlohmann::json& j, const Stats& stats) {
    j = stats.toJson();
}

void from_json(const nlohmann::json& j, Stats& stats) {
    stats.loadFromJson(j);
}

// ============================================================================
// StatMap
// ============================================================================

void StatMap::add(const std::string& source, const Stats& stats) {
    // Always clone to avoid touching the mutable stats of uniques
    Stats* existingStats = getPtr(source);
    if (existingStats == nullptr) {
        put(source, stats.clone());
    } else {
        existingStats->add(stats);
    }
}

Stats StatMap::totalStats() const {
    Stats total;
    for (const auto& entry : *this) {
        total.add(entry.second);
    }
    return total;
}

nlohmann::json StatMap::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    for (const auto& entry : *this) {
        j[entry.first] = entry.second.toJson();
    }
    return j;
}

StatMap StatMap::fromJson(const nlohmann::json& j) {
    StatMap result;
    if (!j.is_object()) {
        return result;
    }
    for (const auto& [key, value] : j.items()) {
        result.put(key, Stats::fromJson(value));
    }
    return result;
}

void to_json(nlohmann::json& j, const StatMap& statMap) {
    j = statMap.toJson();
}

void from_json(const nlohmann::json& j, StatMap& statMap) {
    statMap = StatMap::fromJson(j);
}

} // namespace unciv::models::stats
