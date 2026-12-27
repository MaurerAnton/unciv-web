#include "unciv/ui/screens/worldscreen/RenderEvent.hpp"

#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/screens/civilopediascreen/FormattedLine.hpp"
#include "unciv/ui/screens/civilopediascreen/ICivilopediaText.hpp"
#include "unciv/ui/screens/civilopediascreen/MarkupRenderer.hpp"

#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen {

namespace {

std::mutex& renderEventHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

RenderEvent::RuntimeHooks& renderEventHooksSlot() {
    static RenderEvent::RuntimeHooks hooks;
    return hooks;
}

RenderEvent::RuntimeHooks currentRenderEventHooks() {
    std::lock_guard<std::mutex> lock(renderEventHooksMutex());
    return renderEventHooksSlot();
}

} // namespace

RenderEvent::RenderEvent(const models::ruleset::Event& event,
                         WorldScreen& worldScreenRef,
                         logic::map::mapunit::MapUnit* unitPtr,
                         float labelWidthVal,
                         std::function<void(const models::ruleset::EventChoice&)> onChoiceCb)
    : gdx::Table(),
      worldScreen(worldScreenRef),
      unit(unitPtr),
      labelWidth(labelWidthVal),
      onChoice(std::move(onChoiceCb)) {
    defaults().fillX().center().pad(5.0f);

    const std::shared_ptr<logic::GameInfo> gameInfo = resolveGameInfo(worldScreen);
    logic::civilization::Civilization* currentCiv =
        gameInfo ? gameInfo->currentPlayerCiv : nullptr;
    if (currentCiv == nullptr) {
        isValid = false;
        return;
    }

    models::ruleset::unique::GameContext::Params ctxParams;
    ctxParams.civInfo = currentCiv;
    ctxParams.unit = unit;
    ctxParams.gameInfo = gameInfo.get();
    const models::ruleset::unique::GameContext gameContext(ctxParams);

    const auto choices = event.getMatchingChoices(gameContext);
    isValid = choices.has_value();
    if (!isValid) {
        return;
    }

    if (!event.text.empty()) {
        auto label = std::make_shared<components::widgets::WrappableLabel>(event.text, labelWidth);
        label->setWrap(true);
        label->setAlignment(gdx::Align::center);
        label->optimizePrefWidth();
        add(std::move(label)).row();
    }

    if (!event.civilopediaText.empty()) {
        const civilopediascreen::RulesetObjectCivilopediaText civilopediaAdapter(event);
        WorldScreen* wsPtr = &worldScreen;
        add(civilopediaAdapter.renderCivilopediaText(
                labelWidth,
                [wsPtr](const std::string& link) { dispatchOpenCivilopedia(*wsPtr, link); }))
            .row();
    }

    for (const models::ruleset::EventChoice* choice : *choices) {
        if (choice != nullptr) {
            addChoice(*choice);
        }
    }
}

RenderEvent::RenderEvent(const models::ruleset::Event& event,
                         WorldScreen& worldScreenRef,
                         logic::map::mapunit::MapUnit* unitPtr,
                         std::function<void(const models::ruleset::EventChoice&)> onChoiceCb)
    : RenderEvent(event,
                  worldScreenRef,
                  unitPtr,
                  resolveDefaultLabelWidth(worldScreenRef),
                  std::move(onChoiceCb)) {}

RenderEvent::RenderEvent(const models::ruleset::Event& event,
                         WorldScreen& worldScreenRef,
                         std::function<void(const models::ruleset::EventChoice&)> onChoiceCb)
    : RenderEvent(event,
                  worldScreenRef,
                  nullptr,
                  resolveDefaultLabelWidth(worldScreenRef),
                  std::move(onChoiceCb)) {}

RenderEvent::RenderEvent(const models::ruleset::Event& event,
                         WorldScreen& worldScreenRef,
                         float labelWidthVal,
                         std::function<void(const models::ruleset::EventChoice&)> onChoiceCb)
    : RenderEvent(event, worldScreenRef, nullptr, labelWidthVal, std::move(onChoiceCb)) {}

