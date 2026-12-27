#include "unciv/ui/screens/savescreens/QuickSave.hpp"

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/UncivExceptions.hpp"
#include "unciv/logic/files/UncivFiles.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/components/widgets/WrappableLabel.hpp"
#include "unciv/ui/screens/savescreens/LoadGameScreen.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <exception>
#include <memory>
#include <mutex>
#include <new>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::savescreens {

namespace {

std::mutex& quickSaveHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

QuickSave::RuntimeHooks& quickSaveHooksSlot() {
    static QuickSave::RuntimeHooks hooks;
    return hooks;
}

gdx::Stage* resolveCurrentScreenStage() {
    if (!UncivGame::isCurrentInitialized()) {
        return nullptr;
    }
    const auto screen = UncivGame::current().getScreen();
    if (!screen) {
        return nullptr;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getScreenStage) {
        return gameHooks.getScreenStage(*screen);
    }
    return nullptr;
}

QuickSave::PopupHandle openStageToastFallback(const std::string& message) {
    QuickSave::PopupHandle handle;
    gdx::Stage* stage = resolveCurrentScreenStage();
    if (stage == nullptr) {
        return handle;
    }

    auto toastTable = std::make_shared<gdx::Table>();
    toastTable->setName("ToastPopup");
    toastTable->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.1f, 0.1f, 0.15f, 0.9f)));
    toastTable->pad(12.0f);

    auto label = std::make_shared<components::widgets::ColorMarkupLabel>(message);
    label->setWrap(true);
    label->setAlignment(gdx::Align::center);
    toastTable->add(label).width(stage->getWidth() * 0.5f);
    toastTable->pack();
    toastTable->setPosition(
        (stage->getWidth() - toastTable->getWidth()) * 0.5f,
        stage->getHeight() - (toastTable->getHeight() + 20.0f));
    toastTable->addAction(gdx::Actions::sequence({
        gdx::Actions::delay(2.0f),
        gdx::Actions::removeActor()
    }));
    stage->addActor(toastTable);

    std::weak_ptr<gdx::Table> weakToast = toastTable;
    handle.close = [weakToast]() {
        if (auto locked = weakToast.lock()) {
            locked->remove();
        }
    };
    return handle;
}

QuickSave::PopupHandle openStageLoadingFallback() {
    QuickSave::PopupHandle handle;
    gdx::Stage* stage = resolveCurrentScreenStage();
    if (stage == nullptr) {
        return handle;
    }

    auto popup = std::make_shared<gdx::Table>();
    popup->setName("LoadingPopup");
    popup->setFillParent(true);
    popup->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.0f, 0.0f, 0.0f, 0.65f)));

    auto inner = std::make_shared<gdx::Table>();
    inner->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.08f, 0.12f, 0.22f, 0.95f)));
    inner->pad(20.0f);

    const float labelWidth = stage->getWidth() * 0.5f;
    auto label = std::make_shared<components::widgets::WrappableLabel>(
        Constants::loading, labelWidth);
    label->setAlignment(gdx::Align::center);
    inner->add(label).width(labelWidth);
    popup->add(inner);
    popup->pack();
    stage->addActor(popup);

    std::weak_ptr<gdx::Table> weakPopup = popup;
    handle.close = [weakPopup]() {
        if (auto locked = weakPopup.lock()) {
            locked->remove();
        }
    };
    return handle;
}

QuickSave::PopupHandle openWorldScreenToast(const std::string& message,
                                            worldscreen::WorldScreen& screen) {
    const QuickSave::RuntimeHooks hooks = QuickSave::getRuntimeHooks();
    if (hooks.showWorldScreenToast) {
        return hooks.showWorldScreenToast(message, screen);
    }
    return openStageToastFallback(message);
}

QuickSave::PopupHandle openMainMenuToast(const std::string& message,
                                         mainmenuscreen::MainMenuScreen& screen) {
    const QuickSave::RuntimeHooks hooks = QuickSave::getRuntimeHooks();
    if (hooks.showMainMenuToast) {
        return hooks.showMainMenuToast(message, screen);
    }
    return openStageToastFallback(message);
}

