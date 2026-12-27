#include "unciv/ui/screens/newgamescreen/NationTable.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/objectdescriptions/NationDescriptions.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace unciv::ui::screens::newgamescreen {

namespace {

std::mutex& nationTableHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

NationTable::RuntimeHooks& nationTableHooksSlot() {
    static NationTable::RuntimeHooks hooks;
    return hooks;
}

gdx::Color parseFormattedLineColor(const std::string& colorSpec) {
    if (colorSpec.empty()) {
        return gdx::Color::WHITE;
    }
    if (colorSpec[0] == '#') {
        std::string hex = colorSpec.substr(1);
        if (hex.size() == 3) {
            std::string expanded;
            expanded.reserve(6);
            for (char c : hex) {
                expanded.push_back(c);
                expanded.push_back(c);
            }
            hex = std::move(expanded);
        }
        return gdx::Color::valueOf(hex);
    }
    const std::string upper = gdx::str::toUpper(colorSpec);
    if (upper == "WHITE") return gdx::Color::WHITE;
    if (upper == "BLACK") return gdx::Color::BLACK;
    if (upper == "RED") return gdx::Color::RED;
    if (upper == "GREEN") return gdx::Color::GREEN;
    if (upper == "BLUE") return gdx::Color::BLUE;
    if (upper == "YELLOW") return gdx::Color::YELLOW;
    if (upper == "GOLD") return gdx::Color::GOLD;
    if (upper == "GOLDENROD") return gdx::Color::GOLDENROD;
    if (upper == "ORANGE") return gdx::Color::ORANGE;
    if (upper == "CYAN") return gdx::Color::CYAN;
    if (upper == "GRAY" || upper == "GREY") return gdx::Color::GRAY;
    if (upper == "LIGHT_GRAY") return gdx::Color::LIGHT_GRAY;
    if (upper == "DARK_GRAY") return gdx::Color::DARK_GRAY;
    if (upper == "FIREBRICK") return gdx::Color::FIREBRICK;
    if (upper == "FOREST") return gdx::Color::FOREST;
    if (upper == "LIME") return gdx::Color::LIME;
    if (upper == "CORAL") return gdx::Color::CORAL;
    if (upper == "SALMON") return gdx::Color::SALMON;
    if (upper == "PINK") return gdx::Color::PINK;
    if (upper == "MAGENTA") return gdx::Color::MAGENTA;
    if (upper == "PURPLE") return gdx::Color::PURPLE;
    if (upper == "VIOLET") return gdx::Color::VIOLET;
    if (upper == "ROYAL") return gdx::Color::ROYAL;
    if (upper == "SKY") return gdx::Color::SKY;
    if (upper == "SLATE") return gdx::Color::SLATE;
    if (upper == "NAVY") return gdx::Color::NAVY;
    if (upper == "TEAL") return gdx::Color::TEAL;
    if (upper == "OLIVE") return gdx::Color::OLIVE;
    if (upper == "BROWN") return gdx::Color::BROWN;
    if (upper == "TAN") return gdx::Color::TAN;
    if (upper == "MAROON") return gdx::Color::MAROON;
    if (upper == "SCARLET") return gdx::Color::SCARLET;
    if (upper == "CHARTREUSE") return gdx::Color::CHARTREUSE;
    if (upper == "CLEAR") return gdx::Color::CLEAR;
    return gdx::Color::WHITE;
}

int resolveFormattedLineFontSize(const objectdescriptions::FormattedLineData& line) {
    if (line.header > 0) {
        // Mirrors FormattedLine.headerSizes: header 1 = 36, 2 = 32, 3 = 27, 4 = 24, 5 = 21, 6 = 18.
        switch (line.header) {
            case 1: return 36;
            case 2: return 32;
            case 3: return 27;
            case 4: return 24;
            case 5: return 21;
            default: return Constants::defaultFontSize;
        }
    }
    if (line.size != objectdescriptions::FormattedLineData::kDefaultSize) {
        return line.size;
    }
    return Constants::defaultFontSize;
}

} // namespace

