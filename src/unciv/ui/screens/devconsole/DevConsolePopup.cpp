#include "unciv/ui/screens/devconsole/DevConsolePopup.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Input.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/basescreen/UncivStage.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::devconsole {

namespace {

std::mutex& devConsoleHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

DevConsolePopup::RuntimeHooks& devConsoleHooksSlot() {
    static DevConsolePopup::RuntimeHooks hooks;
    return hooks;
}

std::string removeFromEnd(const std::string& str, int count) {
    const int newLen = std::max(0, static_cast<int>(str.size()) - count);
    return str.substr(0, static_cast<std::size_t>(newLen));
}

int lastIndexOfSpace(const std::string& text, int fromIndex) noexcept {
    if (text.empty() || fromIndex < 0) {
        return -1;
    }
    const std::size_t startPos =
        std::min(static_cast<std::size_t>(fromIndex), text.size() - 1);
    const std::size_t found = text.rfind(' ', startPos);
    return found == std::string::npos ? -1 : static_cast<int>(found);
}

int indexOfSpace(const std::string& text, int fromIndex) noexcept {
    const std::size_t startPos =
        fromIndex <= 0 ? 0u : static_cast<std::size_t>(fromIndex);
    if (startPos >= text.size()) {
        return -1;
    }
    const std::size_t found = text.find(' ', startPos);
    return found == std::string::npos ? -1 : static_cast<int>(found);
}

} // namespace

// --- Nested HistoryPopup (defined outside enclosing class body) ---

class DevConsolePopup::HistoryPopup : public popups::Popup {
public:
    explicit HistoryPopup(DevConsolePopup& owner)
        : popups::Popup(owner.stageToShowOn), owner_(owner) {
        const auto& entries = owner_.history();
        const auto extHooks = components::extensions::getScene2dExtensionsHooks();
        const gdx::Label::LabelStyle labelStyle =
            extHooks.getDefaultLabelStyle ? extHooks.getDefaultLabelStyle()
                                          : gdx::Label::LabelStyle{};

        for (std::size_t index = 0; index < entries.size(); ++index) {
            auto label = std::make_shared<gdx::Label>(entries[index], labelStyle);
            const int entryIndex = static_cast<int>(index);
            components::input::onClick(*label, [this, entryIndex]() {
                owner_.currentHistoryEntry_ = entryIndex;
                owner_.navigateHistory(0);
                close();
            });
            add(label).row();
        }

        clickBehindToClose = true;
        if (owner_.settings_ != nullptr && owner_.settings_->forbidPopupClickBehindToClose) {
            addCloseButton();
        }
        showListeners.push_back([this]() {
            if (gdx::ScrollPane* scrollPane = getScrollPane()) {
                scrollPane->setScrollY(scrollPane->getMaxY());
            }
        });
    }

    ~HistoryPopup() override = default;

private:
    DevConsolePopup& owner_;
};

// --- RuntimeHooks management ---

void DevConsolePopup::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(devConsoleHooksMutex());
    devConsoleHooksSlot() = std::move(hooks);
}

DevConsolePopup::RuntimeHooks DevConsolePopup::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(devConsoleHooksMutex());
    return devConsoleHooksSlot();
}

void DevConsolePopup::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(devConsoleHooksMutex());
    devConsoleHooksSlot() = RuntimeHooks{};
}

// --- Static command enumeration for testing ---

std::vector<DevConsolePopup::ConsoleCommandTestingDescriptor>
DevConsolePopup::enumerateCommands() {
    std::vector<ConsoleCommandTestingDescriptor> out;
    ConsoleCommandRoot root;
    enumerateCommandsRecursive(0, root, {}, out);
    return out;
}

