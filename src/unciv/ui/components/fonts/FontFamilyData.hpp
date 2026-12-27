#pragma once

#include "unciv/models/metadata/GameSettings.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace unciv::ui::components::fonts {

/**
 * Identifies a system or mod-supplied font family.
 *
 * When saving in GameSettings, invariantName is used so encoding differences do not garble names.
 * When displaying to the user, localName is shown (translated via toString()).
 *
 * Mirrors com.unciv.ui.components.fonts.FontFamilyData 1:1.
 */
class FontFamilyData {
public:
    std::string localName;
    std::string invariantName;
    std::optional<std::string> filePath = std::nullopt;

    /** Default constructor for serialization (initializes to FontFamilyData::defaultFont()). */
    FontFamilyData();

    explicit FontFamilyData(std::string localNameValue);

    FontFamilyData(std::string localNameValue,
                   std::string invariantNameValue,
                   std::optional<std::string> filePathValue = std::nullopt);

    /** Seamless interoperability with unciv::models::metadata::FontFamilyData stored in GameSettings. */
    FontFamilyData(const models::metadata::FontFamilyData& metadataFont);
    operator models::metadata::FontFamilyData() const;

    /** Companion default font instance: FontFamilyData("Default Font", Fonts::DEFAULT_FONT_FAMILY). */
    static const FontFamilyData& defaultFont();
    static const FontFamilyData& getDefault() { return defaultFont(); }

    /** Equality contract: compares strictly by invariantName. */
    bool equals(const FontFamilyData& other) const noexcept;
    bool operator==(const FontFamilyData& other) const noexcept { return equals(other); }
    bool operator!=(const FontFamilyData& other) const noexcept { return !equals(other); }

    /** Hash code derived strictly from invariantName. */
    std::size_t hashCode() const noexcept;

    /** For SelectBox usage: returns localName translated via models::translations::tr(). */
    std::string toString() const;

    nlohmann::json toJson() const;
    static FontFamilyData fromJson(const nlohmann::json& j);
};

void to_json(nlohmann::json& j, const FontFamilyData& font);
void from_json(const nlohmann::json& j, FontFamilyData& font);

} // namespace unciv::ui::components::fonts

namespace std {
template <>
struct hash<unciv::ui::components::fonts::FontFamilyData> {
    std::size_t operator()(const unciv::ui::components::fonts::FontFamilyData& font) const noexcept {
        return font.hashCode();
    }
};
} // namespace std
