#include "unciv/ui/components/InputDisabling.hpp"

namespace unciv::ui::components {

gdx::InputProcessor* InputDisabling::disableInput() {
    gdx::InputProcessor* const oldInputProcessor = gdx::Gdx::input().getInputProcessor();
    gdx::Gdx::input().setInputProcessor(nullptr);
    return oldInputProcessor;
}

void InputDisabling::setInputProcessor(gdx::InputProcessor* processor) {
    gdx::Gdx::input().setInputProcessor(processor);
}

} // namespace unciv::ui::components