void DevConsolePopup::enumerateCommandsRecursive(
    int level,
    const ConsoleCommand& node,
    const std::vector<std::string>& nodes,
    std::vector<ConsoleCommandTestingDescriptor>& out) {
    if (const auto* action = dynamic_cast<const ConsoleAction*>(&node)) {
        out.push_back(ConsoleCommandTestingDescriptor{nodes, action->format});
    } else if (const auto* commandNode = dynamic_cast<const ConsoleCommandNode*>(&node)) {
        for (const auto& [name, subnode] : commandNode->subcommands) {
            if (!subnode) {
                continue;
            }
            std::vector<std::string> subnodes = nodes;
            subnodes.push_back(name);
            enumerateCommandsRecursive(level + 1, *subnode, subnodes, out);
        }
    }
}

// --- Static WorldScreen resolution helpers ---

gdx::Stage& DevConsolePopup::resolveWorldScreenStage(worldscreen::WorldScreen& screenRef) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getStage) {
        if (gdx::Stage* st = hooks.getStage(screenRef)) {
            return *st;
        }
    }

    const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (UncivGame::isCurrentInitialized()) {
        if (auto ws = UncivGame::current().worldScreen();
            ws && ws.get() == &screenRef && gameHooks.worldScreenToBaseScreen) {
            if (auto base = gameHooks.worldScreenToBaseScreen(ws)) {
                if (gameHooks.getScreenStage) {
                    if (gdx::Stage* st = gameHooks.getScreenStage(*base)) {
                        return *st;
                    }
                }
                if (base->getStagePtr()) {
                    return base->getStage();
                }
            }
        }
        if (auto currentScreen = UncivGame::current().getScreen()) {
            if (gameHooks.getScreenStage) {
                if (gdx::Stage* st = gameHooks.getScreenStage(*currentScreen)) {
                    return *st;
                }
            }
            if (currentScreen->getStagePtr()) {
                return currentScreen->getStage();
            }
        }
    }

    throw std::logic_error(
        "DevConsolePopup::resolveWorldScreenStage: no stage hook registered for WorldScreen");
}

logic::GameInfo* DevConsolePopup::resolveWorldScreenGameInfo(worldscreen::WorldScreen& screenRef) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getGameInfo) {
        if (logic::GameInfo* gi = hooks.getGameInfo(screenRef)) {
            return gi;
        }
    }

    const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto gi = gameHooks.getWorldScreenGameInfo(screenRef)) {
            return gi.get();
        }
    }

    if (UncivGame::isCurrentInitialized() && UncivGame::current().gameInfo) {
        return UncivGame::current().gameInfo.get();
    }

    return nullptr;
}

models::metadata::GameSettings* DevConsolePopup::resolveWorldScreenSettings(
    worldscreen::WorldScreen& screenRef) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.getSettings) {
        if (models::metadata::GameSettings* settingsPtr = hooks.getSettings(screenRef)) {
            return settingsPtr;
        }
    }

    if (UncivGame::isCurrentInitialized()) {
        return &UncivGame::current().settings;
    }

    return nullptr;
}

// --- Constructor ---

