#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ui/screens/modmanager/ModUIData.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::modmanager {

/**
 * A mod button on the Mod Manager Screen.
 *
 * Used both in the "installed" and the "online/downloadable" columns.
 * The "installed" version shows indicators for "Selected as permanent visual mod" and
 * "update available", as read from the [modInfo_] fields, but requires an [updateIndicators]
 * call when those change.
 *
 * Mirrors `com.unciv.ui.screens.modmanager.ModDecoratedButton` 1:1.
 */
class ModDecoratedButton : public gdx::Table {
public:
    explicit ModDecoratedButton(ModUIData modInfo);
    ~ModDecoratedButton() override = default;

    void updateIndicators();

    void setText(const std::string& text);
    void setColor(const gdx::Color& color);
    void setColor(float r, float g, float b, float a);
    gdx::Color& getColor();
    const gdx::Color& getColor() const;

    void updateUIData(ModUIData newModUIData);

    const ModUIData& getModInfo() const noexcept { return modInfo_; }
    const std::shared_ptr<gdx::TextButton>& getTextButton() const noexcept { return textButton_; }
    bool hasStateImages() const noexcept { return stateImages_ != nullptr; }

private:
    /**
     * Helper class keeping references to decoration images of installed mods to enable dynamic
     * visibility (refills this container selectively so aggregate height adapts and the set
     * centers vertically).
     */
    class ModStateImages : public gdx::Table {
    public:
        ModStateImages();
        ~ModStateImages() override = default;

        void update(const ModUIData& modInfo);
        float getMinWidth() const override { return 20.0f; }

    private:
        /** Image indicating enabled as permanent visual mod. */
        std::shared_ptr<gdx::Image> visualImage_;
        /** Image indicating online mod has been updated. */
        std::shared_ptr<gdx::Image> hasUpdateImage_;
    };

    ModUIData modInfo_;
    std::shared_ptr<ModStateImages> stateImages_;
    std::shared_ptr<gdx::TextButton> textButton_;
};

} // namespace unciv::ui::screens::modmanager
