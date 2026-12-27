#include "unciv/models/ruleset/Speed.hpp"

#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <cmath>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset {

namespace {

// Font icon UTF-8 encodings mirroring com.unciv.ui.components.fonts.Fonts:
//   turn     = U+23F3 (hourglass), strength = U+2020 (dagger).
constexpr const char* kFontTurn = "\xE2\x8F\xB3";
constexpr const char* kFontStrength = "\xE2\x80\xA0";

std::mutex& speedHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Speed::RuntimeHooks& speedHooksSlot() {
    static Speed::RuntimeHooks hooks;
    return hooks;
}

Speed::RuntimeHooks currentSpeedHooks() {
    std::lock_guard<std::mutex> lock(speedHooksMutex());
    return speedHooksSlot();
}

std::optional<float> parseJsonFloat(const nlohmann::json& elem) {
    if (elem.is_number_float()) {
        return static_cast<float>(elem.get<double>());
    }
    if (elem.is_number_integer()) {
        return static_cast<float>(elem.get<std::int64_t>());
    }
    if (elem.is_number_unsigned()) {
        return static_cast<float>(elem.get<std::uint64_t>());
    }
    if (elem.is_string()) {
        return gdx::str::toFloatOrNull(elem.get_ref<const std::string&>());
    }
    if (elem.is_object()) {
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonFloat(*it);
        }
    }
    return std::nullopt;
}

std::optional<int> parseJsonInt(const nlohmann::json& elem) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_unsigned()) {
        return static_cast<int>(elem.get<std::uint64_t>());
    }
    if (elem.is_number_float()) {
        return static_cast<int>(elem.get<double>());
    }
    if (elem.is_string()) {
        return gdx::str::toIntOrNull(elem.get_ref<const std::string&>());
    }
    if (elem.is_object()) {
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonInt(*it);
        }
    }
    return std::nullopt;
}

void readFloatField(const nlohmann::json& j, const char* key, float& out) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return;
    }
    if (const auto parsed = parseJsonFloat(*it); parsed.has_value()) {
        out = *parsed;
    }
}

void readIntField(const nlohmann::json& j, const char* key, int& out) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return;
    }
    if (const auto parsed = parseJsonInt(*it); parsed.has_value()) {
        out = *parsed;
    }
}

/**
 * Formats an IEEE-754 float matching Kotlin/Java `Float.toString()` conventions
 * (e.g. `100.0f` -> `"100.0"`, `67.0f` -> `"67.0"`, `6.5f` -> `"6.5"`).
 */
std::string formatKotlinFloat(float value) {
    if (std::isnan(value)) {
        return "NaN";
    }
    if (std::isinf(value)) {
        return value < 0.0f ? "-Infinity" : "Infinity";
    }
    if (value == 0.0f) {
        return std::signbit(value) ? "-0.0" : "0.0";
    }

    const float absVal = std::fabs(value);
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    if (absVal >= 1e-3f && absVal < 1e7f) {
        oss << std::setprecision(7) << value;
        std::string s = oss.str();
        // If setprecision(7) produced scientific notation for e.g. 0.001, re-render fixed.
        if (s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
            std::ostringstream fixedOss;
            fixedOss.imbue(std::locale::classic());
            fixedOss << std::fixed << std::setprecision(7) << value;
            s = fixedOss.str();
            while (s.size() > 1 && s.back() == '0') {
                s.pop_back();
            }
            if (!s.empty() && s.back() == '.') {
                s.push_back('0');
            }
        } else if (s.find('.') == std::string::npos) {
            s += ".0";
        }
        return s;
    }

    oss << std::uppercase << std::scientific << std::setprecision(6) << value;
    std::string s = oss.str();
    const std::size_t expPos = s.find('E');
    if (expPos != std::string::npos) {
        std::string mantissa = s.substr(0, expPos);
        std::string exponent = s.substr(expPos + 1);
        if (mantissa.find('.') != std::string::npos) {
            while (mantissa.size() > 1 && mantissa.back() == '0') {
                mantissa.pop_back();
            }
            if (!mantissa.empty() && mantissa.back() == '.') {
                mantissa.push_back('0');
            }
        }
        bool negExp = false;
        std::size_t idx = 0;
        if (idx < exponent.size() && (exponent[idx] == '+' || exponent[idx] == '-')) {
            negExp = (exponent[idx] == '-');
            ++idx;
        }
        while (idx + 1 < exponent.size() && exponent[idx] == '0') {
            ++idx;
        }
        s = mantissa + "E" + (negExp ? "-" : "") + exponent.substr(idx);
    }
    return s;
}

