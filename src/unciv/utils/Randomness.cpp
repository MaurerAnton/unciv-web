#include "unciv/utils/Randomness.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <mutex>
#include <stdexcept>

namespace unciv::utils {

namespace {

constexpr char kHexDigits[16] = {
    '0', '1', '2', '3', '4', '5', '6', '7',
    '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'
};

int hexDigitValue(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

std::uint64_t splitMix64(std::uint64_t z) noexcept {
    z = (z ^ (z >> 30U)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27U)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31U);
}

std::uint64_t nextOsEntropy64() noexcept {
    try {
        static std::mutex rdMutex;
        std::lock_guard<std::mutex> lock(rdMutex);
        std::random_device rd;
        const std::uint64_t hi = static_cast<std::uint64_t>(rd()) & 0xFFFFFFFFULL;
        const std::uint64_t lo = static_cast<std::uint64_t>(rd()) & 0xFFFFFFFFULL;
        return (hi << 32U) | lo;
    } catch (...) {
        static std::atomic<std::uint64_t> counter{0ULL};
        const std::uint64_t seq = ++counter;
        const auto steadyTicks = static_cast<std::uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        const auto sysTicks = static_cast<std::uint64_t>(
            std::chrono::system_clock::now().time_since_epoch().count());
        return splitMix64(steadyTicks ^ (sysTicks + 0x9e3779b97f4a7c15ULL + (seq << 6U) + (seq >> 2U)));
    }
}

UUID buildVersion4Uuid(std::uint64_t rawMostSig, std::uint64_t rawLeastSig) noexcept {
    // RFC requires the high 4 bits of the 7th byte to be version 0x4 (random),
    const std::uint64_t mostSigBits = (rawMostSig & ~0xF000ULL) | 0x4000ULL;
    // and the 2 most-significant bits of the 9th byte to be variant 0x8 (OSF DCE).
    const std::uint64_t leastSigBits = (rawLeastSig & 0x3FFFFFFFFFFFFFFFULL) | (std::uint64_t{1} << 63U);
    return UUID(mostSigBits, leastSigBits);
}

} // namespace

std::string UUID::toString() const {
    std::string out(36, '-');

    for (std::size_t i = 0; i < 8; ++i) {
        out[i] = kHexDigits[(mostSigBits_ >> (60U - 4U * i)) & 0x0FULL];
    }
    for (std::size_t i = 0; i < 4; ++i) {
        out[9 + i] = kHexDigits[(mostSigBits_ >> (28U - 4U * i)) & 0x0FULL];
    }
    for (std::size_t i = 0; i < 4; ++i) {
        out[14 + i] = kHexDigits[(mostSigBits_ >> (12U - 4U * i)) & 0x0FULL];
    }
    for (std::size_t i = 0; i < 4; ++i) {
        out[19 + i] = kHexDigits[(leastSigBits_ >> (60U - 4U * i)) & 0x0FULL];
    }
    for (std::size_t i = 0; i < 12; ++i) {
        out[24 + i] = kHexDigits[(leastSigBits_ >> (44U - 4U * i)) & 0x0FULL];
    }

    return out;
}

std::optional<UUID> UUID::tryFromString(std::string_view name) noexcept {
    if (name.empty() || name.size() > 36U) {
        return std::nullopt;
    }

    std::array<std::size_t, 4> dashes{};
    std::size_t dashCount = 0;
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (name[i] == '-') {
            if (dashCount == 4U) return std::nullopt;
            dashes[dashCount++] = i;
        }
    }
    if (dashCount != 4U) {
        return std::nullopt;
    }

    const std::array<std::string_view, 5> parts = {
        name.substr(0, dashes[0]),
        name.substr(dashes[0] + 1U, dashes[1] - dashes[0] - 1U),
        name.substr(dashes[1] + 1U, dashes[2] - dashes[1] - 1U),
        name.substr(dashes[2] + 1U, dashes[3] - dashes[2] - 1U),
        name.substr(dashes[3] + 1U)
    };
    constexpr std::array<std::size_t, 5> kMaxPartLengths = {8U, 4U, 4U, 4U, 12U};

    std::array<std::uint64_t, 5> values{};
    for (std::size_t idx = 0; idx < 5U; ++idx) {
        const std::string_view part = parts[idx];
        if (part.empty() || part.size() > kMaxPartLengths[idx]) {
            return std::nullopt;
        }
        std::uint64_t acc = 0ULL;
        for (char c : part) {
            const int digit = hexDigitValue(c);
            if (digit < 0) return std::nullopt;
            acc = (acc << 4U) | static_cast<std::uint64_t>(digit);
        }
        values[idx] = acc;
    }

    const std::uint64_t msb = (values[0] << 32U) | (values[1] << 16U) | values[2];
    const std::uint64_t lsb = (values[3] << 48U) | values[4];
    return UUID(msb, lsb);
}

