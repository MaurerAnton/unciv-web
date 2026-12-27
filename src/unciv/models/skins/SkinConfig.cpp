#include "unciv/models/skins/SkinConfig.hpp"

#include "gdx/Math.hpp"

#include <cctype>
#include <stdexcept>
#include <utility>

namespace unciv::models::skins {

namespace {

bool isAllHexDigits(const std::string& s) {
    if (s.empty()) return false;
    for (char ch : s) {
        if (!std::isxdigit(static_cast<unsigned char>(ch))) return false;
    }
    return true;
}

std::optional<gdx::Color> tryNamedColor(const std::string& rawName) {
    const std::string upper = gdx::str::toUpper(gdx::str::trim(rawName));
    if (upper == "WHITE") return gdx::Color::WHITE;
    if (upper == "LIGHT_GRAY") return gdx::Color::LIGHT_GRAY;
    if (upper == "GRAY") return gdx::Color::GRAY;
    if (upper == "DARK_GRAY") return gdx::Color::DARK_GRAY;
    if (upper == "BLACK") return gdx::Color::BLACK;
    if (upper == "CLEAR") return gdx::Color::CLEAR;
    if (upper == "BLUE") return gdx::Color::BLUE;
    if (upper == "NAVY") return gdx::Color::NAVY;
    if (upper == "ROYAL") return gdx::Color::ROYAL;
    if (upper == "SLATE") return gdx::Color::SLATE;
    if (upper == "SKY") return gdx::Color::SKY;
    if (upper == "CYAN") return gdx::Color::CYAN;
    if (upper == "TEAL") return gdx::Color::TEAL;
    if (upper == "GREEN") return gdx::Color::GREEN;
    if (upper == "CHARTREUSE") return gdx::Color::CHARTREUSE;
    if (upper == "LIME") return gdx::Color::LIME;
    if (upper == "FOREST") return gdx::Color::FOREST;
    if (upper == "OLIVE") return gdx::Color::OLIVE;
    if (upper == "YELLOW") return gdx::Color::YELLOW;
    if (upper == "GOLD") return gdx::Color::GOLD;
    if (upper == "GOLDENROD") return gdx::Color::GOLDENROD;
    if (upper == "ORANGE") return gdx::Color::ORANGE;
    if (upper == "BROWN") return gdx::Color::BROWN;
    if (upper == "TAN") return gdx::Color::TAN;
    if (upper == "FIREBRICK") return gdx::Color::FIREBRICK;
    if (upper == "RED") return gdx::Color::RED;
    if (upper == "SCARLET") return gdx::Color::SCARLET;
    if (upper == "CORAL") return gdx::Color::CORAL;
    if (upper == "SALMON") return gdx::Color::SALMON;
    if (upper == "PINK") return gdx::Color::PINK;
    if (upper == "MAGENTA") return gdx::Color::MAGENTA;
    if (upper == "PURPLE") return gdx::Color::PURPLE;
    if (upper == "VIOLET") return gdx::Color::VIOLET;
    if (upper == "MAROON") return gdx::Color::MAROON;
    if (upper == "CHARCOAL") return gdx::Color(0x111111FFu);
    return std::nullopt;
}

float parseFloatValue(const nlohmann::json& j, const char* fieldName) {
    if (j.is_number()) {
        return j.get<float>();
    }
    if (j.is_string()) {
        if (auto parsed = gdx::str::toFloatOrNull(j.get<std::string>())) {
            return *parsed;
        }
    }
    throw std::runtime_error(std::string("Invalid float value for field '") + fieldName + "'");
}

gdx::Color parseColorString(const std::string& raw) {
    if (auto named = tryNamedColor(raw)) {
        return *named;
    }

    std::string hex = gdx::str::trim(raw);
    if (!hex.empty() && hex[0] == '#') {
        hex.erase(0, 1);
    } else if (hex.size() > 2 && hex[0] == '0' && (hex[1] == 'x' || hex[1] == 'X')) {
        hex.erase(0, 2);
    }

    if ((hex.size() == 6 || hex.size() == 8) && isAllHexDigits(hex)) {
        return gdx::Color::valueOf(hex);
    }

    throw std::runtime_error("Invalid color string: '" + raw + "'");
}

gdx::Color parseColor(const nlohmann::json& j) {
    if (j.is_string()) {
        return parseColorString(j.get<std::string>());
    }
    if (j.is_number_unsigned()) {
        return gdx::Color(static_cast<std::uint32_t>(j.get<std::uint64_t>()));
    }
    if (j.is_number_integer()) {
        return gdx::Color(static_cast<std::uint32_t>(j.get<std::int64_t>()));
    }
    if (j.is_array() && (j.size() == 3 || j.size() == 4)) {
        float c0 = parseFloatValue(j[0], "r");
        float c1 = parseFloatValue(j[1], "g");
        float c2 = parseFloatValue(j[2], "b");
        float c3 = (j.size() == 4) ? parseFloatValue(j[3], "a") : -1.0f;
        const bool isByteRange = (c0 > 1.0f || c1 > 1.0f || c2 > 1.0f || c3 > 1.0f);
        if (isByteRange) {
            c0 /= 255.0f;
            c1 /= 255.0f;
            c2 /= 255.0f;
            c3 = (j.size() == 4) ? (c3 / 255.0f) : 1.0f;
        } else if (j.size() == 3) {
            c3 = 1.0f;
        }
        gdx::Color result(c0, c1, c2, c3);
        result.clamp();
        return result;
    }
    if (j.is_object()) {
        if (j.contains("hex") && j["hex"].is_string()) {
            return parseColorString(j["hex"].get<std::string>());
        }
        float r = 0.0f;
        float g = 0.0f;
        float b = 0.0f;
        float a = 1.0f;
        if (j.contains("r") && !j["r"].is_null()) r = parseFloatValue(j["r"], "r");
        if (j.contains("g") && !j["g"].is_null()) g = parseFloatValue(j["g"], "g");
        if (j.contains("b") && !j["b"].is_null()) b = parseFloatValue(j["b"], "b");
        if (j.contains("a") && !j["a"].is_null()) a = parseFloatValue(j["a"], "a");
        gdx::Color result(r, g, b, a);
        result.clamp();
        return result;
    }
    throw std::runtime_error("Invalid JSON value for gdx::Color");
}

nlohmann::json serializeColor(const gdx::Color& color) {
    return nlohmann::json{
        {"r", color.r},
        {"g", color.g},
        {"b", color.b},
        {"a", color.a}
    };
}

} // namespace

SkinElement::SkinElement(std::optional<std::string> image,
                         std::optional<gdx::Color> tint,
                         std::optional<float> alpha,
                         std::optional<gdx::Color> foregroundColor,
                         std::optional<gdx::Color> iconColor)
    : image(std::move(image)),
      tint(std::move(tint)),
      alpha(alpha),
      foregroundColor(std::move(foregroundColor)),
      iconColor(std::move(iconColor)) {}

nlohmann::json SkinElement::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (image.has_value()) j["image"] = *image;
    if (tint.has_value()) j["tint"] = serializeColor(*tint);
    if (alpha.has_value()) j["alpha"] = *alpha;
    if (foregroundColor.has_value()) j["foregroundColor"] = serializeColor(*foregroundColor);
    if (iconColor.has_value()) j["iconColor"] = serializeColor(*iconColor);
    return j;
}