nlohmann::json makeUniqueFormattedLineJson(const Ruleset& ruleset,
                                           const unique::Unique& unique,
                                           const Speed::RuntimeHooks& hooks) {
    nlohmann::json line = nlohmann::json::object();
    line["text"] = unique.getDisplayText();

    std::string link;
    const auto& explicitLinks = unique.getModifiers(unique::UniqueType::CivilopediaLink);
    if (!explicitLinks.empty() && !explicitLinks.front().params.empty()) {
        link = explicitLinks.front().params[0];
    } else if (hooks.resolveUniqueLink) {
        link = hooks.resolveUniqueLink(ruleset, unique);
    }

    if (!link.empty()) {
        line["link"] = std::move(link);
    }
    return line;
}

} // namespace

// ============================================================================
// Speed::YearsPerTurn
// ============================================================================

Speed::YearsPerTurn::YearsPerTurn(float yearIntervalValue, int untilTurnValue)
    : yearInterval(yearIntervalValue), untilTurn(untilTurnValue) {}

Speed::YearsPerTurn::YearsPerTurn(const gdx::OrderedMap<std::string, float>& rawRow) {
    const float* ypt = rawRow.getPtr("yearsPerTurn");
    const float* until = rawRow.getPtr("untilTurn");
    if (ypt == nullptr) {
        throw std::out_of_range("Missing required key 'yearsPerTurn' in Speed turn row");
    }
    if (until == nullptr) {
        throw std::out_of_range("Missing required key 'untilTurn' in Speed turn row");
    }
    yearInterval = *ypt;
    untilTurn = static_cast<int>(*until);
}

Speed::YearsPerTurn::YearsPerTurn(const std::unordered_map<std::string, float>& rawRow) {
    const auto yptIt = rawRow.find("yearsPerTurn");
    const auto untilIt = rawRow.find("untilTurn");
    if (yptIt == rawRow.end()) {
        throw std::out_of_range("Missing required key 'yearsPerTurn' in Speed turn row");
    }
    if (untilIt == rawRow.end()) {
        throw std::out_of_range("Missing required key 'untilTurn' in Speed turn row");
    }
    yearInterval = yptIt->second;
    untilTurn = static_cast<int>(untilIt->second);
}

nlohmann::json Speed::YearsPerTurn::toJson() const {
    return nlohmann::json{
        {"yearsPerTurn", yearInterval},
        {"untilTurn", untilTurn}
    };
}

Speed::YearsPerTurn Speed::YearsPerTurn::fromJson(const nlohmann::json& j) {
    if (!j.is_object()) {
        throw std::invalid_argument("Expected JSON object for Speed::YearsPerTurn");
    }
    const auto yptIt = j.find("yearsPerTurn");
    const auto untilIt = j.find("untilTurn");
    if (yptIt == j.end() || untilIt == j.end()) {
        throw std::invalid_argument(
            "Speed::YearsPerTurn JSON must contain 'yearsPerTurn' and 'untilTurn'");
    }
    const auto parsedYpt = parseJsonFloat(*yptIt);
    const auto parsedUntil = parseJsonInt(*untilIt);
    if (!parsedYpt.has_value() || !parsedUntil.has_value()) {
        throw std::invalid_argument("Invalid numeric value in Speed::YearsPerTurn JSON");
    }
    return YearsPerTurn(*parsedYpt, *parsedUntil);
}

