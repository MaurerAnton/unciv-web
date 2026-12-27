#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <utility>

namespace unciv::ui::components::widgets {

TranslatedString::TranslatedString(std::string rawValue)
    : value(std::move(rawValue)),
      translation(models::translations::tr(value, /*hideIcons=*/true)) {}

TranslatedSelectBox::TranslatedSelectBox(const std::vector<std::string>& values,
                                         const std::string& defaultValue)
    : gdx::SelectBox<TranslatedString>() {
    std::vector<TranslatedString> translatedItems;
    translatedItems.reserve(values.size());
    for (const std::string& v : values) {
        translatedItems.emplace_back(v);
    }
    setItems(std::move(translatedItems));

    const auto& currentItems = getItems();
    if (!currentItems.empty()) {
        int matchedIndex = 0;
        for (int i = 0; i < static_cast<int>(currentItems.size()); ++i) {
            if (currentItems[static_cast<std::size_t>(i)].value == defaultValue) {
                matchedIndex = i;
                break;
            }
        }
        setSelectedIndex(matchedIndex);
    }
}

void TranslatedSelectBox::setSelected(const std::string& newValue) {
    const TranslatedString probe(newValue);
    const auto& currentItems = getItems();
    for (int i = 0; i < static_cast<int>(currentItems.size()); ++i) {
        if (currentItems[static_cast<std::size_t>(i)] == probe) {
            setSelectedIndex(i);
            return;
        }
    }
}

} // namespace unciv::ui::components::widgets