UUID UUID::fromString(std::string_view name) {
    auto parsed = tryFromString(name);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid UUID string: " + std::string(name));
    }
    return *parsed;
}

UUID UUID::randomUUID() {
    SecureRandom rng;
    return pseudoRandomUuid(rng);
}

nlohmann::json UUID::toJson() const {
    return nlohmann::json(toString());
}

UUID UUID::fromJson(const nlohmann::json& j) {
    if (!j.is_string()) {
        throw std::invalid_argument("UUID JSON value must be a string");
    }
    return fromString(j.get<std::string>());
}

void to_json(nlohmann::json& j, const UUID& uuid) {
    j = uuid.toString();
}

void from_json(const nlohmann::json& j, UUID& uuid) {
    uuid = UUID::fromJson(j);
}

SecureRandom::SecureRandom() : mixOsEntropy_(true) {
    std::array<std::uint32_t, 8> seedData{};
    for (std::size_t i = 0; i < 4U; ++i) {
        const std::uint64_t e = nextOsEntropy64();
        seedData[i * 2U] = static_cast<std::uint32_t>(e & 0xFFFFFFFFULL);
        seedData[i * 2U + 1U] = static_cast<std::uint32_t>(e >> 32U);
    }
    std::seed_seq seq(seedData.begin(), seedData.end());
    engine_.seed(seq);
}

SecureRandom::SecureRandom(std::uint64_t seed)
    : engine_(seed), mixOsEntropy_(false) {}

std::uint64_t SecureRandom::nextU64() {
    const std::uint64_t prngVal = engine_();
    if (!mixOsEntropy_) {
        return prngVal;
    }
    return prngVal ^ nextOsEntropy64();
}

void SecureRandom::nextBytes(std::uint8_t* buffer, std::size_t length) {
    std::size_t offset = 0;
    while (offset < length) {
        std::uint64_t chunk = nextU64();
        for (std::size_t b = 0; b < 8U && offset < length; ++b, ++offset) {
            buffer[offset] = static_cast<std::uint8_t>(chunk & 0xFFULL);
            chunk >>= 8U;
        }
    }
}

void SecureRandom::nextBytes(std::vector<std::uint8_t>& buffer) {
    if (!buffer.empty()) {
        nextBytes(buffer.data(), buffer.size());
    }
}

std::int32_t SecureRandom::nextInt() {
    return static_cast<std::int32_t>(nextU64() & 0xFFFFFFFFULL);
}

std::int32_t SecureRandom::nextInt(std::int32_t bound) {
    if (bound <= 0) {
        throw std::invalid_argument("SecureRandom::nextInt bound must be positive");
    }
    const std::uint64_t uBound = static_cast<std::uint64_t>(bound);
    const std::uint64_t threshold = (std::uint64_t{0} - uBound) % uBound;
    while (true) {
        const std::uint64_t candidate = nextU64();
        if (candidate >= threshold) {
            return static_cast<std::int32_t>(candidate % uBound);
        }
    }
}

std::int64_t SecureRandom::nextLong() {
    return static_cast<std::int64_t>(nextU64());
}

float SecureRandom::nextFloat() {
    constexpr float kScale = 1.0f / static_cast<float>(std::uint32_t{1} << 24U);
    return static_cast<float>(nextU64() >> 40U) * kScale;
}

double SecureRandom::nextDouble() {
    constexpr double kScale = 1.0 / static_cast<double>(std::uint64_t{1} << 53U);
    return static_cast<double>(nextU64() >> 11U) * kScale;
}

bool SecureRandom::nextBoolean() {
    return (nextU64() & 1ULL) != 0ULL;
}

gdx::Random SecureRandom::asKotlinRandom() {
    return gdx::Random(nextLong());
}

std::int32_t hashOf(const std::vector<std::int32_t>& hashes) noexcept {
    std::int32_t finalHash = 0;
    for (std::int32_t h : hashes) {
        finalHash = withHash(finalHash, h);
    }
    return finalHash;
}

UUID pseudoRandomUuid(gdx::Random& rng) {
    const std::uint64_t rawMostSig = static_cast<std::uint64_t>(rng.nextLong());
    const std::uint64_t rawLeastSig = static_cast<std::uint64_t>(rng.nextLong());
    return buildVersion4Uuid(rawMostSig, rawLeastSig);
}

UUID pseudoRandomUuid(gdx::Random&& rng) {
    return pseudoRandomUuid(rng);
}

UUID pseudoRandomUuid(SecureRandom& rng) {
    const std::uint64_t rawMostSig = static_cast<std::uint64_t>(rng.nextLong());
    const std::uint64_t rawLeastSig = static_cast<std::uint64_t>(rng.nextLong());
    return buildVersion4Uuid(rawMostSig, rawLeastSig);
}

UUID pseudoRandomUuid(SecureRandom&& rng) {
    return pseudoRandomUuid(rng);
}

} // namespace unciv::utils