void to_json(nlohmann::json& j, const Speed::YearsPerTurn& entry) {
    j = entry.toJson();
}

void from_json(const nlohmann::json& j, Speed::YearsPerTurn& entry) {
    entry = Speed::YearsPerTurn::fromJson(j);
}

// ============================================================================
// Speed
// ============================================================================

Speed::Speed(std::string nameValue) : RulesetObject(std::move(nameValue)) {}

Speed::Speed(const Speed& other)
    : stats::INamed(other),
      unique::IHasUniques(other),
      IRulesetObject(other),
      RulesetObject(other),
      modifier(other.modifier),
      goldCostModifier(other.goldCostModifier),
      productionCostModifier(other.productionCostModifier),
      scienceCostModifier(other.scienceCostModifier),
      cultureCostModifier(other.cultureCostModifier),
      faithCostModifier(other.faithCostModifier),
      goldGiftModifier(other.goldGiftModifier),
      cityStateTributeScalingInterval(other.cityStateTributeScalingInterval),
      barbarianModifier(other.barbarianModifier),
      improvementBuildLengthModifier(other.improvementBuildLengthModifier),
      goldenAgeLengthModifier(other.goldenAgeLengthModifier),
      religiousPressureAdjacentCity(other.religiousPressureAdjacentCity),
      peaceDealDuration(other.peaceDealDuration),
      dealDuration(other.dealDuration),
      startYear(other.startYear),
      turns(other.turns) {}

Speed& Speed::operator=(const Speed& other) {
    if (this != &other) {
        RulesetObject::operator=(other);
        modifier = other.modifier;
        goldCostModifier = other.goldCostModifier;
        productionCostModifier = other.productionCostModifier;
        scienceCostModifier = other.scienceCostModifier;
        cultureCostModifier = other.cultureCostModifier;
        faithCostModifier = other.faithCostModifier;
        goldGiftModifier = other.goldGiftModifier;
        cityStateTributeScalingInterval = other.cityStateTributeScalingInterval;
        barbarianModifier = other.barbarianModifier;
        improvementBuildLengthModifier = other.improvementBuildLengthModifier;
        goldenAgeLengthModifier = other.goldenAgeLengthModifier;
        religiousPressureAdjacentCity = other.religiousPressureAdjacentCity;
        peaceDealDuration = other.peaceDealDuration;
        dealDuration = other.dealDuration;
        startYear = other.startYear;
        turns = other.turns;
        invalidateCaches();
    }
    return *this;
}

Speed::Speed(Speed&& other) noexcept
    : stats::INamed(std::move(other)),
      unique::IHasUniques(std::move(other)),
      IRulesetObject(std::move(other)),
      RulesetObject(std::move(other)),
      modifier(other.modifier),
      goldCostModifier(other.goldCostModifier),
      productionCostModifier(other.productionCostModifier),
      scienceCostModifier(other.scienceCostModifier),
      cultureCostModifier(other.cultureCostModifier),
      faithCostModifier(other.faithCostModifier),
      goldGiftModifier(other.goldGiftModifier),
      cityStateTributeScalingInterval(other.cityStateTributeScalingInterval),
      barbarianModifier(other.barbarianModifier),
      improvementBuildLengthModifier(other.improvementBuildLengthModifier),
      goldenAgeLengthModifier(other.goldenAgeLengthModifier),
      religiousPressureAdjacentCity(other.religiousPressureAdjacentCity),
      peaceDealDuration(other.peaceDealDuration),
      dealDuration(other.dealDuration),
      startYear(other.startYear),
      turns(std::move(other.turns)) {
    other.invalidateCaches();
}