void NationTable::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(nationTableHooksMutex());
    nationTableHooksSlot() = std::move(hooks);
}

NationTable::RuntimeHooks NationTable::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(nationTableHooksMutex());
    return nationTableHooksSlot();
}

void NationTable::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(nationTableHooksMutex());
    nationTableHooksSlot() = RuntimeHooks{};
}

const models::skins::SkinStrings& NationTable::resolveSkinStrings() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSkinStrings) {
        if (const auto* s = hooks.getSkinStrings()) {
            return *s;
        }
    }
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getSkinStrings) {
        if (const auto* s = extHooks.getSkinStrings()) {
            return *s;
        }
    }
    static const models::skins::SkinStrings fallback;
    return fallback;
}

std::shared_ptr<gdx::Table> NationTable::renderMarkupLinesNoLink(
    const std::vector<objectdescriptions::FormattedLineData>& lines,
    float labelWidth) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.renderMarkupNoLink) {
        if (auto rendered = hooks.renderMarkupNoLink(lines, labelWidth)) {
            return rendered;
        }
    }

    // Fallback renderer mirroring MarkupRenderer.render(..., iconDisplay = IconDisplay.NoLink)
    constexpr float kEmptyLineHeight = 10.0f;
    constexpr float kDefaultPadding = 2.5f;
    constexpr float kSeparatorTopPadding = 10.0f;
    constexpr float kSeparatorBottomPadding = 10.0f;

    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(kDefaultPadding).align(gdx::Align::left);

    for (const auto& line : lines) {
        if (line.isEmpty()) {
            table->add().padTop(kEmptyLineHeight).row();
            continue;
        }

        const gdx::Color displayColor = parseFormattedLineColor(line.color);
        if (line.separator) {
            const float sepHeight =
                (line.size == objectdescriptions::FormattedLineData::kDefaultSize)
                    ? 2.0f
                    : static_cast<float>(line.size);
            components::extensions::addSeparator(*table, displayColor, 1, sepHeight)
                .pad(kSeparatorTopPadding, 0.0f, kSeparatorBottomPadding, 0.0f);
            continue;
        }

        const int align = line.centered ? gdx::Align::center : gdx::Align::left;
        std::shared_ptr<gdx::Actor> actor;

        if (!line.extraImage.empty()) {
            std::shared_ptr<gdx::Image> img;
            if (images::ImageGetter::imageExists(line.extraImage)) {
                img = images::ImageGetter::getImage(line.extraImage);
            } else if (const auto extFile = images::ImageGetter::findExternalImage(line.extraImage)) {
                img = images::ImageGetter::getExternalImage(*extFile);
            }
            if (img) {
                const float targetWidth = std::isnan(line.imageSize) ? labelWidth : line.imageSize;
                if (targetWidth > 0.0f) {
                    img->setSize(targetWidth, targetWidth);
                }
                actor = img;
            }
        }

        if (!actor) {
            auto rowTable = std::make_shared<gdx::Table>();
            const float indentPad =
                line.indent > 0 ? static_cast<float>(line.indent) * 30.0f : 0.0f;
            if (indentPad > 0.0f) {
                rowTable->add().width(indentPad);
            }

            const std::string displayText =
                line.text.empty() ? line.link : line.text;
            const int fontSize = resolveFormattedLineFontSize(line);
            const gdx::Color labelColor = line.starred ? gdx::Color::WHITE : displayColor;

            if (line.starred) {
                auto star = components::extensions::toLabel("\xE2\x98\x85", displayColor, fontSize);
                rowTable->add(star).padRight(5.0f);
            }

            if (!displayText.empty()) {
                const float availWidth =
                    labelWidth > 0.0f ? std::max(10.0f, labelWidth - indentPad) : 0.0f;
                auto label = std::make_shared<components::widgets::WrappableLabel>(
                    displayText, availWidth > 0.0f ? availWidth : 1000.0f, labelColor, fontSize);
                label->setAlignment(align);
                if (availWidth > 0.0f) {
                    label->setWrap(true);
                    rowTable->add(label).width(availWidth).align(align);
                } else {
                    rowTable->add(label).align(align);
                }
            }
            rowTable->pack();
            actor = rowTable;
        }

        if (labelWidth == 0.0f) {
            table->add(actor).align(align).row();
        } else {
            table->add(actor).width(labelWidth).align(align).row();
        }
    }

    table->pack();
    return table;
}

