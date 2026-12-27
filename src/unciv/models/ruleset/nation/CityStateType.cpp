#include "unciv/models/ruleset/nation/CityStateType.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <mutex>
#include <utility>

namespace unciv::models::ruleset::nation {

namespace {

std::mutex& builderMutex() {
    static std::mutex mtx;
    return mtx;
}

CityStateType::UniqueMapBuilder& builderSlot() {
    static CityStateType::UniqueMapBuilder builder;
    return builder;
}

CityStateType::UniqueMapBuilder currentBuilder() {
    std::lock_guard<std::mutex> lock(builderMutex());
    return builderSlot();
}

int parseJsonInt(const nlohmann::json& elem) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_float()) {
        return static_cast<int>(elem.get<double>());
    }
    if (elem.is_string()) {
        if (auto parsed = gdx::str::toIntOrNull(elem.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    if (elem.is_object()) {
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonInt(*it);
        }
    }
    return 0;
}

void readStringArray(const nlohmann::json& obj,
                     const char* key,
                     std::vector<std::string>& out) {
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_array()) {
        return;
    }
    out.reserve(it->size());
    for (const auto& elem : *it) {
        if (elem.is_string()) {
            out.push_back(elem.get<std::string>());
        }
    }
}

bool listHasTagUnique(const std::vector<std::string>& list, std::string_view tag) {
    for (const std::string& uniqueText : list) {
        if (translations::equalsPlaceholderText(uniqueText, tag)) {
            return true;
        }
    }
    return false;
}

} // namespace

CityStateType::CityStateType() = default;

CityStateType::CityStateType(std::string nameValue)
    : stats::INamed(std::move(nameValue)) {}

CityStateType::CityStateType(const CityStateType& other)
    : stats::INamed(other),
      originRuleset(other.originRuleset),
      uniques(other.uniques),
      civilopediaText(other.civilopediaText),
      friendBonusUniques(other.friendBonusUniques),
      allyBonusUniques(other.allyBonusUniques),
      color(other.color) {}

CityStateType& CityStateType::operator=(const CityStateType& other) {
    if (this == &other) {
        return *this;
    }
    stats::INamed::operator=(other);
    originRuleset = other.originRuleset;
    uniques = other.uniques;
    civilopediaText = other.civilopediaText;
    friendBonusUniques = other.friendBonusUniques;
    allyBonusUniques = other.allyBonusUniques;
    color = other.color;
    invalidateCaches();
    return *this;
}

CityStateType::CityStateType(CityStateType&& other) noexcept
    : stats::INamed(std::move(other)),
      originRuleset(std::move(other.originRuleset)),
      uniques(std::move(other.uniques)),
      civilopediaText(std::move(other.civilopediaText)),
      friendBonusUniques(std::move(other.friendBonusUniques)),
      allyBonusUniques(std::move(other.allyBonusUniques)),
      color(std::move(other.color)) {}

CityStateType& CityStateType::operator=(CityStateType&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    stats::INamed::operator=(std::move(other));
    originRuleset = std::move(other.originRuleset);
    uniques = std::move(other.uniques);
    civilopediaText = std::move(other.civilopediaText);
    friendBonusUniques = std::move(other.friendBonusUniques);
    allyBonusUniques = std::move(other.allyBonusUniques);
    color = std::move(other.color);
    invalidateCaches();
    return *this;
}

CityStateType::~CityStateType() = default;

std::string CityStateType::makeLink() const {
    return "CityStateType/" + name;
}

const gdx::Color& CityStateType::getColor() const {
    if (!colorObjectCache_.has_value() || cachedColorSource_ != color) {
        colorObjectCache_ = colorFromRGB(color);
        cachedColorSource_ = color;
    }
    return *colorObjectCache_;
}

gdx::Color CityStateType::colorFromRGB(int r, int g, int b) {
    return gdx::Color::fromRGB(r, g, b, 255);
}

gdx::Color CityStateType::colorFromRGB(const std::vector<int>& rgb) {
    const int r = rgb.size() > 0 ? rgb[0] : 255;
    const int g = rgb.size() > 1 ? rgb[1] : 255;
    const int b = rgb.size() > 2 ? rgb[2] : 255;
    return colorFromRGB(r, g, b);
}

std::shared_ptr<unique::UniqueMap> CityStateType::getFriendBonusUniqueMap() const {
    if (!friendBonusUniqueMapCache_ ||
        cachedFriendUniquesSource_ != friendBonusUniques ||
        cachedFriendNameSource_ != name) {
        const auto builder = currentBuilder();
        if (!builder) {
            return nullptr;
        }
        friendBonusUniqueMapCache_ = builder(friendBonusUniques, name);
        cachedFriendUniquesSource_ = friendBonusUniques;
        cachedFriendNameSource_ = name;
    }
    return friendBonusUniqueMapCache_;
}

std::shared_ptr<unique::UniqueMap> CityStateType::getAllyBonusUniqueMap() const {
    if (!allyBonusUniqueMapCache_ ||
        cachedAllyUniquesSource_ != allyBonusUniques ||
        cachedAllyNameSource_ != name) {
        const auto builder = currentBuilder();
        if (!builder) {
            return nullptr;
        }
        allyBonusUniqueMapCache_ = builder(allyBonusUniques, name);
        cachedAllyUniquesSource_ = allyBonusUniques;
        cachedAllyNameSource_ = name;
    }
    return allyBonusUniqueMapCache_;
}

