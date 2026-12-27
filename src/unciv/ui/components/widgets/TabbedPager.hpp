#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/KeyCapturingButton.hpp"

#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace unciv::ui::components::widgets {

/**
 * Shortcut key type accepted by `TabbedPager::addPage`.
 *
 * Upstream Kotlin types this parameter as `KeyCharAndCode`, so the shared key value type is
 * aliased here and exposed both as `KeySpec` (namespace scope) and as `TabbedPager::KeySpec`.
 */
using KeySpec = input::KeyCharAndCode;

/**
 * Tabs widget where pages are switched by selecting scrollable header buttons,
 * preserving scroll positions per page, supporting optional horizontally-synced
 * fixed header content, dynamic page add/remove/replace, and password-gated secret pages.
 *
 * Mirrors `com.unciv.ui.components.widgets.TabbedPager` 1:1.
 */
class TabbedPager : public gdx::Table {
public:
    /** Shortcut key type used by `addPage`, also reachable as `TabbedPager::KeySpec`. */
    using KeySpec = ::unciv::ui::components::widgets::KeySpec;

    /**
     * Optional interface implemented by page content actors to receive activation/deactivation
     * notifications and provide optional horizontally-synced fixed content.
     */
    class IPageExtensions {
    public:
        virtual ~IPageExtensions() = default;
        virtual void activated(int index, const std::string& caption, TabbedPager& pager) = 0;
        virtual void deactivated(int index, const std::string& caption, TabbedPager& pager) {
            (void)index;
            (void)caption;
            (void)pager;
        }
        virtual std::shared_ptr<gdx::Actor> getFixedContent() { return nullptr; }
    };

    /**
     * ScrollPane subclass supporting bidirectional horizontal scroll synchronization
     * across linked scroll panes (fixed content <-> main content).
     */
    class LinkedScrollPane : public AutoScrollPane {
    public:
        std::set<LinkedScrollPane*> linkedScrolls;
        bool enableSync = true;

        LinkedScrollPane(bool horizontalOnly,
                         std::shared_ptr<gdx::Actor> widget = nullptr,
                         LinkedScrollPane* linkTo = nullptr);
        ~LinkedScrollPane() override = default;

        void sync(bool updateVisual = true);
        void act(float delta) override;

        bool isFlinging() const noexcept { return flinging_; }
        void setFlinging(bool flinging) noexcept { flinging_ = flinging; }

        void setScrollbarsOnTop(bool onTop) noexcept { scrollbarsOnTop_ = onTop; }
        bool getScrollbarsOnTop() const noexcept { return scrollbarsOnTop_; }
        void setupFadeScrollBars(float fadeAlphaSeconds, float fadeDelaySeconds) noexcept {
            fadeAlphaSeconds_ = fadeAlphaSeconds;
            fadeDelaySeconds_ = fadeDelaySeconds;
        }

        /** Scrolls `scrollX` and propagates sync to linked scroll panes. */
        void setScrollXSynced(float px, bool updateVisual = true);

    private:
        class SyncedScrollListener;
        class LinkedCaptureListener;

        bool flinging_ = false;
        bool scrollbarsOnTop_ = false;
        float fadeAlphaSeconds_ = 0.0f;
        float fadeDelaySeconds_ = 0.0f;
    };