DevConsolePopup::DevConsolePopup(worldscreen::WorldScreen& screenRef)
    : popups::Popup(resolveWorldScreenStage(screenRef), popups::Popup::Scrollability::DevConsole),
      screen(&screenRef),
      textField(std::make_shared<components::widgets::UncivTextField>("")),
      gameInfo(resolveWorldScreenGameInfo(screenRef)),
      settings_(resolveWorldScreenSettings(screenRef)),
      responseLabel_(components::extensions::toLabel("", gdx::Color::RED)),
      inputWrapper_(std::make_shared<gdx::Table>()),
      uniqueBuilderButton_(components::extensions::toImageButton(
          "OtherIcons/Settings", 32.0f, 40.0f, gdx::Color::GRAY, gdx::Color::GOLD)),
      commandRoot_(std::make_unique<ConsoleCommandRoot>()) {
    if (settings_ == nullptr) {
        throw std::logic_error(
            "DevConsolePopup: unable to resolve GameSettings for WorldScreen");
    }
    if (gameInfo == nullptr) {
        throw std::logic_error(
            "DevConsolePopup: unable to resolve GameInfo for WorldScreen");
    }

    currentHistoryEntry_ = static_cast<int>(history().size());
    responseLabel_->setWrap(true);

    // Use untranslated text here! The entire console, including messages, should stay English.
    // "Developer Console" has a translation from KeyboardBinding.DeveloperConsole, so `{}`
    // preserves the untranslated kludge.
    add(components::extensions::toLabel(
            "Developer Console {}", gdx::Color::WHITE, Constants::headingFontSize))
        .growX();
    add(components::extensions::toCheckBox(
            "Keep open {}", keepOpen(), [this](bool checked) { setKeepOpen(checked); }))
        .right()
        .row();

    textField->setMaxLength(1000);
    inputWrapper_->defaults().space(5.0f);
    if (!GUI::keyboardAvailable()) {
        inputWrapper_->add(getAutocompleteButton());
    }
    inputWrapper_->add(textField).growX();
    if (!GUI::keyboardAvailable()) {
        inputWrapper_->add(getHistoryButtons());
    }

    add(inputWrapper_).minWidth(stageToShowOn.getWidth() / 2.0f).growX().colspan(2).row();

    // Without this, console popup will always contain the key used to open it.
    std::weak_ptr<components::widgets::UncivTextField> weakTextField = textField;
    textField->addAction(gdx::Actions::delay(
        0.05f,
        gdx::Actions::run([weakTextField]() {
            if (auto locked = weakTextField.lock()) {
                locked->setText("");
            }
        })));

    add(responseLabel_)
        .colspan(2)
        .minWidth(innerTable->getPrefWidth())
        .maxWidth(stageToShowOn.getWidth() * 0.8f);

    uniqueBuilderButton_->setVisible(false);
    uniqueBuilderButton_->getColor().a = 0.0f;
    components::input::onClick(*uniqueBuilderButton_, [this]() {
        const std::vector<CliInput> params = CliInput::splitToCliInput(textField->getText());
        const models::ruleset::unique::UniqueTarget target =
            (!params.empty() && params.front().content == "unit")
                ? models::ruleset::unique::UniqueTarget::UnitTriggerable
                : models::ruleset::unique::UniqueTarget::Triggerable;
        const std::string initialText = params.size() > 2 ? params[2].content : "";

        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.openUniqueBuilderScreen && screen != nullptr && gameInfo != nullptr) {
            std::weak_ptr<components::widgets::UncivTextField> weakField = textField;
            hooks.openUniqueBuilderScreen(
                *screen,
                gameInfo->ruleset,
                target,
                initialText,
                [weakField, params](const std::string& chosenUnique) {
                    if (auto locked = weakField.lock()) {
                        std::vector<std::string> prefix;
                        const std::size_t takeCount = std::min<std::size_t>(2, params.size());
                        prefix.reserve(takeCount);
                        for (std::size_t i = 0; i < takeCount; ++i) {
                            prefix.push_back(params[i].toString());
                        }
                        locked->setText(gdx::str::join(prefix, " ") + " \"" + chosenUnique + "\"");
                        locked->setCursorPosition(1000);
                    }
                });
        }
    });
    inputWrapper_->addActor(uniqueBuilderButton_);

    components::input::keyShortcuts(*this).add(
        components::input::KeyCharAndCode::BACK, [this]() { close(); });

    auto& textFieldShortcuts = components::input::keyShortcuts(*textField);
    textFieldShortcuts.add(gdx::Input::Keys::ENTER, [this]() { onEnter(); });
    textFieldShortcuts.add(components::input::KeyCharAndCode::TAB, [this]() { onAutocomplete(); });
    textFieldShortcuts.add(
        components::input::KeyCharAndCode::ctrlFromCode(gdx::Input::Keys::BACKSPACE),
        [this]() { onAltDelete(); });
    textFieldShortcuts.add(
        components::input::KeyCharAndCode::ctrlFromCode(gdx::Input::Keys::RIGHT),
        [this]() { onAltRight(); });
    textFieldShortcuts.add(
        components::input::KeyCharAndCode::ctrlFromCode(gdx::Input::Keys::LEFT),
        [this]() { onAltLeft(); });

    components::input::keyShortcuts(*this).add(
        gdx::Input::Keys::UP, [this]() { navigateHistory(-1); });
    components::input::keyShortcuts(*this).add(
        gdx::Input::Keys::DOWN, [this]() { navigateHistory(1); });

    open(true);

    stageToShowOn.setKeyboardFocus(textField.get());
}

