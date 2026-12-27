#include "unciv/models/tilesets/TileSetConfig.hpp"

#include "gdx/Math.hpp"

#include <cctype>
#include <stdexcept>
#include <utility>

namespace unciv::models::tilesets {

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
    if (upper == "CHARCOAL") return gdx::Color(TileSetConfig::DEFAULT_FOG_OF_WAR_COLOR_RGBA);
    return std::nullopt;
}

bool parseBoolValue(const nlohmann::json& j, const char* fieldName) {
    if (j.is_boolean()) {
        return j.get<bool>();
    }
    if (j.is_string()) {
        const std::string trimmed = gdx::str::trim(j.get<std::string>());
        if (gdx::str::equalsIgnoreCase(trimmed, "true")) return true;
        if (gdx::str::equalsIgnoreCase(trimmed, "false")) return false;
    }
    throw std::runtime_error(std::string("Invalid boolean value for field '") + fieldName + "'");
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

TileSetConfig TileSetConfig::clone() const {
    TileSetConfig toReturn;
    toReturn.useColorAsBaseTerrain = useColorAsBaseTerrain;
    toReturn.useSummaryImages = useSummaryImages;
    toReturn.fogOfWarColor = fogOfWarColor.cpy();
    toReturn.fallbackTileSet = fallbackTileSet;
    toReturn.tileScale = tileScale;
    for (const auto& [tileString, scale] : tileScales) {
        toReturn.tileScales.insertOrAssign(tileString, scale);
    }
    for (const auto& [tileSetString, renderOrder] : ruleVariants) {
        toReturn.ruleVariants.insertOrAssign(tileSetString, renderOrder);
    }
    return toReturn;
}

void TileSetConfig::updateConfig(const TileSetConfig& other) {
    if (this == &other) return;
    useColorAsBaseTerrain = other.useColorAsBaseTerrain;
    useSummaryImages = other.useSummaryImages;
    fogOfWarColor = other.fogOfWarColor.cpy();
    fallbackTileSet = other.fallbackTileSet;
    tileScale = other.tileScale;
    for (const auto& [tileString, scale] : other.tileScales) {
        tileScales.insertOrAssign(tileString, scale);
    }
    for (const auto& [tileSetString, renderOrder] : other.ruleVariants) {
        ruleVariants.insertOrAssign(tileSetString, renderOrder);
    }
}

nlohmann::json TileSetConfig::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["useColorAsBaseTerrain"] = useColorAsBaseTerrain;
    j["useSummaryImages"] = useSummaryImages;
    j["fogOfWarColor"] = serializeColor(fogOfWarColor);
    if (fallbackTileSet.has_value()) {
        j["fallbackTileSet"] = *fallbackTileSet;
    } else {
        j["fallbackTileSet"] = nullptr;
    }
    j["tileScale"] = tileScale;
    if (!tileScales.empty()) {
        nlohmann::json scalesJson = nlohmann::json::object();
        for (const auto& [tileString, scale] : tileScales) {
            scalesJson[tileString] = scale;
        }
        j["tileScales"] = std::move(scalesJson);
    }
    if (!ruleVariants.empty()) {
        nlohmann::json variantsJson = nlohmann::json::object();
        for (const auto& [tileSetString, renderOrder] : ruleVariants) {
            variantsJson[tileSetString] = renderOrder;
        }
        j["ruleVariants"] = std::move(variantsJson);
    }
    return j;
}

TileSetConfig TileSetConfig::fromJson(const nlohmann::json& j) {
    if (j.is_discarded() || !j.is_object()) {
        throw std::runtime_error("TileSetConfig JSON must be a valid object");
    }

    TileSetConfig config;
    if (j.contains("useColorAsBaseTerrain") && !j["useColorAsBaseTerrain"].is_null()) {
        config.useColorAsBaseTerrain =
            parseBoolValue(j["useColorAsBaseTerrain"], "useColorAsBaseTerrain");
    }
    if (j.contains("useSummaryImages") && !j["useSummaryImages"].is_null()) {
        config.useSummaryImages = parseBoolValue(j["useSummaryImages"], "useSummaryImages");
    }
    if (j.contains("fogOfWarColor") && !j["fogOfWarColor"].is_null()) {
        config.fogOfWarColor = parseColor(j["fogOfWarColor"]);
    }
    if (j.contains("fallbackTileSet")) {
        if (j["fallbackTileSet"].is_null()) {
            config.fallbackTileSet = std::nullopt;
        } else if (j["fallbackTileSet"].is_string()) {
            config.fallbackTileSet = j["fallbackTileSet"].get<std::string>();
        } else {
            throw std::runtime_error("TileSetConfig.fallbackTileSet must be a string or null");
        }
    }
    if (j.contains("tileScale") && !j["tileScale"].is_null()) {
        config.tileScale = parseFloatValue(j["tileScale"], "tileScale");
    }
    if (j.contains("tileScales") && !j["tileScales"].is_null()) {
        if (!j["tileScales"].is_object()) {
            throw std::runtime_error("TileSetConfig.tileScales must be an object");
        }
        for (auto it = j["tileScales"].begin(); it != j["tileScales"].end(); ++it) {
            if (it.value().is_null()) continue;
            config.tileScales.insertOrAssign(it.key(), parseFloatValue(it.value(), "tileScales"));
        }
    }
    if (j.contains("ruleVariants") && !j["ruleVariants"].is_null()) {
        if (!j["ruleVariants"].is_object()) {
            throw std::runtime_error("TileSetConfig.ruleVariants must be an object");
        }
        for (auto it = j["ruleVariants"].begin(); it != j["ruleVariants"].end(); ++it) {
            if (it.value().is_null()) continue;
            if (!it.value().is_array()) {
                throw std::runtime_error("TileSetConfig.ruleVariants entry must be an array");
            }
            std::vector<std::string> layers;
            layers.reserve(it.value().size());
            for (const auto& entry : it.value()) {
                if (!entry.is_string()) {
                    throw std::runtime_error(
                        "TileSetConfig.ruleVariants array element must be a string");
                }
                layers.push_back(entry.get<std::string>());
            }
            config.ruleVariants.insertOrAssign(it.key(), std::move(layers));
        }
    }
    return config;
}

TileSetConfig TileSetConfig::fromJsonFile(const gdx::FileHandle& file) {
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

bool TileSetConfig::operator==(const TileSetConfig& other) const {
    if (useColorAsBaseTerrain != other.useColorAsBaseTerrain) return false;
    if (useSummaryImages != other.useSummaryImages) return false;
    if (fogOfWarColor != other.fogOfWarColor) return false;
    if (fallbackTileSet != other.fallbackTileSet) return false;
    if (!gdx::MathUtils::isEqual(tileScale, other.tileScale, 1e-4f)) return false;
    if (tileScales.size() != other.tileScales.size()) return false;
    for (const auto& [key, scale] : tileScales) {
        const float* otherScale = other.tileScales.getPtr(key);
        if (!otherScale || !gdx::MathUtils::isEqual(scale, *otherScale, 1e-4f)) return false;
    }
    if (ruleVariants != other.ruleVariants) return false;
    return true;
}

} // namespace unciv::models::tilesets