void RenderEvent::addChoice(const models::ruleset::EventChoice& choice) {
    components::extensions::addSeparator(*this);

    auto button = components::extensions::toTextButton(choice.text);

    // Copy choice and capture WorldScreen/callback/unit by value so onChoice closing an owning
    // popup (such as AlertPopup) cannot invalidate state before triggerChoice runs.
    models::ruleset::EventChoice choiceCopy = choice;
    WorldScreen* wsPtr = &worldScreen;
    logic::map::mapunit::MapUnit* unitPtr = unit;
    auto onChoiceFn = onChoice;
    components::input::onActivation(*button, [choiceCopy = std::move(choiceCopy),
                                              wsPtr,
                                              unitPtr,
                                              onChoiceFn = std::move(onChoiceFn)]() {
        if (onChoiceFn) {
            onChoiceFn(choiceCopy);
        }
        if (const std::shared_ptr<logic::GameInfo> gameInfo = resolveGameInfo(*wsPtr)) {
            if (gameInfo->currentPlayerCiv != nullptr) {
                choiceCopy.triggerChoice(*gameInfo->currentPlayerCiv, unitPtr);
            }
        }
    });

    const components::input::KeyCharAndCode key =
        components::input::KeyCharAndCode::parse(choice.keyShortcut);
    if (key != components::input::KeyCharAndCode::UNKNOWN) {
        components::input::keyShortcuts(*button).add(key);
        components::addTooltip(*button, key);
    }
    add(std::move(button)).row();

    std::vector<civilopediascreen::FormattedLine> lines =
        civilopediascreen::formattedLinesFromJson(choice.civilopediaText);
    for (const models::ruleset::unique::Unique& unique : choice.uniqueObjects()) {
        if ((unique.isTriggerable || unique.type == models::ruleset::unique::UniqueType::Comment) &&
            !unique.isHiddenToUsers()) {
            lines.emplace_back(unique);
        }
    }

    add(civilopediascreen::MarkupRenderer::render(
            lines,
            labelWidth,
            civilopediascreen::MarkupRenderer::defaultPadding,
            civilopediascreen::FormattedLine::IconDisplay::All,
            [wsPtr](const std::string& link) { dispatchOpenCivilopedia(*wsPtr, link); }))
        .row();
}

void RenderEvent::openCivilopedia(const std::string& link) {
    dispatchOpenCivilopedia(worldScreen, link);
}

std::shared_ptr<logic::GameInfo> RenderEvent::resolveGameInfo(const WorldScreen& ws) {
    const RuntimeHooks hooks = currentRenderEventHooks();
    if (hooks.getWorldScreenGameInfo) {
        if (auto info = hooks.getWorldScreenGameInfo(ws)) {
            return info;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto info = gameHooks.getWorldScreenGameInfo(ws)) {
            return info;
        }
    }
    return UncivGame::getGameInfoOrNull();
}

float RenderEvent::resolveDefaultLabelWidth(const WorldScreen& ws) {
    const RuntimeHooks hooks = currentRenderEventHooks();
    if (hooks.getWorldScreenStageWidth) {
        return hooks.getWorldScreenStageWidth(ws) * 0.5f;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.worldScreenToBaseScreen && gameHooks.getScreenStage) {
        if (UncivGame* currentGame = UncivGame::currentOrNull()) {
            if (auto activeWs = currentGame->worldScreen(); activeWs && activeWs.get() == &ws) {
                if (auto base = gameHooks.worldScreenToBaseScreen(activeWs)) {
                    if (gdx::Stage* st = gameHooks.getScreenStage(*base)) {
                        return st->getWidth() * 0.5f;
                    }
                }
            }
        }
    }
    return 1280.0f * 0.5f;
}

void RenderEvent::dispatchOpenCivilopedia(WorldScreen& ws, const std::string& link) {
    const RuntimeHooks hooks = currentRenderEventHooks();
    if (hooks.openWorldScreenCivilopedia) {
        hooks.openWorldScreenCivilopedia(ws, link);
        return;
    }
    GUI::openCivilopedia(link);
}

void RenderEvent::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(renderEventHooksMutex());
    renderEventHooksSlot() = std::move(hooks);
}

RenderEvent::RuntimeHooks RenderEvent::getRuntimeHooks() {
    return currentRenderEventHooks();
}

void RenderEvent::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(renderEventHooksMutex());
    renderEventHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::worldscreen