Speed& Speed::operator=(Speed&& other) noexcept {
    if (this != &other) {
        RulesetObject::operator=(std::move(other));
        modifier = other.modifier;
        goldCostModifier = other.goldCostModifier;
        productionCostModifier = other.productionCostModifier;
        scienceCostModifier = other.scienceCostModifier;
        cultureCostModifier = other.cultureCostModifier;
        faithCostModifier = other.faithCostModifier;
        goldGiftModifier = other.goldGiftModifier;
        cityStateTributeScalingInterval = other.cityStateTributeScalingInterval;
        barbarianModifier = other.barbarianModifier;
        improvementBuildLengthModifier = other.improvementBuildLengthModifier;
        goldenAgeLengthModifier = other.goldenAgeLengthModifier;
        religiousPressureAdjacentCity = other.religiousPressureAdjacentCity;
        peaceDealDuration = other.peaceDealDuration;
        dealDuration = other.dealDuration;
        startYear = other.startYear;
        turns = std::move(other.turns);
        invalidateCaches();
        other.invalidateCaches();
    }
    return *this;
}

const std::vector<Speed::YearsPerTurn>& Speed::yearsPerTurn() const {
    if (!yearsPerTurnCache_.has_value() || cachedTurnsSource_ != turns) {
        std::vector<YearsPerTurn> built;
        built.reserve(turns.size());
        for (const auto& rawRow : turns) {
            built.emplace_back(rawRow);
        }
        yearsPerTurnCache_ = std::move(built);
        cachedTurnsSource_ = turns;
    }
    return *yearsPerTurnCache_;
}

int Speed::numTotalTurns() const {
    const auto& ypt = yearsPerTurn();
    if (ypt.empty()) {
        throw std::out_of_range("Speed.yearsPerTurn is empty");
    }
    return ypt.back().untilTurn;
}

float Speed::turnToYear(int turn) const {
    float year = startYear;
    int intervalStartTurn = 0;
    const int lastIntervalEndTurn = numTotalTurns();
    for (const YearsPerTurn& entry : yearsPerTurn()) {
        const float turnLength = entry.yearInterval;
        const int intervalEndTurn = entry.untilTurn;
        if (intervalStartTurn >= turn) {
            // Ensure year is not projected backwards for negative `turn`.
            break;
        }
        if (turn <= intervalEndTurn || intervalEndTurn == lastIntervalEndTurn) {
            // We can interpolate linearly within this interval and are done.
            year += static_cast<float>(turn - intervalStartTurn) * turnLength;
            break;
        }
        // Accumulate total length in years of this interval and move on to the following intervals.
        year += static_cast<float>(intervalEndTurn - intervalStartTurn) * turnLength;
        intervalStartTurn = intervalEndTurn;
    }
    return year;
}

const gdx::OrderedMap<stats::Stat, float>& Speed::statCostModifiers() const {
    const std::array<float, 5> currentSource = {
        productionCostModifier,
        goldCostModifier,
        scienceCostModifier,
        faithCostModifier,
        cultureCostModifier
    };
    if (!statCostModifiersCache_.has_value() || cachedStatModifierSource_ != currentSource) {
        gdx::OrderedMap<stats::Stat, float> map;
        for (stats::Stat stat : stats::StatUtil::entries()) {
            float value = 1.0f;
            switch (stat) {
                case stats::Stat::Production:
                    value = productionCostModifier;
                    break;
                case stats::Stat::Gold:
                    value = goldCostModifier;
                    break;
                case stats::Stat::Science:
                    value = scienceCostModifier;
                    break;
                case stats::Stat::Faith:
                    value = faithCostModifier;
                    break;
                case stats::Stat::Culture:
                    value = cultureCostModifier;
                    break;
                default:
                    value = 1.0f;
                    break;
            }
            map.put(stat, value);
        }
        statCostModifiersCache_ = std::move(map);
        cachedStatModifierSource_ = currentSource;
    }
    return *statCostModifiersCache_;
}

float Speed::getStatCostModifier(stats::Stat stat) const {
    return statCostModifiers().at(stat);
}

