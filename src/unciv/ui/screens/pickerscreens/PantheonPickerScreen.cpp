#include "unciv/ui/screens/pickerscreens/PantheonPickerScreen.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/civilopediascreen/FormattedLine.hpp"
#include "unciv/ui/screens/civilopediascreen/MarkupRenderer.hpp"

#include <nlohmann/json.hpp>

#include <stdexcept>
#include <utility>
#include <vector>

namespace unciv::ui::screens::pickerscreens {

// ============================================================================
// PantheonPickerScreen::Selection
// ============================================================================

void PantheonPickerScreen::Selection::switchSelection(std::shared_ptr<gdx::Button> newButton) {
    if (button_) {
        components::extensions::enable(*button_);
    }
    button_ = std::move(newButton);
    if (button_) {
        components::extensions::disable(*button_);
    }
}

// ============================================================================
// PantheonPickerScreen
// ============================================================================

gdx::Color PantheonPickerScreen::redDisableColor() {
    return components::extensions::darken(gdx::Color::RED, 0.25f);
}

gdx::Color PantheonPickerScreen::greenDisableColor() {
    return components::extensions::darken(gdx::Color::GREEN, 0.25f);
}

PantheonPickerScreen::PantheonPickerScreen(logic::civilization::Civilization& choosingCiv)
    : PickerScreen(false),
      choosingCiv_(choosingCiv),
      gameInfo_(*choosingCiv.gameInfo),
      ruleset_(gameInfo_.ruleset),
      descriptionTable_(std::make_shared<gdx::Table>()) {
    // Replace the PickerScreen's descriptionLabel (mirrors ReligionPickerScreenCommon init).
    descriptionTable_->defaults().top().left().pad(10.0f);
    descriptionLabel->remove();
    descriptionScroll->setScrollingDisabled(true, false);
    descriptionScroll->setFadeScrollBars(false);
    descriptionScroll->setActor(descriptionTable_);

    closeButton->setVisible(true);
    setDefaultCloseAction();

    globalShortcuts.add(components::input::KeyboardBinding::Civilopedia, [this]() {
        openCivilopedia(civilopediaLink_);
    });

    // PantheonPickerScreen init.
    topTable->defaults().pad(10.0f).fillX();

    for (const auto& [beliefName, belief] : ruleset_.beliefs) {
        (void)beliefName;
        if (belief.type != models::ruleset::BeliefType::Pantheon) {
            continue;
        }
        auto beliefButton = getBeliefButton(&belief, std::nullopt, false);
        if (choosingCiv_.religionManager.getReligionWithBelief(belief) == nullptr &&
            beliefIsAllowed(belief, choosingCiv_)) {
            const models::ruleset::Belief* beliefPtr = &belief;
            onClickSelect(beliefButton, selection_, beliefPtr, [this, beliefPtr]() {
                selectedPantheon_ = beliefPtr;
                pick(models::translations::tr(std::string("Follow [") + beliefPtr->name + "]"));
            });
        } else {
            disableButton(*beliefButton, redDisableColor());
        }
        topTable->add(std::move(beliefButton)).row();
    }

    setOKAction("Choose a pantheon", [this](logic::civilization::managers::ReligionManager& rm) {
        if (selectedPantheon_ != nullptr) {
            rm.chooseBeliefs(
                std::vector<const models::ruleset::Belief*>{selectedPantheon_},
                rm.usingFreeBeliefs());
        }
    });
}

models::ruleset::Ruleset PantheonPickerScreen::getCivilopediaRuleset() {
    return ruleset_;
}

bool PantheonPickerScreen::beliefIsAllowed(
    const models::ruleset::Belief& belief,
    const logic::civilization::Civilization& choosingCiv) const {
    const auto onlyAvailable = belief.getMatchingUniques(
        models::ruleset::unique::UniqueType::OnlyAvailable,
        models::ruleset::unique::GameContext::ignoreConditionalsContext());
    for (const models::ruleset::unique::Unique* unique : onlyAvailable) {
        if (unique != nullptr && !unique->conditionalsApply(choosingCiv.state)) {
            return false;
        }
    }
    const auto unavailable = belief.getMatchingUniques(
        models::ruleset::unique::UniqueType::Unavailable, choosingCiv.state);
    if (!unavailable.empty()) {
        return false;
    }
    return true;
}

void PantheonPickerScreen::setOKAction(
    const std::string& buttonText,
    std::function<void(logic::civilization::managers::ReligionManager&)> action) {
    rightSideButton->setText(models::translations::tr(buttonText));
    components::input::onClick(
        *rightSideButton,
        models::UncivSound::Choir,
        [this, action = std::move(action)]() {
            if (action) {
                action(choosingCiv_.religionManager);
            }
            UncivGame::current().popScreen();
        });
}

std::shared_ptr<gdx::Button> PantheonPickerScreen::getBeliefButton(
    const models::ruleset::Belief* belief,
    std::optional<models::ruleset::BeliefType> beliefType,
    bool withTypeLabel) {
    // 32f empirically measured padding inside button, 20f outside padding.
    const float labelWidth = stage->getWidth() * 0.5f - 52.0f;
    auto button = std::make_shared<gdx::Button>(basescreen::BaseScreen::defaultButtonStyle);

    if (belief != nullptr) {
        if (withTypeLabel) {
            button->add(components::extensions::toLabel(
                            models::ruleset::BeliefTypeUtil::name(belief->type),
                            gdx::Color::valueOf(
                                models::ruleset::BeliefTypeUtil::color(belief->type))))
                .row();
        }
        auto nameLabel = std::make_shared<components::widgets::WrappableLabel>(
            belief->name, labelWidth, gdx::Color::WHITE, Constants::headingFontSize);
        nameLabel->setWrap(true);
        button->add(std::move(nameLabel)).row();

        std::vector<std::string> effectLines;
        for (const models::ruleset::unique::Unique& unique : belief->uniqueObjects()) {
            if (!unique.isHiddenToUsers()) {
                effectLines.push_back(models::translations::tr(unique.getDisplayText()));
            }
        }
        const std::string effectText = gdx::str::join(effectLines, "\n");
        auto effectLabel =
            std::make_shared<components::widgets::WrappableLabel>(effectText, labelWidth);
        effectLabel->setWrap(true);
        button->add(std::move(effectLabel));
    } else if (beliefType.has_value() && *beliefType == models::ruleset::BeliefType::Any) {
        button->add(toOwnStyleLabel("Choose any belief!"));
    } else if (beliefType.has_value()) {
        button->add(toOwnStyleLabel(
            std::string("Choose a [") +
            models::ruleset::BeliefTypeUtil::name(*beliefType) +
            "] belief!"));
    } else {
        throw std::invalid_argument("getBeliefButton must have one non-null parameter");
    }

    return button;
}

void PantheonPickerScreen::onClickSelect(std::shared_ptr<gdx::Button> button,
                                         Selection& selection,
                                         const models::ruleset::Belief* belief,
                                         std::function<void()> fn) {
    if (!button) {
        return;
    }
    std::weak_ptr<gdx::Button> buttonWeak = button;
    components::input::onClick(
        *button,
        [this, buttonWeak, &selection, belief, fn = std::move(fn)]() {
            if (auto btnStrong = buttonWeak.lock()) {
                selection.switchSelection(std::move(btnStrong));
            }
            if (fn) {
                fn();
            }
            descriptionTable_->clearChildren();
            civilopediaLink_ = (belief != nullptr) ? belief->makeLink() : std::string(defaultLink);
            if (belief == nullptr) {
                return;
            }
            descriptionScroll->setScrollY(0.0f);
            descriptionScroll->updateVisualScroll();
            const float labelWidth =
                descriptionScroll->getWidth() < 700.0f ? (descriptionScroll->getWidth() - 40.0f) : 0.0f;

            const std::vector<nlohmann::json> rawLines = belief->getCivilopediaTextLines(true);
            std::vector<civilopediascreen::FormattedLine> formattedLines;
            formattedLines.reserve(rawLines.size());
            for (const nlohmann::json& rawLine : rawLines) {
                formattedLines.push_back(civilopediascreen::FormattedLine::fromJson(rawLine));
            }
            descriptionTable_->add(civilopediascreen::MarkupRenderer::render(
                formattedLines,
                labelWidth,
                civilopediascreen::MarkupRenderer::defaultPadding,
                civilopediascreen::FormattedLine::IconDisplay::All,
                [this](const std::string& link) { openCivilopedia(link); }));
        });
}

void PantheonPickerScreen::disableButton(gdx::Button& button, const gdx::Color& color) {
    button.setTouchable(gdx::Touchable::disabled);
    button.setColor(color);
}

std::shared_ptr<gdx::Label> PantheonPickerScreen::toOwnStyleLabel(const std::string& text) {
    return std::make_shared<gdx::Label>(
        models::translations::tr(text),
        gdx::Label::LabelStyle(basescreen::BaseScreen::defaultLabelStyle));
}

} // namespace unciv::ui::screens::pickerscreens
