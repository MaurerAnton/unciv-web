#include "unciv/ui/screens/cityscreen/CityReligionInfoTable.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/cityscreen/CityScreen.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace unciv::ui::screens::cityscreen {

CityReligionInfoTable::CityReligionInfoTable(view::ForeignCityView cityView, bool showMajority)
    : gdx::Table(),
      cityView_(std::move(cityView)) {
    const gdx::Color gridColor = gdx::Color::DARK_GRAY;
    const auto followers = cityView_.getNumberOfFollowers();
    const auto futurePressures = cityView_.getPressuresFromSurroundingCities();

    if (showMajority) {
        const models::Religion* majorityReligion = cityView_.getMajorityReligion();
        const auto [iconName, label] = getIconAndLabel(majorityReligion);
        const std::optional<std::string> majorityName =
            majorityReligion != nullptr ? std::optional<std::string>(majorityReligion->name)
                                        : std::nullopt;
        add(linkedReligionIcon(iconName, majorityName)).pad(5.0f);
        add(); // skip vertical separator
        add(components::extensions::toLabel("Majority Religion: [" + label + "]"))
            .colspan(3)
            .center()
            .row();
    }

    const auto& holyCityOf = cityView_.getReligionThisIsTheHolyCityOf();
    if (holyCityOf.has_value()) {
        const auto [iconName, label] = getIconAndLabel(holyCityOf);
        add(linkedReligionIcon(iconName, holyCityOf)).pad(5.0f);
        add();
        if (!cityView_.isBlockedHolyCity()) {
            add(components::extensions::toLabel("Holy City of: [" + label + "]"))
                .colspan(3)
                .center()
                .row();
        } else {
            add(components::extensions::toLabel("Former Holy City of: [" + label + "]"))
                .colspan(3)
                .center()
                .row();
        }
    }

    if (!followers.empty()) {
        add().pad(5.0f); // column for icon
        components::extensions::addSeparatorVertical(*this, gridColor);
        add(components::extensions::toLabel("Followers")).pad(5.0f);
        components::extensions::addSeparatorVertical(*this, gridColor);
        add(components::extensions::toLabel("Pressure")).pad(5.0f).row();
        components::extensions::addSeparator(*this, gridColor);

        std::vector<std::pair<std::string, int>> sortedFollowers;
        sortedFollowers.reserve(followers.size());
        for (const auto& entry : followers) {
            sortedFollowers.emplace_back(entry.first, entry.second);
        }
        std::stable_sort(
            sortedFollowers.begin(),
            sortedFollowers.end(),
            [](const auto& lhs, const auto& rhs) { return lhs.second > rhs.second; });

        for (const auto& [religion, followerCount] : sortedFollowers) {
            const models::Religion* religionObj = cityView_.getReligion(religion);
            const std::string iconName =
                religionObj != nullptr ? religionObj->getIconName() : std::string("Religion");
            add(linkedReligionIcon(iconName, religion)).pad(5.0f);
            components::extensions::addSeparatorVertical(*this, gridColor);
            add(components::extensions::toLabel(followerCount)).pad(5.0f);
            components::extensions::addSeparatorVertical(*this, gridColor);
            if (const int* pressurePtr = futurePressures.getPtr(religion)) {
                add(components::extensions::toLabel(
                        "+ [" + std::to_string(*pressurePtr) + "] pressure"))
                    .pad(5.0f);
            } else {
                add();
            }
            row();
        }
    }
}

std::pair<std::string, std::string> CityReligionInfoTable::getIconAndLabel(
    const std::optional<std::string>& religionName) const {
    return getIconAndLabel(cityView_.getReligion(religionName));
}

std::pair<std::string, std::string> CityReligionInfoTable::getIconAndLabel(
    const models::Religion* religion) const {
    if (religion == nullptr) {
        return {"Religion", "None"};
    }
    return {religion->getIconName(), religion->getReligionDisplayName()};
}

std::shared_ptr<images::Portrait> CityReligionInfoTable::linkedReligionIcon(
    const std::string& iconName,
    const std::optional<std::string>& religion) const {
    auto icon = images::ImageGetter::getReligionPortrait(iconName, 30.0f);
    if (!religion.has_value()) {
        return icon;
    }

    const std::string religionName = *religion;
    if (religionName == iconName) {
        components::input::onClick(*icon, [religionName]() {
            if (GUI::isWorldLoaded()) {
                CityScreen::openWorldScreenEmpireOverview(
                    GUI::getWorldScreen(),
                    models::metadata::OverviewCategory::Religion,
                    religionName);
            }
        });
    } else {
        // This is used only for Pantheons
        components::input::onClick(*icon, [religionName]() {
            GUI::openCivilopedia("Belief/" + religionName);
        });
    }
    return icon;
}

std::shared_ptr<components::widgets::ExpanderTab> CityReligionInfoTable::asExpander(
    std::function<void()> onChange) {
    const auto [icon, label] = getIconAndLabel(cityView_.getMajorityReligion());
    components::widgets::ExpanderTab::Config config;
    config.title = "Majority Religion: [" + label + "]";
    config.fontSize = Constants::defaultFontSize;
    config.icon = images::ImageGetter::getReligionPortrait(icon, 30.0f);
    config.defaultPad = 0.0f;
    config.persistenceID = std::string("CityStatsTable.Religion");
    config.startsOutOpened = false;
    config.toggleKeyName = components::input::KeyboardBindingUtil::name(
        components::input::KeyboardBinding::ReligionDetail);
    config.onChange = std::move(onChange);
    config.initContent = [this](gdx::Table& content) {
        defaults().center().pad(5.0f);
        auto self = weak_from_this().lock();
        if (!self) {
            self = std::shared_ptr<gdx::Actor>(std::shared_ptr<void>{}, this);
        }
        content.add(self);
    };
    return std::make_shared<components::widgets::ExpanderTab>(std::move(config));
}

} // namespace unciv::ui::screens::cityscreen
