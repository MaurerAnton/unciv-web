#pragma once

#include "gdx/Input.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace unciv::ui::components::input {

/**
 * Used to enable mapping unused mouse buttons to virtual keys, and allowing users to assign them
 * as keyboard bindings.
 *
 * - `UncivStage` implements mapping to virtual keystrokes
 * - `GdxKeyCodeFixes` handles visualization for the key bindings options page
 *
 * Mirrors `com.unciv.ui.components.input.VirtualMouseButtonKeys`.
 */
enum class VirtualMouseButtonKeys {
    Middle,
    Back,
    Forward
};

inline constexpr std::size_t VIRTUAL_MOUSE_BUTTON_KEYS_COUNT = 3;

/** Static metadata for a [VirtualMouseButtonKeys] entry. */
struct VirtualMouseButtonKeyInfo {
    VirtualMouseButtonKeys value;
    int button;
    int keyCode;
    std::string_view label;
};

/** Companion and member utilities mirroring `VirtualMouseButtonKeys`. */
class VirtualMouseButtonKeysUtil {
public:
    static const std::array<VirtualMouseButtonKeys, VIRTUAL_MOUSE_BUTTON_KEYS_COUNT>& entries();

    static const VirtualMouseButtonKeyInfo& info(VirtualMouseButtonKeys key);
    static int button(VirtualMouseButtonKeys key);
    static int keyCode(VirtualMouseButtonKeys key);
    static std::string_view label(VirtualMouseButtonKeys key);

    /** Dispatches a synthetic `keyDown` to `Gdx::input().getInputProcessor()`. */
    static std::optional<bool> keyDown(VirtualMouseButtonKeys key);

    /** Dispatches a synthetic `keyUp` to `Gdx::input().getInputProcessor()`. */
    static std::optional<bool> keyUp(VirtualMouseButtonKeys key);

    // Hardcoded switches mirroring upstream to avoid per-call allocations.
    static std::optional<VirtualMouseButtonKeys> fromButton(int button);
    static std::optional<VirtualMouseButtonKeys> fromKey(int keyCode);
    static std::optional<VirtualMouseButtonKeys> fromLabel(std::string_view label);
};

} // namespace unciv::ui::components::input
