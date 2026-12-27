#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/skins/SkinStrings.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

namespace unciv::ui::components::widgets {

/**
 * A widget with a header that when clicked shows/hides a sub-Table.
 *
 * Mirrors `com.unciv.ui.components.widgets.ExpanderTab` 1:1.
 */
class ExpanderTab : public gdx::Table {
public:
    /**
     * Runtime callbacks decoupling `ExpanderTab` from higher-layer `BaseScreen`,
     * `ImageGetter`, `Scene2dExtensions`, and `ui::components::input` helpers.
     * Built-in native fallbacks allow full standalone operation.
     */
    struct RuntimeHooks {
        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Mirrors `ImageGetter.getImage(path)`. */
        std::function<std::shared_ptr<gdx::Image>(const std::string& path)> getImage;

        /** Mirrors `text.toLabel(fontSize = fontSize, hideIcons = hideIcons)`. */
        std::function<std::shared_ptr<gdx::Label>(const std::string& text,
                                                  int fontSize,
                                                  bool hideIcons)>
            createLabel;

        /** Mirrors `actor.onActivation { action() }`. */
        std::function<void(gdx::Actor& actor, std::function<void()> action)> bindOnActivation;

        /** Mirrors `actor.clearActivationActions(ActivationTypes.Tap)`. */
        std::function<void(gdx::Actor& actor)> clearTapActivationActions;

        /** Mirrors `actor.keyShortcuts.add(toggleKeyName)` (binding name, empty or "None" ignored). */
        std::function<void(gdx::Actor& actor, const std::string& bindingName)> addToggleKeyShortcut;
    };

    /**
     * Named parameter bundle matching Kotlin's `ExpanderTab(...)` constructor parameters.
     */
    struct Config {
        std::string title;
        int fontSize = Constants::headingFontSize;
        std::shared_ptr<gdx::Actor> icon = nullptr;
        bool startsOutOpened = true;
        float defaultPad = 10.0f;
        std::optional<float> topPad = std::nullopt; // Defaults to defaultPad when unset
        float headerPad = 10.0f;
        float expanderWidth = 0.0f;
        float expanderHeight = 0.0f;
        std::optional<std::string> persistenceID = std::nullopt;
        std::string toggleKeyName = "None"; // Mirrors KeyboardBinding.None
        std::function<void()> onChange = nullptr;
        std::function<void(gdx::Table&)> initContent = nullptr;
    };

    /**
     * Header table subclass invoking `ExpanderTab::positionToggleHitArea()` on size change.
     */
    class HeaderTable : public gdx::Table {
    public:
        explicit HeaderTable(ExpanderTab& owner) : owner_(owner) {}

        void setWidth(float w) override;
        void setHeight(float h) override;
        void setSize(float w, float h) override;
        void setBounds(float x, float y, float w, float h) override;

        /** Mirrors LibGDX `Actor.sizeChanged()` hook. */
        void sizeChanged();

    private:
        ExpanderTab& owner_;
    };

    /**
     * Circular invisible hit area mirroring `com.unciv.ui.components.input.ClickableCircle`
     * used when `toggleOnIconOnly()` is enabled.
     */
    class ToggleClickableCircle : public gdx::Group {
    public:
        explicit ToggleClickableCircle(float size);

        void setWidth(float w) override;
        void setHeight(float h) override;
        void setSize(float w, float h) override;
        void setBounds(float x, float y, float w, float h) override;

        gdx::Actor* hit(float x, float y, bool touchable) override;
        void draw(gdx::SpriteBatch& batch, float parentAlpha) override {
            (void)batch;
            (void)parentAlpha;
        }

    private:
        void updateMetrics();

        gdx::Vector2 center_;
        float maxDst2_ = 0.0f;
    };

    static constexpr float kArrowSize = 18.0f;
    static constexpr const char* kArrowImage = "OtherIcons/BackArrow";
    static constexpr float kAnimationDuration = 0.2f;

    /** Returns `Color(1f, 0.96f, 0.75f, 1f)` matching `ExpanderTab.arrowColor`. */
    static const gdx::Color& arrowColor();

    /** Mirrors `ExpanderTab.wasOpen(persistenceID)`. */
    static std::optional<bool> wasOpen(const std::string& persistenceID);

    /** Clears persisted open/closed states (useful for tests or app reset). */
    static void clearPersistedStates();

    std::string title;

    /** Header with label, `headerContent` and icon, touchable to show/hide. */
    std::shared_ptr<HeaderTable> header;

    /** Additional elements can be added to the ExpanderTab's header using this container. */
    std::shared_ptr<gdx::Table> headerContent;

    /** Arrow icon displayed in the header. */
    std::shared_ptr<gdx::Image> headerIcon;

    /** The container where the client should add the content to toggle. */
    std::shared_ptr<gdx::Table> innerTable;

    explicit ExpanderTab(Config config);

    ExpanderTab(std::string title,
                int fontSize = Constants::headingFontSize,
                std::shared_ptr<gdx::Actor> icon = nullptr,
                bool startsOutOpened = true,
                float defaultPad = 10.0f,
                std::optional<float> topPad = std::nullopt,
                float headerPad = 10.0f,
                float expanderWidth = 0.0f,
                float expanderHeight = 0.0f,
                std::optional<std::string> persistenceID = std::nullopt,
                std::string toggleKeyName = "None",
                std::function<void()> onChange = nullptr,
                std::function<void(gdx::Table&)> initContent = nullptr);

    ~ExpanderTab() override = default;

    /** Indicates whether the contents are currently shown; changing this animates the widget. */
    bool isOpen() const noexcept { return isOpen_; }
    void setOpen(bool value);

    bool isHeaderIconVisible() const;
    void setHeaderIconVisible(bool visible);

    /** Toggle `isOpen`, animated, and try to auto-scroll the header into view inside any ScrollPane. */
    void toggle();

    /** Change header label text after initialization (does not auto-translate). */
    void setText(const std::string& text);

    /**
     * Stop opening/closing by clicking anywhere in the header; instead use a circular hit area
     * around the arrow. Calling this more than once throws `std::logic_error`.
     */
    void toggleOnIconOnly();

    /** Resets fixed sizes on the first two header cells and centers them. */
    void setDynamicHeaderSize();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    class ArrowFloatAction;

    void update(bool noAnimation = false);
    bool testForBorderedTable() const;
    void tryAutoScroll(gdx::ScrollPane& scrollPane);
    void positionToggleHitArea();

    static gdx::Cell& resetFixedSize(gdx::Cell& cell);
    static const models::skins::SkinStrings& resolveSkinStrings();
    static std::shared_ptr<gdx::Image> resolveImage(const std::string& path);
    static std::shared_ptr<gdx::Label> resolveLabel(const std::string& text,
                                                    int fontSize,
                                                    bool hideIcons);

    std::optional<std::string> persistenceID_;
    std::function<void()> onChange_;
    std::shared_ptr<ToggleClickableCircle> toggleHitArea_;
    std::shared_ptr<gdx::Label> headerLabel_;
    std::shared_ptr<gdx::Table> contentWrapper_;
    std::shared_ptr<gdx::EventListener> fallbackHeaderClickListener_;
    bool isOpen_ = true;
};

} // namespace unciv::ui::components::widgets
