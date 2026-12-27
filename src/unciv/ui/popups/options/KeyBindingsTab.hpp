#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/input/KeyboardBindings.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/components/widgets/KeyCapturingButton.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupTab.hpp"

#include <memory>
#include <string>

namespace unciv::ui::popups::options {

/**
 * The "Keys" (Key Bindings) tab inside [OptionsPopup], grouping all non-hidden
 * [KeyboardBinding] entries by category with live conflict detection.
 *
 * Mirrors `com.unciv.ui.popups.options.KeyBindingsTab` 1:1.
 */
class KeyBindingsTab : public OptionsPopupTab {
public:
    using BindingWidgetMap =
        gdx::OrderedMap<components::input::KeyboardBinding,
                        std::shared_ptr<components::widgets::KeyCapturingButton>>;
    using GroupedWidgetsMap =
        gdx::OrderedMap<components::input::KeyboardBindingCategory, BindingWidgetMap>;

    KeyBindingsTab(OptionsPopup& optionsPopup, float labelWidth);
    ~KeyBindingsTab() override = default;

    void save();

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    void deactivated(int index,
                     const std::string& caption,
                     components::widgets::TabbedPager& pager) override;

private:
    GroupedWidgetsMap& getGroupedWidgets();
    GroupedWidgetsMap createGroupedWidgets();
    void update();
    std::shared_ptr<components::widgets::ExpanderTab> getCategoryWidget(
        components::input::KeyboardBindingCategory category,
        const BindingWidgetMap& bindings);
    void onKeyHit();

    static components::widgets::KeyCapturingButton::KeyCharAndCode toWidgetKey(
        const components::input::KeyCharAndCode& key);
    static components::input::KeyCharAndCode toInputKey(
        const components::widgets::KeyCapturingButton::KeyCharAndCode& key);

    float labelWidth_ = 0.0f;
    components::input::KeyboardBindings keyBindings_;
    GroupedWidgetsMap groupedWidgets_;
    bool groupedWidgetsInitialized_ = false;
    std::shared_ptr<gdx::Table> disclaimer_;
};

} // namespace unciv::ui::popups::options