SkinElement SkinElement::fromJson(const nlohmann::json& j) {
    if (!j.is_object()) {
        throw std::runtime_error("SkinElement JSON must be an object");
    }

    SkinElement elem;
    if (j.contains("image") && !j["image"].is_null()) {
        if (!j["image"].is_string()) {
            throw std::runtime_error("SkinElement.image must be a string");
        }
        elem.image = j["image"].get<std::string>();
    }
    if (j.contains("tint") && !j["tint"].is_null()) {
        elem.tint = parseColor(j["tint"]);
    }
    if (j.contains("alpha") && !j["alpha"].is_null()) {
        elem.alpha = parseFloatValue(j["alpha"], "alpha");
    }
    if (j.contains("foregroundColor") && !j["foregroundColor"].is_null()) {
        elem.foregroundColor = parseColor(j["foregroundColor"]);
    }
    if (j.contains("iconColor") && !j["iconColor"].is_null()) {
        elem.iconColor = parseColor(j["iconColor"]);
    }
    return elem;
}

bool SkinElement::operator==(const SkinElement& other) const {
    if (image != other.image) return false;
    if (tint != other.tint) return false;
    if (alpha.has_value() != other.alpha.has_value()) return false;
    if (alpha.has_value() && !gdx::MathUtils::isEqual(*alpha, *other.alpha, 1e-4f)) return false;
    if (foregroundColor != other.foregroundColor) return false;
    if (iconColor != other.iconColor) return false;
    return true;
}

