#pragma once

#include "gdx/KotlinCompat.hpp"

#include <concepts>
#include <exception>
#include <initializer_list>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic {

/**
 * An exception wrapper marking an exception as suitable to be shown to the user.
 *
 * `errorText` should be the untranslated error message.
 * Use [getLocalizedMessage] to get the translated [message], or pass [message] to
 * auto-translating UI helpers. Usual placeholder/sentence formatting (`[]` or `{}`) applies.
 *
 * Mirrors `com.unciv.logic.UncivShowableException` 1:1.
 */
class UncivShowableException : public std::runtime_error {
public:
    explicit UncivShowableException(std::string errorText,
                                    std::exception_ptr cause = nullptr);

    template <typename ExceptionT>
        requires std::derived_from<std::decay_t<ExceptionT>, std::exception>
    UncivShowableException(std::string errorText, const ExceptionT& cause)
        : UncivShowableException(std::move(errorText), std::make_exception_ptr(cause)) {}

    ~UncivShowableException() noexcept override = default;

    /** Non-null untranslated error message matching Kotlin's `override val message: String`. */
    const std::string& message() const noexcept { return message_; }

    /** Standard C++ exception message returning `message().c_str()`. */
    const char* what() const noexcept override { return message_.c_str(); }

    /** Returns the translated message via `unciv::models::translations::tr(message())`. */
    virtual std::string getLocalizedMessage() const;

    /** Optional underlying cause exception, mirroring `Throwable.cause`. */
    std::exception_ptr cause() const noexcept { return cause_; }

private:
    std::string message_;
    std::exception_ptr cause_;
};

/**
 * Exception indicating a game or map cannot be loaded because required mods are missing.
 *
 * Stores all missing mod names in [missingMods], while including at most the first five
 * elements in the formatted exception message (`Missing mods: [...]`).
 *
 * Mirrors `com.unciv.logic.MissingModsException` 1:1.
 */
class MissingModsException : public UncivShowableException {
public:
    std::vector<std::string> missingMods;

    explicit MissingModsException(std::vector<std::string> missingModsList);
    explicit MissingModsException(const gdx::OrderedSet<std::string>& missingModsSet);
    explicit MissingModsException(const std::unordered_set<std::string>& missingModsSet);
    explicit MissingModsException(const std::set<std::string>& missingModsSet);
    MissingModsException(std::initializer_list<std::string> missingModsList);

    ~MissingModsException() noexcept override = default;

private:
    static std::string shorten(const std::vector<std::string>& mods);
};

/**
 * Exception indicating a referenced nation cannot be found in the active ruleset/mods.
 *
 * Mirrors `com.unciv.logic.MissingNationException` 1:1.
 */
class MissingNationException : public UncivShowableException {
public:
    gdx::OrderedSet<std::string> modNames;

    MissingNationException(std::string errorText, gdx::OrderedSet<std::string> activeModNames);

    ~MissingNationException() noexcept override = default;
};

} // namespace unciv::logic
