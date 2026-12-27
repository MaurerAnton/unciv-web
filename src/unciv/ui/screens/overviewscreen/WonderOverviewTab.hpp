#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/view/CivView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::overviewscreen {

class EmpireOverviewScreen;

/**
 * Collects and structures World Wonder and Natural Wonder discovery/ownership information
 * for `WonderOverviewTab`.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.WonderInfo` 1:1.
 * Note: Because C++ prohibits a nested class from sharing its enclosing class's name,
 * Kotlin's nested `WonderInfo.WonderInfo` data holder is named `WonderInfo::Entry`.
 */
class WonderInfo {
public:
    enum class WonderStatus {
        Hidden = 0,
        Unknown = 1,
        Unbuilt = 2,
        NotFound = 3,
        Known = 4,
        Owned = 5
    };

    /** Civilopedia category subset used by WonderOverviewTab (`Wonder` vs `Terrain`). */
    enum class Category {
        Wonder,
        Terrain
    };

    /** Mirrors nested Kotlin class `WonderInfo.WonderInfo`. */
    class Entry {
    public:
        std::string name;
        Category category = Category::Wonder;
        std::string groupName;
        gdx::Color groupColor = gdx::Color::WHITE;
        WonderStatus status = WonderStatus::Hidden;
        logic::civilization::Civilization* civ = nullptr;
        logic::city::City* city = nullptr;
        logic::map::tile::Tile* location = nullptr;

        Entry() = default;
        Entry(std::string nameValue,
              Category categoryValue,
              std::string groupNameValue,
              gdx::Color groupColorValue,
              WonderStatus statusValue,
              logic::civilization::Civilization* civPtr,
              logic::city::City* cityPtr,
              logic::map::tile::Tile* locationPtr,
              const models::ruleset::Ruleset* rulesetPtr = nullptr);

        std::shared_ptr<gdx::Actor> getImage() const;
        std::string getNameColumn() const;
        std::string getStatusColumn() const;
        std::string getLocationColumn() const;
        std::string makeLink() const;

    private:
        bool viewEntireMapForDebug_ = false;
        const models::ruleset::Ruleset* ruleset_ = nullptr;
    };

    /**
     * Optional runtime hooks decoupling `WonderInfo` from `CivilopediaCategories::getImage`
     * and locale collator lookup. Built-in fallbacks render Wonder portraits and Terrain tiles directly.
     */
    struct RuntimeHooks {
        /** Mirrors `category.getImage?.invoke(name, size)`. */
        std::function<std::shared_ptr<gdx::Actor>(Category category,
                                                  const std::string& name,
                                                  float size)>
            getCategoryImage;

        /** Mirrors `UncivGame.Current.settings.getCollatorFromLocale()`. */
        std::function<models::metadata::LocaleCollator()> getCollator;
    };

    static const std::string& statusLabel(WonderStatus status);
    static const std::string& categoryName(Category category);

    std::vector<Entry> collectInfo(logic::civilization::Civilization& viewingPlayer) const;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static bool shouldBeDisplayed(const logic::civilization::Civilization& viewingPlayer,
                                  const models::ruleset::Building& wonder,
                                  std::optional<int> wonderEra);
    static bool knownFromQuest(const logic::civilization::Civilization& viewingPlayer,
                               const std::string& name);
};

/**
 * Empire Overview tab listing all World Wonders (grouped by Era) and Natural Wonders
 * with status, owning civilization, and clickable map location links.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.WonderOverviewTab` 1:1.
 */
class WonderOverviewTab : public gdx::Table,
                          public components::widgets::TabbedPager::IPageExtensions {
public:
    /**
     * Optional runtime callbacks decoupling `WonderOverviewTab` from `EmpireOverviewScreen`
     * and `WorldScreen::mapHolder` (not yet translated in this batch).
     */
    struct RuntimeHooks {
        /** Mirrors `overviewScreen.openCivilopedia(link)`. */
        std::function<void(EmpireOverviewScreen& screen, const std::string& link)> openCivilopedia;

        /** Mirrors `val ws = UncivGame.Current.resetToWorldScreen(); ws.mapHolder.setCenterPosition(pos)`. */
        std::function<void(const logic::map::HexCoord& position)> centerWorldMapOn;

        /** Mirrors `overviewScreen.persistState.last = category`. */
        std::function<void(EmpireOverviewScreen& screen,
                           models::metadata::OverviewCategory category)>
            setPersistStateLast;
    };

    view::CivView viewingPlayer;
    EmpireOverviewScreen* overviewScreen = nullptr;
    logic::GameInfo* gameInfo = nullptr;
    std::shared_ptr<models::metadata::OverviewTabPersistableData> persistableData;

    WonderOverviewTab(view::CivView viewingPlayerView, EmpireOverviewScreen* screen);
    ~WonderOverviewTab() override = default;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    std::shared_ptr<gdx::Actor> getFixedContent() override;
    virtual std::optional<float> select(const std::string& selection);

    const std::vector<WonderInfo::Entry>& getWonders() const noexcept { return wonders_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void createGrid();

    WonderInfo wonderInfo_;
    std::vector<WonderInfo::Entry> wonders_;
    std::shared_ptr<gdx::Table> fixedContent_;
};

} // namespace unciv::ui::screens::overviewscreen
