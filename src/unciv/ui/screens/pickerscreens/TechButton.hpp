#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/ui/objectdescriptions/TechnologyDescriptions.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::pickerscreens {

/**
 * Interactive technology card widget used both on the WorldScreen current-tech display
 * (with vertical science progress bar) and inside `TechPickerScreen`.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.TechButton : Table` 1:1.
 */
class TechButton : public gdx::Table {
public:
    std::shared_ptr<gdx::Label> text;
    std::shared_ptr<gdx::Label> turns;

    TechButton(const std::string& techName,
               logic::civilization::managers::TechManager& techManager,
               bool isWorldScreen = true,
               const objectdescriptions::TechnologyDescriptions::TechIconsIndex* techIconsIndex =
                   nullptr);

    ~TechButton() override = default;

    void setButtonColor(const gdx::Color& color);

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

private:
    void addTechEnabledIcons(const std::string& techName, gdx::Table& rightSide);

    logic::civilization::managers::TechManager& techManager_;
    const objectdescriptions::TechnologyDescriptions::TechIconsIndex* techIconsIndex_ = nullptr;
    std::shared_ptr<gdx::Image> backgroundImage_; // Table.background is the border
};

} // namespace unciv::ui::screens::pickerscreens
