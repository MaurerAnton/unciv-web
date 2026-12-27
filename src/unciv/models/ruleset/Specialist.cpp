#include "unciv/models/ruleset/Specialist.hpp"

#include "gdx/KotlinCompat.hpp"

#include <utility>

namespace unciv::models::ruleset {

namespace {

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

} // namespace

Specialist::Specialist(std::string nameValue) : stats::INamed(std::move(nameValue)), stats::NamedStats() {}

const gdx::Color& Specialist::colorObject() const {
    if (!colorObjectCache_.has_value() || cachedColorSource_ != color) {
        colorObjectCache_ = colorFromRGB(color);
        cachedColorSource_ = color;
    }
    return *colorObjectCache_;
}

void Specialist::invalidateColorCache() const {
    colorObjectCache_.reset();
    cachedColorSource_.clear();
}

gdx::Color Specialist::colorFromRGB(int r, int g, int b) {
    return gdx::Color::fromRGB(r, g, b, 255);
}

gdx::Color Specialist::colorFromRGB(const std::vector<int>& rgb) {
    const int r = rgb.size() > 0 ? rgb[0] : 255;
    const int g = rgb.size() > 1 ? rgb[1] : 255;
    const int b = rgb.size() > 2 ? rgb[2] : 255;
    return colorFromRGB(r, g, b);
}

Specialist Specialist::clone() const {
    Specialist copy;
    copy.name = name;
    copy.production = production;
    copy.food = food;
    copy.gold = gold;
    copy.science = science;
    copy.culture = culture;
    copy.happiness = happiness;
    copy.faith = faith;
    copy.color = color;
    copy.greatPersonPoints = greatPersonPoints.clone();
    return copy;
}

bool Specialist::equals(const Specialist& other) const {
    return stats::NamedStats::equals(other) &&
           color == other.color &&
           greatPersonPoints == other.greatPersonPoints;
}

nlohmann::json Specialist::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Specialist::writeToJson(nlohmann::json& j) const {
    stats::NamedStats::writeToJson(j);
    if (!color.empty()) {
        j["color"] = color;
    }
    if (!greatPersonPoints.isEmpty()) {
        j["greatPersonPoints"] = greatPersonPoints.toJson();
    }
}

void Specialist::loadFromJson(const nlohmann::json& j) {
    stats::NamedStats::loadFromJson(j);
    color.clear();
    greatPersonPoints.clear();
    invalidateColorCache();

    if (!j.is_object()) {
        return;
    }

    if (const auto colorIt = j.find("color"); colorIt != j.end() && colorIt->is_array()) {
        color.reserve(colorIt->size());
        for (const auto& elem : *colorIt) {
            color.push_back(parseJsonInt(elem));
        }
    }

    if (const auto gppIt = j.find("greatPersonPoints"); gppIt != j.end() && gppIt->is_object()) {
        greatPersonPoints.readFromJson(*gppIt);
    }
}

Specialist Specialist::fromJson(const nlohmann::json& j) {
    Specialist result;
    result.loadFromJson(j);
    return result;
}

void to_json(nlohmann::json& j, const Specialist& specialist) {
    j = specialist.toJson();
}

void from_json(const nlohmann::json& j, Specialist& specialist) {
    specialist.loadFromJson(j);
}

} // namespace unciv::models::ruleset
