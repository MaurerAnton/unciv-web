#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/view/CivView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::ui::screens::overviewscreen {

class EmpireOverviewScreen;

/**
 * Empire Overview tab presenting a breakdown of empire-wide Luxury and Strategic resources
 * by origin, totals, WLTK status, unimproved tiles, trade offers, and stockpiles, in either
 * horizontal or vertical table orientation.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.ResourcesOverviewTab` 1:1.
 */
class ResourcesOverviewTab : public gdx::Table,
                             public components::widgets::TabbedPager::IPageExtensions {
public:
    /** Persistable layout orientation state mirroring `ResourcesTabPersistableData`. */
    class ResourcesTabPersistableData : public models::metadata::OverviewTabPersistableData {
    public:
        bool vertical = false;

        explicit ResourcesTabPersistableData(bool isVertical = false) : vertical(isVertical) {}
        ~ResourcesTabPersistableData() override = default;

        bool isEmpty() const override { return !vertical; }
        nlohmann::json toJson() const override;
        void readFromJson(const nlohmann::json& j) override;
        std::shared_ptr<models::metadata::OverviewTabPersistableData> clone() const override;
        bool equals(const models::metadata::OverviewTabPersistableData& other) const override;
    };

    /**
     * Optional runtime callbacks decoupling `ResourcesOverviewTab` from `EmpireOverviewScreen`
     * (not yet translated in this batch).
     */
    struct RuntimeHooks {
        /** Mirrors `overviewScreen.game`. Falls back to `UncivGame::currentOrNull()`. */
        std::function<UncivGame*(EmpireOverviewScreen& screen)> getGame;

        /** Mirrors `overviewScreen.openCivilopedia(link)`. */
        std::function<void(EmpireOverviewScreen& screen, const std::string& link)> openCivilopedia;

        /** Mirrors `overviewScreen.showOneTimeNotification(notification)`. */
        std::function<void(EmpireOverviewScreen& screen,
                           const std::optional<logic::civilization::Notification>& notification)>
            showOneTimeNotification;

        /** Mirrors `overviewScreen.resizePage(tab)`. */
        std::function<void(EmpireOverviewScreen& screen, gdx::Table& tab)> resizePage;

        /** Mirrors `overviewScreen.persistState.last = category`. */
        std::function<void(EmpireOverviewScreen& screen,
                           models::metadata::OverviewCategory category)>
            setPersistStateLast;
    };

    view::CivView viewingPlayer;
    EmpireOverviewScreen* overviewScreen = nullptr;
    logic::GameInfo* gameInfo = nullptr;
    std::shared_ptr<ResourcesTabPersistableData> persistableData;

    ResourcesOverviewTab(
        view::CivView viewingPlayerView,
        EmpireOverviewScreen* screen,
        std::shared_ptr<models::metadata::OverviewTabPersistableData> persistedData = nullptr);
    ~ResourcesOverviewTab() override = default;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    std::shared_ptr<gdx::Actor> getFixedContent() override;
    virtual std::optional<float> select(const std::string& selection);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    enum class ExtraInfoOrigin {
        Unimproved,
        CelebratingWLTK,
        DemandingWLTK,
        TradeOffer,
        Stockpile
    };

    static constexpr float kIconSize = 50.0f;
    static constexpr float kDefaultPad = 10.0f;
    static constexpr float kTooltipSize = 24.0f;
    static constexpr const char* kTotalLabel = "Total";

    static const std::string& originName(ExtraInfoOrigin origin);
    static const std::string& horizontalCaption(ExtraInfoOrigin origin);
    static const std::string& verticalCaption(ExtraInfoOrigin origin);
    static const std::string& originTooltip(ExtraInfoOrigin origin);
    static std::optional<ExtraInfoOrigin> safeValueOfOrigin(const std::string& name);

    static std::shared_ptr<gdx::Group> getTurnImage(bool vertical);

    std::shared_ptr<gdx::Label> getLabel(
        const models::ruleset::tile::ResourceSupplyList& list,
        const models::ruleset::tile::TileResource& resource,
        const std::string& origin) const;
    std::shared_ptr<gdx::Label> getTotalLabel(
        const models::ruleset::tile::ResourceSupplyList& list,
        const models::ruleset::tile::TileResource& resource) const;
    std::shared_ptr<gdx::Label> getLabel(
        const models::ruleset::tile::ResourceSupplyList& list,
        const models::ruleset::tile::TileResource& resource,
        const std::string& origin,
        int amount) const;
    static int getOrZero(const models::ruleset::tile::ResourceSupplyList& list,
                         const models::ruleset::tile::TileResource& resource,
                         const std::string& origin);
    bool isDeficit(const models::ruleset::tile::ResourceSupplyList& list,
                   const models::ruleset::tile::TileResource& resource,
                   const std::string& origin,
                   int amount) const;

    std::shared_ptr<gdx::Actor> getResourceImage(const std::string& name) const;
    std::shared_ptr<gdx::Label> getResourceNameLabel(
        const models::ruleset::tile::TileResource& resource) const;

    void update();
    void updateHorizontal();
    void updateVertical();

    bool countAsUnimproved(const logic::map::tile::Tile& tile) const;
    models::ruleset::tile::ResourceSupplyList getExtraDrilldown() const;
    models::metadata::LocaleCollator resolveCollator() const;

    std::shared_ptr<gdx::Group> turnImageH_;
    std::shared_ptr<gdx::Group> turnImageV_;
    models::ruleset::tile::ResourceSupplyList resourceDrilldown_;
    models::ruleset::tile::ResourceSupplyList extraDrilldown_;
    std::vector<const models::ruleset::tile::TileResource*> resources_;
    std::vector<std::string> origins_;
    std::vector<ExtraInfoOrigin> extraOrigins_;
    std::shared_ptr<gdx::Table> fixedContent_;
};

} // namespace unciv::ui::screens::overviewscreen
