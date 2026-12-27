#include "unciv/ui/screens/worldscreen/topbar/WorldScreenTopBarResources.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/MayaCalendar.hpp"
#include "unciv/ui/components/YearTextUtil.hpp"
#include "unciv/ui/components/extensions/FormattingExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewCategories.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"
#include "unciv/ui/screens/worldscreen/topbar/WorldScreenTopBar.hpp"

#include <cstddef>
#include <string>
#include <utility>

namespace unciv::ui::screens::worldscreen::topbar {

WorldScreenTopBarResources::WorldScreenTopBarResources(WorldScreenTopBar& topbar)
    : components::widgets::ScalingTableWrapper(),
      worldScreen(topbar.worldScreen),
      turnsLabel_(components::extensions::toLabel("Turns: 0/400")),
      resourcesWrapper_(std::make_shared<gdx::Table>()) {
    resourceActors_.reserve(12);

    defaults()
        .space(extraPadBetweenLabelAndResources)
        .pad(defaultPad, outerHorizontalPad, bottomPad, outerHorizontalPad);

    resourcesWrapper_->defaults().space(defaultPad);
    resourcesWrapper_->setTouchable(gdx::Touchable::enabled);

    components::input::onClick(*turnsLabel_, [this]() {
        auto openVictory = [this]() {
            if (UncivGame* game = WorldScreenTopBar::resolveGame(worldScreen)) {
                game->pushScreen([this]() {
                    return std::make_shared<victoryscreen::VictoryScreen>(worldScreen);
                });
            }
        };

        logic::civilization::Civilization* selectedCiv =
            WorldScreenTopBar::resolveSelectedCiv(worldScreen);
        if (selectedCiv != nullptr && selectedCiv->isLongCountDisplay()) {
            logic::GameInfo* gameInfo = selectedCiv->gameInfo != nullptr
                                            ? selectedCiv->gameInfo
                                            : WorldScreenTopBar::resolveGameInfo(worldScreen);
            const int year = gameInfo != nullptr ? gameInfo->getYear() : 0;
            // The turn label normally opens the Victory screen, so keep a way there from the popup
            if (basescreen::BaseScreen* baseScreen =
                    WorldScreenTopBar::resolveBaseScreen(worldScreen)) {
                components::MayaCalendar::openPopup(*baseScreen, *selectedCiv, year, openVictory);
            } else {
                openVictory();
            }
        } else {
            openVictory();
        }
    });

    components::input::onClick(*resourcesWrapper_, [this]() {
        WorldScreenTopBar::openEmpireOverview(
            worldScreen, overviewscreen::EmpireOverviewCategories::Resources);
    });

    if (logic::GameInfo* gameInfo = WorldScreenTopBar::resolveGameInfo(worldScreen)) {
        for (const auto& [resourceName, resource] : gameInfo->ruleset.tileResources) {
            (void)resourceName;
            if (resource.resourceType != models::ruleset::tile::ResourceType::Strategic ||
                resource.isCityWide()) {
                continue;
            }
            auto resourceImage = images::ImageGetter::getResourcePortrait(resource.name, iconSize);
            auto resourceLabel = components::extensions::toLabel("0");
            resourceActors_.push_back(
                ResourceActors{resource, std::move(resourceLabel), std::move(resourceImage)});
        }
    }

    add(turnsLabel_);

    // In case the icons are configured higher than a label, we add a dummy -
    // height will be measured once before it is updated.
    if (!resourceActors_.empty()) {
        resourcesWrapper_->add(resourceActors_[0].icon);
        add(resourcesWrapper_);
    }
}

void WorldScreenTopBarResources::update(logic::civilization::Civilization& civInfo) {
    resetScale();

    const int year = civInfo.gameInfo != nullptr ? civInfo.gameInfo->getYear() : 0;
    const int turns = civInfo.gameInfo != nullptr ? civInfo.gameInfo->turns : 0;
    const std::string yearText =
        components::YearTextUtil::toYearText(year, civInfo.isLongCountDisplay());
    // U+2004: Three-Per-Em Space
    constexpr const char* kThreePerEmSpace = "\xE2\x80\x84";
    turnsLabel_->setText(
        std::string(components::fonts::Fonts::turnStr) + kThreePerEmSpace +
        models::translations::tr(turns) + kThreePerEmSpace + "|" + kThreePerEmSpace + yearText);

    resourcesWrapper_->clearChildren();
    const gdx::OrderedMap<std::string, int> civResources = civInfo.getCivResourcesByName();
    const models::ruleset::tile::ResourceSupplyList& civResourceSupply =
        civInfo.getCivResourceSupply();

    for (std::size_t index = 0; index < resourceActors_.size(); ++index) {
        const ResourceActors& entry = resourceActors_[index];
        const models::ruleset::tile::TileResource& resource = entry.resource;

        if (resource.hasUnique(models::ruleset::unique::UniqueType::NotShownOnWorldScreen,
                               civInfo.state)) {
            continue;
        }

        const int amount = civResources.getOrDefault(resource.name, 0);

        // You cannot trade for resources you cannot process yourself yet
        if (!civInfo.canSeeResource(resource) && amount == 0) {
            continue;
        }

        resourcesWrapper_->add(entry.icon)
            .padLeft(index == 0 ? 0.0f : extraPadBetweenResources);

        if (!resource.isStockpiled()) {
            entry.label->setText(models::translations::tr(amount));
        } else {
            int perTurn = 0;
            for (const auto& supply : civResourceSupply) {
                if (supply.resource == resource) {
                    perTurn = supply.amount;
                    break;
                }
            }
            if (perTurn == 0) {
                entry.label->setText(models::translations::tr(amount));
            } else {
                entry.label->setText(
                    models::translations::tr(amount) + " (" +
                    components::extensions::toStringSigned(perTurn) + ")");
            }
        }
        // Digits do not have descenders, so push them down a little
        resourcesWrapper_->add(entry.label).padTop(resourceAmountDescentTweak);
    }

    const float stageW = WorldScreenTopBar::resolveStageWidth(worldScreen, getStage());
    if (stageW > 0.0f) {
        scaleToWidth(stageW);
    }
}

} // namespace unciv::ui::screens::worldscreen::topbar
