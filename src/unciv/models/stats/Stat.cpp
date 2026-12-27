#include "unciv/models/stats/Stat.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::models::stats {

namespace {

constexpr gdx::Color colorFromRgbHex(std::uint32_t hexColor) {
    const float r = static_cast<float>((hexColor >> 16) & 0xFFu) / 255.0f;
    const float g = static_cast<float>((hexColor >> 8) & 0xFFu) / 255.0f;
    const float b = static_cast<float>(hexColor & 0xFFu) / 255.0f;
    return gdx::Color(r, g, b, 1.0f);
}

std::size_t statIndex(Stat stat) {
    const int raw = static_cast<int>(stat);
    if (raw < 0 || raw >= static_cast<int>(STAT_COUNT)) {
        throw std::invalid_argument("Invalid Stat enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<StatMetadata, STAT_COUNT>& metadataTable() {
    // Font icon UTF-8 encodings mirror com.unciv.ui.components.fonts.Fonts:
    //   production = U+2699 (gear),      food      = U+2042 (asterism),
    //   gold       = U+00A4 (currency),  science   = U+237E (bell),
    //   culture    = U+266A (eighth note), happiness = U+2323 (smile),
    //   faith      = U+262E (peace symbol).
    static const std::array<StatMetadata, STAT_COUNT> kTable = {{
        {
            Stat::Production,
            "Production",
            "StatIcons/Production",
            "click",
            U'\u2699',
            "\xE2\x9A\x99",
            colorFromRgbHex(0xc14d00u),
            true
        },
        {
            Stat::Food,
            "Food",
            "StatIcons/Food",
            "click",
            U'\u2042',
            "\xE2\x81\x82",
            colorFromRgbHex(0x24A348u),
            true
        },
        {
            Stat::Gold,
            "Gold",
            "StatIcons/Gold",
            "coin",
            U'\u00A4',
            "\xC2\xA4",
            colorFromRgbHex(0xffeb7fu),
            false
        },
        {
            Stat::Science,
            "Science",
            "StatIcons/Science",
            "chimes",
            U'\u237E',
            "\xE2\x8D\xBE",
            colorFromRgbHex(0x8c9dffu),
            false
        },
        {
            Stat::Culture,
            "Culture",
            "StatIcons/Culture",
            "paper",
            U'\u266A',
            "\xE2\x99\xAA",
            colorFromRgbHex(0x8b60ffu),
            false
        },
        {
            Stat::Happiness,
            "Happiness",
            "StatIcons/Happiness",
            "click",
            U'\u2323',
            "\xE2\x8C\xA3",
            colorFromRgbHex(0xffd800u),
            false
        },
        {
            Stat::Faith,
            "Faith",
            "StatIcons/Faith",
            "choir",
            U'\u262E',
            "\xE2\x98\xAE",
            colorFromRgbHex(0xcbdfffu),
            false
        }
    }};
    return kTable;
}

const std::unordered_map<std::string, Stat>& valuesAsMap() {
    static const std::unordered_map<std::string, Stat> kMap = [] {
        std::unordered_map<std::string, Stat> map;
        map.reserve(STAT_COUNT);
        for (const auto& meta : metadataTable()) {
            map.emplace(meta.name, meta.stat);
        }
        return map;
    }();
    return kMap;
}

const std::array<StatGameResource, STAT_COUNT>& gameResourceAdapters() {
    static const std::array<StatGameResource, STAT_COUNT> kAdapters = {{
        StatGameResource(Stat::Production),
        StatGameResource(Stat::Food),
        StatGameResource(Stat::Gold),
        StatGameResource(Stat::Science),
        StatGameResource(Stat::Culture),
        StatGameResource(Stat::Happiness),
        StatGameResource(Stat::Faith)
    }};
    return kAdapters;
}

} // namespace

StatGameResource::StatGameResource(Stat stat) : stat_(stat) {}

const std::string& StatGameResource::getName() const {
    return StatUtil::name(stat_);
}

const std::array<Stat, STAT_COUNT>& StatUtil::entries() {
    static const std::array<Stat, STAT_COUNT> kEntries = {
        Stat::Production,
        Stat::Food,
        Stat::Gold,
        Stat::Science,
        Stat::Culture,
        Stat::Happiness,
        Stat::Faith
    };
    return kEntries;
}

const std::array<Stat, STAT_COUNT>& StatUtil::values() {
    return entries();
}

const StatMetadata& StatUtil::metadata(Stat stat) {
    return metadataTable()[statIndex(stat)];
}

const std::string& StatUtil::name(Stat stat) {
    return metadata(stat).name;
}

const std::string& StatUtil::notificationIcon(Stat stat) {
    return metadata(stat).notificationIcon;
}

const std::string& StatUtil::purchaseSoundName(Stat stat) {
    return metadata(stat).purchaseSoundName;
}

char32_t StatUtil::codePoint(Stat stat) {
    return metadata(stat).codePoint;
}

const std::string& StatUtil::character(Stat stat) {
    return metadata(stat).character;
}

const gdx::Color& StatUtil::color(Stat stat) {
    return metadata(stat).color;
}

bool StatUtil::isCityWide(Stat stat) {
    return metadata(stat).isCityWide;
}

Stat StatUtil::valueOf(std::string_view statName) {
    const auto parsed = safeValueOf(statName);
    if (!parsed.has_value()) {
        throw std::invalid_argument("No enum constant unciv::models::stats::Stat." +
                                    std::string(statName));
    }
    return *parsed;
}

std::optional<Stat> StatUtil::safeValueOf(std::string_view statName) {
    const auto& map = valuesAsMap();
    const auto it = map.find(std::string(statName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool StatUtil::isValid(std::string_view statName) {
    return safeValueOf(statName).has_value();
}

bool StatUtil::isStat(std::string_view statName) {
    return isValid(statName);
}

const gdx::OrderedSet<std::string>& StatUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : metadataTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

const gdx::OrderedSet<Stat>& StatUtil::statsUsableToBuy() {
    static const gdx::OrderedSet<Stat> kUsable = {
        Stat::Gold,
        Stat::Food,
        Stat::Science,
        Stat::Culture,
        Stat::Faith
    };
    return kUsable;
}

const gdx::OrderedSet<Stat>& StatUtil::statsWithCivWideField() {
    static const gdx::OrderedSet<Stat> kCivWide = {
        Stat::Gold,
        Stat::Science,
        Stat::Culture,
        Stat::Faith,
        Stat::Happiness
    };
    return kCivWide;
}

const gdx::OrderedSet<char32_t>& StatUtil::fontChars() {
    static const gdx::OrderedSet<char32_t> kChars = [] {
        gdx::OrderedSet<char32_t> out;
        for (const auto& meta : metadataTable()) {
            out.insert(meta.codePoint);
        }
        return out;
    }();
    return kChars;
}

const gdx::OrderedSet<std::string>& StatUtil::fontCharStrings() {
    static const gdx::OrderedSet<std::string> kStrings = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : metadataTable()) {
            out.insert(meta.character);
        }
        return out;
    }();
    return kStrings;
}

bool StatUtil::containsFontChar(std::string_view text) {
    for (const auto& glyph : fontCharStrings()) {
        if (text.find(glyph) != std::string_view::npos) {
            return true;
        }
    }
    return false;
}

bool StatUtil::isUsableToBuy(Stat stat) {
    return statsUsableToBuy().contains(stat);
}

bool StatUtil::hasCivWideField(Stat stat) {
    return statsWithCivWideField().contains(stat);
}

const GameResource& StatUtil::asGameResource(Stat stat) {
    return gameResourceAdapters()[statIndex(stat)];
}

nlohmann::json StatUtil::toJson(Stat stat) {
    return nlohmann::json(name(stat));
}

Stat StatUtil::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for Stat");
    }
    return valueOf(j.get<std::string>());
}

const StatMetadata& statMetadata(Stat stat) {
    return StatUtil::metadata(stat);
}

const std::string& statName(Stat stat) {
    return StatUtil::name(stat);
}

const std::string& statNotificationIcon(Stat stat) {
    return StatUtil::notificationIcon(stat);
}

const std::string& statPurchaseSoundName(Stat stat) {
    return StatUtil::purchaseSoundName(stat);
}

char32_t statCodePoint(Stat stat) {
    return StatUtil::codePoint(stat);
}

const std::string& statCharacter(Stat stat) {
    return StatUtil::character(stat);
}

const gdx::Color& statColor(Stat stat) {
    return StatUtil::color(stat);
}

bool isStatCityWide(Stat stat) {
    return StatUtil::isCityWide(stat);
}

bool isStat(std::string_view statNameValue) {
    return StatUtil::isStat(statNameValue);
}

Stat statValueOf(std::string_view statNameValue) {
    return StatUtil::valueOf(statNameValue);
}

std::optional<Stat> statSafeValueOf(std::string_view statNameValue) {
    return StatUtil::safeValueOf(statNameValue);
}

const GameResource& asGameResource(Stat stat) {
    return StatUtil::asGameResource(stat);
}

std::ostream& operator<<(std::ostream& os, Stat stat) {
    return os << StatUtil::name(stat);
}

void to_json(nlohmann::json& j, Stat stat) {
    j = StatUtil::name(stat);
}

void from_json(const nlohmann::json& j, Stat& stat) {
    stat = StatUtil::fromJson(j);
}

} // namespace unciv::models::stats
