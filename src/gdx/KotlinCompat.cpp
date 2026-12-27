#include "gdx/KotlinCompat.hpp"

#include <charconv>

namespace gdx {

Random::Random() : engine_(static_cast<std::uint64_t>(nanoTime()) ^ 0x9e3779b97f4a7c15ULL) {}

Random::Random(std::int64_t seed)
    : engine_(static_cast<std::uint64_t>(seed)) {}

void Random::setSeed(std::int64_t seed) {
    engine_.seed(static_cast<std::uint64_t>(seed));
    hasNextGaussian_ = false;
}

std::int32_t Random::nextInt() {
    return static_cast<std::int32_t>(engine_() & 0xFFFFFFFFULL);
}

std::int32_t Random::nextInt(std::int32_t bound) {
    if (bound <= 0) throw std::invalid_argument("Random::nextInt bound must be positive");
    std::uniform_int_distribution<std::int32_t> dist(0, bound - 1);
    return dist(engine_);
}

std::int32_t Random::nextInt(std::int32_t from, std::int32_t until) {
    if (until <= from) throw std::invalid_argument("Random::nextInt invalid range");
    std::uniform_int_distribution<std::int32_t> dist(from, until - 1);
    return dist(engine_);
}

std::int64_t Random::nextLong() {
    return static_cast<std::int64_t>(engine_());
}

float Random::nextFloat() {
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    return dist(engine_);
}

double Random::nextDouble() {
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    return dist(engine_);
}

bool Random::nextBoolean() {
    return (engine_() & 1ULL) != 0ULL;
}

double Random::nextGaussian() {
    if (hasNextGaussian_) {
        hasNextGaussian_ = false;
        return nextGaussian_;
    }
    double v1 = 0.0, v2 = 0.0, s = 0.0;
    do {
        v1 = 2.0 * nextDouble() - 1.0;
        v2 = 2.0 * nextDouble() - 1.0;
        s = v1 * v1 + v2 * v2;
    } while (s >= 1.0 || s == 0.0);
    const double mult = std::sqrt(-2.0 * std::log(s) / s);
    nextGaussian_ = v2 * mult;
    hasNextGaussian_ = true;
    return v1 * mult;
}

Random& Random::Default() {
    static Random instance;
    return instance;
}

std::string generateUUID() {
    auto& rng = Random::Default();
    std::uint8_t bytes[16];
    for (int i = 0; i < 16; ++i) bytes[i] = static_cast<std::uint8_t>(rng.nextInt(256));
    bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0F) | 0x40);
    bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3F) | 0x80);
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (int i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) oss << '-';
        oss << std::setw(2) << static_cast<int>(bytes[i]);
    }
    return oss.str();
}

std::int64_t currentTimeMillis() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

std::int64_t nanoTime() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

namespace str {

std::string toLower(std::string_view s) {
    std::string out(s.size(), '\0');
    for (std::size_t i = 0; i < s.size(); ++i)
        out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(s[i])));
    return out;
}

std::string toUpper(std::string_view s) {
    std::string out(s.size(), '\0');
    for (std::size_t i = 0; i < s.size(); ++i)
        out[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[i])));
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return true;
}

bool startsWith(std::string_view s, std::string_view prefix, bool ignoreCase) {
    if (prefix.size() > s.size()) return false;
    auto head = s.substr(0, prefix.size());
    return ignoreCase ? equalsIgnoreCase(head, prefix) : head == prefix;
}

bool endsWith(std::string_view s, std::string_view suffix, bool ignoreCase) {
    if (suffix.size() > s.size()) return false;
    auto tail = s.substr(s.size() - suffix.size());
    return ignoreCase ? equalsIgnoreCase(tail, suffix) : tail == suffix;
}

bool contains(std::string_view s, std::string_view sub, bool ignoreCase) {
    if (sub.empty()) return true;
    if (!ignoreCase) return s.find(sub) != std::string_view::npos;
    return toLower(s).find(toLower(sub)) != std::string::npos;
}

std::string trimStart(std::string_view s) {
    std::size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return std::string(s.substr(i));
}

std::string trimEnd(std::string_view s) {
    std::size_t j = s.size();
    while (j > 0 && std::isspace(static_cast<unsigned char>(s[j - 1]))) --j;
    return std::string(s.substr(0, j));
}

std::string trim(std::string_view s) {
    std::size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    std::size_t j = s.size();
    while (j > i && std::isspace(static_cast<unsigned char>(s[j - 1]))) --j;
    return std::string(s.substr(i, j - i));
}

std::string removePrefix(std::string_view s, std::string_view prefix) {
    if (startsWith(s, prefix)) return std::string(s.substr(prefix.size()));
    return std::string(s);
}

std::string removeSuffix(std::string_view s, std::string_view suffix) {
    if (endsWith(s, suffix)) return std::string(s.substr(0, s.size() - suffix.size()));
    return std::string(s);
}

std::string replaceAll(std::string_view s, std::string_view from, std::string_view to) {
    if (from.empty()) return std::string(s);
    std::string out;
    out.reserve(s.size());
    std::size_t pos = 0;
    while (pos < s.size()) {
        std::size_t found = s.find(from, pos);
        if (found == std::string_view::npos) {
            out.append(s.substr(pos));
            break;
        }
        out.append(s.substr(pos, found - pos));
        out.append(to);
        pos = found + from.size();
    }
    return out;
}

