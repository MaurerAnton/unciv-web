#pragma once

#include "gdx/KotlinCompat.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#include <nlohmann/json.hpp>

namespace unciv::utils {

/**
 * Immutable 128-bit universally unique identifier mirroring java.util.UUID.
 */
class UUID {
public:
    constexpr UUID() noexcept = default;
    constexpr UUID(std::uint64_t mostSigBits, std::uint64_t leastSigBits) noexcept
        : mostSigBits_(mostSigBits), leastSigBits_(leastSigBits) {}

    constexpr std::uint64_t mostSignificantBits() const noexcept { return mostSigBits_; }
    constexpr std::uint64_t leastSignificantBits() const noexcept { return leastSigBits_; }
    constexpr std::uint64_t getMostSignificantBits() const noexcept { return mostSigBits_; }
    constexpr std::uint64_t getLeastSignificantBits() const noexcept { return leastSigBits_; }

    constexpr int version() const noexcept {
        return static_cast<int>((mostSigBits_ >> 12U) & 0x0FULL);
    }

    constexpr int variant() const noexcept {
        if ((leastSigBits_ >> 63U) == 0ULL) return 0; // NCS backward compatibility
        if ((leastSigBits_ >> 62U) == 2ULL) return 2; // IETF RFC 4122 (Leach-Salz)
        if ((leastSigBits_ >> 61U) == 6ULL) return 6; // Microsoft Corporation backward compatibility
        return 7;                                     // Reserved for future definition
    }

    constexpr std::int32_t hashCode() const noexcept {
        const std::uint64_t hilo = mostSigBits_ ^ leastSigBits_;
        return static_cast<std::int32_t>((hilo >> 32U) ^ (hilo & 0xFFFFFFFFULL));
    }

    std::string toString() const;

    static UUID fromString(std::string_view name);
    static std::optional<UUID> tryFromString(std::string_view name) noexcept;
    static UUID randomUUID();

    nlohmann::json toJson() const;
    static UUID fromJson(const nlohmann::json& j);

    constexpr bool operator==(const UUID& other) const noexcept {
        return mostSigBits_ == other.mostSigBits_ && leastSigBits_ == other.leastSigBits_;
    }
    constexpr bool operator!=(const UUID& other) const noexcept {
        return !(*this == other);
    }
    constexpr bool operator<(const UUID& other) const noexcept {
        return mostSigBits_ != other.mostSigBits_ ? mostSigBits_ < other.mostSigBits_
                                                  : leastSigBits_ < other.leastSigBits_;
    }

private:
    std::uint64_t mostSigBits_ = 0ULL;
    std::uint64_t leastSigBits_ = 0ULL;
};

void to_json(nlohmann::json& j, const UUID& uuid);
void from_json(const nlohmann::json& j, UUID& uuid);

/**
 * Cryptographically seeded random generator mirroring java.security.SecureRandom.
 */
class SecureRandom {
public:
    SecureRandom();
    explicit SecureRandom(std::uint64_t seed);

    void nextBytes(std::uint8_t* buffer, std::size_t length);
    void nextBytes(std::vector<std::uint8_t>& buffer);

    std::int32_t nextInt();
    std::int32_t nextInt(std::int32_t bound);
    std::int64_t nextLong();
    float nextFloat();
    double nextDouble();
    bool nextBoolean();

    gdx::Random asKotlinRandom();

private:
    std::uint64_t nextU64();

    std::mt19937_64 engine_;
    bool mixOsEntropy_ = true;
};

/** Combines a running 32-bit hash with another 32-bit hash using Kotlin's 31*base + hash formula. */
constexpr std::int32_t withHash(std::int32_t base, std::int32_t hash) noexcept {
    return static_cast<std::int32_t>(
        static_cast<std::uint32_t>(base) * 31U + static_cast<std::uint32_t>(hash)
    );
}

/** Computes a combined 32-bit hash over a variadic sequence of 32-bit integer hashes. */
template <typename... Args>
    requires (std::is_convertible_v<Args, std::int32_t> && ...)
constexpr std::int32_t hashOf(Args... hashes) noexcept {
    std::int32_t finalHash = 0;
    ((finalHash = withHash(finalHash, static_cast<std::int32_t>(hashes))), ...);
    return finalHash;
}

/** Computes a combined 32-bit hash over an initializer list of 32-bit integer hashes. */
constexpr std::int32_t hashOf(std::initializer_list<std::int32_t> hashes) noexcept {
    std::int32_t finalHash = 0;
    for (std::int32_t h : hashes) {
        finalHash = withHash(finalHash, h);
    }
    return finalHash;
}

/** Computes a combined 32-bit hash over a vector of 32-bit integer hashes. */
std::int32_t hashOf(const std::vector<std::int32_t>& hashes) noexcept;

/** Generates an RFC 4122 version 4, OSF DCE variant UUID from the given random generator. */
UUID pseudoRandomUuid(gdx::Random& rng);
UUID pseudoRandomUuid(gdx::Random&& rng);
UUID pseudoRandomUuid(SecureRandom& rng);
UUID pseudoRandomUuid(SecureRandom&& rng);

} // namespace unciv::utils

namespace std {
template <>
struct hash<unciv::utils::UUID> {
    std::size_t operator()(const unciv::utils::UUID& uuid) const noexcept {
        std::uint64_t h = uuid.mostSignificantBits() ^ uuid.leastSignificantBits();
        h = (h ^ (h >> 30U)) * 0xbf58476d1ce4e5b9ULL;
        h = (h ^ (h >> 27U)) * 0x94d049bb133111ebULL;
        h = h ^ (h >> 31U);
        return static_cast<std::size_t>(h);
    }
};
} // namespace std
