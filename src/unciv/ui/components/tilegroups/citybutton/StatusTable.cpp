#include "unciv/ui/components/tilegroups/citybutton/StatusTable.hpp"

#include "unciv/GUI.hpp"
#include "unciv/models/TutorialTrigger.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

namespace unciv::ui::components::tilegroups::citybutton {

StatusTable::StatusTable(view::ForeignCityView& cityView, float iconSize) {
    defaults().space(2.0f);

    const auto hooks = CityButton::getRuntimeHooks();
    const bool isOwnedByViewer = hooks.isCityOwnedByViewer && hooks.isCityOwnedByViewer(cityView);

    if (isOwnedByViewer) {
        if (hooks.isCityBlockaded && hooks.isCityBlockaded(cityView)) {
            auto connectionImage = images::ImageGetter::getImage("OtherIcons/Blockade");
            add(connectionImage).size(iconSize);
            if (GUI::isWorldLoaded() && hooks.displayWorldScreenTutorial) {
                try {
                    hooks.displayWorldScreenTutorial(
                        GUI::getWorldScreen(), models::TutorialTrigger::CityBlockade);
                } catch (...) {
                    // Ignore if WorldScreen is unavailable in standalone tests.
                }
            }
        } else if (!(hooks.isCityCapital && hooks.isCityCapital(cityView)) &&
                   (hooks.isCityConnectedToCapital && hooks.isCityConnectedToCapital(cityView))) {
            auto connectionImage = images::ImageGetter::getStatIcon("CityConnection");
            add(connectionImage).size(iconSize);
        }
    }

    if (hooks.isCityInResistance && hooks.isCityInResistance(cityView)) {
        auto resistanceImage = images::ImageGetter::getImage("StatIcons/Resistance");
        add(resistanceImage).size(iconSize);
    }

    if (hooks.isCityPuppet && hooks.isCityPuppet(cityView)) {
        auto puppetImage = images::ImageGetter::getImage("OtherIcons/Puppet");
        add(puppetImage).size(iconSize);
    }

    if (hooks.isCityBeingRazed && hooks.isCityBeingRazed(cityView)) {
        auto fireImage = images::ImageGetter::getImage("OtherIcons/Fire");
        add(fireImage).size(iconSize);
    }

    if (isOwnedByViewer && hooks.isCityWeLoveTheKingDayActive &&
        hooks.isCityWeLoveTheKingDayActive(cityView)) {
        auto wltkdImage = images::ImageGetter::getImage("OtherIcons/WLTKD");
        add(wltkdImage).size(iconSize);
    }
}

} // namespace unciv::ui::components::tilegroups::citybutton
