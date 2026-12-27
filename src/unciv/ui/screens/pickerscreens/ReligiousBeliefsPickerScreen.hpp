#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/pickerscreens/ReligionPickerScreenCommon.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::pickerscreens {

/**
 * Screen for founding, enhancing, or adding free beliefs to a civilization's religion.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.ReligiousBeliefsPickerScreen` 1:1.
 */
class ReligiousBeliefsPickerScreen : public ReligionPickerScreenCommon {
public:
    /**
     * One entry per new belief to choose; the left pane offers these below beliefs
     * already chosen earlier in the game.
     */
    class BeliefToChoose {
    public:
        const models::ruleset::BeliefType type;
        const models::ruleset::Belief* belief = nullptr;

        explicit BeliefToChoose(models::ruleset::BeliefType beliefType,
                                const models::ruleset::Belief* chosenBelief = nullptr)
            : type(beliefType), belief(chosenBelief) {}
    };

    ReligiousBeliefsPickerScreen(
        logic::civilization::Civilization& choosingCivRef,
        const models::Counter<models::ruleset::BeliefType>& numberOfBeliefsCanChoose,
        bool pickIconAndName);

    ~ReligiousBeliefsPickerScreen() override = default;

private:
    void checkAndEnableRightSideButton();
    void setupChoosableReligionIcons();
    void setupVisibleReligionIcons();
    void addIconsScroll(
        const std::function<void(const std::shared_ptr<gdx::Button>&, const std::string&)>&
            buttonSetup);
    void updateLeftTable();
    void loadRightTable(models::ruleset::BeliefType beliefType, int leftButtonIndex);
    static void equalizeAllButtons(gdx::Table& table);
    void addChoosableBeliefButton(const models::ruleset::Belief* belief,
                                  models::ruleset::BeliefType beliefType,
                                  int index);

    std::shared_ptr<gdx::Table> topReligionIcons_;
    std::shared_ptr<gdx::Table> leftChosenBeliefs_;
    std::shared_ptr<components::widgets::AutoScrollPane> leftScrollPane_;
    std::shared_ptr<gdx::Table> rightBeliefsToChoose_;
    std::shared_ptr<components::widgets::AutoScrollPane> rightScrollPane_;
    std::shared_ptr<gdx::Table> middlePanes_;

    Selection iconSelection_;
    std::optional<std::string> displayName_;
    std::optional<std::string> religionName_;

    std::vector<BeliefToChoose> beliefsToChoose_;

    Selection leftSelection_;
    int leftSelectedIndex_ = -1;
    Selection rightSelection_;

    std::optional<models::Religion> fallbackReligion_;
    models::Religion* currentReligion_ = nullptr;
};

} // namespace unciv::ui::screens::pickerscreens
