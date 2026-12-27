#include "unciv/ui/screens/devconsole/DevConsoleResponse.hpp"

#include <utility>

namespace unciv::ui::screens::devconsole {

DevConsoleResponse::DevConsoleResponse(const gdx::Color& colorValue,
                                       std::optional<std::string> messageValue,
                                       bool isOKValue)
    : color(colorValue), message(std::move(messageValue)), isOK(isOKValue) {}

const DevConsoleResponse DevConsoleResponse::OK(gdx::Color::GREEN, std::nullopt, true);

DevConsoleResponse DevConsoleResponse::ok(const std::string& message) {
    return DevConsoleResponse(gdx::Color::GREEN, message, true);
}

DevConsoleResponse DevConsoleResponse::error(const std::string& message) {
    return DevConsoleResponse(gdx::Color::RED, message, false);
}

DevConsoleResponse DevConsoleResponse::hint(const std::string& message) {
    return DevConsoleResponse(gdx::Color::GOLD, message, false);
}

} // namespace unciv::ui::screens::devconsole