SkinConfig::SkinConfig() : SkinConfig(DEFAULT_INITIAL_CAPACITY) {}

SkinConfig::SkinConfig(std::size_t initialCapacity) {
    (void)initialCapacity;
}

SkinConfig SkinConfig::clone() const {
    SkinConfig copy(skinVariants.size());
    copy.updateConfig(*this);
    return copy;
}

void SkinConfig::updateConfig(const SkinConfig& other) {
    if (this == &other) return;
    baseColor = other.baseColor.cpy();
    clearColor = other.clearColor.cpy();
    defaultVariantTint = other.defaultVariantTint.has_value()
                             ? std::make_optional(other.defaultVariantTint->cpy())
                             : std::nullopt;
    fallbackSkin = other.fallbackSkin;
    for (const auto& [key, variant] : other.skinVariants) {
        skinVariants.insertOrAssign(key, variant);
    }
}

nlohmann::json SkinConfig::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["baseColor"] = serializeColor(baseColor);
    j["clearColor"] = serializeColor(clearColor);
    if (defaultVariantTint.has_value()) {
        j["defaultVariantTint"] = serializeColor(*defaultVariantTint);
    }
    if (fallbackSkin.has_value()) {
        j["fallbackSkin"] = *fallbackSkin;
    } else {
        j["fallbackSkin"] = nullptr;
    }
    if (!skinVariants.empty()) {
        nlohmann::json variantsJson = nlohmann::json::object();
        for (const auto& [key, variant] : skinVariants) {
            variantsJson[key] = variant.toJson();
        }
        j["skinVariants"] = std::move(variantsJson);
    }
    return j;
}

SkinConfig SkinConfig::fromJson(const nlohmann::json& j) {
    if (j.is_discarded() || !j.is_object()) {
        throw std::runtime_error("SkinConfig JSON must be a valid object");
    }

    SkinConfig config;
    if (j.contains("baseColor") && !j["baseColor"].is_null()) {
        config.baseColor = parseColor(j["baseColor"]);
    }
    if (j.contains("clearColor") && !j["clearColor"].is_null()) {
        config.clearColor = parseColor(j["clearColor"]);
    }
    if (j.contains("defaultVariantTint")) {
        if (j["defaultVariantTint"].is_null()) {
            config.defaultVariantTint = std::nullopt;
        } else {
            config.defaultVariantTint = parseColor(j["defaultVariantTint"]);
        }
    }
    if (j.contains("fallbackSkin")) {
        if (j["fallbackSkin"].is_null()) {
            config.fallbackSkin = std::nullopt;
        } else if (j["fallbackSkin"].is_string()) {
            config.fallbackSkin = j["fallbackSkin"].get<std::string>();
        } else {
            throw std::runtime_error("SkinConfig.fallbackSkin must be a string or null");
        }
    }
    if (j.contains("skinVariants") && !j["skinVariants"].is_null()) {
        if (!j["skinVariants"].is_object()) {
            throw std::runtime_error("SkinConfig.skinVariants must be an object");
        }
        for (auto it = j["skinVariants"].begin(); it != j["skinVariants"].end(); ++it) {
            if (it.value().is_null()) continue;
            config.skinVariants.insertOrAssign(it.key(), SkinElement::fromJson(it.value()));
        }
    }
    return config;
}

SkinConfig SkinConfig::fromJsonFile(const gdx::FileHandle& file) {
    if (!file.exists() || file.isDirectory()) {
        throw std::runtime_error("Could not parse json of file " + file.name() +
                                 ": file does not exist or is a directory");
    }
    const nlohmann::json parsed = gdx::JsonParser::parseFile(file);
    if (parsed.is_discarded() || !parsed.is_object()) {
        throw std::runtime_error("Could not parse json of file " + file.name());
    }
    try {
        return fromJson(parsed);
    } catch (const std::exception& ex) {
        throw std::runtime_error("Could not parse json of file " + file.name() + ": " + ex.what());
    }
}

bool SkinConfig::operator==(const SkinConfig& other) const {
    return baseColor == other.baseColor &&
           clearColor == other.clearColor &&
           defaultVariantTint == other.defaultVariantTint &&
           fallbackSkin == other.fallbackSkin &&
           skinVariants == other.skinVariants;
}

} // namespace unciv::models::skins