    /**
     * Runtime hooks decoupling `TabbedPager` from `BaseScreen`, `IconTextButton`,
     * `UncivTooltip`, `ActivationExtensions`, and `Popup`.
     */
    struct RuntimeHooks {
        /** Mirrors `BaseScreen.skin`. */
        std::function<const gdx::Skin*()> getSkin;
        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;
        /** Mirrors `screen.stage` size query (`width, height`). */
        std::function<std::pair<float, float>(const screens::basescreen::BaseScreen& screen)>
            getScreenStageSize;
        /** Mirrors `IconTextButton(caption, icon, fontSize, fontColor)` creation. */
        std::function<std::shared_ptr<gdx::Button>(const std::string& caption,
                                                   std::shared_ptr<gdx::Actor> icon,
                                                   float iconSize,
                                                   int fontSize,
                                                   const gdx::Color& fontColor,
                                                   float headerPadding)>
            createHeaderButton;
        /** Mirrors `button.onActivation(action)`. */
        std::function<void(gdx::Actor& button, std::function<void()> action)> bindActivation;
        /** Mirrors `button.keyShortcuts.add(key)` + `button.addTooltip(key, tooltipSize)`. */
        std::function<void(gdx::Actor& button, const KeySpec& shortcutKey, float tooltipSize)>
            bindShortcutAndTooltip;
        /** Mirrors opening `PassPopup` for `askForPassword(secretHashCode)`. */
        std::function<void(screens::basescreen::BaseScreen& screen,
                           std::int32_t secretHashCode,
                           std::function<void()> unlockAction,
                           std::function<void()> lockAction)>
            openPasswordPopup;
    };

    using SelectionCallback =
        std::function<void(int index, const std::string& caption, TabbedPager& pager)>;

    std::shared_ptr<LinkedScrollPane> headerScroll;

    TabbedPager(float minimumWidth = 0.0f,
                float maximumWidth = std::numeric_limits<float>::max(),
                float minimumHeight = 0.0f,
                float maximumHeight = std::numeric_limits<float>::max(),
                int headerFontSize = Constants::defaultFontSize,
                const gdx::Color& headerFontColor = gdx::Color::WHITE,
                const gdx::Color& highlightColor = gdx::Color::BLUE,
                std::optional<gdx::Color> backgroundColor = std::nullopt,
                float headerPadding = 10.0f,
                const gdx::Color& separatorColor = gdx::Color::CLEAR,
                screens::basescreen::BaseScreen* shortcutScreen = nullptr,
                int capacity = 4);
    ~TabbedPager() override = default;

    // Widget dynamic sizing interface
    float getPrefWidth() const override { return dimW_.pref; }
    void setPrefWidth(float width);
    float getPrefHeight() const override { return dimH_.pref + headerHeight_; }
    void setPrefHeight(float height);
    float getMinWidth() const override { return dimW_.min; }
    virtual float getMaxWidth() const { return dimW_.max; }
    float getMinHeight() const override { return headerHeight_; }
    virtual float getMaxHeight() const { return dimH_.max + headerHeight_; }

    // Page API
    int getActivePage() const noexcept { return activePage_; }
    int pageCount() const noexcept { return static_cast<int>(pages_.size()); }
    int getPageIndex(const std::string& caption) const;

    bool selectPage(int index, bool centerButton = true);
    bool selectPage(const std::string& caption, bool centerButton = true);

    bool setPageDisabled(int index, bool disabled);
    bool setPageDisabled(const std::string& caption, bool disabled);

    std::shared_ptr<gdx::Button> getPageButton(int index) const;

    float getPageScrollY(int index) const;
    void setPageScrollY(int index, float scrollY, bool animation = false);
    void pageScrollTo(const gdx::Actor& actor, bool animation = false);

    /** Disables/enables built-in content ScrollPane including listener preservation. */
    void setScrollDisabled(bool disabled);

    bool removePage(int index);
    bool removePage(const std::string& caption);

    void replacePage(int index, std::shared_ptr<gdx::Actor> content);
    void replacePage(const std::string& caption, std::shared_ptr<gdx::Actor> content);

    int addPage(const std::string& caption,
                std::shared_ptr<gdx::Actor> content = nullptr,
                std::shared_ptr<gdx::Actor> icon = nullptr,
                float iconSize = 0.0f,
                int insertBefore = -1,
                bool secret = false,
                bool disabled = false,
                KeySpec shortcutKey = KeySpec::UNKNOWN,
                int scrollAlign = gdx::Align::top,
                bool syncScroll = true);

    /** Activates deferred secret pages by prompting for a password matching Java `String.hashCode()`. */
    void askForPassword(std::int32_t secretHashCode = 0);

