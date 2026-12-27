#include "unciv/ui/screens/pickerscreens/PromotionScreenColors.hpp"

#include "gdx/FilesAndNet.hpp"
#include "gdx/Gdx.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <mutex>
#include <string>
#include <utility>

namespace unciv::ui::screens::pickerscreens {

namespace {

std::mutex& promotionColorsMutex() {
    static std::mutex mtx;
    return mtx;
}

std::optional<PromotionScreenColors>& promotionColorsOverride() {
    static std::optional<PromotionScreenColors> overrideColors;
    return overrideColors;
}

gdx::Color parseColorValue(const nlohmann::json& val,
                           const gdx::Color& fallback,
                           const gdx::Skin* skin) {
    if (val.is_string()) {
        const std::string s = val.get<std::string>();
        if (skin != nullptr) {
            const auto it = skin->colors.find(s);
            if (it != skin->colors.end()) {
                return it->second;
            }
        }
        return gdx::Color::valueOf(s);
    }
    if (val.is_object()) {
        if (val.contains("hex") && val["hex"].is_string()) {
            return gdx::Color::valueOf(val["hex"].get<std::string>());
        }
        const float r = val.value("r", fallback.r);
        const float g = val.value("g", fallback.g);
        const float b = val.value("b", fallback.b);
        const float a = val.value("a", 1.0f);
        return gdx::Color(r, g, b, a);
    }
    return fallback;
}

nlohmann::json colorToJson(const gdx::Color& c) {
    return nlohmann::json{{"r", c.r}, {"g", c.g}, {"b", c.b}, {"a", c.a}};
}

} // namespace

PromotionScreenColors PromotionScreenColors::fromSkin() {
    {
        std::lock_guard<std::mutex> lock(promotionColorsMutex());
        if (promotionColorsOverride().has_value()) {
            return *promotionColorsOverride();
        }
    }

    PromotionScreenColors colors;
    if (!gdx::Gdx::isInitialized()) {
        return colors;
    }

    const gdx::FileHandle skinFile = gdx::Gdx::files().internal("Skin.json");
    if (!skinFile.exists()) {
        return colors;
    }

    try {
        const nlohmann::json root = gdx::JsonParser::parseFile(skinFile);
        if (!root.is_object()) {
            return colors;
        }
        const auto classIt =
            root.find("com.unciv.ui.screens.pickerscreens.PromotionScreenColors");
        if (classIt == root.end() || !classIt->is_object()) {
            return colors;
        }
        const auto defIt = classIt->find("default");
        if (defIt == classIt->end() || !defIt->is_object()) {
            return colors;
        }
        const gdx::Skin* skinPtr =
            basescreen::BaseScreen::isSkinInitialized() ? &basescreen::BaseScreen::getSkin() : nullptr;
        const nlohmann::json& entry = *defIt;
        if (entry.contains("default")) {
            colors.defaultColor = parseColorValue(entry["default"], colors.defaultColor, skinPtr);
        }
        if (entry.contains("selected")) {
            colors.selected = parseColorValue(entry["selected"], colors.selected, skinPtr);
        }
        if (entry.contains("pathToSelection")) {
            colors.pathToSelection =
                parseColorValue(entry["pathToSelection"], colors.pathToSelection, skinPtr);
        }
        if (entry.contains("promoted")) {
            colors.promoted = parseColorValue(entry["promoted"], colors.promoted, skinPtr);
        }
        if (entry.contains("promotedText")) {
            colors.promotedText =
                parseColorValue(entry["promotedText"], colors.promotedText, skinPtr);
        }
        if (entry.contains("pickable")) {
            colors.pickable = parseColorValue(entry["pickable"], colors.pickable, skinPtr);
        }
        if (entry.contains("prerequisite")) {
            colors.prerequisite =
                parseColorValue(entry["prerequisite"], colors.prerequisite, skinPtr);
        }
        if (entry.contains("groupLines")) {
            colors.groupLines = parseColorValue(entry["groupLines"], colors.groupLines, skinPtr);
        }
        if (entry.contains("otherLines")) {
            colors.otherLines = parseColorValue(entry["otherLines"], colors.otherLines, skinPtr);
        }
    } catch (...) {
        // Fall back to default colors if Skin.json is absent or malformed.
    }

    return colors;
}

void PromotionScreenColors::setSkinOverride(std::optional<PromotionScreenColors> colors) {
    std::lock_guard<std::mutex> lock(promotionColorsMutex());
    promotionColorsOverride() = std::move(colors);
}

void PromotionScreenColors::resetSkinOverride() {
    std::lock_guard<std::mutex> lock(promotionColorsMutex());
    promotionColorsOverride().reset();
}

nlohmann::json PromotionScreenColors::toJson() const {
    return nlohmann::json{
        {"default", colorToJson(defaultColor)},
        {"selected", colorToJson(selected)},
        {"pathToSelection", colorToJson(pathToSelection)},
        {"promoted", colorToJson(promoted)},
        {"promotedText", colorToJson(promotedText)},
        {"pickable", colorToJson(pickable)},
        {"prerequisite", colorToJson(prerequisite)},
        {"groupLines", colorToJson(groupLines)},
        {"otherLines", colorToJson(otherLines)}
    };
}

PromotionScreenColors PromotionScreenColors::fromJson(const nlohmann::json& j) {
    PromotionScreenColors colors;
    if (!j.is_object()) {
        return colors;
    }
    if (j.contains("default")) {
        colors.defaultColor = parseColorValue(j["default"], colors.defaultColor, nullptr);
    }
    if (j.contains("selected")) {
        colors.selected = parseColorValue(j["selected"], colors.selected, nullptr);
    }
    if (j.contains("pathToSelection")) {
        colors.pathToSelection =
            parseColorValue(j["pathToSelection"], colors.pathToSelection, nullptr);
    }
    if (j.contains("promoted")) {
        colors.promoted = parseColorValue(j["promoted"], colors.promoted, nullptr);
    }
    if (j.contains("promotedText")) {
        colors.promotedText = parseColorValue(j["promotedText"], colors.promotedText, nullptr);
    }
    if (j.contains("pickable")) {
        colors.pickable = parseColorValue(j["pickable"], colors.pickable, nullptr);
    }
    if (j.contains("prerequisite")) {
        colors.prerequisite = parseColorValue(j["prerequisite"], colors.prerequisite, nullptr);
    }
    if (j.contains("groupLines")) {
        colors.groupLines = parseColorValue(j["groupLines"], colors.groupLines, nullptr);
    }
    if (j.contains("otherLines")) {
        colors.otherLines = parseColorValue(j["otherLines"], colors.otherLines, nullptr);
    }
    return colors;
}

void to_json(nlohmann::json& j, const PromotionScreenColors& colors) {
    j = colors.toJson();
}

void from_json(const nlohmann::json& j, PromotionScreenColors& colors) {
    colors = PromotionScreenColors::fromJson(j);
}

} // namespace unciv::ui::screens::pickerscreens