NationTable::NationTable(const models::ruleset::nation::Nation& nationValue,
                         float width,
                         float minHeight,
                         const models::ruleset::Ruleset* ruleset)
    : gdx::Table(),
      nation(nationValue),
      innerTable(std::make_shared<gdx::Table>()) {
    const models::skins::SkinStrings& skinStrings = resolveSkinStrings();

    const gdx::Color innerColor = nation.getInnerColor().cpy();
    const gdx::Color outerColor = nation.getOuterColor().cpy();
    const gdx::Color textBackgroundColor(0x002042ffu);
    constexpr float borderWidth = 5.0f;
    // pad*2 + innerTable.pad*2 + borderTable.pad*2
    constexpr float totalPadding = 10.0f + 4.0f * borderWidth;
    const float internalWidth = width - totalPadding;

    auto titleTable = std::make_shared<gdx::Table>();
    titleTable->setBackground(skinStrings.getUiBackground(
        "NewGameScreen/NationTable/Title", std::nullopt, outerColor));
    auto nationIndicator = images::ImageGetter::getNationPortrait(nation, 50.0f); // Works for Random too
    // left 0 for centering with label
    titleTable->add(nationIndicator).pad(10.0f).padLeft(0.0f);

    const std::string titleText =
        (ruleset == nullptr || nation.name == Constants::random ||
         nation.name == Constants::spectator)
            ? nation.name
            : nation.getLeaderDisplayName();
    const float leaderDisplayNameMaxWidth = internalWidth - 70.0f; // for the nation indicator with padding
    auto leaderDisplayLabel = std::make_shared<components::widgets::WrappableLabel>(
        titleText,
        leaderDisplayNameMaxWidth,
        innerColor,
        Constants::headingFontSize,
        /*hideIcons=*/true);
    if (leaderDisplayLabel->getPrefWidth() > leaderDisplayNameMaxWidth - 2.0f) {
        leaderDisplayLabel->setWrap(true);
        titleTable->add(leaderDisplayLabel).width(leaderDisplayNameMaxWidth);
    } else {
        components::extensions::pad(
            titleTable->add(leaderDisplayLabel).align(gdx::Align::center), 10.0f, 0.0f);
    }

    innerTable->add(titleTable).growX().fillY().row();

    if (ruleset != nullptr) {
        titleTable->pad(0.0f, 0.0f, borderWidth, 0.0f); // visual centering including upper border
        innerTable->setBackground(skinStrings.getUiBackground(
            "NewGameScreen/NationTable/RightInnerTable", std::nullopt, textBackgroundColor));

        const std::vector<objectdescriptions::FormattedLineData> allLines =
            objectdescriptions::NationDescriptions::getNationCivilopediaTextLines(nation, *ruleset);
        std::vector<objectdescriptions::FormattedLineData> filteredLines;
        filteredLines.reserve(allLines.size());
        for (const auto& line : allLines) {
            if (line.header != 3) {
                filteredLines.push_back(line);
            }
        }

        innerTable->add(renderMarkupLinesNoLink(filteredLines, internalWidth)).pad(10.0f);

        auto borderTable = std::make_shared<gdx::Table>();
        borderTable->setBackground(skinStrings.getUiBackground(
            "NewGameScreen/NationTable/BorderTable", std::nullopt, outerColor));
        borderTable->add(innerTable).pad(borderWidth).grow();
        add(borderTable).pad(borderWidth).width(width).minHeight(minHeight - totalPadding);
    } else {
        add(innerTable).width(width).minHeight(minHeight - totalPadding);
    }

    setTouchable(gdx::Touchable::enabled);
    setBackground(skinStrings.getUiBackground(
        "NewGameScreen/NationTable/Background", std::nullopt, innerColor));
}

} // namespace unciv::ui::screens::newgamescreen
