#include "unciv/ui/screens/basescreen/UncivStage.hpp"

#include "gdx/Gdx.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/input/VirtualMouseButtonKeys.hpp"
#include "unciv/ui/crashhandling/CrashHandlingExtensions.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/basescreen/FontLodBiasBatch.hpp"
#include "unciv/ui/screens/basescreen/SceneDebugMode.hpp"
#include "unciv/ui/screens/basescreen/StageMouseOverDebug.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <exception>
#include <sstream>
#include <string>
#include <utility>

namespace unciv::ui::screens::basescreen {

namespace {

std::string formatRectangle(const gdx::Rectangle& rect) {
    std::ostringstream oss;
    oss << "[" << rect.x << "," << rect.y << "," << rect.width << "," << rect.height << "]";
    return oss.str();
}

} // namespace

std::shared_ptr<gdx::SpriteBatch> UncivStage::getBatch(int size) {
    if (UncivGame::isCurrentInitialized() &&
        UncivGame::current().settings.isAlternativeRenderingEnabled()) {
        return std::make_shared<gdx::SpriteBatch>();
    }
    try {
        return std::make_shared<FontLodBiasBatch>(size);
    } catch (const std::exception&) {
        return std::make_shared<gdx::SpriteBatch>();
    }
}

UncivStage::UncivStage(std::shared_ptr<gdx::Viewport> viewport,
                       std::shared_ptr<gdx::SpriteBatch> batch)
    : gdx::Stage(std::move(viewport)),
      batch_(batch ? std::move(batch) : BaseScreen::getBatchPtr()) {
    lastKnownVisibleArea_ = gdx::Rectangle(0.0f, 0.0f, getWidth(), getHeight());
    events_.receive<VisibleAreaChanged>([this](const VisibleAreaChanged& event) {
        utils::Log::debug(
            utils::Tag("UncivStage"),
            "Visible stage area changed: %s",
            formatRectangle(event.visibleArea));
        lastKnownVisibleArea_ = event.visibleArea;
    });
}

UncivStage::~UncivStage() {
    events_.stopReceiving();
}

void UncivStage::setMouseOverDebug(bool value) {
    if (value) {
        if (!mouseOverDebugImpl_) {
            mouseOverDebugImpl_ = std::make_unique<StageMouseOverDebug>();
        }
    } else {
        mouseOverDebugImpl_.reset();
    }
}

void UncivStage::setSceneDebugMode() {
    const SceneDebugMode mode = BaseScreen::enableSceneDebug;
    setDebugAll(mode == SceneDebugMode::All);
    setDebugUnderMouse(mode == SceneDebugMode::Tables || mode == SceneDebugMode::All);
    setDebugParentUnderMouse(false);
    setDebugTableUnderMouse(mode == SceneDebugMode::Tables);
    setMouseOverDebug(isActive(mode));
}

void UncivStage::dispose() {
    events_.stopReceiving();
    gdx::Stage::dispose();
    // Stage does not own the batch supplied to its constructor - the shared BaseScreen::batch
    // outlives all stages.
    // Act once after clearing children so mouse-over actor references are reset.
    gdx::Stage::act(0.0f);
}

void UncivStage::drawStageContents() {
    if (!batch_) {
        gdx::Stage::draw();
        return;
    }
    auto root = getRoot();
    if (!root) {
        return;
    }
    if (auto* textureArrayBatch = TextureArraySpriteBatch::findByBatch(batch_.get())) {
        textureArrayBatch->begin();
        root->draw(*textureArrayBatch, 1.0f);
        textureArrayBatch->end();
    } else {
        batch_->begin();
        root->draw(*batch_, 1.0f);
        batch_->end();
    }
}

void UncivStage::draw() {
    crashhandling::wrapCrashHandlingUnit([this]() {
        drawStageContents();
    })();
    if (mouseOverDebugImpl_) {
        mouseOverDebugImpl_->draw(*this, batch_.get());
    }
}

void UncivStage::act() {
    crashhandling::wrapCrashHandlingUnit([this]() {
        const float rawDelta = gdx::Gdx::isInitialized()
            ? gdx::Gdx::graphics().getDeltaTime()
            : (1.0f / 60.0f);
        const float delta = std::min(rawDelta, 1.0f / 30.0f);

        if (performPointerEnterExitEvents) {
            gdx::Stage::act(delta);
        } else {
            if (auto root = getRoot()) {
                root->act(delta);
            }
        }
    })();
}

void UncivStage::act(float delta) {
    crashhandling::wrapCrashHandlingUnit([this, delta]() {
        gdx::Stage::act(delta);
    })();
}

bool UncivStage::touchDown(int screenX, int screenY, int pointer, int button) {
    if (mouseOverDebugImpl_) {
        mouseOverDebugImpl_->touchDown(*this, screenX, screenY, pointer, button);
    }
    if (const auto virtualKey = components::input::VirtualMouseButtonKeysUtil::fromButton(button)) {
        if (components::input::VirtualMouseButtonKeysUtil::keyDown(*virtualKey) == true) {
            return true;
        }
    }
    return crashhandling::wrapCrashHandling([this, screenX, screenY, pointer, button]() {
        return gdx::Stage::touchDown(screenX, screenY, pointer, button);
    })().value_or(true);
}

bool UncivStage::touchDragged(int screenX, int screenY, int pointer) {
    return crashhandling::wrapCrashHandling([this, screenX, screenY, pointer]() {
        return gdx::Stage::touchDragged(screenX, screenY, pointer);
    })().value_or(true);
}

bool UncivStage::touchUp(int screenX, int screenY, int pointer, int button) {
    if (const auto virtualKey = components::input::VirtualMouseButtonKeysUtil::fromButton(button)) {
        if (components::input::VirtualMouseButtonKeysUtil::keyUp(*virtualKey) == true) {
            return true;
        }
    }
    return crashhandling::wrapCrashHandling([this, screenX, screenY, pointer, button]() {
        return gdx::Stage::touchUp(screenX, screenY, pointer, button);
    })().value_or(true);
}

bool UncivStage::mouseMoved(int screenX, int screenY) {
    return crashhandling::wrapCrashHandling([this, screenX, screenY]() {
        return gdx::Stage::mouseMoved(screenX, screenY);
    })().value_or(true);
}

bool UncivStage::scrolled(float amountX, float amountY) {
    return crashhandling::wrapCrashHandling([this, amountX, amountY]() {
        return gdx::Stage::scrolled(amountX, amountY);
    })().value_or(true);
}

bool UncivStage::deferKeyEvent(std::function<bool()> handler) {
    const bool isAndroid = gdx::Gdx::isInitialized() &&
                           gdx::Gdx::app().getType() == gdx::ApplicationType::Android;
    const bool focusIsTextField =
        dynamic_cast<gdx::TextField*>(getKeyboardFocus()) != nullptr;

    if (!isAndroid || !focusIsTextField) {
        return crashhandling::wrapCrashHandling<bool>(std::move(handler))().value_or(true);
    }

    gdx::Gdx::app().postRunnable([fn = std::move(handler)]() mutable {
        (void)crashhandling::wrapCrashHandling<bool>(std::move(fn))();
    });
    return true;
}

bool UncivStage::keyDown(int keyCode) {
    return deferKeyEvent([this, keyCode]() {
        return gdx::Stage::keyDown(keyCode);
    });
}

bool UncivStage::keyUp(int keyCode) {
    return deferKeyEvent([this, keyCode]() {
        return gdx::Stage::keyUp(keyCode);
    });
}

bool UncivStage::keyTyped(char character) {
    return deferKeyEvent([this, character]() {
        return gdx::Stage::keyTyped(character);
    });
}

} // namespace unciv::ui::screens::basescreen