QuickSave::PopupHandle openMainMenuLoadingPopup(mainmenuscreen::MainMenuScreen& screen) {
    const QuickSave::RuntimeHooks hooks = QuickSave::getRuntimeHooks();
    if (hooks.showMainMenuLoadingPopup) {
        return hooks.showMainMenuLoadingPopup(screen);
    }
    return openStageLoadingFallback();
}

void stopWorldScreenAutoPlay(worldscreen::WorldScreen& screen) {
    const QuickSave::RuntimeHooks hooks = QuickSave::getRuntimeHooks();
    if (hooks.stopAutoPlay) {
        hooks.stopAutoPlay(screen);
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.stopWorldScreenAutoPlay) {
        gameHooks.stopWorldScreenAutoPlay(screen);
    }
}

UncivGame* resolveMainMenuGame(mainmenuscreen::MainMenuScreen& screen) {
    const QuickSave::RuntimeHooks hooks = QuickSave::getRuntimeHooks();
    if (hooks.getMainMenuGame) {
        if (UncivGame* g = hooks.getMainMenuGame(screen)) {
            return g;
        }
    }
    return UncivGame::currentOrNull();
}

} // namespace

void QuickSave::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(quickSaveHooksMutex());
    quickSaveHooksSlot() = std::move(hooks);
}

QuickSave::RuntimeHooks QuickSave::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(quickSaveHooksMutex());
    return quickSaveHooksSlot();
}

void QuickSave::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(quickSaveHooksMutex());
    quickSaveHooksSlot() = RuntimeHooks{};
}

void QuickSave::save(logic::GameInfo& gameInfo, worldscreen::WorldScreen& screen) {
    // See #10353 - we don't support locally saving an online multiplayer game
    if (gameInfo.gameParameters.isOnlineMultiplayer) {
        return;
    }
    if (!UncivGame::isCurrentInitialized() || !UncivGame::current().files) {
        return;
    }

    auto files = UncivGame::current().files;
    auto toast = std::make_shared<PopupHandle>(openWorldScreenToast("Quicksaving...", screen));
    logic::GameInfo* gameInfoPtr = &gameInfo;
    worldscreen::WorldScreen* screenPtr = &screen;

    utils::Concurrency::runOnNonDaemonThreadPool(
        "QuickSaveGame", [files, gameInfoPtr, screenPtr, toast]() {
            files->saveGame(*gameInfoPtr, "QuickSave", [screenPtr, toast](std::exception_ptr ex) {
                utils::Concurrency::runOnGLThread([screenPtr, toast, ex]() {
                    if (toast->close) {
                        toast->close();
                    }
                    if (ex) {
                        openWorldScreenToast("Could not save game!", *screenPtr);
                    } else {
                        openWorldScreenToast("Quicksave successful.", *screenPtr);
                    }
                });
            });
        });
}

void QuickSave::load(worldscreen::WorldScreen& screen) {
    stopWorldScreenAutoPlay(screen);
    if (!UncivGame::isCurrentInitialized() || !UncivGame::current().files) {
        return;
    }

    auto files = UncivGame::current().files;
    auto toast = std::make_shared<PopupHandle>(openWorldScreenToast("Quickloading...", screen));
    worldscreen::WorldScreen* screenPtr = &screen;

    utils::Concurrency::run(
        "QuickLoadGame", [files, screenPtr, toast](utils::CoroutineScope& scope) {
            try {
                auto loadedGame =
                    std::make_shared<logic::GameInfo>(files->loadGameByName("QuickSave"));
                utils::launchOnGLThread(
                    scope, [screenPtr, toast, loadedGame = std::move(loadedGame)]() mutable {
                        if (toast->close) {
                            toast->close();
                        }
                        if (UncivGame::isCurrentInitialized()) {
                            UncivGame::current().loadGame(std::move(loadedGame));
                        }
                        openWorldScreenToast("Quickload successful.", *screenPtr);
                    });
            } catch (...) {
                std::exception_ptr exPtr = std::current_exception();
                utils::Log::error("Exception while quickloading", exPtr);
                const auto [message, isUserFixable] =
                    LoadGameScreen::getLoadExceptionMessage(exPtr);
                (void)isUserFixable;
                utils::launchOnGLThread(scope, [screenPtr, toast, message]() {
                    if (toast->close) {
                        toast->close();
                    }
                    openWorldScreenToast(message, *screenPtr);
                });
            }
        });
}