void Speed::invalidateCaches() const noexcept {
    yearsPerTurnCache_.reset();
    cachedTurnsSource_.clear();
    statCostModifiersCache_.reset();
    cachedStatModifierSource_ = {
        DEFAULT_MODIFIER, DEFAULT_MODIFIER, DEFAULT_MODIFIER, DEFAULT_MODIFIER, DEFAULT_MODIFIER};
}

unique::UniqueTarget Speed::getUniqueTarget() const {
    return unique::UniqueTarget::Speed;
}

std::string Speed::makeLink() const {
    return "Speed/" + name;
}

std::optional<nlohmann::json> Speed::getCivilopediaTextHeader() const {
    nlohmann::json header = nlohmann::json::object();
    header["text"] = name;
    header["header"] = 2;
    return header;
}

std::vector<nlohmann::json> Speed::getCivilopediaTextLines(const Ruleset& ruleset) const {
    std::vector<nlohmann::json> lines;
    lines.reserve(16 + uniques.size());

    auto addText = [&](std::string text) {
        lines.push_back(nlohmann::json{{"text", std::move(text)}});
    };

    const std::string& prodFont = stats::StatUtil::character(stats::Stat::Production);
    const std::string& goldFont = stats::StatUtil::character(stats::Stat::Gold);
    const std::string& scienceFont = stats::StatUtil::character(stats::Stat::Science);
    const std::string& cultureFont = stats::StatUtil::character(stats::Stat::Culture);
    const std::string& faithFont = stats::StatUtil::character(stats::Stat::Faith);
    const std::string& happinessFont = stats::StatUtil::character(stats::Stat::Happiness);

    addText("General speed modifier: [" + formatKotlinFloat(modifier * 100.0f) + "]%" + kFontTurn);
    addText("Production cost modifier: [" + formatKotlinFloat(productionCostModifier * 100.0f) +
            "]%" + prodFont);
    addText("Gold cost modifier: [" + formatKotlinFloat(goldCostModifier * 100.0f) + "]%" +
            goldFont);
    addText("Science cost modifier: [" + formatKotlinFloat(scienceCostModifier * 100.0f) + "]%" +
            scienceFont);
    addText("Culture cost modifier: [" + formatKotlinFloat(cultureCostModifier * 100.0f) + "]%" +
            cultureFont);
    addText("Faith cost modifier: [" + formatKotlinFloat(faithCostModifier * 100.0f) + "]%" +
            faithFont);
    addText("Improvement build length modifier: [" +
            formatKotlinFloat(improvementBuildLengthModifier * 100.0f) + "]%" + kFontTurn);
    addText("Diplomatic deal duration: [" + std::to_string(dealDuration) + "] turns" + kFontTurn);
    addText("Gold gift influence gain modifier: [" + formatKotlinFloat(goldGiftModifier * 100.0f) +
            "]%" + goldFont);
    addText("City-state tribute scaling interval: [" +
            formatKotlinFloat(cityStateTributeScalingInterval) + "] turns" + kFontTurn);
    addText("Barbarian spawn modifier: [" + formatKotlinFloat(barbarianModifier * 100.0f) + "]%" +
            kFontStrength);
    addText("Golden age length modifier: [" + formatKotlinFloat(goldenAgeLengthModifier * 100.0f) +
            "]%" + happinessFont);
    addText("Adjacent city religious pressure: [" + std::to_string(religiousPressureAdjacentCity) +
            "]" + faithFont);
    addText("Peace deal duration: [" + std::to_string(peaceDealDuration) + "] turns" + kFontTurn);

    const int absStartYear = static_cast<int>(std::abs(startYear));
    const std::string startYearRaw =
        "{[" + std::to_string(absStartYear) + "] " + (startYear < 0.0f ? "BC" : "AD") + "}]";
    addText("Start year: [" + translations::tr(startYearRaw));

    // Mirrors FormattedLineListBuilder.addUniques() with default leadingSeparator = SeparatorType.Space.
    const auto hooks = currentSpeedHooks();
    bool addedLeadingSpace = false;
    for (const unique::Unique& unique : uniqueObjects()) {
        if (unique.isHiddenToUsers()) {
            continue;
        }
        if (!addedLeadingSpace) {
            addedLeadingSpace = true;
            lines.push_back(nlohmann::json::object());
        }
        lines.push_back(makeUniqueFormattedLineJson(ruleset, unique, hooks));
    }

    return lines;
}

