#pragma once

#include <concepts>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>

namespace unciv::utils {

// Tag identifying the source component or class of a log message.
class Tag {
public:
    std::string name;

    Tag() = default;
    explicit Tag(std::string tagName) : name(std::move(tagName)) {}

    bool operator==(const Tag& other) const = default;
};

// Pluggable backend interface for emitting formatted log lines and querying OS info.
class LogBackend {
public:
    virtual ~LogBackend() = default;

    virtual void debug(const Tag& tag, const std::string& curThreadName, const std::string& msg) = 0;
    virtual void error(const Tag& tag, const std::string& curThreadName, const std::string& msg) = 0;

    // Do not log debug messages on release builds for performance reasons.
    virtual bool isRelease() const = 0;

    // Get string information about the operating system.
    virtual std::string getSystemInfo() const = 0;
};

// Default log backend used for tests or temporary main() functions.
class DefaultLogBackend : public LogBackend {
public:
    void debug(const Tag& tag, const std::string& curThreadName, const std::string& msg) override;
    void error(const Tag& tag, const std::string& curThreadName, const std::string& msg) override;
    bool isRelease() const override;
    std::string getSystemInfo() const override;
};

// Cross-platform thread naming helpers (used by Concurrency worker pools and Log).
std::string currentThreadName();
void setCurrentThreadName(std::string name);

// Formats an ISO-8601 UTC timestamp matching Java's Instant.now().toString().
std::string formatCurrentInstantUtc();

// Removes trailing JVM/anonymous-class numeric suffixes matching "(\$\d+)+$".
std::string removeAnonymousSuffix(std::string_view tag);

// Derives a simple Tag from a fully qualified class, symbol, or file name.
Tag deriveTagFromName(std::string_view fullName);

namespace detail {

template <typename T>
struct is_std_optional : std::false_type {};

template <typename T>
struct is_std_optional<std::optional<T>> : std::true_type {};

template <typename T>
inline constexpr bool is_std_optional_v = is_std_optional<T>::value;

template <typename T>
struct is_shared_ptr : std::false_type {};

template <typename T>
struct is_shared_ptr<std::shared_ptr<T>> : std::true_type {};

template <typename T>
inline constexpr bool is_shared_ptr_v = is_shared_ptr<T>::value;

template <typename T>
struct is_unique_ptr : std::false_type {};

template <typename T, typename D>
struct is_unique_ptr<std::unique_ptr<T, D>> : std::true_type {};

template <typename T>
inline constexpr bool is_unique_ptr_v = is_unique_ptr<T>::value;

template <typename T>
inline constexpr bool is_exception_arg_v =
    std::is_base_of_v<std::exception, std::decay_t<T>> ||
    std::is_same_v<std::decay_t<T>, std::exception_ptr>;

// Type-erased argument value used by the Java-compatible log message formatter.
struct LogArg {
    enum class Kind {
        Null,
        Bool,
        Char,
        Int64,
        Uint64,
        Double,
        String
    };

    Kind kind = Kind::Null;
    bool boolVal = false;
    char charVal = '\0';
    std::int64_t intVal = 0;
    std::uint64_t uintVal = 0;
    double doubleVal = 0.0;
    std::string strVal;

    static LogArg fromNull() { return LogArg{}; }

    static LogArg fromBool(bool v) {
        LogArg arg;
        arg.kind = Kind::Bool;
        arg.boolVal = v;
        return arg;
    }

    static LogArg fromChar(char v) {
        LogArg arg;
        arg.kind = Kind::Char;
        arg.charVal = v;
        return arg;
    }

    static LogArg fromInt64(std::int64_t v) {
        LogArg arg;
        arg.kind = Kind::Int64;
        arg.intVal = v;
        return arg;
    }

    static LogArg fromUint64(std::uint64_t v) {
        LogArg arg;
        arg.kind = Kind::Uint64;
        arg.uintVal = v;
        return arg;
    }

    static LogArg fromDouble(double v) {
        LogArg arg;
        arg.kind = Kind::Double;
        arg.doubleVal = v;
        return arg;
    }

    static LogArg fromString(std::string v) {
        LogArg arg;
        arg.kind = Kind::String;
        arg.strVal = std::move(v);
        return arg;
    }

