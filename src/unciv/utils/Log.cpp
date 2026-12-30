#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <mutex>
#include <thread>

namespace unciv::utils {

namespace {

thread_local std::string tlsThreadName;
thread_local std::string tlsScopedTag;
thread_local bool tlsHasScopedTag = false;

std::thread::id getMainThreadId() {
    static const std::thread::id mainId = std::this_thread::get_id();
    return mainId;
}

// Force capture of main thread ID during static initialization when possible.
[[maybe_unused]] const std::thread::id kCapturedMainThreadId = getMainThreadId();

std::mutex& logOutputMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

std::mutex& logConfigMutex() {
    static auto* mtx = new std::mutex();
    return *mtx;
}

std::set<std::string> splitFilterList(std::string_view csv) {
    std::set<std::string> result;
    std::size_t pos = 0;
    while (pos <= csv.size()) {
        const std::size_t comma = csv.find(',', pos);
        const std::string_view part = (comma == std::string_view::npos)
            ? csv.substr(pos)
            : csv.substr(pos, comma - pos);
        if (!part.empty()) {
            result.emplace(part);
        }
        if (comma == std::string_view::npos) break;
        pos = comma + 1;
    }
    return result;
}

std::set<std::string> initialDisableLogsFrom() {
    const char* envVal = std::getenv("noLog");
    if (envVal != nullptr) {
        return splitFilterList(envVal);
    }
    return splitFilterList(Log::DEFAULT_DISABLE_LOGS_FROM);
}

std::set<std::string> initialEnableLogsFrom() {
    const char* envVal = std::getenv("onlyLog");
    if (envVal != nullptr) {
        return splitFilterList(envVal);
    }
    return {};
}

std::string toAsciiUpper(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return s;
}

std::string insertThousandsSeparators(const std::string& digits) {
    if (digits.size() <= 3) return digits;
    std::string out;
    out.reserve(digits.size() + digits.size() / 3);
    const std::size_t firstGroup = digits.size() % 3;
    std::size_t i = 0;
    if (firstGroup > 0) {
        out.append(digits, 0, firstGroup);
        i = firstGroup;
    }
    while (i < digits.size()) {
        if (!out.empty()) out.push_back(',');
        out.append(digits, i, 3);
        i += 3;
    }
    return out;
}

std::string insertGroupingIntoFloat(const std::string& formatted) {
    std::size_t start = 0;
    while (start < formatted.size() &&
           (formatted[start] == '+' || formatted[start] == '-' || formatted[start] == ' ')) {
        ++start;
    }
    std::size_t end = start;
    while (end < formatted.size() && std::isdigit(static_cast<unsigned char>(formatted[end]))) {
        ++end;
    }
    if (end - start <= 3) return formatted;
    return formatted.substr(0, start) +
           insertThousandsSeparators(formatted.substr(start, end - start)) +
           formatted.substr(end);
}

std::string padString(const std::string& text, int width, bool leftAlign, char padChar) {
    if (width <= 0 || static_cast<std::size_t>(width) <= text.size()) {
        return text;
    }
    const std::size_t padCount = static_cast<std::size_t>(width) - text.size();
    if (leftAlign) {
        return text + std::string(padCount, ' ');
    }
    return std::string(padCount, padChar) + text;
}

std::string formatUnsignedBase(std::uint64_t val, int base, bool uppercase) {
    static constexpr char kLowerDigits[] = "0123456789abcdef";
    static constexpr char kUpperDigits[] = "0123456789ABCDEF";
    const char* digits = uppercase ? kUpperDigits : kLowerDigits;

    if (val == 0) return "0";
    std::string out;
    while (val > 0) {
        out.push_back(digits[val % static_cast<std::uint64_t>(base)]);
        val /= static_cast<std::uint64_t>(base);
    }
    std::reverse(out.begin(), out.end());
    return out;
}

bool extractSignedInt(const detail::LogArg& arg, std::int64_t& out) {
    switch (arg.kind) {
        case detail::LogArg::Kind::Int64:
            out = arg.intVal;
            return true;
        case detail::LogArg::Kind::Uint64:
            out = static_cast<std::int64_t>(arg.uintVal);
            return true;
        case detail::LogArg::Kind::Char:
            out = static_cast<unsigned char>(arg.charVal);
            return true;
        case detail::LogArg::Kind::Bool:
            out = arg.boolVal ? 1 : 0;
            return true;
        case detail::LogArg::Kind::Double:
            out = static_cast<std::int64_t>(arg.doubleVal);
            return true;
        default:
            return false;
    }
}

bool extractUnsignedInt(const detail::LogArg& arg, std::uint64_t& out) {
    switch (arg.kind) {
        case detail::LogArg::Kind::Uint64:
            out = arg.uintVal;
            return true;
        case detail::LogArg::Kind::Int64:
            out = static_cast<std::uint64_t>(arg.intVal);
            return true;
        case detail::LogArg::Kind::Char:
            out = static_cast<unsigned char>(arg.charVal);
            return true;
        case detail::LogArg::Kind::Bool:
            out = arg.boolVal ? 1ULL : 0ULL;
            return true;
        case detail::LogArg::Kind::Double:
            out = static_cast<std::uint64_t>(arg.doubleVal);
            return true;
        default:
            return false;
    }
}

bool extractDouble(const detail::LogArg& arg, double& out) {
    switch (arg.kind) {
        case detail::LogArg::Kind::Double:
            out = arg.doubleVal;
            return true;
        case detail::LogArg::Kind::Int64:
            out = static_cast<double>(arg.intVal);
            return true;
        case detail::LogArg::Kind::Uint64:
            out = static_cast<double>(arg.uintVal);
            return true;
        default:
            return false;
    }
}

struct FormatSpec {
    bool leftAlign = false;
    bool altForm = false;
    bool plusSign = false;
    bool spaceSign = false;
    bool zeroPad = false;
    bool grouping = false;
    bool parenNeg = false;
    bool reusePrev = false;
    int explicitIndex = -1; // 0-based when >= 0
    int width = -1;
    int precision = -1;
    char conversion = '\0';
};

std::string formatSingleArg(const detail::LogArg& arg, const FormatSpec& spec) {
    const char conv = spec.conversion;
    const bool upper = (conv == 'S' || conv == 'B' || conv == 'C' || conv == 'X' ||
                        conv == 'H' || conv == 'E' || conv == 'G' || conv == 'A');

    if (conv == 's' || conv == 'S') {
        std::string text = arg.toString();
        if (spec.precision >= 0 && static_cast<std::size_t>(spec.precision) < text.size()) {
            text.resize(static_cast<std::size_t>(spec.precision));
        }
        if (upper) text = toAsciiUpper(std::move(text));
        return padString(text, spec.width, spec.leftAlign, ' ');
    }

    if (conv == 'b' || conv == 'B') {
        bool truth = false;
        if (arg.kind == detail::LogArg::Kind::Null) {
            truth = false;
        } else if (arg.kind == detail::LogArg::Kind::Bool) {
            truth = arg.boolVal;
        } else {
            truth = true;
        }
        std::string text = truth ? "true" : "false";
        if (spec.precision >= 0 && static_cast<std::size_t>(spec.precision) < text.size()) {
            text.resize(static_cast<std::size_t>(spec.precision));
        }
        if (upper) text = toAsciiUpper(std::move(text));
        return padString(text, spec.width, spec.leftAlign, ' ');
    }

    if (conv == 'c' || conv == 'C') {
        char ch = '?';
        if (arg.kind == detail::LogArg::Kind::Char) {
            ch = arg.charVal;
        } else if (arg.kind == detail::LogArg::Kind::Int64) {
            ch = static_cast<char>(arg.intVal);
        } else if (arg.kind == detail::LogArg::Kind::Uint64) {
            ch = static_cast<char>(arg.uintVal);
        } else if (arg.kind == detail::LogArg::Kind::String && !arg.strVal.empty()) {
            ch = arg.strVal[0];
        } else if (arg.kind == detail::LogArg::Kind::Null) {
            std::string text = upper ? "NULL" : "null";
            return padString(text, spec.width, spec.leftAlign, ' ');
        }
        if (upper) {
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        }
        return padString(std::string(1, ch), spec.width, spec.leftAlign, ' ');
    }

    if (conv == 'h' || conv == 'H') {
        if (arg.kind == detail::LogArg::Kind::Null) {
            return padString(upper ? "NULL" : "null", spec.width, spec.leftAlign, ' ');
        }
        const std::size_t h = std::hash<std::string>{}(arg.toString());
        std::string text = formatUnsignedBase(static_cast<std::uint64_t>(h), 16, upper);
        if (spec.precision >= 0 && static_cast<std::size_t>(spec.precision) < text.size()) {
            text.resize(static_cast<std::size_t>(spec.precision));
        }
        return padString(text, spec.width, spec.leftAlign, ' ');
    }

    if (conv == 'd' || conv == 'i') {
        if (arg.kind == detail::LogArg::Kind::Null) {
            return padString("null", spec.width, spec.leftAlign, ' ');
        }
        std::int64_t signedVal = 0;
        if (!extractSignedInt(arg, signedVal)) {
            return padString(arg.toString(), spec.width, spec.leftAlign, ' ');
        }
        const bool isNeg = signedVal < 0;
        const std::uint64_t magnitude = isNeg
            ? (static_cast<std::uint64_t>(-(signedVal + 1)) + 1ULL)
            : static_cast<std::uint64_t>(signedVal);
        std::string digits = formatUnsignedBase(magnitude, 10, false);
        if (spec.grouping) {
            digits = insertThousandsSeparators(digits);
        }

        std::string prefix;
        std::string suffix;
        if (isNeg) {
            if (spec.parenNeg) {
                prefix = "(";
                suffix = ")";
            } else {
                prefix = "-";
            }
        } else if (spec.plusSign) {
            prefix = "+";
        } else if (spec.spaceSign) {
            prefix = " ";
        }

        if (spec.zeroPad && !spec.leftAlign && spec.width > 0) {
            const std::size_t used = prefix.size() + digits.size() + suffix.size();
            if (static_cast<std::size_t>(spec.width) > used) {
                return prefix + std::string(static_cast<std::size_t>(spec.width) - used, '0') + digits + suffix;
            }
        }
        return padString(prefix + digits + suffix, spec.width, spec.leftAlign, ' ');
    }

    if (conv == 'u' || conv == 'o' || conv == 'x' || conv == 'X') {
        if (arg.kind == detail::LogArg::Kind::Null) {
            return padString("null", spec.width, spec.leftAlign, ' ');
        }
        std::uint64_t uval = 0;
        if (!extractUnsignedInt(arg, uval)) {
            return padString(arg.toString(), spec.width, spec.leftAlign, ' ');
        }
        const int base = (conv == 'o') ? 8 : ((conv == 'u') ? 10 : 16);
        std::string digits = formatUnsignedBase(uval, base, conv == 'X');
        if (conv == 'u' && spec.grouping) {
            digits = insertThousandsSeparators(digits);
        }
        std::string prefix;
        if (spec.altForm && uval != 0) {
            if (conv == 'o') prefix = "0";
            else if (conv == 'x') prefix = "0x";
            else if (conv == 'X') prefix = "0X";
        }
        if (spec.zeroPad && !spec.leftAlign && spec.width > 0) {
            const std::size_t used = prefix.size() + digits.size();
            if (static_cast<std::size_t>(spec.width) > used) {
                return prefix + std::string(static_cast<std::size_t>(spec.width) - used, '0') + digits;
            }
        }
        return padString(prefix + digits, spec.width, spec.leftAlign, ' ');
    }

    if (conv == 'f' || conv == 'e' || conv == 'E' || conv == 'g' || conv == 'G' ||
        conv == 'a' || conv == 'A') {
        if (arg.kind == detail::LogArg::Kind::Null) {
            return padString("null", spec.width, spec.leftAlign, ' ');
        }
        double dval = 0.0;
        if (!extractDouble(arg, dval)) {
            return padString(arg.toString(), spec.width, spec.leftAlign, ' ');
        }

        const bool negativeWithParens = spec.parenNeg && std::signbit(dval) && !std::isnan(dval);
        const double formatVal = negativeWithParens ? -dval : dval;

        std::string cFmt = "%";
        if (spec.altForm) cFmt.push_back('#');
        if (!negativeWithParens) {
            if (spec.plusSign) cFmt.push_back('+');
            else if (spec.spaceSign) cFmt.push_back(' ');
        }
        if (spec.precision >= 0) {
            cFmt.push_back('.');
            cFmt.append(std::to_string(spec.precision));
        }
        cFmt.push_back(conv);

        const int needed = std::snprintf(nullptr, 0, cFmt.c_str(), formatVal);
        std::string body;
        if (needed > 0) {
            body.resize(static_cast<std::size_t>(needed));
            std::snprintf(body.data(), body.size() + 1, cFmt.c_str(), formatVal);
        } else {
            body = arg.toString();
        }

        if (spec.grouping && (conv == 'f' || conv == 'g' || conv == 'G')) {
            body = insertGroupingIntoFloat(body);
        }

        if (negativeWithParens) {
            body = "(" + body + ")";
        }

        if (spec.zeroPad && !spec.leftAlign && spec.width > 0 &&
            static_cast<std::size_t>(spec.width) > body.size() &&
            !std::isnan(dval) && !std::isinf(dval)) {
            std::size_t prefixLen = 0;
            if (!body.empty() && (body[0] == '+' || body[0] == '-' || body[0] == ' ' || body[0] == '(')) {
                prefixLen = 1;
            }
            const std::size_t padCount = static_cast<std::size_t>(spec.width) - body.size();
            return body.substr(0, prefixLen) + std::string(padCount, '0') + body.substr(prefixLen);
        }

        return padString(body, spec.width, spec.leftAlign, ' ');
    }

    return arg.toString();
}

void appendNestedExceptionChain(std::ostringstream& oss, const std::exception& ex, int depth) {
    if (depth > 0) {
        oss << "\nCaused by: ";
    }
    oss << typeid(ex).name() << ": " << (ex.what() ? ex.what() : "");
    if (depth >= 16) return;
    try {
        std::rethrow_if_nested(ex);
    } catch (const std::exception& nested) {
        appendNestedExceptionChain(oss, nested, depth + 1);
    } catch (...) {
        oss << "\nCaused by: unknown exception";
    }
}

} // namespace

std::string currentThreadName() {
    if (!tlsThreadName.empty()) {
        return tlsThreadName;
    }
    if (std::this_thread::get_id() == getMainThreadId()) {
        return "main";
    }
    std::ostringstream oss;
    oss << "thread-" << std::this_thread::get_id();
    return oss.str();
}

void setCurrentThreadName(std::string name) {
    tlsThreadName = std::move(name);
}

std::string formatCurrentInstantUtc() {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto secs = time_point_cast<seconds>(now);
    const auto micros = duration_cast<microseconds>(now - secs).count();
    const std::time_t tt = system_clock::to_time_t(secs);

    std::tm utcTm{};
#if defined(_WIN32)
    gmtime_s(&utcTm, &tt);
#else
    gmtime_r(&tt, &utcTm);
#endif

    const int clampedMicros = static_cast<int>(std::clamp<long long>(
        static_cast<long long>(micros), 0LL, 999999LL));

    char buf[64];
    std::snprintf(
        buf,
        sizeof(buf),
        "%04d-%02d-%02dT%02d:%02d:%02d.%06dZ",
        utcTm.tm_year + 1900,
        utcTm.tm_mon + 1,
        utcTm.tm_mday,
        utcTm.tm_hour,
        utcTm.tm_min,
        utcTm.tm_sec,
        clampedMicros);
    return std::string(buf);
}

std::string removeAnonymousSuffix(std::string_view tag) {
    // Matches Pattern.compile("(\\$\\d+)+$") at the end of the tag.
    std::size_t end = tag.size();
    while (end > 0) {
        std::size_t pos = end;
        while (pos > 0 && std::isdigit(static_cast<unsigned char>(tag[pos - 1]))) {
            --pos;
        }
        // Must have at least one digit immediately preceded by '$'.
        if (pos < end && pos > 0 && tag[pos - 1] == '$') {
            end = pos - 1;
        } else {
            break;
        }
    }
    return std::string(tag.substr(0, end));
}

Tag deriveTagFromName(std::string_view fullName) {
    // Strip path/namespace/package prefixes.
    std::string_view simple = fullName;
    if (const std::size_t slash = simple.find_last_of("/\\"); slash != std::string_view::npos) {
        simple = simple.substr(slash + 1);
    }
    if (const std::size_t colons = simple.rfind("::"); colons != std::string_view::npos) {
        simple = simple.substr(colons + 2);
    }
    if (const std::size_t dot = simple.rfind('.'); dot != std::string_view::npos) {
        // Handle Java-style package names vs C++ filenames (.cpp/.hpp).
        const std::string_view suffix = simple.substr(dot + 1);
        if (suffix == "cpp" || suffix == "hpp" || suffix == "cc" || suffix == "h" || suffix == "kt") {
            simple = simple.substr(0, dot);
        } else {
            simple = suffix;
        }
    }
    return Tag(removeAnonymousSuffix(simple));
}

namespace detail {

std::string LogArg::toString() const {
    switch (kind) {
        case Kind::Null:
            return "null";
        case Kind::Bool:
            return boolVal ? "true" : "false";
        case Kind::Char:
            return std::string(1, charVal);
        case Kind::Int64:
            return std::to_string(intVal);
        case Kind::Uint64:
            return std::to_string(uintVal);
        case Kind::Double: {
            std::ostringstream oss;
            oss << doubleVal;
            return oss.str();
        }
        case Kind::String:
            return strVal;
    }
    return "null";
}

std::string formatLogMessage(std::string_view fmt, const std::vector<LogArg>& args) {
    if (args.empty()) {
        return std::string(fmt);
    }

    std::string out;
    out.reserve(fmt.size() + args.size() * 16);

    std::size_t nextArgIndex = 0;
    std::optional<std::size_t> lastArgIndex;

    std::size_t i = 0;
    while (i < fmt.size()) {
        if (fmt[i] != '%') {
            out.push_back(fmt[i]);
            ++i;
            continue;
        }

        const std::size_t specStart = i;
        ++i;
        if (i >= fmt.size()) {
            out.push_back('%');
            break;
        }

        if (fmt[i] == '%') {
            out.push_back('%');
            ++i;
            continue;
        }
        if (fmt[i] == 'n') {
            out.push_back('\n');
            ++i;
            continue;
        }

        FormatSpec spec;

        // Parse optional positional index: "<digits>$"
        {
            std::size_t scan = i;
            while (scan < fmt.size() && std::isdigit(static_cast<unsigned char>(fmt[scan]))) {
                ++scan;
            }
            if (scan > i && scan < fmt.size() && fmt[scan] == '$') {
                int idx = 0;
                for (std::size_t k = i; k < scan; ++k) {
                    idx = idx * 10 + (fmt[k] - '0');
                }
                if (idx >= 1) {
                    spec.explicitIndex = idx - 1;
                }
                i = scan + 1;
            }
        }

        // Parse flags.
        while (i < fmt.size()) {
            const char c = fmt[i];
            if (c == '-') spec.leftAlign = true;
            else if (c == '#') spec.altForm = true;
            else if (c == '+') spec.plusSign = true;
            else if (c == ' ') spec.spaceSign = true;
            else if (c == '0') spec.zeroPad = true;
            else if (c == ',') spec.grouping = true;
            else if (c == '(') spec.parenNeg = true;
            else if (c == '<') spec.reusePrev = true;
            else break;
            ++i;
        }

        // Parse optional width.
        if (i < fmt.size() && std::isdigit(static_cast<unsigned char>(fmt[i]))) {
            int width = 0;
            while (i < fmt.size() && std::isdigit(static_cast<unsigned char>(fmt[i]))) {
                width = width * 10 + (fmt[i] - '0');
                ++i;
            }
            spec.width = width;
        }

        // Parse optional precision.
        if (i < fmt.size() && fmt[i] == '.') {
            ++i;
            int prec = 0;
            while (i < fmt.size() && std::isdigit(static_cast<unsigned char>(fmt[i]))) {
                prec = prec * 10 + (fmt[i] - '0');
                ++i;
            }
            spec.precision = prec;
        }

        // Skip optional C printf length modifiers (hh, h, ll, l, z, t, j, L) for convenience.
        if (i < fmt.size()) {
            const char c = fmt[i];
            if (c == 'l' || c == 'h') {
                ++i;
                if (i < fmt.size() && fmt[i] == c) ++i;
            } else if (c == 'z' || c == 't' || c == 'j' || c == 'L') {
                ++i;
            }
        }

        if (i >= fmt.size()) {
            out.append(fmt.substr(specStart));
            break;
        }

        const char conv = fmt[i];
        const bool knownConversion =
            conv == 's' || conv == 'S' || conv == 'b' || conv == 'B' ||
            conv == 'c' || conv == 'C' || conv == 'h' || conv == 'H' ||
            conv == 'd' || conv == 'i' || conv == 'u' || conv == 'o' ||
            conv == 'x' || conv == 'X' || conv == 'f' || conv == 'e' ||
            conv == 'E' || conv == 'g' || conv == 'G' || conv == 'a' ||
            conv == 'A';

        if (!knownConversion) {
            out.append(fmt.substr(specStart, i - specStart + 1));
            ++i;
            continue;
        }

        spec.conversion = conv;
        ++i;

        std::size_t argIndex = 0;
        bool validIndex = true;
        if (spec.explicitIndex >= 0) {
            argIndex = static_cast<std::size_t>(spec.explicitIndex);
            lastArgIndex = argIndex;
        } else if (spec.reusePrev && lastArgIndex.has_value()) {
            argIndex = *lastArgIndex;
        } else {
            argIndex = nextArgIndex++;
            lastArgIndex = argIndex;
        }

        if (argIndex >= args.size()) {
            validIndex = false;
        }

        if (!validIndex) {
            out.append(fmt.substr(specStart, i - specStart));
        } else {
            out.append(formatSingleArg(args[argIndex], spec));
        }
    }

    return out;
}

std::string buildThrowableMessage(std::string_view msg, const std::exception& throwable) {
    std::ostringstream oss;
    oss << msg << " | ";
    appendNestedExceptionChain(oss, throwable, 0);
    return oss.str();
}

std::string buildThrowableMessage(std::string_view msg, std::exception_ptr throwable) {
    if (!throwable) {
        return std::string(msg) + " | null";
    }
    try {
        std::rethrow_exception(throwable);
    } catch (const std::exception& ex) {
        return buildThrowableMessage(msg, ex);
    } catch (...) {
        return std::string(msg) + " | unknown exception";
    }
}

} // namespace detail

void DefaultLogBackend::debug(const Tag& tag, const std::string& curThreadName, const std::string& msg) {
    const std::string line =
        formatCurrentInstantUtc() + " [" + curThreadName + "] [" + tag.name + "] " + msg + "\n";
    std::lock_guard<std::mutex> lock(logOutputMutex());
    std::cout << line << std::flush;
}

void DefaultLogBackend::error(const Tag& tag, const std::string& curThreadName, const std::string& msg) {
    const std::string line =
        formatCurrentInstantUtc() + " [" + curThreadName + "] [" + tag.name + "] [ERROR] " + msg + "\n";
    std::lock_guard<std::mutex> lock(logOutputMutex());
    std::cout << line << std::flush;
}

bool DefaultLogBackend::isRelease() const {
    return false;
}

std::string DefaultLogBackend::getSystemInfo() const {
    return "";
}

std::set<std::string>& Log::disableLogsFrom() {
    static auto* filters = new std::set<std::string>(initialDisableLogsFrom());
    return *filters;
}

std::set<std::string>& Log::enableLogsFrom() {
    static auto* filters = new std::set<std::string>(initialEnableLogsFrom());
    return *filters;
}

void Log::resetFilters(std::optional<std::string_view> noLog,
                       std::optional<std::string_view> onlyLog) {
    std::lock_guard<std::mutex> lock(logConfigMutex());
    if (noLog.has_value()) {
        disableLogsFrom() = splitFilterList(*noLog);
    } else {
        disableLogsFrom() = initialDisableLogsFrom();
    }
    if (onlyLog.has_value()) {
        enableLogsFrom() = splitFilterList(*onlyLog);
    } else {
        enableLogsFrom() = initialEnableLogsFrom();
    }
}

std::shared_ptr<LogBackend>& Log::backend() {
    static auto* instance = new std::shared_ptr<LogBackend>(std::make_shared<DefaultLogBackend>());
    return *instance;
}

std::shared_ptr<LogBackend> Log::backendPtr() {
    std::lock_guard<std::mutex> lock(logConfigMutex());
    auto& current = backend();
    if (!current) {
        current = std::make_shared<DefaultLogBackend>();
    }
    return current;
}

void Log::setBackend(std::shared_ptr<LogBackend> newBackend) {
    std::lock_guard<std::mutex> lock(logConfigMutex());
    if (newBackend) {
        backend() = std::move(newBackend);
    } else {
        backend() = std::make_shared<DefaultLogBackend>();
    }
}

LogBackend& Log::getBackend() {
    std::lock_guard<std::mutex> lock(logConfigMutex());
    auto& current = backend();
    if (!current) {
        current = std::make_shared<DefaultLogBackend>();
    }
    return *current;
}

bool Log::isTagDisabled(const Tag& tag) {
    std::lock_guard<std::mutex> lock(logConfigMutex());
    const auto& disabled = disableLogsFrom();
    for (const auto& pattern : disabled) {
        if (tag.name.find(pattern) != std::string::npos) {
            return true;
        }
    }
    const auto& enabled = enableLogsFrom();
    if (!enabled.empty()) {
        bool anyMatch = false;
        for (const auto& pattern : enabled) {
            if (tag.name.find(pattern) != std::string::npos) {
                anyMatch = true;
                break;
            }
        }
        if (!anyMatch) {
            return true;
        }
    }
    return false;
}

bool Log::shouldLog() {
    return shouldLog(getTag());
}

bool Log::shouldLog(const Tag& tag) {
    return !backendPtr()->isRelease() && !isTagDisabled(tag);
}

Tag Log::getTag() {
    if (tlsHasScopedTag) {
        return Tag(removeAnonymousSuffix(tlsScopedTag));
    }
    return Tag("Unciv");
}

Tag Log::getTag(std::string_view callerName) {
    return deriveTagFromName(callerName);
}

Log::ScopedTag::ScopedTag(std::string_view tagName)
    : previousTag_(tlsScopedTag), hadPrevious_(tlsHasScopedTag) {
    tlsScopedTag = std::string(tagName);
    tlsHasScopedTag = true;
}

Log::ScopedTag::~ScopedTag() {
    tlsScopedTag = std::move(previousTag_);
    tlsHasScopedTag = hadPrevious_;
}

void Log::debug(std::string_view msg, const std::exception& throwable) {
    if (backendPtr()->isRelease()) return;
    debug(getTag(), msg, throwable);
}

void Log::debug(const Tag& tag, std::string_view msg, const std::exception& throwable) {
    if (!shouldLog(tag)) return;
    emitDebug(tag, detail::buildThrowableMessage(msg, throwable));
}

void Log::debug(std::string_view msg, std::exception_ptr throwable) {
    if (backendPtr()->isRelease()) return;
    debug(getTag(), msg, std::move(throwable));
}

void Log::debug(const Tag& tag, std::string_view msg, std::exception_ptr throwable) {
    if (!shouldLog(tag)) return;
    emitDebug(tag, detail::buildThrowableMessage(msg, std::move(throwable)));
}

void Log::error(std::string_view msg, const std::exception& throwable) {
    error(getTag(), msg, throwable);
}

void Log::error(const Tag& tag, std::string_view msg, const std::exception& throwable) {
    emitError(tag, detail::buildThrowableMessage(msg, throwable));
}

void Log::error(std::string_view msg, std::exception_ptr throwable) {
    error(getTag(), msg, std::move(throwable));
}

void Log::error(const Tag& tag, std::string_view msg, std::exception_ptr throwable) {
    emitError(tag, detail::buildThrowableMessage(msg, std::move(throwable)));
}

std::string Log::getSystemInfo() {
    return backendPtr()->getSystemInfo();
}

void Log::emitDebug(const Tag& tag, const std::string& formattedMessage) {
    backendPtr()->debug(tag, currentThreadName(), formattedMessage);
}

void Log::emitError(const Tag& tag, const std::string& formattedMessage) {
    backendPtr()->error(tag, currentThreadName(), formattedMessage);
}

} // namespace unciv::utils
