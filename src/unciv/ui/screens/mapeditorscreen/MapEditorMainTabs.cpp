#include "unciv/ui/screens/mapeditorscreen/MapEditorMainTabs.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/logic/files/MapSaver.hpp"
#include "unciv/models/ruleset/RulesetCache.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/mapeditorscreen/MapEditorScreen.hpp"

#include <limits>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>

namespace unciv::ui::screens::mapeditorscreen {

namespace {

std::mutex& mainTabsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

MapEditorMainTabs::RuntimeHooks& mainTabsHooksSlot() {
    static MapEditorMainTabs::RuntimeHooks hooks;
    return hooks;
}

template <typename R, typename C, typename A0, typename A1, typename A2, typename A3, typename A4,
          typename A5, typename A6, typename A7, typename A8, typename A9>
A7 extractAddPageShortcutParam(R (C::*)(A0, A1, A2, A3, A4, A5, A6, A7, A8, A9));

using PagerShortcutKeyT =
    decltype(extractAddPageShortcutParam(&components::widgets::TabbedPager::addPage));

template <typename KeyT>
KeyT makePagerCtrlShortcut(char letter) {
    const auto realKey = components::input::KeyCharAndCode::ctrl(letter);
    if constexpr (std::is_same_v<KeyT, components::input::KeyCharAndCode>) {
        return realKey;
    } else if constexpr (requires { KeyT::ctrl(letter); }) {
        return KeyT::ctrl(letter);
    } else if constexpr (std::is_constructible_v<KeyT, char, int>) {
        return KeyT(realKey.character, realKey.code);
    } else {
        return KeyT{};
    }
}

std::shared_ptr<gdx::Actor> ensureActor(std::shared_ptr<gdx::Actor> actor) {
    return actor ? std::move(actor) : std::make_shared<gdx::Table>();
}

} // namespace

MapEditorMainTabs::MapEditorMainTabs(MapEditorScreen& editorScreen)
    : components::widgets::TabbedPager(
          /*minimumWidth=*/0.0f,
          /*maximumWidth=*/(std::numeric_limits<float>::max)(),
          /*minimumHeight=*/editorScreen.getStage().getHeight(),
          /*maximumHeight=*/editorScreen.getStage().getHeight(),
          /*headerFontSize=*/24,
          /*headerFontColor=*/gdx::Color::WHITE,
          /*highlightColor=*/gdx::Color::BLUE,
          /*backgroundColor=*/std::nullopt,
          /*headerPadding=*/10.0f,
          /*separatorColor=*/gdx::Color::CLEAR,
          /*shortcutScreen=*/nullptr,
          /*capacity=*/7) {
    const RuntimeHooks hooks = getRuntimeHooks();

    std::shared_ptr<gdx::Actor> viewActor;
    std::shared_ptr<gdx::Actor> generateActor;
    std::shared_ptr<gdx::Actor> editActor;
    std::shared_ptr<gdx::Actor> loadActor;
    std::shared_ptr<gdx::Actor> saveActor;
    std::shared_ptr<gdx::Actor> modsActor;
    std::shared_ptr<gdx::Actor> optionsActor;

    if (hooks.createViewTab) {
        auto created = hooks.createViewTab(editorScreen);
        view = std::move(created.tab);
        viewActor = std::move(created.actor);
    }
    if (hooks.createGenerateTab) {
        auto created = hooks.createGenerateTab(editorScreen, headerHeight_);
        generate = std::move(created.tab);
        generateActor = std::move(created.actor);
    }
    if (hooks.createEditTab) {
        auto created = hooks.createEditTab(editorScreen, headerHeight_);
        edit = std::move(created.tab);
        editActor = std::move(created.actor);
    }
    if (hooks.createLoadTab) {
        auto created = hooks.createLoadTab(editorScreen, headerHeight_);
        load = std::move(created.tab);
        loadActor = std::move(created.actor);
    }
    if (hooks.createSaveTab) {
        auto created = hooks.createSaveTab(editorScreen, headerHeight_);
        save = std::move(created.tab);
        saveActor = std::move(created.actor);
    }
    if (hooks.createModsTab) {
        auto created = hooks.createModsTab(editorScreen);
        mods = std::move(created.tab);
        modsActor = std::move(created.actor);
    }
    if (hooks.createOptionsTab) {
        auto created = hooks.createOptionsTab(editorScreen);
        options = std::move(created.tab);
        optionsActor = std::move(created.actor);
    }

    setPrefWidth(editorScreen.getToolsWidth());

    auto addTabWithShortcut = [this](const std::string& caption,
                                     std::shared_ptr<gdx::Actor> content,
                                     const std::string& iconPath,
                                     char ctrlLetter,
                                     bool disabled = false) {
        const int idx = addPage(caption,
                                ensureActor(std::move(content)),
                                images::ImageGetter::getImage(iconPath),
                                25.0f,
                                -1,
                                false,
                                disabled,
                                makePagerCtrlShortcut<PagerShortcutKeyT>(ctrlLetter));
        if (idx >= 0) {
            if (const auto btn = getPageButton(idx)) {
                const auto key = components::input::KeyCharAndCode::ctrl(ctrlLetter);
                auto& dispatcher = components::input::keyShortcuts(*btn);
                if (!dispatcher.contains(key)) {
                    dispatcher.add(key);
                }
            }
        }
    };

    addTabWithShortcut("View", std::move(viewActor), "OtherIcons/Search", 'i');
    addTabWithShortcut("Generate", std::move(generateActor), "OtherIcons/New", 'n');
    addTabWithShortcut("Edit", std::move(editActor), "OtherIcons/Terrains", 'e');
    addTabWithShortcut("Load",
                       std::move(loadActor),
                       "OtherIcons/Load",
                       'l',
                       isLoadTabNoMapsAvailable());
    addTabWithShortcut("Save", std::move(saveActor), "OtherIcons/Checkmark", 's');
    addTabWithShortcut("Mods", std::move(modsActor), "OtherIcons/Mods", 'd');
    addTabWithShortcut("Options", std::move(optionsActor), "OtherIcons/Settings", 'o');

    selectPage(0);

    if (headerScroll) {
        headerScroll->setFadeScrollBars(false);
    }
}

void MapEditorMainTabs::selectGeneratePage(int index) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (generate && hooks.generateTabSelectPage) {
        hooks.generateTabSelectPage(*generate, index);
    }
}

