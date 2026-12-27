#include "unciv/ui/components/fonts/FontFamilyData.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"

#include <utility>

namespace unciv::ui::components::fonts {

FontFamilyData::FontFamilyData()
    : localName(defaultFont().localName),
      invariantName(defaultFont().invariantName),
      filePath(std::nullopt) {}

FontFamilyData::FontFamilyData(std::string localNameValue)
    : localName(localNameValue),
      invariantName(std::move(localNameValue)),
      filePath(std::nullopt) {}

FontFamilyData::FontFamilyData(std::string localNameValue,
                               std::string invariantNameValue,
                               std::optional<std::string> filePathValue)
    : localName(std::move(localNameValue)),
      invariantName(std::move(invariantNameValue)),
      filePath(std::move(filePathValue)) {}

FontFamilyData::FontFamilyData(const models::metadata::FontFamilyData& metadataFont)
    : localName(metadataFont.localName),
      invariantName(metadataFont.invariantName),
      filePath(metadataFont.filePath) {}

FontFamilyData::operator models::metadata::FontFamilyData() const {
    return models::metadata::FontFamilyData(localName, invariantName, filePath);
}

const FontFamilyData& FontFamilyData::defaultFont() {
    static const FontFamilyData kDefault("Default Font", Fonts::DEFAULT_FONT_FAMILY, std::nullopt);
    return kDefault;
}

bool FontFamilyData::equals(const FontFamilyData& other) const noexcept {
    return invariantName == other.invariantName;
}

std::size_t FontFamilyData::hashCode() const noexcept {
    return std::hash<std::string>{}(invariantName);
}

std::string FontFamilyData::toString() const {
    return models::translations::tr(localName);
}

nlohmann::json FontFamilyData::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["localName"] = localName;
    j["invariantName"] = invariantName;
    if (filePath.has_value()) {
        j["filePath"] = *filePath;
    }
    return j;
}

FontFamilyData FontFamilyData::fromJson(const nlohmann::json& j) {
    if (!j.is_object()) {
        return defaultFont();
    }
    FontFamilyData font;
    if (j.contains("localName") && j.at("localName").is_string()) {
        font.localName = j.at("localName").get<std::string>();
    }
    if (j.contains("invariantName") && j.at("invariantName").is_string()) {
        font.invariantName = j.at("invariantName").get<std::string>();
    }
    if (j.contains("filePath") && j.at("filePath").is_string()) {
        font.filePath = j.at("filePath").get<std::string>();
    }
    return font;
}

void to_json(nlohmann::json& j, const FontFamilyData& font) {
    j = font.toJson();
}

void from_json(const nlohmann::json& j, FontFamilyData& font) {
    font = FontFamilyData::fromJson(j);
}

} // namespace unciv::ui::components::fonts
