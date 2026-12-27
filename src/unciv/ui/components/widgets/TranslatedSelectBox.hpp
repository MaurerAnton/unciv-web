#pragma once

#include "gdx/Scene2D.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace unciv::ui::components::widgets {

/**
 * A `gdx::SelectBox` displaying automatically translated strings while keeping
 * their original untranslated key value for lookup and equality.
 *
 * Mirrors `com.unciv.ui.components.widgets.TranslatedSelectBox` 1:1.
 */
struct TranslatedString {
    std::string value;
    std::string translation;

    TranslatedString() = default;
    explicit TranslatedString(std::string rawValue);

    const std::string& toString() const noexcept { return translation; }

    bool operator==(const TranslatedString& other) const noexcept {
        return value == other.value;
    }
    bool operator!=(const TranslatedString& other) const noexcept {
        return value != other.value;
    }
    std::size_t hashCode() const noexcept {
        return std::hash<std::string>{}(value);
    }
};

class TranslatedSelectBox : public gdx::SelectBox<TranslatedString> {
public:
    using TranslatedString = ::unciv::ui::components::widgets::TranslatedString;

    TranslatedSelectBox(const std::vector<std::string>& values, const std::string& defaultValue);
    ~TranslatedSelectBox() override = default;

    /** Selects the entry matching raw untranslated `newValue`, or does nothing if absent. */
    void setSelected(const std::string& newValue);

    using gdx::SelectBox<TranslatedString>::setSelected;
};

} // namespace unciv::ui::components::widgets

namespace std {

template <>
struct hash<unciv::ui::components::widgets::TranslatedString> {
    std::size_t operator()(
        const unciv::ui::components::widgets::TranslatedString& item) const noexcept {
        return item.hashCode();
    }
};

} // namespace std