int Speed::getSortGroup(const Ruleset& ruleset) const {
    (void)ruleset;
    return static_cast<int>(modifier * 1000.0f);
}

Speed Speed::clone() const {
    return Speed(*this);
}

bool Speed::equals(const Speed& other) const {
    return equalsRulesetObject(other) &&
           modifier == other.modifier &&
           goldCostModifier == other.goldCostModifier &&
           productionCostModifier == other.productionCostModifier &&
           scienceCostModifier == other.scienceCostModifier &&
           cultureCostModifier == other.cultureCostModifier &&
           faithCostModifier == other.faithCostModifier &&
           goldGiftModifier == other.goldGiftModifier &&
           cityStateTributeScalingInterval == other.cityStateTributeScalingInterval &&
           barbarianModifier == other.barbarianModifier &&
           improvementBuildLengthModifier == other.improvementBuildLengthModifier &&
           goldenAgeLengthModifier == other.goldenAgeLengthModifier &&
           religiousPressureAdjacentCity == other.religiousPressureAdjacentCity &&
           peaceDealDuration == other.peaceDealDuration &&
           dealDuration == other.dealDuration &&
           startYear == other.startYear &&
           turns == other.turns;
}

nlohmann::json Speed::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Speed::writeToJson(nlohmann::json& j) const {
    RulesetObject::writeToJson(j);
    if (modifier != DEFAULT_MODIFIER) {
        j["modifier"] = modifier;
    }
    if (goldCostModifier != DEFAULT_MODIFIER) {
        j["goldCostModifier"] = goldCostModifier;
    }
    if (productionCostModifier != DEFAULT_MODIFIER) {
        j["productionCostModifier"] = productionCostModifier;
    }
    if (scienceCostModifier != DEFAULT_MODIFIER) {
        j["scienceCostModifier"] = scienceCostModifier;
    }
    if (cultureCostModifier != DEFAULT_MODIFIER) {
        j["cultureCostModifier"] = cultureCostModifier;
    }
    if (faithCostModifier != DEFAULT_MODIFIER) {
        j["faithCostModifier"] = faithCostModifier;
    }
    if (goldGiftModifier != DEFAULT_MODIFIER) {
        j["goldGiftModifier"] = goldGiftModifier;
    }
    if (cityStateTributeScalingInterval != DEFAULT_CITY_STATE_TRIBUTE_SCALING_INTERVAL) {
        j["cityStateTributeScalingInterval"] = cityStateTributeScalingInterval;
    }
    if (barbarianModifier != DEFAULT_MODIFIER) {
        j["barbarianModifier"] = barbarianModifier;
    }
    if (improvementBuildLengthModifier != DEFAULT_MODIFIER) {
        j["improvementBuildLengthModifier"] = improvementBuildLengthModifier;
    }
    if (goldenAgeLengthModifier != DEFAULT_MODIFIER) {
        j["goldenAgeLengthModifier"] = goldenAgeLengthModifier;
    }
    if (religiousPressureAdjacentCity != DEFAULT_RELIGIOUS_PRESSURE_ADJACENT_CITY) {
        j["religiousPressureAdjacentCity"] = religiousPressureAdjacentCity;
    }
    if (peaceDealDuration != DEFAULT_PEACE_DEAL_DURATION) {
        j["peaceDealDuration"] = peaceDealDuration;
    }
    if (dealDuration != DEFAULT_DEAL_DURATION) {
        j["dealDuration"] = dealDuration;
    }
    if (startYear != DEFAULT_START_YEAR) {
        j["startYear"] = startYear;
    }
    if (!turns.empty()) {
        nlohmann::json turnsArr = nlohmann::json::array();
        for (const auto& row : turns) {
            nlohmann::json rowObj = nlohmann::json::object();
            for (const auto& [k, v] : row) {
                rowObj[k] = v;
            }
            turnsArr.push_back(std::move(rowObj));
        }
        j["turns"] = std::move(turnsArr);
    }
}

