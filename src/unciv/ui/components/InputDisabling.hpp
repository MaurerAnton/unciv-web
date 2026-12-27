#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Input.hpp"

#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>

namespace unciv::ui::components {

/**
 * Input-disabling utility used to prevent ANRs or unintended clicks during heavy operations
 * or screen transitions.
 *
 * Mirrors `com.unciv.ui.components.InputDisabling` 1:1.
 */
class InputDisabling {
public:
    InputDisabling() = delete;

    /**
     * Temporarily clears `Gdx::input().getInputProcessor()`, invokes [block], and always
     * restores the previous `InputProcessor` (even if [block] throws).
     *
     * This is NOT what you want if you are creating a new screen, since it restores the
     * previous input processor instead of keeping the new screen's processor.
     */
    template <typename Fn>
        requires std::invocable<Fn&>
    static decltype(auto) withInputDisabled(Fn&& block) {
        gdx::InputProcessor* const inputProcessor = gdx::Gdx::input().getInputProcessor();
        gdx::Gdx::input().setInputProcessor(nullptr);
        struct RestoreGuard {
            gdx::InputProcessor* previous;
            ~RestoreGuard() {
                gdx::Gdx::input().setInputProcessor(previous);
            }
        } guard{inputProcessor};
        return std::invoke(std::forward<Fn>(block));
    }

    /**
     * Avoids ANRs when we are about to replace the screen.
     * If using when not about to replace the screen, ensure `setInputProcessor` is called afterwards.
     */
    static gdx::InputProcessor* disableInput();

    /** Sets the active `gdx::InputProcessor` on `Gdx::input()`. */
    static void setInputProcessor(gdx::InputProcessor* processor);
};

} // namespace unciv::ui::components