// --- Overrides & UI helpers ---

void DevConsolePopup::validate() {
    popups::Popup::validate();
    uniqueBuilderButton_->setPosition(
        textField->getX() + textField->getWidth() - 5.0f,
        textField->getY() + textField->getHeight() / 2.0f,
        gdx::Align::right);
}

std::vector<std::string>& DevConsolePopup::history() {
    return settings_->consoleCommandHistory;
}

const std::vector<std::string>& DevConsolePopup::history() const {
    return settings_->consoleCommandHistory;
}

bool DevConsolePopup::keepOpen() const {
    return settings_->keepConsoleOpen;
}

void DevConsolePopup::setKeepOpen(bool value) {
    settings_->keepConsoleOpen = value;
}

std::shared_ptr<gdx::Group> DevConsolePopup::getAutocompleteButton() {
    auto arrow = images::ImageGetter::getArrowImage();
    auto button = components::extensions::surroundWithCircle(
        arrow, 50.0f, true, gdx::Color::DARK_GRAY);
    components::input::onClick(*button, [this]() { onAutocomplete(); });
    return button;
}

std::shared_ptr<gdx::Actor> DevConsolePopup::getHistoryButtons() {
    auto group = std::make_shared<gdx::Table>();
    auto getArrow = [this](float rotation, int delta) {
        auto image = images::ImageGetter::getImage("OtherIcons/ForwardArrow");
        image->setName(delta > 0 ? "down" : "up");
        image->setScaling(gdx::Scaling::fillX);
        image->setSize(36.0f, 16.0f);
        image->setScale(0.75f, image->getScaleY());
        image->setOrigin(18.0f, 8.0f);
        image->setRotation(rotation);
        components::input::onClick(*image, [this, delta]() { navigateHistory(delta); });
        return image;
    };

    group->add(getArrow(90.0f, -1)).size(36.0f, 16.0f).padBottom(4.0f).row();
    group->add(getArrow(-90.0f, 1)).size(36.0f, 16.0f);
    group->setSize(40.0f, 40.0f);

    auto wrapped = components::extensions::surroundWithCircle(
        group, 50.0f, false, gdx::Color::DARK_GRAY);
    components::input::onRightClick(*wrapped, [this]() { showHistory(); });
    return wrapped;
}

void DevConsolePopup::onAutocomplete() {
    std::optional<std::pair<int, std::string>> completion;
    try {
        completion = getAutocomplete();
    } catch (const ConsoleErrorException& ex) {
        showResponse(ex.error, gdx::Color::RED);
        return;
    }
    if (!completion.has_value()) {
        return;
    }

    const auto& [toRemove, toAdd] = *completion;
    textField->setText(removeFromEnd(textField->getText(), toRemove) + toAdd);
    // Because setText resets cursor after paste; keep max sentinel mirroring upstream.
    textField->setCursorPosition(std::numeric_limits<int>::max());
    pack();
}

void DevConsolePopup::onAltDelete() {
    if (!components::extensions::isAltKeyPressed(gdx::Gdx::input())) {
        return;
    }

    std::shared_ptr<components::widgets::UncivTextField> field = textField;
    utils::Concurrency::runOnGLThread([field]() {
        const std::string text = field->getText();
        const int textLen = static_cast<int>(text.size());
        const int cursor = std::clamp(field->getCursorPosition(), 0, textLen);
        // cursor - 1 avoids catching the space we are currently positioned on
        const int lastSpace = lastIndexOfSpace(text, cursor - 1);
        if (lastSpace == -1) {
            field->setText(text.substr(static_cast<std::size_t>(cursor)));
            return;
        }
        // Keep the last space
        field->setText(text.substr(0, static_cast<std::size_t>(lastSpace + 1)) +
                       text.substr(static_cast<std::size_t>(cursor)));
        field->setCursorPosition(lastSpace + 1);
    });
}