    std::string toString() const;
};

std::string formatLogMessage(std::string_view fmt, const std::vector<LogArg>& args);
std::string buildThrowableMessage(std::string_view msg, const std::exception& throwable);
std::string buildThrowableMessage(std::string_view msg, std::exception_ptr throwable);

template <int Depth = 0, typename T>
LogArg toLogArg(T&& value) {
    using D = std::decay_t<T>;

    // Value-producing lambdas/callables (Function0<*>) are lazily evaluated when formatting.
    if constexpr (Depth < 4 && std::invocable<T&>) {
        if constexpr (std::is_pointer_v<D>) {
            if (value == nullptr) return LogArg::fromNull();
        }
        if constexpr (std::is_void_v<std::invoke_result_t<T&>>) {
            std::invoke(value);
            return LogArg::fromString("Unit");
        } else {
            return toLogArg<Depth + 1>(std::invoke(value));
        }
    } else if constexpr (std::is_same_v<D, std::nullptr_t>) {
        return LogArg::fromNull();
    } else if constexpr (std::is_same_v<D, bool>) {
        return LogArg::fromBool(value);
    } else if constexpr (std::is_same_v<D, char>) {
        return LogArg::fromChar(value);
    } else if constexpr (std::is_same_v<D, const char*> || std::is_same_v<D, char*>) {
        if (value == nullptr) return LogArg::fromNull();
        return LogArg::fromString(std::string(value));
    } else if constexpr (std::is_same_v<D, std::string>) {
        return LogArg::fromString(value);
    } else if constexpr (std::is_same_v<D, std::string_view>) {
        return LogArg::fromString(std::string(value));
    } else if constexpr (std::is_integral_v<D>) {
        if constexpr (std::is_signed_v<D>) {
            return LogArg::fromInt64(static_cast<std::int64_t>(value));
        } else {
            return LogArg::fromUint64(static_cast<std::uint64_t>(value));
        }
    } else if constexpr (std::is_floating_point_v<D>) {
        return LogArg::fromDouble(static_cast<double>(value));
    } else if constexpr (is_std_optional_v<D>) {
        if (!value.has_value()) return LogArg::fromNull();
        return toLogArg<Depth + 1>(*value);
    } else if constexpr (is_shared_ptr_v<D> || is_unique_ptr_v<D>) {
        if (!value) return LogArg::fromNull();
        if constexpr (std::is_void_v<typename D::element_type>) {
            std::ostringstream oss;
            oss << value.get();
            return LogArg::fromString(oss.str());
        } else {
            return toLogArg<Depth + 1>(*value);
        }
    } else if constexpr (std::is_base_of_v<std::exception, D>) {
        return LogArg::fromString(value.what() ? std::string(value.what()) : std::string());
    } else if constexpr (std::is_same_v<D, std::exception_ptr>) {
        if (!value) return LogArg::fromNull();
        try {
            std::rethrow_exception(value);
        } catch (const std::exception& e) {
            return LogArg::fromString(e.what() ? std::string(e.what()) : std::string());
        } catch (...) {
            return LogArg::fromString("unknown exception");
        }
    } else if constexpr (requires(const D& v) { { v.toString() } -> std::convertible_to<std::string>; }) {
        return LogArg::fromString(std::string(value.toString()));
    } else if constexpr (requires(std::ostream& os, const D& v) { os << v; }) {
        std::ostringstream oss;
        oss << value;
        return LogArg::fromString(oss.str());
    } else if constexpr (std::is_enum_v<D>) {
        using Underlying = std::underlying_type_t<D>;
        return toLogArg<Depth + 1>(static_cast<Underlying>(value));
    } else if constexpr (std::is_pointer_v<D>) {
        if (value == nullptr) return LogArg::fromNull();
        std::ostringstream oss;
        oss << static_cast<const void*>(value);
        return LogArg::fromString(oss.str());
    } else {
        return LogArg::fromString(typeid(D).name());
    }
}

template <typename... Params>
std::vector<LogArg> collectLogArgs(Params&&... params) {
    std::vector<LogArg> out;
    out.reserve(sizeof...(Params));
    (out.push_back(toLogArg(std::forward<Params>(params))), ...);
    return out;
}

} // namespace detail

/**
 * Central logging facade mirroring com.unciv.utils.Log.
 *
 * Log filtering is controlled by disableLogsFrom (environment variable `noLog`, defaulting
 * to the standard noisy subsystems) and enableLogsFrom (environment variable `onlyLog`).
 */
class Log {
public:
    static constexpr std::string_view DEFAULT_DISABLE_LOGS_FROM =
        "Battle,Music,Sounds,Translations,WorkerAutomation,assignRegions,"
        "RoadBetweenCitiesAutomation,StageMouseOverDebug,DiplomacyAutomation";

    // Tags containing any substring in disableLogsFrom will not be logged by debug().
    static std::set<std::string>& disableLogsFrom();

    // When non-empty, only tags containing a substring in enableLogsFrom will be logged by debug()
    // (disableLogsFrom is still respected).
    static std::set<std::string>& enableLogsFrom();

    // Resets filter sets from explicit strings or from environment variables (noLog / onlyLog).
    static void resetFilters(std::optional<std::string_view> noLog = std::nullopt,
                             std::optional<std::string_view> onlyLog = std::nullopt);

    // Active log backend (defaults to DefaultLogBackend).
    static std::shared_ptr<LogBackend>& backend();
    static std::shared_ptr<LogBackend> backendPtr();
    static void setBackend(std::shared_ptr<LogBackend> newBackend);
    static LogBackend& getBackend();

    // Checks whether debug logging is enabled for the given tag (or default caller tag).
    static bool shouldLog();
    static bool shouldLog(const Tag& tag);

    // Checks whether a tag is filtered out by disableLogsFrom / enableLogsFrom.
    static bool isTagDisabled(const Tag& tag);

