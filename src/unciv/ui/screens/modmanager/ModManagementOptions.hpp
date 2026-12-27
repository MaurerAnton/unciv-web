#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/metadata/ModCategories.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/screens/modmanager/ModUIData.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::screens::modmanager {

class ModManagementScreen;

/**
 * Helper class for Mod Manager - filtering and sorting.
 *
 * This isn't a UI Widget, but offers one: [expander] can be used to offer filtering and sorting
 * options. It holds the variables [sortInstalled] and [sortOnline] for the [modManagementScreen_]
 * and knows how to sort collections of [ModUIData] by providing comparators.
 *
 * Mirrors `com.unciv.ui.screens.modmanager.ModManagementOptions` 1:1.
 */
class ModManagementOptions {
public:
    /**
     * Callable comparator bridging Kotlin's 3-way `Comparator<ModUIData>` (`compare()`)
     * with C++ STL strict-weak-ordering predicates (`operator()`).
     */
    struct ModComparator {
        int (*compareFn)(const ModUIData&, const ModUIData&) = nullptr;

        constexpr ModComparator() = default;
        explicit constexpr ModComparator(int (*fn)(const ModUIData&, const ModUIData&))
            : compareFn(fn) {}

        int compare(const ModUIData& mod1, const ModUIData& mod2) const {
            return compareFn != nullptr ? compareFn(mod1, mod2) : 0;
        }

        bool operator()(const ModUIData& mod1, const ModUIData& mod2) const {
            return compare(mod1, mod2) < 0;
        }
    };

    using Filter = ModFilter;

    enum class SortType {
        Name = 0,
        NameDesc = 1,
        Date = 2,
        DateDesc = 3,
        Stars = 4,
        Status = 5
    };

    static constexpr std::size_t kSortTypeCount = 6;

    static constexpr const char* installedHeaderText = "Current mods";
    static constexpr const char* onlineHeaderText = "Downloadable mods";

    // Companion comparator functions and instances
    static int compareByName(const ModUIData& mod1, const ModUIData& mod2);
    static int compareByNameDesc(const ModUIData& mod1, const ModUIData& mod2);
    static int compareByDate(const ModUIData& mod1, const ModUIData& mod2);
    static int compareByDateDesc(const ModUIData& mod1, const ModUIData& mod2);
    static int compareByStars(const ModUIData& mod1, const ModUIData& mod2);
    static int compareByStatus(const ModUIData& mod1, const ModUIData& mod2);

    static const ModComparator sortByName;
    static const ModComparator sortByNameDesc;
    static const ModComparator sortByDate;
    static const ModComparator sortByDateDesc;
    static const ModComparator sortByStars;
    static const ModComparator sortByStatus;

    // SortType enum metadata and helpers mirroring SortType properties and Companion
    static const std::array<SortType, kSortTypeCount>& sortTypeEntries();
    static std::string sortTypeLabel(SortType type);
    static std::string sortTypeSymbols(SortType type);
    static ModComparator sortTypeComparator(SortType type);
    static SortType nextSortType(SortType type);
    static SortType sortTypeFromSelectBox(
        const components::widgets::TranslatedSelectBox& selectBox);

    models::metadata::ModCategories::Category category;
    SortType sortInstalled = SortType::Name;
    SortType sortOnline = SortType::Stars;

    std::function<void()> expanderChangeEvent;
    std::shared_ptr<components::widgets::ExpanderTab> expander;

    explicit ModManagementOptions(ModManagementScreen& modManagementScreen);
    ~ModManagementOptions() = default;

    ModManagementOptions(const ModManagementOptions&) = delete;
    ModManagementOptions& operator=(const ModManagementOptions&) = delete;
    ModManagementOptions(ModManagementOptions&&) = delete;
    ModManagementOptions& operator=(ModManagementOptions&&) = delete;

    Filter getFilter() const;

    std::string getInstalledHeader() const;
    std::string getOnlineHeader() const;

    void installedHeaderClicked();
    void onlineHeaderClicked();

    const std::shared_ptr<components::widgets::UncivTextField>& getTextField() const noexcept {
        return textField_;
    }
    const std::shared_ptr<components::widgets::TranslatedSelectBox>& getCategorySelect()
        const noexcept {
        return categorySelect_;
    }
    const std::shared_ptr<components::widgets::TranslatedSelectBox>& getSortInstalledSelect()
        const noexcept {
        return sortInstalledSelect_;
    }
    const std::shared_ptr<components::widgets::TranslatedSelectBox>& getSortOnlineSelect()
        const noexcept {
        return sortOnlineSelect_;
    }
    const std::shared_ptr<gdx::Group>& getSearchIcon() const noexcept { return searchIcon_; }

private:
    ModManagementScreen& modManagementScreen_;
    std::shared_ptr<components::widgets::UncivTextField> textField_;
    std::shared_ptr<components::widgets::TranslatedSelectBox> categorySelect_;
    std::shared_ptr<components::widgets::TranslatedSelectBox> sortInstalledSelect_;
    std::shared_ptr<components::widgets::TranslatedSelectBox> sortOnlineSelect_;
    std::shared_ptr<gdx::Group> searchIcon_;
};

} // namespace unciv::ui::screens::modmanager
