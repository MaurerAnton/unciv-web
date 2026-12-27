#include "unciv/models/translations/TranslationEntry.hpp"

#include <ostream>
#include <sstream>

namespace unciv::models::translations {

std::vector<std::string> TranslationEntry::keys() const {
    std::vector<std::string> out;
    out.reserve(size());
    for (const auto& [language, translation] : *this) {
        (void)translation;
        out.push_back(language);
    }
    return out;
}

std::vector<std::string> TranslationEntry::values() const {
    std::vector<std::string> out;
    out.reserve(size());
    for (const auto& [language, translation] : *this) {
        (void)language;
        out.push_back(translation);
    }
    return out;
}

std::string TranslationEntry::toString() const {
    std::ostringstream oss;
    oss << '{';
    bool first = true;
    for (const auto& [language, translation] : *this) {
        if (!first) oss << ", ";
        first = false;
        oss << language << '=' << translation;
    }
    oss << '}';
    return oss.str();
}

nlohmann::json TranslationEntry::toJson() const {
    nlohmann::json translationsObj = nlohmann::json::object();
    for (const auto& [language, translation] : *this) {
        translationsObj[language] = translation;
    }
    nlohmann::json j = nlohmann::json::object();
    j["entry"] = entry;
    j["translations"] = std::move(translationsObj);
    return j;
}

TranslationEntry TranslationEntry::fromJson(const nlohmann::json& j) {
    TranslationEntry result;
    if (!j.is_object()) return result;

    if (j.contains("entry") && j.at("entry").is_string()) {
        result.entry = j.at("entry").get<std::string>();
    }
    if (j.contains("translations") && j.at("translations").is_object()) {
        for (auto it = j.at("translations").begin(); it != j.at("translations").end(); ++it) {
            if (it.value().is_string()) {
                result.insert_or_assign(it.key(), it.value().get<std::string>());
            }
        }
    } else {
        // Also support flat map representations where non-"entry" string keys are languages.
        for (auto it = j.begin(); it != j.end(); ++it) {
            if (it.key() == "entry") continue;
            if (it.value().is_string()) {
                result.insert_or_assign(it.key(), it.value().get<std::string>());
            }
        }
    }
    return result;
}

std::ostream& operator<<(std::ostream& os, const TranslationEntry& translationEntry) {
    return os << translationEntry.toString();
}

void to_json(nlohmann::json& j, const TranslationEntry& translationEntry) {
    j = translationEntry.toJson();
}

void from_json(const nlohmann::json& j, TranslationEntry& translationEntry) {
    translationEntry = TranslationEntry::fromJson(j);
}

} // namespace unciv::models::translations
