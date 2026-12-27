#include "unciv/logic/UncivExceptions.hpp"

#include "unciv/models/translations/TranslationExtensions.hpp"

#include <utility>

namespace unciv::logic {

UncivShowableException::UncivShowableException(std::string errorText,
                                               std::exception_ptr cause)
    : std::runtime_error(errorText),
      message_(std::move(errorText)),
      cause_(std::move(cause)) {}

std::string UncivShowableException::getLocalizedMessage() const {
    return models::translations::tr(message_);
}

std::string MissingModsException::shorten(const std::vector<std::string>& mods) {
    // Matches Kotlin's `missingMods.joinToString(limit = 5) { it }`.
    constexpr std::size_t kLimit = 5;
    std::string out;
    std::size_t count = 0;
    for (const auto& mod : mods) {
        ++count;
        if (count > 1) {
            out.append(", ");
        }
        if (count <= kLimit) {
            out.append(mod);
        } else {
            break;
        }
    }
    if (count > kLimit) {
        out.append("...");
    }
    return out;
}

MissingModsException::MissingModsException(std::vector<std::string> missingModsList)
    : UncivShowableException("Missing mods: [" + shorten(missingModsList) + "]"),
      missingMods(std::move(missingModsList)) {}

MissingModsException::MissingModsException(const gdx::OrderedSet<std::string>& missingModsSet)
    : MissingModsException(missingModsSet.toVector()) {}

MissingModsException::MissingModsException(const std::unordered_set<std::string>& missingModsSet)
    : MissingModsException(std::vector<std::string>(missingModsSet.begin(), missingModsSet.end())) {}

MissingModsException::MissingModsException(const std::set<std::string>& missingModsSet)
    : MissingModsException(std::vector<std::string>(missingModsSet.begin(), missingModsSet.end())) {}

MissingModsException::MissingModsException(std::initializer_list<std::string> missingModsList)
    : MissingModsException(std::vector<std::string>(missingModsList.begin(), missingModsList.end())) {}

MissingNationException::MissingNationException(std::string errorText,
                                               gdx::OrderedSet<std::string> activeModNames)
    : UncivShowableException(std::move(errorText)),
      modNames(std::move(activeModNames)) {}

} // namespace unciv::logic