void MapEditorMainTabs::paintTilesWithBrush(logic::map::tile::Tile& centerTile) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (edit && hooks.editTabPaintTilesWithBrush) {
        hooks.editTabPaintTilesWithBrush(*edit, centerTile);
    }
}

void MapEditorMainTabs::updateOptionsTab() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (options && hooks.optionsTabUpdate) {
        hooks.optionsTabUpdate(*options);
    }
}

bool MapEditorMainTabs::isLoadTabNoMapsAvailable() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (load && hooks.loadTabNoMapsAvailable) {
        return hooks.loadTabNoMapsAvailable(*load);
    }
    return fallbackNoMapsAvailable();
}

bool MapEditorMainTabs::fallbackNoMapsAvailable() {
    if (!logic::files::MapSaver::getMaps().empty()) {
        return false;
    }
    for (const auto& [rulesetName, ruleset] : models::ruleset::RulesetCache::instance()) {
        (void)rulesetName;
        if (!ruleset.folderLocation.has_value()) {
            continue;
        }
        const gdx::FileHandle mapsFolder =
            ruleset.folderLocation->child(logic::files::MapSaver::mapsFolder);
        if (mapsFolder.exists() && !mapsFolder.list().empty()) {
            return false;
        }
    }
    return true;
}

void MapEditorMainTabs::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(mainTabsHooksMutex());
    mainTabsHooksSlot() = std::move(hooks);
}

MapEditorMainTabs::RuntimeHooks MapEditorMainTabs::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mainTabsHooksMutex());
    return mainTabsHooksSlot();
}

void MapEditorMainTabs::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(mainTabsHooksMutex());
    mainTabsHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::mapeditorscreen