std::string replaceFirst(std::string_view s, std::string_view from, std::string_view to) {
    if (from.empty()) return std::string(s);
    std::size_t found = s.find(from);
    if (found == std::string_view::npos) return std::string(s);
    std::string out;
    out.reserve(s.size() - from.size() + to.size());
    out.append(s.substr(0, found));
    out.append(to);
    out.append(s.substr(found + from.size()));
    return out;
}

std::vector<std::string> split(std::string_view s, char delimiter) {
    std::vector<std::string> out;
    std::size_t pos = 0;
    while (true) {
        std::size_t next = s.find(delimiter, pos);
        if (next == std::string_view::npos) {
            out.emplace_back(s.substr(pos));
            break;
        }
        out.emplace_back(s.substr(pos, next - pos));
        pos = next + 1;
    }
    return out;
}

std::vector<std::string> split(std::string_view s, std::string_view delimiter) {
    std::vector<std::string> out;
    if (delimiter.empty()) {
        out.emplace_back(s);
        return out;
    }
    std::size_t pos = 0;
    while (true) {
        std::size_t next = s.find(delimiter, pos);
        if (next == std::string_view::npos) {
            out.emplace_back(s.substr(pos));
            break;
        }
        out.emplace_back(s.substr(pos, next - pos));
        pos = next + delimiter.size();
    }
    return out;
}

std::vector<std::string> lines(std::string_view s) {
    std::vector<std::string> out;
    std::size_t pos = 0;
    while (pos <= s.size()) {
        std::size_t next = s.find('\n', pos);
        if (next == std::string_view::npos) {
            std::string_view tail = s.substr(pos);
            if (!tail.empty() && tail.back() == '\r') tail.remove_suffix(1);
            out.emplace_back(tail);
            break;
        }
        std::string_view line = s.substr(pos, next - pos);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        out.emplace_back(line);
        pos = next + 1;
        if (pos == s.size()) {
            out.emplace_back();
            break;
        }
    }
    return out;
}

std::string join(const std::vector<std::string>& parts, std::string_view sep,
                 std::string_view prefix, std::string_view postfix) {
    std::string out(prefix);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) out.append(sep);
        out.append(parts[i]);
    }
    out.append(postfix);
    return out;
}

std::string substringBefore(std::string_view s, std::string_view delim) {
    std::size_t pos = s.find(delim);
    return pos == std::string_view::npos ? std::string(s) : std::string(s.substr(0, pos));
}

std::string substringAfter(std::string_view s, std::string_view delim) {
    std::size_t pos = s.find(delim);
    return pos == std::string_view::npos ? std::string(s)
                                         : std::string(s.substr(pos + delim.size()));
}

std::string substringBeforeLast(std::string_view s, std::string_view delim) {
    std::size_t pos = s.rfind(delim);
    return pos == std::string_view::npos ? std::string(s) : std::string(s.substr(0, pos));
}

std::string substringAfterLast(std::string_view s, std::string_view delim) {
    std::size_t pos = s.rfind(delim);
    return pos == std::string_view::npos ? std::string(s)
                                         : std::string(s.substr(pos + delim.size()));
}

std::optional<int> toIntOrNull(std::string_view s) {
    std::string t = trim(s);
    if (t.empty()) return std::nullopt;
    int val = 0;
    const char* begin = t.data();
    const char* end = t.data() + t.size();
    if (*begin == '+') ++begin;
    auto [ptr, ec] = std::from_chars(begin, end, val);
    if (ec != std::errc{} || ptr != end) return std::nullopt;
    return val;
}

std::optional<std::int64_t> toLongOrNull(std::string_view s) {
    std::string t = trim(s);
    if (t.empty()) return std::nullopt;
    std::int64_t val = 0;
    const char* begin = t.data();
    const char* end = t.data() + t.size();
    if (*begin == '+') ++begin;
    auto [ptr, ec] = std::from_chars(begin, end, val);
    if (ec != std::errc{} || ptr != end) return std::nullopt;
    return val;
}

std::optional<float> toFloatOrNull(std::string_view s) {
    std::string t = trim(s);
    if (t.empty()) return std::nullopt;
    try {
        std::size_t idx = 0;
        float v = std::stof(t, &idx);
        if (idx != t.size()) return std::nullopt;
        return v;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<double> toDoubleOrNull(std::string_view s) {
    std::string t = trim(s);
    if (t.empty()) return std::nullopt;
    try {
        std::size_t idx = 0;
        double v = std::stod(t, &idx);
        if (idx != t.size()) return std::nullopt;
        return v;
    } catch (...) {
        return std::nullopt;
    }
}

std::string formatFloat(float v, int decimals) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(decimals) << v;
    return oss.str();
}

bool isBlank(std::string_view s) {
    for (char c : s) {
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

std::string padStart(std::string_view s, std::size_t length, char padChar) {
    if (s.size() >= length) return std::string(s);
    return std::string(length - s.size(), padChar) + std::string(s);
}

} // namespace str

} // namespace gdx