void Speed::loadFromJson(const nlohmann::json& j) {
    RulesetObject::loadFromJson(j);
    modifier = DEFAULT_MODIFIER;
    goldCostModifier = DEFAULT_MODIFIER;
    productionCostModifier = DEFAULT_MODIFIER;
    scienceCostModifier = DEFAULT_MODIFIER;
    cultureCostModifier = DEFAULT_MODIFIER;
    faithCostModifier = DEFAULT_MODIFIER;
    goldGiftModifier = DEFAULT_MODIFIER;
    cityStateTributeScalingInterval = DEFAULT_CITY_STATE_TRIBUTE_SCALING_INTERVAL;
    barbarianModifier = DEFAULT_MODIFIER;
    improvementBuildLengthModifier = DEFAULT_MODIFIER;
    goldenAgeLengthModifier = DEFAULT_MODIFIER;
    religiousPressureAdjacentCity = DEFAULT_RELIGIOUS_PRESSURE_ADJACENT_CITY;
    peaceDealDuration = DEFAULT_PEACE_DEAL_DURATION;
    dealDuration = DEFAULT_DEAL_DURATION;
    startYear = DEFAULT_START_YEAR;
    turns.clear();
    invalidateCaches();

    if (!j.is_object()) {
        return;
    }

    readFloatField(j, "modifier", modifier);
    readFloatField(j, "goldCostModifier", goldCostModifier);
    readFloatField(j, "productionCostModifier", productionCostModifier);
    readFloatField(j, "scienceCostModifier", scienceCostModifier);
    readFloatField(j, "cultureCostModifier", cultureCostModifier);
    readFloatField(j, "faithCostModifier", faithCostModifier);
    readFloatField(j, "goldGiftModifier", goldGiftModifier);
    readFloatField(j, "cityStateTributeScalingInterval", cityStateTributeScalingInterval);
    readFloatField(j, "barbarianModifier", barbarianModifier);
    readFloatField(j, "improvementBuildLengthModifier", improvementBuildLengthModifier);
    readFloatField(j, "goldenAgeLengthModifier", goldenAgeLengthModifier);
    readIntField(j, "religiousPressureAdjacentCity", religiousPressureAdjacentCity);
    readIntField(j, "peaceDealDuration", peaceDealDuration);
    readIntField(j, "dealDuration", dealDuration);
    readFloatField(j, "startYear", startYear);

    if (const auto it = j.find("turns"); it != j.end() && it->is_array()) {
        turns.reserve(it->size());
        for (const auto& elem : *it) {
            if (!elem.is_object()) {
                continue;
            }
            gdx::OrderedMap<std::string, float> row;
            for (auto kv = elem.begin(); kv != elem.end(); ++kv) {
                if (const auto parsed = parseJsonFloat(kv.value()); parsed.has_value()) {
                    row.put(kv.key(), *parsed);
                }
            }
            turns.push_back(std::move(row));
        }
    }
}

Speed Speed::fromJson(const nlohmann::json& j) {
    Speed result;
    result.loadFromJson(j);
    return result;
}

void Speed::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(speedHooksMutex());
    speedHooksSlot() = std::move(hooks);
}

Speed::RuntimeHooks Speed::getRuntimeHooks() {
    return currentSpeedHooks();
}

void Speed::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(speedHooksMutex());
    speedHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const Speed& speed) {
    j = speed.toJson();
}

void from_json(const nlohmann::json& j, Speed& speed) {
    speed.loadFromJson(j);
}

} // namespace unciv::models::ruleset
