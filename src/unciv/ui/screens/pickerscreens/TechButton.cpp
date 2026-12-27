#include "unciv/ui/screens/pickerscreens/TechButton.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>

namespace unciv::ui::screens::pickerscreens {

namespace {

class DrawPassThroughImage : public gdx::Image {
public:
    using gdx::Image::Image;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override {
        gdx::Image::draw(batch, parentAlpha);
    }
};

class DrawPassThroughTable : public gdx::Table {
public:
    using gdx::Table::Table;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override {
        gdx::Table::draw(batch, parentAlpha);
    }
};

} // namespace

TechButton::TechButton(
    const std::string& techName,
    logic::civilization::managers::TechManager& techManager,
    bool isWorldScreen,
    const objectdescriptions::TechnologyDescriptions::TechIconsIndex* techIconsIndex)
    : gdx::Table(),
      text(components::extensions::toLabel("")),
      turns(components::extensions::toLabel("")),
      techManager_(techManager),
      techIconsIndex_(techIconsIndex) {
    text->setWrap(false);
    components::extensions::setFontSize(*text, 14);
    text->setAlignment(gdx::Align::left);
    text->setEllipsis(true);

    components::extensions::setFontSize(*turns, 14);
    turns->setAlignment(gdx::Align::right);

    setTouchable(gdx::Touchable::enabled);

    const std::string path = "TechPickerScreen/TechButton";
    const std::string defaultShape =
        basescreen::BaseScreen::skinStrings.roundedEdgeRectangleMidShape;
    backgroundImage_ = std::make_shared<DrawPassThroughImage>(
        basescreen::BaseScreen::skinStrings.getUiBackground(path, defaultShape));
    setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        path, defaultShape, components::extensions::darken(gdx::Color::WHITE, 0.3f)));

    addActor(backgroundImage_);

    pad(5.0f, 5.0f, 5.0f, 0.0f);

    add(images::ImageGetter::getTechIconPortrait(techName, 46.0f))
        .padRight(5.0f)
        .padLeft(2.0f)
        .left();

    if (isWorldScreen) {
        const int techCost = techManager_.costOfTech(techName);
        const int remainingTech = techManager_.remainingScienceToTech(techName);
        const float techThisTurn =
            techManager_.civInfo != nullptr ? techManager_.civInfo->stats.statsForNextTurn.science
                                            : 0.0f;

        const float denom = static_cast<float>(techCost);
        const float percentComplete =
            denom != 0.0f ? static_cast<float>(techCost - remainingTech) / denom : 0.0f;
        const float percentWillBeComplete =
            denom != 0.0f
                ? (static_cast<float>(techCost) - (static_cast<float>(remainingTech) - techThisTurn)) /
                      denom
                : 0.0f;

        auto progressBar = std::make_shared<images::ImageGetter::ProgressBar>(2.0f, 48.0f, true);
        progressBar->setBackground(gdx::Color::WHITE)
            .setSemiProgress(components::extensions::brighten(gdx::Color::BLUE.cpy(), 0.3f),
                             percentWillBeComplete)
            .setProgress(components::extensions::darken(gdx::Color::BLUE.cpy(), 0.5f),
                         percentComplete);
        add(components::extensions::addBorder(progressBar, 1.0f, gdx::Color::GRAY.cpy()))
            .padLeft(0.0f)
            .padRight(5.0f);
    }

    auto rightSide = std::make_shared<DrawPassThroughTable>();

    rightSide->add(text).width(140.0f).top().left().padRight(15.0f);
    rightSide->add(turns).width(40.0f).top().left().padRight(10.0f).row();

    addTechEnabledIcons(techName, *rightSide);

    components::extensions::centerY(*rightSide, *this);
    add(rightSide).expandX().left();

    // Render both Skin images adjacently to reduce a texture swap between them
    rightSide->toBack();
    backgroundImage_->toBack();
    pack();

    backgroundImage_->setSize(getWidth() - 3.0f, getHeight() - 3.0f);
    components::extensions::center(*backgroundImage_, *this);

    pack();
}

void TechButton::setButtonColor(const gdx::Color& color) {
    backgroundImage_->setColor(color);
    pack();
}

void TechButton::addTechEnabledIcons(const std::string& techName, gdx::Table& rightSide) {
    auto techEnabledIcons = std::make_shared<DrawPassThroughTable>();
    techEnabledIcons->align(gdx::Align::left);

    gdx::Color outlineTint = images::ImageGetter::charcoal().cpy();
    outlineTint.a = 0.7f;
    techEnabledIcons->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "TechPickerScreen/TechButtonIconsOutline",
        basescreen::BaseScreen::skinStrings.roundedEdgeRectangleSmallShape,
        outlineTint));
    techEnabledIcons->pad(2.0f, 10.0f, 2.0f, 0.0f);
    techEnabledIcons->defaults().padRight(5.0f);

    if (techManager_.civInfo == nullptr || techManager_.civInfo->gameInfo == nullptr) {
        throw std::logic_error("TechButton requires techManager.civInfo and gameInfo");
    }
    auto& civ = *techManager_.civInfo;
    const auto* techPtr = civ.gameInfo->ruleset.technologies.getPtr(techName);
    if (techPtr == nullptr || !(*techPtr)) {
        throw std::out_of_range(std::string("TechButton: unknown technology '") + techName + "'");
    }

    const auto enabledIcons = objectdescriptions::TechnologyDescriptions::getTechEnabledIcons(
        **techPtr, civ, 30.0f, techIconsIndex_);
    const std::size_t iconLimit = (std::min)(enabledIcons.size(), static_cast<std::size_t>(5));
    for (std::size_t i = 0; i < iconLimit; ++i) {
        techEnabledIcons->add(enabledIcons[i]);
    }

    rightSide.add(techEnabledIcons)
        .colspan(2)
        .minWidth(195.0f)
        .width(195.0f)
        .maxWidth(195.0f)
        .expandX()
        .left()
        .row();

    // First thing in the table to render so the 2 skin textures are rendered back to back
    techEnabledIcons->toBack();
}

void TechButton::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    gdx::Table::draw(batch, parentAlpha);
}

} // namespace unciv::ui::screens::pickerscreens
