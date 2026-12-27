#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/newgamescreen/IPreviousScreen.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

class PlayerPickerTable;
class NationTable;

/**
 * Popup displaying all selectable civilizations in either List mode or Icon grid mode,
 * with a live details pane, oscillating color highlight in Icon mode, keyboard round-robin
 * navigation by word initials, double-click confirmation, and nation music preview.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.NationPickerPopup : Popup(..., Scrollability.None)` 1:1.
 */
class NationPickerPopup : public gdx::Table {
public:
    /**
     * Runtime hooks decoupling `NationPickerPopup` from not-yet-translated
     * `PlayerPickerTable`, `NationTable`, `BaseScreen`, and `Popup`.
     */
    struct RuntimeHooks {
        /** Mirrors `&playerPicker.previousScreen`. */
        std::function<IPreviousScreen*(PlayerPickerTable& picker)> getPreviousScreen;

        /** Mirrors `playerPicker.civBlocksWidth`. */
        std::function<float(const PlayerPickerTable& picker)> getCivBlocksWidth;

        /** Mirrors `playerPicker.update()`. */
        std::function<void(PlayerPickerTable& picker)> updatePlayerPicker;

        /** Mirrors `playerPicker.getAvailablePlayerCivs(dontSkipNation)`. */
        std::function<std::vector<models::ruleset::nation::Nation>(
            const PlayerPickerTable& picker,
            const std::optional<std::string>& dontSkipNation)>
            getAvailablePlayerCivs;

        /** Mirrors `NationTable(nation, width, minHeight, ruleset)`. */
        std::function<std::shared_ptr<gdx::Table>(
            const models::ruleset::nation::Nation& nation,
            float width,
            float minHeight,
            const models::ruleset::Ruleset* ruleset)>
            createNationTable;

        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Optional hook invoked when `open` attaches this popup to a stage. */
        std::function<void(gdx::Stage& stage, std::shared_ptr<gdx::Actor> popup, bool force)>
            openPopupOnStage;
    };

    /**
     * Centered `gdx::Container` subclass with a tintable background drawable,
     * used for the oscillating highlight ring around each icon in Icons mode.
     */
    class NationIconContainer : public gdx::Container {
    public:
        explicit NationIconContainer(std::shared_ptr<gdx::Actor> actor = nullptr);
        ~NationIconContainer() override = default;

        void setBackground(std::shared_ptr<gdx::Drawable> background);
        std::shared_ptr<gdx::Drawable> getBackground() const noexcept { return background_; }

        void setRound(bool round) noexcept { round_ = round; }
        bool isRound() const noexcept { return round_; }
        NationIconContainer& center() noexcept {
            align_ = gdx::Align::center;
            return *this;
        }

        void layout() override;
        void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

    private:
        std::shared_ptr<gdx::Drawable> background_;
        int align_ = gdx::Align::center;
        bool round_ = true;
    };

    // Note - innerTable has pad(20f) and defaults().pad(5f), so content bottomLeft is at x=25/y=25
    // These are used for the Close/OK/SwitchView buttons in the lower left/right corners:
    static constexpr float buttonsCircleSize = 70.0f;
    static constexpr float buttonsIconSize = 50.0f;
    static constexpr float buttonsOffsetFromEdge = 5.0f;
    static gdx::Color buttonsBackColor();

    // Icon view sizing
    static constexpr float iconViewIconSize = 50.0f; // Portrait lies and will be bigger than asked for (55f)
    static constexpr float iconViewCellSize = 60.0f; // Difference to the above is used for selection highlight
    static constexpr float iconViewSpacing = 5.0f;   // Extra spacing between icons
    static constexpr float iconViewPadTop = 18.0f;   // Align top row with nation icon in detail pane - empiric
    // Allow scrolling the bottom left icons out from under the close/toggle view buttons
    static constexpr float iconViewPadBottom =
        buttonsCircleSize + buttonsOffsetFromEdge - 25.0f + iconViewSpacing;
    static constexpr float iconViewPadHorz = iconViewSpacing / 2.0f; // a little empiric

    /** Callbacks invoked whenever this popup is shown/closed (mirroring `Popup`). */
    std::vector<std::function<void()>> showListeners;
    std::vector<std::function<void()>> closeListeners;