    float getHeaderPrefWidth() const;

    void decorateHeader(std::shared_ptr<gdx::Actor> actor,
                        bool leftSide = false,
                        bool fixed = true);

    void onSelection(SelectionCallback action);

    /** Java-compatible UTF-16 `String.hashCode()` used for password hash matching. */
    static std::int32_t javaStringHashCode(const std::string& text) noexcept;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    float headerHeight_ = 0.0f;

private:
    struct DimensionMeasurement {
        float min = 0.0f;
        float pref = 0.0f;
        float max = 0.0f;
        float limit = std::numeric_limits<float>::max();
        bool growMax = true;

        DimensionMeasurement() = default;
        explicit DimensionMeasurement(float lim) : limit(lim), growMax(true) {}
        DimensionMeasurement(float minV, float prefV, float maxV, float lim, bool grow)
            : min(minV), pref(prefV), max(maxV), limit(lim), growMax(grow) {}

        static DimensionMeasurement from(float minV, float maxV, float lim);
        bool measure(float newMin, float newPref, float newMax);
        bool measureWidth(gdx::WidgetGroup* group);
        bool measureHeight(gdx::WidgetGroup* group);
        void combine(const DimensionMeasurement& top, const DimensionMeasurement& bottom);
    };

    struct PageState {
        std::string caption;
        std::shared_ptr<gdx::Actor> content;
        std::shared_ptr<gdx::Actor> fixedContent;
        bool disabled = false;
        KeySpec shortcutKey = KeySpec::UNKNOWN;
        int scrollAlign = gdx::Align::top;
        bool syncScroll = true;
        float fixedHeight = 0.0f;
        float scrollX = 0.0f;
        float scrollY = 0.0f;
        std::shared_ptr<gdx::Button> button;
        float buttonX = 0.0f;
        float buttonW = 0.0f;

        std::string toString() const;
    };

    int getPageIndex(const PageState* page) const;
    bool selectPageByState(const PageState* page);
    void measureContent(PageState& page);
    int addAndShowPage(std::shared_ptr<PageState> page, int insertBefore);
    gdx::Cell& insertHeaderCellAt(int insertBefore);
    void addDeferredSecrets();
    void rebuildHeaderCellsAfterRemoval(const std::shared_ptr<gdx::Button>& removedButton);

    static const gdx::Skin& activeSkin();
    static const models::skins::SkinStrings& activeSkinStrings();
    static gdx::Color darkenColor(const gdx::Color& base, float t);
    static std::shared_ptr<gdx::Button> buildHeaderButton(
        const std::string& caption,
        std::shared_ptr<gdx::Actor> icon,
        float iconSize,
        int fontSize,
        const gdx::Color& fontColor,
        float headerPadding);

    int headerFontSize_ = Constants::defaultFontSize;
    gdx::Color headerFontColor_ = gdx::Color::WHITE;
    gdx::Color highlightColor_ = gdx::Color::BLUE;
    float headerPadding_ = 10.0f;
    screens::basescreen::BaseScreen* shortcutScreen_ = nullptr;

    DimensionMeasurement dimW_;
    DimensionMeasurement dimH_;

    std::vector<std::shared_ptr<PageState>> pages_;
    int activePage_ = -1;

    std::shared_ptr<gdx::Table> header_;
    gdx::Cell* headerDecorationRightCell_ = nullptr;

    std::shared_ptr<LinkedScrollPane> fixedContentScroll_;
    gdx::Cell* fixedContentScrollCell_ = nullptr;
    std::shared_ptr<LinkedScrollPane> contentScroll_;
    std::vector<std::shared_ptr<gdx::EventListener>> savedScrollListeners_;

    std::deque<std::shared_ptr<PageState>> deferredSecretPages_;
    bool askPasswordLock_ = false;
    SelectionCallback onSelectionCallback_;
};

} // namespace unciv::ui::components::widgets
