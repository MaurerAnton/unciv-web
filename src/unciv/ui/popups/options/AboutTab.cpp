#include "unciv/ui/popups/options/AboutTab.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"

#include <regex>
#include <string>
#include <vector>

namespace unciv::ui::popups::options {

AboutTab::AboutTab(OptionsPopup& optionsPopup) : OptionsPopupTab(optionsPopup) {
    renderTo(*this);
}

std::shared_ptr<gdx::Table> AboutTab::asTable() {
    auto table = std::make_shared<gdx::Table>();
    renderTo(*table);
    return table;
}

void AboutTab::renderTo(gdx::Table& table) {
    using objectdescriptions::FormattedLineData;

    table.pad(20.0f);

    // The changelog has no patches, and anchors per release tag omit the dots.
    const std::regex anchorPattern(R"(\.|-patch\d+$)");
    const std::string versionAnchor =
        std::regex_replace(UncivGame::version().text, anchorPattern, "");

    std::vector<FormattedLineData> lines;
    lines.reserve(6);

    FormattedLineData::Params bannerParams;
    bannerParams.extraImage = "banner";
    bannerParams.imageSize = 240.0f;
    bannerParams.centered = true;
    lines.emplace_back(bannerParams);

    lines.emplace_back();

    lines.emplace_back(
        "{Version}: " + UncivGame::version().toNiceString(),
        std::string(Constants::uncivRepoURL) + "blob/master/changelog.md#" + versionAnchor);
    lines.emplace_back(
        "See online Readme",
        std::string(Constants::uncivRepoURL) +
            "blob/master/README.md#unciv---foss-civ-v-for-androiddesktop");
    lines.emplace_back("Visit repository", std::string(Constants::uncivRepoURL));
    lines.emplace_back("Visit the wiki", std::string(Constants::wikiURL));

    OptionsPopupHelpers::renderMarkupLinesTo(table, lines);
}

} // namespace unciv::ui::popups::options