std::shared_ptr<unique::UniqueMap> CityStateType::getUniqueMap() const {
    if (!uniqueMapCache_ ||
        cachedUniquesSource_ != uniques ||
        cachedUniqueNameSource_ != name) {
        const auto builder = currentBuilder();
        if (!builder) {
            return nullptr;
        }
        uniqueMapCache_ = builder(uniques, name);
        cachedUniquesSource_ = uniques;
        cachedUniqueNameSource_ = name;
    }
    return uniqueMapCache_;
}

void CityStateType::invalidateCaches() const {
    colorObjectCache_.reset();
    cachedColorSource_.clear();
    friendBonusUniqueMapCache_.reset();
    cachedFriendUniquesSource_.clear();
    cachedFriendNameSource_.clear();
    allyBonusUniqueMapCache_.reset();
    cachedAllyUniquesSource_.clear();
    cachedAllyNameSource_.clear();
    uniqueMapCache_.reset();
    cachedUniquesSource_.clear();
    cachedUniqueNameSource_.clear();
}

bool CityStateType::hasTagUnique(std::string_view tag) const {
    return listHasTagUnique(uniques, tag);
}

bool CityStateType::hasFriendBonusTagUnique(std::string_view tag) const {
    return listHasTagUnique(friendBonusUniques, tag);
}

bool CityStateType::hasAllyBonusTagUnique(std::string_view tag) const {
    return listHasTagUnique(allyBonusUniques, tag);
}

std::vector<std::string> CityStateType::getAllUniqueTexts() const {
    std::vector<std::string> all;
    all.reserve(allyBonusUniques.size() + friendBonusUniques.size() + uniques.size());
    all.insert(all.end(), allyBonusUniques.begin(), allyBonusUniques.end());
    all.insert(all.end(), friendBonusUniques.begin(), friendBonusUniques.end());
    all.insert(all.end(), uniques.begin(), uniques.end());
    return all;
}

void CityStateType::setUniqueMapBuilder(UniqueMapBuilder builder) {
    std::lock_guard<std::mutex> lock(builderMutex());
    builderSlot() = std::move(builder);
}

void CityStateType::clearUniqueMapBuilder() {
    std::lock_guard<std::mutex> lock(builderMutex());
    builderSlot() = UniqueMapBuilder{};
}

CityStateType CityStateType::clone() const {
    return CityStateType(*this);
}

bool CityStateType::equals(const CityStateType& other) const {
    return name == other.name &&
           originRuleset == other.originRuleset &&
           uniques == other.uniques &&
           civilopediaText == other.civilopediaText &&
           friendBonusUniques == other.friendBonusUniques &&
           allyBonusUniques == other.allyBonusUniques &&
           color == other.color;
}

nlohmann::json CityStateType::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void CityStateType::writeToJson(nlohmann::json& j) const {
    if (!j.is_object()) {
        j = nlohmann::json::object();
    }
    if (!name.empty()) {
        j["name"] = name;
    }
    if (!friendBonusUniques.empty()) {
        j["friendBonusUniques"] = friendBonusUniques;
    }
    if (!allyBonusUniques.empty()) {
        j["allyBonusUniques"] = allyBonusUniques;
    }
    if (!uniques.empty()) {
        j["uniques"] = uniques;
    }
    if (!color.empty()) {
        j["color"] = color;
    }
    if (!civilopediaText.empty()) {
        j["civilopediaText"] = civilopediaText;
    }
    if (!originRuleset.empty()) {
        j["originRuleset"] = originRuleset;
    }
}

void CityStateType::loadFromJson(const nlohmann::json& j) {
    name.clear();
    originRuleset.clear();
    uniques.clear();
    civilopediaText.clear();
    friendBonusUniques.clear();
    allyBonusUniques.clear();
    color = {255, 255, 255};
    invalidateCaches();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("name"); it != j.end() && it->is_string()) {
        name = it->get<std::string>();
    }
    readStringArray(j, "friendBonusUniques", friendBonusUniques);
    readStringArray(j, "allyBonusUniques", allyBonusUniques);
    readStringArray(j, "uniques", uniques);

    if (const auto it = j.find("color"); it != j.end() && it->is_array()) {
        color.clear();
        color.reserve(it->size());
        for (const auto& elem : *it) {
            color.push_back(parseJsonInt(elem));
        }
    }

    if (const auto it = j.find("civilopediaText"); it != j.end() && it->is_array()) {
        civilopediaText.reserve(it->size());
        for (const auto& elem : *it) {
            civilopediaText.push_back(elem);
        }
    }

    if (const auto it = j.find("originRuleset"); it != j.end() && it->is_string()) {
        originRuleset = it->get<std::string>();
    }
}

CityStateType CityStateType::fromJson(const nlohmann::json& j) {
    CityStateType result;
    result.loadFromJson(j);
    return result;
}

void to_json(nlohmann::json& j, const CityStateType& cityStateType) {
    j = cityStateType.toJson();
}

void from_json(const nlohmann::json& j, CityStateType& cityStateType) {
    cityStateType.loadFromJson(j);
}

} // namespace unciv::models::ruleset::nation
