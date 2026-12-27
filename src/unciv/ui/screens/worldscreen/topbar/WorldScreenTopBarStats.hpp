#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/ui/components/widgets/ScalingTableWrapper.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewCategories.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::screens::worldscreen::topbar {

class WorldScreenTopBar;

/**
 * First row of [WorldScreenTopBar] displaying Gold, Science, Happiness/Golden Age, Culture,
 * and Faith yields and quick-access navigation to the corresponding empire/picker screens.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.topbar.WorldScreenTopBarStats` 1:1.
 */
class WorldScreenTopBarStats : public components::widgets::ScalingTableWrapper {
public:
    static constexpr float defaultImageSize = 20.0f;
    static constexpr float defaultHorizontalPad = 3.0f;
    static constexpr float defaultTopPad = 8.0f;
    static constexpr float defaultBottomPad = 3.0f;
    static constexpr float defaultImageBottomPad = 6.0f;
    static constexpr float padRightBetweenStats = 20.0f;

    explicit WorldScreenTopBarStats(WorldScreenTopBar& topbar);
    ~WorldScreenTopBarStats() override = default;

    WorldScreenTopBarStats(const WorldScreenTopBarStats&) = delete;
    WorldScreenTopBarStats& operator=(const WorldScreenTopBarStats&) = delete;

    void update(logic::civilization::Civilization& civInfo);

    const std::shared_ptr<gdx::Label>& getGoldLabel() const noexcept { return goldLabel_; }
    const std::shared_ptr<gdx::Label>& getGoldPerTurnLabel() const noexcept {
        return goldPerTurnLabel_;
    }
    const std::shared_ptr<gdx::Label>& getScienceLabel() const noexcept { return scienceLabel_; }
    const std::shared_ptr<gdx::Label>& getHappinessLabel() const noexcept {
        return happinessLabel_;
    }
    const std::shared_ptr<gdx::Label>& getCultureLabel() const noexcept { return cultureLabel_; }
    const std::shared_ptr<gdx::Label>& getFaithLabel() const noexcept { return faithLabel_; }
    const std::shared_ptr<gdx::Label>& getFaithPerTurnLabel() const noexcept {
        return faithPerTurnLabel_;
    }

private:
    void addStat(const std::string& icon,
                 const std::shared_ptr<gdx::Label>& label,
                 bool noPad,
                 std::function<std::shared_ptr<basescreen::BaseScreen>()> screenFactory);

    void addStat(const std::string& icon,
                 const std::shared_ptr<gdx::Label>& label,
                 overviewscreen::EmpireOverviewCategories overviewPage,
                 bool noPad = false);

    void addPerTurnLabel(const std::shared_ptr<gdx::Label>& label);

    static std::string getCultureText(const logic::civilization::Civilization& civInfo,
                                      const models::stats::Stats& nextTurnStats);
    static std::string getHappinessText(const logic::civilization::Civilization& civInfo);
    static std::string rateLabel(float value);

    std::shared_ptr<gdx::Label> goldLabel_;
    std::shared_ptr<gdx::Label> goldPerTurnLabel_;
    std::shared_ptr<gdx::Label> scienceLabel_;
    std::shared_ptr<gdx::Label> happinessLabel_;
    std::shared_ptr<gdx::Label> cultureLabel_;
    std::shared_ptr<gdx::Label> faithLabel_;
    std::shared_ptr<gdx::Label> faithPerTurnLabel_;
    std::shared_ptr<gdx::Group> happinessContainer_;

    // Cached to reduce update time
    gdx::Color malcontentColor_;
    gdx::Color happinessColor_;
    std::shared_ptr<gdx::Image> malcontentImage_;
    std::shared_ptr<gdx::Image> happinessImage_;

    WorldScreen& worldScreen_;
};

} // namespace unciv::ui::screens::worldscreen::topbar