    NationPickerPopup(PlayerPickerTable& playerPicker,
                      models::metadata::Player& player,
                      bool noRandom);

    /** Direct constructor usable without a `PlayerPickerTable` hook (e.g. standalone/tests). */
    NationPickerPopup(
        IPreviousScreen& previousScreen,
        models::metadata::Player& player,
        bool noRandom,
        float civBlocksWidth,
        std::function<std::vector<models::ruleset::nation::Nation>(
            const std::optional<std::string>&)>
            availableCivsProvider = nullptr,
        std::function<void()> onUpdatePlayerPicker = nullptr);

    ~NationPickerPopup() override = default;

    static std::shared_ptr<NationPickerPopup> create(PlayerPickerTable& playerPicker,
                                                     models::metadata::Player& player,
                                                     bool noRandom);

    void open(bool force = false);
    virtual void close();

    bool isOpened() const noexcept { return opened_; }
    models::metadata::GameSettings::NationPickerListMode getListMode() const noexcept {
        return listMode_;
    }
    std::optional<std::string> getSelectedNationName() const;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct SelectInfo {
        models::ruleset::nation::Nation nation;
        float scrollY = 0.0f;
        std::shared_ptr<NationIconContainer> widget; // nullptr = unused in List mode
    };

    struct NationIterationElement {
        models::ruleset::nation::Nation nation;
        std::string translatedName;

        explicit NationIterationElement(models::ruleset::nation::Nation n);
    };

    class HighlightAction : public components::TemporalAction {
    public:
        explicit HighlightAction(const SelectInfo& selectInfo);

    protected:
        void begin() override;
        void update(float percent) override;
        void end() override;

    private:
        gdx::Color innerColor_;
        gdx::Color outerColor_;
        std::shared_ptr<NationIconContainer> widget_;
        gdx::Color tempColor_;
    };

    void initialize();
    void buildPopupShell();

    void toggleListMode(
        std::optional<models::metadata::GameSettings::NationPickerListMode> newMode = std::nullopt);
    static std::shared_ptr<gdx::Group> makeImageButton(const std::string& imagePath,
                                                       const gdx::Color& overColor);
    void addActionIcons();
    void returnSelected();
    void updateNationListTable();
    std::vector<NationIterationElement> getSortedNations() const;
    void onKeyPress(char key);
    void highlightNation(const std::shared_ptr<SelectInfo>& selectInfo);
    void show();

    static float computeFirstRowHeight(const gdx::Table& table);

    PlayerPickerTable* playerPicker_ = nullptr;
    IPreviousScreen* previousScreen_ = nullptr;
    models::ruleset::Ruleset* ruleset_ = nullptr;
    models::metadata::GameSettings* settings_ = nullptr;
    models::metadata::Player* player_ = nullptr;
    bool noRandom_ = false;
    std::function<std::vector<models::ruleset::nation::Nation>(
        const std::optional<std::string>&)>
        availableCivsProvider_;
    std::function<void()> onUpdatePlayerPicker_;

    gdx::Stage* stageToShowOn_ = nullptr;
    float maxPopupWidth_ = 0.0f;
    float maxPopupHeight_ = 0.0f;
    float partHeight_ = 0.0f;
    float civBlocksWidth_ = 0.0f;
    bool clickBehindToClose_ = true;
    bool opened_ = false;
    bool attachedToStage_ = false;

    std::shared_ptr<gdx::Table> innerTable_;
    std::shared_ptr<gdx::Table> nationListTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> nationListScroll_;
    std::shared_ptr<gdx::Table> nationDetailsTable_;
    std::shared_ptr<components::widgets::AutoScrollPane> nationDetailsScroll_;

    models::metadata::GameSettings::NationPickerListMode listMode_ =
        models::metadata::GameSettings::NationPickerListMode::List;
    std::shared_ptr<SelectInfo> selection_;
    std::unordered_map<char, std::vector<std::shared_ptr<SelectInfo>>> keySelectMap_;
    char lastKeyPressed_ = '\0';
    int keyRoundRobin_ = 0;
};

} // namespace unciv::ui::screens::newgamescreen
