#include "unciv/ui/screens/pickerscreens/ReligionPickerScreenCommon.hpp"

#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/screens/civilopediascreen/FormattedLine.hpp"
#include "unciv/ui/screens/civilopediascreen/MarkupRenderer.hpp"

#include <stdexcept>
#include <utility>
#include <vector>

namespace unciv::ui::screens::pickerscreens {

namespace {

logic::GameInfo& requireGameInfo(logic::civilization::Civilization& civ) {
    if (civ.gameInfo == nullptr) {
        throw std::logic_error("ReligionPickerScreenCommon requires choosingCiv.gameInfo to be set");
    }
    return *civ.gameInfo;
}

} // namespace

void ReligionPickerScreenCommon::Selection::switchSelection(
    std::shared_ptr<gdx::Button> newButton) {
    if (button_) {
        components::extensions::enable(*button_);
    }
    button_ = std::move(newButton);
    if (button_) {
        components::extensions::disable(*button_);
    }
}

ReligionPickerScreenCommon::ReligionPickerScreenCommon(
    logic::civilization::Civilization& choosingCivRef,
    bool disableScroll)
    : BaseScreen(),
      choosingCiv(choosingCivRef),
      gameInfo(requireGameInfo(choosingCivRef)),
      ruleset(gameInfo.ruleset),
      descriptionTable_(std::make_shared<gdx::Table>()) {
    buildPickerPane(disableScroll);

    // Replace the PickerScreen's descriptionLabel with a MarkupRenderer-hosted descriptionTable.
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
}

void ReligionPickerScreenCommon::buildPickerPane(bool disableScroll) {
    pickerPane = std::make_shared<gdx::Table>();
    pickerPane->setFillParent(true);

    topTable = std::make_shared<gdx::Table>();
    bottomTable = std::make_shared<gdx::Table>();

    scrollPane = std::make_shared<components::widgets::AutoScrollPane>(topTable);
    if (disableScroll) {
        scrollPane->setScrollingDisabled(true, true);
        scrollPane->clearListeners();
    }

    closeButton = components::extensions::toTextButton(Constants::close);
    descriptionLabel = std::make_shared<gdx::Label>("", defaultLabelStyle);
    descriptionLabel->setWrap(true);

    rightSideGroup = std::make_shared<gdx::Table>();
    rightSideButton = components::extensions::toTextButton("");
    components::extensions::disable(*rightSideButton);
    rightSideGroup->add(rightSideButton);

    auto descriptionWithPad = std::make_shared<gdx::Table>();
    descriptionWithPad->add(descriptionLabel).pad(10.0f).grow();
    descriptionScroll = std::make_shared<components::widgets::AutoScrollPane>(descriptionWithPad);

    bottomTable->add(closeButton).pad(10.0f);
    bottomTable->add(descriptionScroll).grow();
    bottomTable->add(rightSideGroup).pad(10.0f).right();

    pickerPane->add(scrollPane).grow().row();
    pickerPane->add(bottomTable).growX().maxHeight(150.0f);

    stage->addActor(pickerPane);
    pickerPane->validate();
}

void ReligionPickerScreenCommon::setDefaultCloseAction() {
    components::input::onActivation(*closeButton, [this]() {
        getGame().popScreen();
    });
    components::input::keyShortcuts(*closeButton).add(components::input::KeyCharAndCode::BACK);
}

void ReligionPickerScreenCommon::setRightSideButtonEnabled(bool enabled) {
    if (rightSideButton) {
        components::extensions::setEnabled(*rightSideButton, enabled);
    }
}

void ReligionPickerScreenCommon::pick(const std::string& rightButtonText) {
    if (GUI::isMyTurn()) {
        components::extensions::enable(*rightSideButton);
    }
    rightSideButton->setText(rightButtonText);
}

models::ruleset::Ruleset ReligionPickerScreenCommon::getCivilopediaRuleset() {
    return ruleset;
}

void ReligionPickerScreenCommon::setOKAction(
    const std::string& buttonText,
    std::function<void(logic::civilization::managers::ReligionManager&)> action) {
    rightSideButton->setText(models::translations::tr(buttonText));
    components::input::onClick(
        *rightSideButton,
        models::UncivSound::Choir,
        [this, okAction = std::move(action)]() {
            if (okAction) {
                okAction(choosingCiv.religionManager);
            }
            getGame().popScreen();
        });
}

std::shared_ptr<gdx::Button> ReligionPickerScreenCommon::getBeliefButton(
    const models::ruleset::Belief* belief,
    std::optional<models::ruleset::BeliefType> beliefType,
    bool withTypeLabel) {
    // 32f empirically measured padding inside button, 20f outside padding
    const float labelWidth = stage->getWidth() * 0.5f - 52.0f;
    auto button = std::make_shared<gdx::Button>(defaultButtonStyle);

    if (belief != nullptr) {
        if (withTypeLabel) {
            const gdx::Color typeColor =
                gdx::Color::valueOf(models::ruleset::beliefTypeColor(belief->type));
            button->add(components::extensions::toLabel(
                            models::ruleset::beliefTypeName(belief->type), typeColor))
                .row();
        }

        auto nameLabel = std::make_shared<components::widgets::WrappableLabel>(
            belief->name, labelWidth, gdx::Color::WHITE, Constants::headingFontSize);
        nameLabel->setWrap(true);
        button->add(nameLabel).row();

        std::string effectText;
        bool first = true;
        for (const auto& unique : belief->uniqueObjects()) {
            if (unique.isHiddenToUsers()) {
                continue;
            }
            if (!first) {
                effectText += '\n';
            }
            first = false;
            effectText += models::translations::tr(unique.getDisplayText());
        }
        auto effectLabel =
            std::make_shared<components::widgets::WrappableLabel>(effectText, labelWidth);
        effectLabel->setWrap(true);
        button->add(effectLabel);
    } else if (beliefType.has_value() && *beliefType == models::ruleset::BeliefType::Any) {
        button->add(toLabel("Choose any belief!"));
    } else if (beliefType.has_value()) {
        button->add(toLabel(std::string("Choose a [") +
                            models::ruleset::beliefTypeName(*beliefType) + "] belief!"));
    } else {
        throw std::invalid_argument("getBeliefButton must have one non-null parameter");
    }

    return button;
}

void ReligionPickerScreenCommon::onClickSelect(const std::shared_ptr<gdx::Button>& button,
                                               Selection& selection,
                                               const models::ruleset::Belief* belief,
                                               std::function<void()> function) {
    components::input::onClick(
        *button,
        [this, button, &selection, belief, callback = std::move(function)]() {
            selection.switchSelection(button);
            if (callback) {
                callback();
            }
            descriptionTable_->clearChildren();
            civilopediaLink_ = belief != nullptr ? belief->makeLink() : std::string(defaultLink);
            if (belief == nullptr) {
                return;
            }

            descriptionScroll->setScrollY(0.0f);
            descriptionScroll->updateVisualScroll();
            const float labelWidth =
                descriptionScroll->getWidth() < 700.0f ? descriptionScroll->getWidth() - 40.0f : 0.0f;

            const auto rawLines = belief->getCivilopediaTextLines(true);
            std::vector<civilopediascreen::FormattedLine> formattedLines;
            formattedLines.reserve(rawLines.size());
            for (const auto& rawLine : rawLines) {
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

void ReligionPickerScreenCommon::disableButton(gdx::Button& button, const gdx::Color& color) {
    button.setTouchable(gdx::Touchable::disabled);
    button.setColor(color);
}

std::shared_ptr<gdx::Label> ReligionPickerScreenCommon::toLabel(const std::string& text) const {
    // Forces an independent copy of the default LabelStyle, mirroring Kotlin's LabelStyle(skin[...]).
    return std::make_shared<gdx::Label>(models::translations::tr(text), defaultLabelStyle);
}

const gdx::Color& ReligionPickerScreenCommon::redDisableColor() {
    static const gdx::Color color = components::extensions::darken(gdx::Color::RED, 0.25f);
    return color;
}

const gdx::Color& ReligionPickerScreenCommon::greenDisableColor() {
    static const gdx::Color color = components::extensions::darken(gdx::Color::GREEN, 0.25f);
    return color;
}

} // namespace unciv::ui::screens::pickerscreens