void DevConsolePopup::onAltRight() {
    if (!components::extensions::isAltKeyPressed(gdx::Gdx::input())) {
        return;
    }

    std::shared_ptr<components::widgets::UncivTextField> field = textField;
    utils::Concurrency::runOnGLThread([field]() {
        const std::string text = field->getText();
        const int textLen = static_cast<int>(text.size());
        const int cursor = std::clamp(field->getCursorPosition(), 0, textLen);
        const int nextSpace = indexOfSpace(text, cursor);
        if (nextSpace == -1) {
            field->setCursorPosition(textLen);
            return;
        }
        field->setCursorPosition(nextSpace);
    });
}

void DevConsolePopup::onAltLeft() {
    if (!components::extensions::isAltKeyPressed(gdx::Gdx::input())) {
        return;
    }

    std::shared_ptr<components::widgets::UncivTextField> field = textField;
    utils::Concurrency::runOnGLThread([field]() {
        const std::string text = field->getText();
        const int textLen = static_cast<int>(text.size());
        const int cursor = std::clamp(field->getCursorPosition(), 0, textLen);
        const int previousSpace = lastIndexOfSpace(text, cursor - 1);
        if (previousSpace == -1) {
            field->setCursorPosition(0);
            return;
        }
        field->setCursorPosition(previousSpace);
    });
}

void DevConsolePopup::navigateHistory(int delta) {
    auto& entries = history();
    if (entries.empty()) {
        return;
    }
    const int maxIndex = static_cast<int>(entries.size()) - 1;
    currentHistoryEntry_ = std::clamp(currentHistoryEntry_ + delta, 0, maxIndex);
    textField->setText(entries[static_cast<std::size_t>(currentHistoryEntry_)]);
    textField->setCursorPosition(static_cast<int>(textField->getText().size()));
}

void DevConsolePopup::showHistory() {
    if (history().empty()) {
        return;
    }
    auto popup = std::make_shared<HistoryPopup>(*this);
    popup->open(true);
}

void DevConsolePopup::onEnter() {
    const DevConsoleResponse response = handleCommand();
    if (response.isOK) {
        setShouldUpdate(true);
        addHistory();
        hideUniqueBuilderButton();
        if (!keepOpen()) {
            close();
        } else {
            textField->setText("");
        }
        return;
    }
    showResponse(response.message, response.color);
}

void DevConsolePopup::addHistory() {
    const std::string text = textField->getText();
    if (gdx::str::isBlank(text)) {
        return;
    }
    auto& entries = history();
    if (!entries.empty() && gdx::str::equalsIgnoreCase(entries.back(), text)) {
        return;
    }
    if (static_cast<int>(entries.size()) >= maxHistorySize) {
        entries.erase(
            std::remove_if(entries.begin(),
                           entries.end(),
                           [&text](const std::string& item) {
                               return gdx::str::equalsIgnoreCase(item, text);
                           }),
            entries.end());
        if (static_cast<int>(entries.size()) >= maxHistorySize) {
            entries.erase(entries.begin());
        }
    }
    entries.push_back(textField->getText());
    currentHistoryEntry_ = static_cast<int>(entries.size());
}

void DevConsolePopup::showResponse(const std::optional<std::string>& message,
                                   const gdx::Color& color) {
    responseLabel_->setText(message.value_or(""));
    responseLabel_->getStyle().fontColor = color;
    innerTable->validate();
    const float newHeight = std::max(120.0f, std::min(innerTable->getPrefHeight(), maxPopupHeight));
    const auto& outerCells = getCells();
    if (!outerCells.empty() && outerCells.front()) {
        // Gdx quirks: otherwise the ScrollPane's new prefHeight won't be respected
        outerCells.front()->height(newHeight);
    }
    if (const auto& keyboard = textField->getOnscreenKeyboard()) {
        keyboard->show(*textField);
    }
    fitOrCenterContentIntoVisibleArea();
}

