#include "unciv/ui/components/input/VirtualMouseButtonKeys.hpp"

#include "gdx/Gdx.hpp"

#include <stdexcept>

namespace unciv::ui::components::input {

namespace {

constexpr std::size_t keyIndex(VirtualMouseButtonKeys key) {
    return static_cast<std::size_t>(key);
}

const std::array<VirtualMouseButtonKeyInfo, VIRTUAL_MOUSE_BUTTON_KEYS_COUNT>& infoTable() {
    static const std::array<VirtualMouseButtonKeyInfo, VIRTUAL_MOUSE_BUTTON_KEYS_COUNT> kTable = {{
        {VirtualMouseButtonKeys::Middle, gdx::Input::Buttons::MIDDLE, 200, "Mouse middle button"},
        {VirtualMouseButtonKeys::Back, gdx::Input::Buttons::BACK, 201, "Mouse back button"},
        {VirtualMouseButtonKeys::Forward, gdx::Input::Buttons::FORWARD, 202, "Mouse forward button"},
    }};
    return kTable;
}

} // namespace

const std::array<VirtualMouseButtonKeys, VIRTUAL_MOUSE_BUTTON_KEYS_COUNT>&
VirtualMouseButtonKeysUtil::entries() {
    static const std::array<VirtualMouseButtonKeys, VIRTUAL_MOUSE_BUTTON_KEYS_COUNT> kEntries = {{
        VirtualMouseButtonKeys::Middle,
        VirtualMouseButtonKeys::Back,
        VirtualMouseButtonKeys::Forward,
    }};
    return kEntries;
}

const VirtualMouseButtonKeyInfo& VirtualMouseButtonKeysUtil::info(VirtualMouseButtonKeys key) {
    const std::size_t idx = keyIndex(key);
    if (idx >= VIRTUAL_MOUSE_BUTTON_KEYS_COUNT) {
        throw std::out_of_range("Invalid VirtualMouseButtonKeys value");
    }
    return infoTable()[idx];
}

int VirtualMouseButtonKeysUtil::button(VirtualMouseButtonKeys key) {
    return info(key).button;
}

int VirtualMouseButtonKeysUtil::keyCode(VirtualMouseButtonKeys key) {
    return info(key).keyCode;
}

std::string_view VirtualMouseButtonKeysUtil::label(VirtualMouseButtonKeys key) {
    return info(key).label;
}

std::optional<bool> VirtualMouseButtonKeysUtil::keyDown(VirtualMouseButtonKeys key) {
    if (!gdx::Gdx::isInitialized()) return std::nullopt;
    gdx::InputProcessor* processor = gdx::Gdx::input().getInputProcessor();
    if (!processor) return std::nullopt;
    return processor->keyDown(keyCode(key));
}

std::optional<bool> VirtualMouseButtonKeysUtil::keyUp(VirtualMouseButtonKeys key) {
    if (!gdx::Gdx::isInitialized()) return std::nullopt;
    gdx::InputProcessor* processor = gdx::Gdx::input().getInputProcessor();
    if (!processor) return std::nullopt;
    return processor->keyUp(keyCode(key));
}

std::optional<VirtualMouseButtonKeys> VirtualMouseButtonKeysUtil::fromButton(int button) {
    switch (button) {
        case gdx::Input::Buttons::MIDDLE:
            return VirtualMouseButtonKeys::Middle;
        case gdx::Input::Buttons::BACK:
            return VirtualMouseButtonKeys::Back;
        case gdx::Input::Buttons::FORWARD:
            return VirtualMouseButtonKeys::Forward;
        default:
            return std::nullopt;
    }
}

std::optional<VirtualMouseButtonKeys> VirtualMouseButtonKeysUtil::fromKey(int keyCode) {
    switch (keyCode) {
        case 200:
            return VirtualMouseButtonKeys::Middle;
        case 201:
            return VirtualMouseButtonKeys::Back;
        case 202:
            return VirtualMouseButtonKeys::Forward;
        default:
            return std::nullopt;
    }
}

std::optional<VirtualMouseButtonKeys> VirtualMouseButtonKeysUtil::fromLabel(std::string_view lbl) {
    for (VirtualMouseButtonKeys entry : entries()) {
        if (label(entry) == lbl) {
            return entry;
        }
    }
    return std::nullopt;
}

} // namespace unciv::ui::components::input
