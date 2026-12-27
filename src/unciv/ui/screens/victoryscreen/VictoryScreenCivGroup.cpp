#include "unciv/ui/screens/victoryscreen/VictoryScreenCivGroup.hpp"

#include "unciv/Constants.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

namespace unciv::ui::screens::victoryscreen {

VictoryScreenCivGroup::VictoryScreenCivGroup(
    const CivWithStat& civEntry,
    logic::civilization::Civilization& currentPlayer,
    DefeatedPlayerStyle defeatedPlayerStyle)
    : VictoryScreenCivGroup(
          *civEntry.civ,
          ": ",
          civEntry.civ->isDefeated() ? std::string() : std::to_string(civEntry.value),
          currentPlayer,
          defeatedPlayerStyle) {}

VictoryScreenCivGroup::VictoryScreenCivGroup(
    logic::civilization::Civilization& civ,
    const std::string& additionalInfo,
    logic::civilization::Civilization& currentPlayer,
    DefeatedPlayerStyle defeatedPlayerStyle)
    : VictoryScreenCivGroup(
          civ,
          "\n",
          models::translations::tr(additionalInfo),
          currentPlayer,
          defeatedPlayerStyle) {}

VictoryScreenCivGroup::VictoryScreenCivGroup(
    logic::civilization::Civilization& civ,
    const std::string& separator,
    const std::string& additionalInfo,
    logic::civilization::Civilization& currentPlayer,
    DefeatedPlayerStyle defeatedPlayerStyle) {
    const std::string labelText =
        (currentPlayer.knows(civ) || &currentPlayer == &civ ||
         civ.isDefeated() || currentPlayer.isDefeated())
            ? (additionalInfo.empty()
                   ? civ.civName
                   : "{" + civ.civName + "}" + separator + "{" + additionalInfo + "}")
            : std::string(Constants::unknownNationName);

    const CivImageAndColors civInfo =
        getCivImageAndColors(civ, currentPlayer, defeatedPlayerStyle);
    if (civInfo.image) {
        add(civInfo.image).size(30.0f);
    }
    const gdx::Color backgroundColor = civInfo.backgroundColor;
    const gdx::Color labelColor = civInfo.labelColor;

    setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "VictoryScreen/CivGroup",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        backgroundColor));
    auto label = components::extensions::toLabel(
        labelText, labelColor, Constants::defaultFontSize, gdx::Align::left, /*hideIcons=*/true);
    label->setAlignment(gdx::Align::center);

    add(label).padLeft(10.0f);
}

CivImageAndColors VictoryScreenCivGroup::getCivImageAndColors(
    logic::civilization::Civilization& civ,
    logic::civilization::Civilization& currentPlayer,
    DefeatedPlayerStyle defeatedPlayerStyle) {
    if (civ.isDefeated() && defeatedPlayerStyle == DefeatedPlayerStyle::GREYED_OUT) {
        auto icon = images::ImageGetter::getImage("OtherIcons/DisbandUnit");
        icon->setSize(30.0f, 30.0f);
        return CivImageAndColors{
            std::static_pointer_cast<gdx::Actor>(icon),
            gdx::Color::LIGHT_GRAY,
            images::ImageGetter::CHARCOAL};
    }
    if (currentPlayer.isSpectator
        || (civ.isDefeated() && defeatedPlayerStyle == DefeatedPlayerStyle::REGULAR)
        || &currentPlayer == &civ
        || currentPlayer.knows(civ)
        || currentPlayer.isDefeated()
        || currentPlayer.victoryManager.hasWon()) {
        return CivImageAndColors{
            std::static_pointer_cast<gdx::Actor>(
                images::ImageGetter::getNationPortrait(civ.nation(), 30.0f)),
            civ.nation().getOuterColor().cpy(),
            civ.nation().getInnerColor().cpy()};
    }
    return CivImageAndColors{
        std::static_pointer_cast<gdx::Actor>(
            images::ImageGetter::getRandomNationPortrait(30.0f)),
        gdx::Color::LIGHT_GRAY,
        images::ImageGetter::CHARCOAL};
}

} // namespace unciv::ui::screens::victoryscreen