void DevConsolePopup::showUniqueBuilderButton() {
    if (uniqueBuilderButton_->isVisible()) {
        return;
    }
    uniqueBuilderButton_->setVisible(true);
    uniqueBuilderButton_->addAction(gdx::Actions::fadeIn(0.33f));
}

void DevConsolePopup::hideUniqueBuilderButton() {
    if (!uniqueBuilderButton_->isVisible()) {
        return;
    }
    std::weak_ptr<gdx::Group> weakButton = uniqueBuilderButton_;
    uniqueBuilderButton_->addAction(gdx::Actions::sequence(
        std::vector<std::shared_ptr<gdx::Action>>{
            gdx::Actions::fadeOut(0.33f),
            gdx::Actions::run([weakButton]() {
                if (auto locked = weakButton.lock()) {
                    locked->setVisible(false);
                }
            })}));
}

DevConsoleResponse DevConsolePopup::handleCommand() {
    const std::vector<CliInput> params =
        CliInput::splitToCliInput(gdx::str::trim(textField->getText()));
    return commandRoot_->handle(*this, params);
}

std::optional<std::pair<int, std::string>> DevConsolePopup::getAutocomplete() {
    const std::vector<CliInput> rawParams = CliInput::splitToCliInput(textField->getText());
    std::vector<CliInput> params = rawParams;
    if (rawParams.size() == 1 &&
        commandRoot_->subcommands.find(rawParams[0].toString()) !=
            commandRoot_->subcommands.end()) {
        params.emplace_back("");
    }
    const std::optional<std::string> autoCompleteString = commandRoot_->autocomplete(*this, params);
    if (!autoCompleteString.has_value()) {
        return std::nullopt;
    }
    const int replaceLength = params.empty() ? 0 : params.back().originalLength();
    return std::make_pair(replaceLength, *autoCompleteString);
}

// --- Command lookup helpers ---

logic::civilization::Civilization& DevConsolePopup::getCivByName(const CliInput& name) {
    if (logic::civilization::Civilization* civ = getCivByNameOrNull(name)) {
        return *civ;
    }
    throw ConsoleErrorException("Unknown civ: " + name.toString());
}

logic::civilization::Civilization& DevConsolePopup::getCivByNameOrSelected(const CliInput* name) {
    if (name != nullptr) {
        return getCivByName(*name);
    }
    return getSelectedCiv();
}

logic::civilization::Civilization* DevConsolePopup::getCivByNameOrNull(const CliInput& name) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    for (const auto& civ : gameInfo->civilizations) {
        if (civ && name.equals(civ->civID)) {
            return civ.get();
        }
    }
    return nullptr;
}

logic::civilization::Civilization& DevConsolePopup::getSelectedCiv() {
    if (screen != nullptr) {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.getSelectedCiv) {
            if (logic::civilization::Civilization* civ = hooks.getSelectedCiv(*screen)) {
                return *civ;
            }
        }
        const GUI::RuntimeHooks guiHooks = GUI::getRuntimeHooks();
        if (guiHooks.getWorldScreenSelectedCiv) {
            if (logic::civilization::Civilization* civ =
                    guiHooks.getWorldScreenSelectedCiv(*screen)) {
                return *civ;
            }
        }
        const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
        if (gameHooks.getWorldScreenViewingCivId && gameInfo != nullptr) {
            const std::string civId = gameHooks.getWorldScreenViewingCivId(*screen);
            if (logic::civilization::Civilization* civ = gameInfo->getCivilizationOrNull(civId)) {
                return *civ;
            }
        }
    }
    throw std::logic_error("DevConsolePopup::getSelectedCiv: unable to resolve selected civ");
}

