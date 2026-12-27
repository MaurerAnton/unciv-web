#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/ui/components/NonTransformGroup.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/pickerscreens/TechButton.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace unciv::ui::screens::pickerscreens {

/**
 * Interactive technology tree picker screen showing eras, prerequisites, research queue
 * order indicators, free-tech selection, and Civilopedia links.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.TechPickerScreen : PickerScreen` 1:1.
 * Inline-builds the `PickerPane` layout on top of `basescreen::BaseScreen` while
 * `PickerScreen` itself lives in another translation batch.
 */
class TechPickerScreen : public basescreen::BaseScreen {
public:
    /**
     * Table subclass exposing protected `cullingArea_` so `techTable_` can synchronize its
     * culling bounds with `topTable`, matching `topTable.cullingArea` in LibGDX.
     */
    class CullingAwareTable : public gdx::Table {
    public:
        const std::optional<gdx::Rectangle>& getCullingArea() const noexcept {
            return cullingArea_;
        }
    };

    /**
     * Label subclass mirroring `PickerPane`'s `descriptionLabel` whose `setText` resets
     * `descriptionScroll` to the top whenever the selected description changes.
     */
    class DescriptionLabel : public gdx::Label {
    public:
        DescriptionLabel(std::string text,
                         gdx::Label::LabelStyle style,
                         components::widgets::AutoScrollPane* scrollPane);

        void setText(std::string newText);

    private:
        components::widgets::AutoScrollPane* scrollPane_ = nullptr;
    };

    explicit TechPickerScreen(logic::civilization::Civilization& civInfoRef,
                              const models::ruleset::tech::Technology* centerOnTech = nullptr);

    ~TechPickerScreen() override = default;

    // --- Public / internal fields matching TechPickerScreen & PickerScreen ---
    logic::civilization::Civilization& civInfo;

    std::shared_ptr<gdx::Table> pickerPane;
    std::shared_ptr<CullingAwareTable> topTable;
    std::shared_ptr<gdx::Table> bottomTable;
    std::shared_ptr<components::widgets::AutoScrollPane> scrollPane;
    std::shared_ptr<gdx::TextButton> closeButton;
    std::shared_ptr<DescriptionLabel> descriptionLabel;
    std::shared_ptr<components::widgets::AutoScrollPane> descriptionScroll;
    std::shared_ptr<gdx::Table> rightSideGroup;
    std::shared_ptr<gdx::TextButton> rightSideButton;

    void setDefaultCloseAction();
    void setRightSideButtonEnabled(bool enabled);
    void pick(const std::string& rightButtonText);

    models::ruleset::Ruleset getCivilopediaRuleset() override;

    /**
     * Registers `NotificationAction::RuntimeHooks::openTechPicker` when `WorldScreen`
     * hooks are also available.
     */
    static void registerRuntimeHooks();

private:
    class TechTable : public gdx::Table {
    public:
        explicit TechTable(const CullingAwareTable* topTableRef) : topTable_(topTableRef) {}
        void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    private:
        const CullingAwareTable* topTable_ = nullptr;
    };

    void buildPickerPane();
    void tryExit();
    void createTechTable();
    void setButtonsInfo();
    void addConnectingLines();
    void addOrderIndicators();
    void selectTechnology(const models::ruleset::tech::Technology* tech,
                          bool queue = false,
                          bool center = false,
                          bool switchFromWorldScreen = true);
    std::string getTechProgressLabel(const std::vector<std::string>& techs) const;
    void centerOnTechnology(const models::ruleset::tech::Technology& tech);
    void selectTechnologyForFreeTech(const models::ruleset::tech::Technology& tech);

    bool freeTechPick_ = false;
    models::ruleset::Ruleset& ruleset_;
    std::unordered_map<std::string, std::shared_ptr<TechButton>> techNameToButton_;
    const models::ruleset::tech::Technology* selectedTech_ = nullptr;
    logic::civilization::managers::TechManager& civTech_;
    std::vector<std::string> tempTechsToResearch_;
    std::shared_ptr<components::NonTransformGroup> lines_;
    std::shared_ptr<components::NonTransformGroup> orderIndicators_;
    std::vector<std::shared_ptr<gdx::Label>> eraLabels_;
    std::shared_ptr<TechTable> techTable_;

    std::unordered_set<std::string> researchableTechs_;

    gdx::Color currentTechColor_;
    gdx::Color researchedTechColor_;
    gdx::Color researchableTechColor_;
    gdx::Color queuedTechColor_;
    gdx::Color researchedFutureTechColor_;

    std::unordered_map<std::string, std::string> turnsToTech_;
};

} // namespace unciv::ui::screens::pickerscreens