void QuickSave::autoLoadGame(mainmenuscreen::MainMenuScreen& screen) {
    auto loadingPopup = std::make_shared<PopupHandle>(openMainMenuLoadingPopup(screen));
    mainmenuscreen::MainMenuScreen* screenPtr = &screen;

    utils::Concurrency::run("autoLoadGame", [screenPtr, loadingPopup](utils::CoroutineScope& scope) {
        // Load game from file to class on separate thread to avoid ANR...
        auto outOfMemory = [&scope, screenPtr, loadingPopup]() {
            utils::launchOnGLThread(scope, [screenPtr, loadingPopup]() {
                if (loadingPopup->close) {
                    loadingPopup->close();
                }
                openMainMenuToast("Not enough memory on phone to load game!", *screenPtr);
            });
        };

        UncivGame* game = resolveMainMenuGame(*screenPtr);
        std::shared_ptr<logic::GameInfo> savedGame;
        try {
            if (game == nullptr || !game->files) {
                throw std::runtime_error("UncivFiles is not initialized");
            }
            savedGame =
                std::make_shared<logic::GameInfo>(game->files->autosaves.loadLatestAutosave());
        } catch (const std::bad_alloc&) {
            outOfMemory();
            return;
        } catch (...) {
            std::exception_ptr exPtr = std::current_exception();
            utils::Log::error("Could not autoload game", exPtr);
            utils::launchOnGLThread(scope, [screenPtr, loadingPopup, exPtr]() {
                if (loadingPopup->close) {
                    loadingPopup->close();
                }
                const auto [message, isUserFixable] =
                    LoadGameScreen::getLoadExceptionMessage(exPtr, "Cannot resume game!");
                (void)isUserFixable;
                openMainMenuToast(message, *screenPtr);
            });
            return;
        }

        if (savedGame->gameParameters.isOnlineMultiplayer) {
            try {
                if (game == nullptr || !game->onlineMultiplayer) {
                    throw std::runtime_error("Multiplayer is not initialized");
                }
                game->onlineMultiplayer->downloadGame(savedGame);
            } catch (const std::bad_alloc&) {
                outOfMemory();
            } catch (const logic::UncivShowableException&) {
                std::exception_ptr exPtr = std::current_exception();
                const auto [message, isUserFixable] =
                    LoadGameScreen::getLoadExceptionMessage(exPtr);
                (void)isUserFixable;
                utils::launchOnGLThread(scope, [screenPtr, loadingPopup, message]() {
                    if (loadingPopup->close) {
                        loadingPopup->close();
                    }
                    openMainMenuToast(message, *screenPtr);
                });
            } catch (...) {
                std::exception_ptr exPtr = std::current_exception();
                utils::Log::error("Could not autoload game", exPtr);
                const auto [message, isUserFixable] =
                    LoadGameScreen::getLoadExceptionMessage(exPtr);
                (void)isUserFixable;
                utils::launchOnGLThread(scope, [screenPtr, loadingPopup, message]() {
                    if (loadingPopup->close) {
                        loadingPopup->close();
                    }
                    openMainMenuToast(message, *screenPtr);
                });
            }
        } else {
            try {
                if (game == nullptr) {
                    throw std::runtime_error("UncivGame is not initialized");
                }
                game->loadGame(savedGame);
                // It's no longer on stage, but having an event receiver would keep it alive
                if (loadingPopup->close) {
                    loadingPopup->close();
                }
            } catch (const std::bad_alloc&) {
                outOfMemory();
            } catch (...) {
                std::exception_ptr exPtr = std::current_exception();
                utils::launchOnGLThread(scope, [screenPtr, loadingPopup, exPtr]() {
                    utils::Log::error("Could not autoload game", exPtr);
                    if (loadingPopup->close) {
                        loadingPopup->close();
                    }
                    openMainMenuToast("Cannot resume game!", *screenPtr);
                });
            }
        }
    });
}

} // namespace unciv::ui::screens::savescreens