    // Derives the current caller tag (using thread-local tag override if set, else "Unciv").
    static Tag getTag();
    static Tag getTag(std::string_view callerName);

    // RAII helper to bind a default Tag on the current thread for Log::debug/error calls without an explicit Tag.
    class ScopedTag {
    public:
        explicit ScopedTag(std::string_view tagName);
        ~ScopedTag();
        ScopedTag(const ScopedTag&) = delete;
        ScopedTag& operator=(const ScopedTag&) = delete;

    private:
        std::string previousTag_;
        bool hadPrevious_ = false;
    };

    // Debug logging with implicit caller tag and optional printf-style format arguments (supports lazy lambdas).
    template <typename... Params>
        requires (!(sizeof...(Params) == 1 && (detail::is_exception_arg_v<Params> && ...)))
    static void debug(std::string_view msg, Params&&... params) {
        if (backendPtr()->isRelease()) return;
        debug(getTag(), msg, std::forward<Params>(params)...);
    }

    // Debug logging with explicit tag and optional printf-style format arguments (supports lazy lambdas).
    template <typename... Params>
        requires (!(sizeof...(Params) == 1 && (detail::is_exception_arg_v<Params> && ...)))
    static void debug(const Tag& tag, std::string_view msg, Params&&... params) {
        if (!shouldLog(tag)) return;
        if constexpr (sizeof...(Params) == 0) {
            emitDebug(tag, std::string(msg));
        } else {
            auto args = detail::collectLogArgs(std::forward<Params>(params)...);
            emitDebug(tag, detail::formatLogMessage(msg, args));
        }
    }

    // Debug logging with a throwable/exception appended to msg.
    static void debug(std::string_view msg, const std::exception& throwable);
    static void debug(const Tag& tag, std::string_view msg, const std::exception& throwable);
    static void debug(std::string_view msg, std::exception_ptr throwable);
    static void debug(const Tag& tag, std::string_view msg, std::exception_ptr throwable);

    // Error logging with implicit caller tag (always logs, even in release builds).
    template <typename... Params>
        requires (!(sizeof...(Params) == 1 && (detail::is_exception_arg_v<Params> && ...)))
    static void error(std::string_view msg, Params&&... params) {
        error(getTag(), msg, std::forward<Params>(params)...);
    }

    // Error logging with explicit tag (always logs, even in release builds).
    template <typename... Params>
        requires (!(sizeof...(Params) == 1 && (detail::is_exception_arg_v<Params> && ...)))
    static void error(const Tag& tag, std::string_view msg, Params&&... params) {
        if constexpr (sizeof...(Params) == 0) {
            emitError(tag, std::string(msg));
        } else {
            auto args = detail::collectLogArgs(std::forward<Params>(params)...);
            emitError(tag, detail::formatLogMessage(msg, args));
        }
    }

    // Error logging with a throwable/exception appended to msg (always logs, even in release builds).
    static void error(std::string_view msg, const std::exception& throwable);
    static void error(const Tag& tag, std::string_view msg, const std::exception& throwable);
    static void error(std::string_view msg, std::exception_ptr throwable);
    static void error(const Tag& tag, std::string_view msg, std::exception_ptr throwable);

    // Get string information about the operating system.
    static std::string getSystemInfo();

private:
    static void emitDebug(const Tag& tag, const std::string& formattedMessage);
    static void emitError(const Tag& tag, const std::string& formattedMessage);
};

// Top-level shortcuts for Log::debug matching com.unciv.utils.debug.
template <typename... Params>
    requires (!(sizeof...(Params) == 1 && (detail::is_exception_arg_v<Params> && ...)))
inline void debug(std::string_view msg, Params&&... params) {
    Log::debug(msg, std::forward<Params>(params)...);
}

template <typename... Params>
    requires (!(sizeof...(Params) == 1 && (detail::is_exception_arg_v<Params> && ...)))
inline void debug(const Tag& tag, std::string_view msg, Params&&... params) {
    Log::debug(tag, msg, std::forward<Params>(params)...);
}

inline void debug(std::string_view msg, const std::exception& throwable) {
    Log::debug(msg, throwable);
}

inline void debug(const Tag& tag, std::string_view msg, const std::exception& throwable) {
    Log::debug(tag, msg, throwable);
}

inline void debug(std::string_view msg, std::exception_ptr throwable) {
    Log::debug(msg, std::move(throwable));
}

inline void debug(const Tag& tag, std::string_view msg, std::exception_ptr throwable) {
    Log::debug(tag, msg, std::move(throwable));
}

/**
 * If condition is met, returns a non-empty optional containing msg.
 * Otherwise, logs an error and returns std::nullopt.
 *
 * Usage:
 *   if (!softRequire(input > 0, "input %s must be positive", input)) return;
 */
template <typename... Params>
inline std::optional<std::string> softRequire(bool condition, std::string_view msg, Params&&... params) {
    if (condition) {
        return std::string(msg);
    }
    Log::error(msg, std::forward<Params>(params)...);
    return std::nullopt;
}

} // namespace unciv::utils