logic::civilization::Civilization* DevConsolePopup::getViewingCiv() {
    if (screen != nullptr) {
        const RuntimeHooks hooks = getRuntimeHooks();
        if (hooks.getViewingCiv) {
            if (logic::civilization::Civilization* civ = hooks.getViewingCiv(*screen)) {
                return civ;
            }
        }
        const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
        if (gameHooks.getWorldScreenViewingCivId && gameInfo != nullptr) {
            const std::string civId = gameHooks.getWorldScreenViewingCivId(*screen);
            if (logic::civilization::Civilization* civ = gameInfo->getCivilizationOrNull(civId)) {
                return civ;
            }
        }
        const GUI::RuntimeHooks guiHooks = GUI::getRuntimeHooks();
        if (guiHooks.getWorldScreenSelectedCiv) {
            if (logic::civilization::Civilization* civ =
                    guiHooks.getWorldScreenSelectedCiv(*screen)) {
                return civ;
            }
        }
    }
    return nullptr;
}

logic::map::tile::Tile& DevConsolePopup::getSelectedTile() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (screen != nullptr && gameInfo != nullptr && hooks.getSelectedTilePosition) {
        if (const auto pos = hooks.getSelectedTilePosition(*screen); pos.has_value()) {
            if (logic::map::tile::Tile* tile = gameInfo->tileMap.getOrNull(*pos)) {
                return *tile;
            }
        }
    }
    throw ConsoleErrorException("Select tile");
}

logic::city::City& DevConsolePopup::getSelectedCity() {
    logic::map::tile::Tile& tile = getSelectedTile();
    if (logic::city::City* city = tile.getCity()) {
        return *city;
    }
    throw ConsoleErrorException("Select tile belonging to city");
}

logic::city::City& DevConsolePopup::getCity(const CliInput& cityName) {
    if (gameInfo != nullptr) {
        for (logic::city::City* city : gameInfo->getCities()) {
            if (city != nullptr && cityName.equals(city->name)) {
                return *city;
            }
        }
    }
    throw ConsoleErrorException("Unknown city: " + cityName.toString());
}

logic::map::mapunit::MapUnit& DevConsolePopup::getSelectedUnit() {
    logic::map::tile::Tile& selectedTile = getSelectedTile();
    if (selectedTile.getFirstUnit() == nullptr) {
        throw ConsoleErrorException("Select tile with units");
    }
    const std::vector<logic::map::mapunit::MapUnit*> units = selectedTile.getUnits();
    const RuntimeHooks hooks = getRuntimeHooks();
    std::optional<int> selectedUnitId;
    if (screen != nullptr && hooks.getSelectedUnitId) {
        selectedUnitId = hooks.getSelectedUnitId(*screen);
    }
    if (selectedUnitId.has_value()) {
        for (logic::map::mapunit::MapUnit* unit : units) {
            if (unit != nullptr && unit->id == *selectedUnitId) {
                return *unit;
            }
        }
    }
    return *units.front();
}

void DevConsolePopup::setWorldScreenShouldUpdate(worldscreen::WorldScreen* screenPtr,
                                                 bool value) {
    if (screenPtr == nullptr) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setShouldUpdate) {
        hooks.setShouldUpdate(*screenPtr, value);
        return;
    }
    const GUI::RuntimeHooks guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.setWorldScreenShouldUpdate) {
        guiHooks.setWorldScreenShouldUpdate(*screenPtr, value);
        return;
    }
    const UncivGame::RuntimeHooks gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.setWorldScreenShouldUpdate) {
        gameHooks.setWorldScreenShouldUpdate(*screenPtr, value);
    }
}

void DevConsolePopup::setShouldUpdate(bool value) {
    setWorldScreenShouldUpdate(screen, value);
}

void DevConsolePopup::setOneTimeNotification(
    const logic::civilization::Notification& notification) {
    if (screen == nullptr) {
        return;
    }
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setOneTimeNotification) {
        hooks.setOneTimeNotification(*screen, notification);
    }
}

} // namespace unciv::ui::screens::devconsole
