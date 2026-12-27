#pragma once

#include "gdx/Graphics.hpp"

#include <optional>
#include <string>

namespace unciv::ui::screens::devconsole {

/**
 * Result returned by executing a developer console command.
 *
 * Mirrors `com.unciv.ui.screens.devconsole.DevConsoleResponse` 1:1.
 */
class DevConsoleResponse {
public:
    gdx::Color color;
    std::optional<std::string> message;
    bool isOK = false;

    static const DevConsoleResponse OK;

    static DevConsoleResponse ok(const std::string& message);
    static DevConsoleResponse error(const std::string& message);
    static DevConsoleResponse hint(const std::string& message);

    DevConsoleResponse(const DevConsoleResponse&) = default;
    DevConsoleResponse& operator=(const DevConsoleResponse&) = default;
    DevConsoleResponse(DevConsoleResponse&&) noexcept = default;
    DevConsoleResponse& operator=(DevConsoleResponse&&) noexcept = default;
    ~DevConsoleResponse() = default;

    bool operator==(const DevConsoleResponse& other) const {
        return color == other.color && message == other.message && isOK == other.isOK;
    }
    bool operator!=(const DevConsoleResponse& other) const { return !(*this == other); }

private:
    DevConsoleResponse(const gdx::Color& colorValue,
                       std::optional<std::string> messageValue = std::nullopt,
                       bool isOKValue = false);
};

} // namespace unciv::ui::screens::devconsole
