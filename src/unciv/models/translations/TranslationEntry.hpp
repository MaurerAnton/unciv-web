#pragma once

#include <iosfwd>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::translations {

/**
 * One 'translatable' string.
 *
 * - entry: Original translatable string as defined in the game, including [placeholders]
 *          or {subsentences}.
 * - map keys: The language names.
 * - map values: The translations for each language.
 *
 * Mirrors com.unciv.models.translations.TranslationEntry 1:1.
 */
class TranslationEntry : public std::unordered_map<std::string, std::string> {
public:
    using Base = std::unordered_map<std::string, std::string>;

    std::string entry;

    TranslationEntry() = default;
    explicit TranslationEntry(std::string originalEntry) : entry(std::move(originalEntry)) {}

    TranslationEntry(const TranslationEntry&) = default;
    TranslationEntry& operator=(const TranslationEntry&) = default;
    TranslationEntry(TranslationEntry&&) noexcept = default;
    TranslationEntry& operator=(TranslationEntry&&) noexcept = default;
    ~TranslationEntry() = default;

    bool containsKey(const std::string& language) const {
        return find(language) != end();
    }

    bool isEmpty() const noexcept { return empty(); }

    const std::string* getPtr(const std::string& language) const {
        auto it = find(language);
        return it == end() ? nullptr : &it->second;
    }

    std::string* getPtr(const std::string& language) {
        auto it = find(language);
        return it == end() ? nullptr : &it->second;
    }

    std::optional<std::string> get(const std::string& language) const {
        auto it = find(language);
        if (it == end()) return std::nullopt;
        return it->second;
    }

    void put(const std::string& language, std::string translation) {
        insert_or_assign(language, std::move(translation));
    }

    std::vector<std::string> keys() const;
    std::vector<std::string> values() const;

    std::string toString() const;

    bool operator==(const TranslationEntry& other) const {
        return entry == other.entry &&
               static_cast<const Base&>(*this) == static_cast<const Base&>(other);
    }

    bool operator!=(const TranslationEntry& other) const {
        return !(*this == other);
    }

    nlohmann::json toJson() const;
    static TranslationEntry fromJson(const nlohmann::json& j);
};

std::ostream& operator<<(std::ostream& os, const TranslationEntry& translationEntry);

void to_json(nlohmann::json& j, const TranslationEntry& translationEntry);
void from_json(const nlohmann::json& j, TranslationEntry& translationEntry);

} // namespace unciv::models::translations
