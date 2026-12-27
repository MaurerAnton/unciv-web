#include "unciv/models/ruleset/validation/TextSimilarity.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace unciv::models::ruleset::validation {

namespace {

// Decodes a UTF-8 byte sequence into Unicode code points so indexing, length, and
// reversal operate on characters rather than corrupting multi-byte UTF-8 sequences.
std::vector<char32_t> decodeUtf8(std::string_view text) {
    std::vector<char32_t> out;
    out.reserve(text.size());

    std::size_t i = 0;
    const std::size_t n = text.size();
    while (i < n) {
        const auto b0 = static_cast<std::uint8_t>(text[i]);
        if (b0 < 0x80u) {
            out.push_back(static_cast<char32_t>(b0));
            ++i;
        } else if ((b0 & 0xE0u) == 0xC0u && i + 1 < n) {
            const auto b1 = static_cast<std::uint8_t>(text[i + 1]);
            if ((b1 & 0xC0u) == 0x80u) {
                const char32_t cp =
                    (static_cast<char32_t>(b0 & 0x1Fu) << 6) | static_cast<char32_t>(b1 & 0x3Fu);
                out.push_back(cp);
                i += 2;
                continue;
            }
            out.push_back(static_cast<char32_t>(b0));
            ++i;
        } else if ((b0 & 0xF0u) == 0xE0u && i + 2 < n) {
            const auto b1 = static_cast<std::uint8_t>(text[i + 1]);
            const auto b2 = static_cast<std::uint8_t>(text[i + 2]);
            if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
                const char32_t cp = (static_cast<char32_t>(b0 & 0x0Fu) << 12) |
                                    (static_cast<char32_t>(b1 & 0x3Fu) << 6) |
                                    static_cast<char32_t>(b2 & 0x3Fu);
                out.push_back(cp);
                i += 3;
                continue;
            }
            out.push_back(static_cast<char32_t>(b0));
            ++i;
        } else if ((b0 & 0xF8u) == 0xF0u && i + 3 < n) {
            const auto b1 = static_cast<std::uint8_t>(text[i + 1]);
            const auto b2 = static_cast<std::uint8_t>(text[i + 2]);
            const auto b3 = static_cast<std::uint8_t>(text[i + 3]);
            if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u && (b3 & 0xC0u) == 0x80u) {
                const char32_t cp = (static_cast<char32_t>(b0 & 0x07u) << 18) |
                                    (static_cast<char32_t>(b1 & 0x3Fu) << 12) |
                                    (static_cast<char32_t>(b2 & 0x3Fu) << 6) |
                                    static_cast<char32_t>(b3 & 0x3Fu);
                out.push_back(cp);
                i += 4;
                continue;
            }
            out.push_back(static_cast<char32_t>(b0));
            ++i;
        } else {
            out.push_back(static_cast<char32_t>(b0));
            ++i;
        }
    }
    return out;
}

char32_t lowercaseCodePoint(char32_t cp) noexcept {
    if (cp >= U'A' && cp <= U'Z') {
        return cp + (U'a' - U'A');
    }
    if ((cp >= 0x00C0u && cp <= 0x00D6u) || (cp >= 0x00D8u && cp <= 0x00DEu)) {
        return cp + 0x20u;
    }
    if ((cp >= 0x0391u && cp <= 0x03A1u) || (cp >= 0x03A3u && cp <= 0x03ABu)) {
        return cp + 0x20u;
    }
    if (cp >= 0x0410u && cp <= 0x042Fu) {
        return cp + 0x20u;
    }
    if (cp == 0x0401u) {
        return 0x0451u;
    }
    return cp;
}

int computeTextDistance(const std::vector<char32_t>& seq1,
                        const std::vector<char32_t>& seq2,
                        std::string_view rawText1,
                        std::string_view rawText2) {
    int dist = 0;
    std::size_t i1 = 0;
    std::size_t i2 = 0;

    auto inRange = [&]() noexcept { return i1 < seq1.size() && i2 < seq2.size(); };

    while (inRange()) {
        const char32_t char1 = seq1[i1];
        const char32_t char2 = seq2[i2];
        if (char1 == char2) {
            ++i1;
            ++i2;
        } else if (lowercaseCodePoint(char1) == lowercaseCodePoint(char2)) {
            ++dist;
            ++i1;
            ++i2;
        } else {
            std::optional<std::size_t> firstMatchIndex1;
            for (std::size_t idx = i1; idx < seq1.size(); ++idx) {
                if (seq1[idx] == char2) {
                    firstMatchIndex1 = idx;
                    break;
                }
            }

            std::optional<std::size_t> firstMatchIndex2;
            for (std::size_t idx = i2; idx < seq2.size(); ++idx) {
                if (seq2[idx] == char1) {
                    firstMatchIndex2 = idx;
                    break;
                }
            }

            if (!firstMatchIndex1.has_value() && !firstMatchIndex2.has_value()) {
                ++dist;
                ++i1;
                ++i2;
                continue;
            }

            const std::optional<std::size_t> firstMatchOffset1 =
                firstMatchIndex1.has_value() ? std::optional<std::size_t>(*firstMatchIndex1 - i1)
                                             : std::nullopt;
            const std::optional<std::size_t> firstMatchOffset2 =
                firstMatchIndex2.has_value() ? std::optional<std::size_t>(*firstMatchIndex2 - i2)
                                             : std::nullopt;

            if (!firstMatchOffset2.has_value() ||
                (firstMatchOffset1.has_value() && *firstMatchOffset1 < *firstMatchOffset2)) {
                // Preferential behavior when offsets are equal makes the operation slightly non-commutative.
                dist += static_cast<int>(*firstMatchOffset1);
                i1 = *firstMatchIndex1 + 1;
                ++i2;
            } else if (!firstMatchOffset1.has_value() || *firstMatchOffset1 >= *firstMatchOffset2) {
                dist += static_cast<int>(*firstMatchOffset2);
                ++i1;
                i2 = *firstMatchIndex2 + 1;
            } else {
                throw std::logic_error("Can't compare Strings:\n\t" + std::string(rawText1) +
                                       "\n\t" + std::string(rawText2));
            }
        }
    }

    dist += static_cast<int>(((seq1.size() - i1) + (seq2.size() - i2)) / 2);
    return dist;
}

} // namespace

int getTextDistance(std::string_view text1, std::string_view text2) {
    const std::vector<char32_t> seq1 = decodeUtf8(text1);
    const std::vector<char32_t> seq2 = decodeUtf8(text2);
    return computeTextDistance(seq1, seq2, text1, text2);
}

double getRelativeTextDistance(std::string_view text1, std::string_view text2) {
    const std::vector<char32_t> seq1 = decodeUtf8(text1);
    const std::vector<char32_t> seq2 = decodeUtf8(text2);
    const std::size_t totalLength = seq1.size() + seq2.size();
    if (totalLength == 0) {
        return std::numeric_limits<double>::quiet_NaN();
    }

    const double denominator = static_cast<double>(totalLength);
    const double forwardDistance =
        static_cast<double>(computeTextDistance(seq1, seq2, text1, text2)) / denominator * 2.0;

    std::vector<char32_t> reversed1(seq1.rbegin(), seq1.rend());
    std::vector<char32_t> reversed2(seq2.rbegin(), seq2.rend());
    const double reverseDistance =
        static_cast<double>(computeTextDistance(reversed1, reversed2, text1, text2)) / denominator *
        2.0;

    return (std::min)(forwardDistance, reverseDistance);
}

} // namespace unciv::models::ruleset::validation
