#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <bit>
#include <stdexcept>
#include <string>

namespace unciv::utils {

namespace {

constexpr std::uint64_t kWordMask = ~std::uint64_t{0};
constexpr unsigned kBitsPerWord = 64U;

constexpr unsigned trailingShiftMask(unsigned bitCount) noexcept {
    return (kBitsPerWord - (bitCount & 63U)) & 63U;
}

void checkBitIndex(int bitIndex) {
    if (bitIndex < 0) {
        throw std::out_of_range("bitIndex < 0: " + std::to_string(bitIndex));
    }
}

void checkBitRange(int fromIndex, int toIndex) {
    if (fromIndex < 0) {
        throw std::out_of_range("fromIndex < 0: " + std::to_string(fromIndex));
    }
    if (toIndex < 0) {
        throw std::out_of_range("toIndex < 0: " + std::to_string(toIndex));
    }
    if (fromIndex > toIndex) {
        throw std::out_of_range("fromIndex: " + std::to_string(fromIndex) +
                                " > toIndex: " + std::to_string(toIndex));
    }
}

} // namespace

BitSet::BitSet(int initialBits) {
    if (initialBits < 0) {
        throw std::invalid_argument("nbits < 0: " + std::to_string(initialBits));
    }
    if (initialBits > 0) {
        const std::size_t numWords = wordIndex(initialBits - 1) + 1U;
        words_.reserve(numWords);
    }
}

std::size_t BitSet::wordIndex(int bitIndex) noexcept {
    return static_cast<std::size_t>(bitIndex) >> 6U;
}

void BitSet::ensureWordCapacity(std::size_t wordIdx) {
    if (wordIdx >= words_.size()) {
        words_.resize(wordIdx + 1U, 0ULL);
    }
}

void BitSet::trimTrailingZeros() noexcept {
    while (!words_.empty() && words_.back() == 0ULL) {
        words_.pop_back();
    }
}

void BitSet::set(int bitIndex) {
    checkBitIndex(bitIndex);
    const std::size_t idx = wordIndex(bitIndex);
    ensureWordCapacity(idx);
    words_[idx] |= (std::uint64_t{1} << (static_cast<unsigned>(bitIndex) & 63U));
}

void BitSet::set(int bitIndex, bool value) {
    if (value) {
        set(bitIndex);
    } else {
        clear(bitIndex);
    }
}

void BitSet::set(int fromIndex, int toIndex) {
    checkBitRange(fromIndex, toIndex);
    if (fromIndex == toIndex) return;

    const std::size_t startWord = wordIndex(fromIndex);
    const std::size_t endWord = wordIndex(toIndex - 1);
    ensureWordCapacity(endWord);

    const std::uint64_t firstMask = kWordMask << (static_cast<unsigned>(fromIndex) & 63U);
    const unsigned endShift = trailingShiftMask(static_cast<unsigned>(toIndex));
    const std::uint64_t lastMask = kWordMask >> endShift;

    if (startWord == endWord) {
        words_[startWord] |= (firstMask & lastMask);
    } else {
        words_[startWord] |= firstMask;
        for (std::size_t i = startWord + 1U; i < endWord; ++i) {
            words_[i] = kWordMask;
        }
        words_[endWord] |= lastMask;
    }
}

void BitSet::set(int fromIndex, int toIndex, bool value) {
    if (value) {
        set(fromIndex, toIndex);
    } else {
        clear(fromIndex, toIndex);
    }
}

void BitSet::clear() {
    words_.clear();
}

void BitSet::clear(int bitIndex) {
    checkBitIndex(bitIndex);
    const std::size_t idx = wordIndex(bitIndex);
    if (idx >= words_.size()) return;
    words_[idx] &= ~(std::uint64_t{1} << (static_cast<unsigned>(bitIndex) & 63U));
    trimTrailingZeros();
}

void BitSet::clear(int fromIndex, int toIndex) {
    checkBitRange(fromIndex, toIndex);
    if (fromIndex == toIndex || words_.empty()) return;

    const std::size_t startWord = wordIndex(fromIndex);
    if (startWord >= words_.size()) return;

    std::size_t endWord = wordIndex(toIndex - 1);
    int effectiveTo = toIndex;
    if (endWord >= words_.size()) {
        effectiveTo = length();
        if (fromIndex >= effectiveTo) return;
        endWord = words_.size() - 1U;
    }

    const std::uint64_t firstMask = kWordMask << (static_cast<unsigned>(fromIndex) & 63U);
    const unsigned endShift = trailingShiftMask(static_cast<unsigned>(effectiveTo));
    const std::uint64_t lastMask = kWordMask >> endShift;

    if (startWord == endWord) {
        words_[startWord] &= ~(firstMask & lastMask);
    } else {
        words_[startWord] &= ~firstMask;
        for (std::size_t i = startWord + 1U; i < endWord; ++i) {
            words_[i] = 0ULL;
        }
        words_[endWord] &= ~lastMask;
    }
    trimTrailingZeros();
}

void BitSet::flip(int bitIndex) {
    checkBitIndex(bitIndex);
    const std::size_t idx = wordIndex(bitIndex);
    ensureWordCapacity(idx);
    words_[idx] ^= (std::uint64_t{1} << (static_cast<unsigned>(bitIndex) & 63U));
    trimTrailingZeros();
}

void BitSet::flip(int fromIndex, int toIndex) {
    checkBitRange(fromIndex, toIndex);
    if (fromIndex == toIndex) return;

    const std::size_t startWord = wordIndex(fromIndex);
    const std::size_t endWord = wordIndex(toIndex - 1);
    ensureWordCapacity(endWord);

    const std::uint64_t firstMask = kWordMask << (static_cast<unsigned>(fromIndex) & 63U);
    const unsigned endShift = trailingShiftMask(static_cast<unsigned>(toIndex));
    const std::uint64_t lastMask = kWordMask >> endShift;

    if (startWord == endWord) {
        words_[startWord] ^= (firstMask & lastMask);
    } else {
        words_[startWord] ^= firstMask;
        for (std::size_t i = startWord + 1U; i < endWord; ++i) {
            words_[i] ^= kWordMask;
        }
        words_[endWord] ^= lastMask;
    }
    trimTrailingZeros();
}

bool BitSet::get(int bitIndex) const {
    checkBitIndex(bitIndex);
    const std::size_t idx = wordIndex(bitIndex);
    if (idx >= words_.size()) return false;
    return (words_[idx] & (std::uint64_t{1} << (static_cast<unsigned>(bitIndex) & 63U))) != 0ULL;
}

BitSet BitSet::get(int fromIndex, int toIndex) const {
    checkBitRange(fromIndex, toIndex);
    const int len = length();
    if (len <= fromIndex || fromIndex == toIndex) {
        return BitSet(0);
    }

    const int clampedTo = std::min(toIndex, len);
    const int resultLen = clampedTo - fromIndex;
    BitSet result(resultLen);
    const std::size_t targetWords = wordIndex(resultLen - 1) + 1U;
    result.words_.resize(targetWords, 0ULL);

    std::size_t sourceIndex = wordIndex(fromIndex);
    const unsigned bitOffset = static_cast<unsigned>(fromIndex) & 63U;
    const bool wordAligned = (bitOffset == 0U);

    for (std::size_t i = 0; i + 1U < targetWords; ++i, ++sourceIndex) {
        result.words_[i] = wordAligned
                               ? words_[sourceIndex]
                               : ((words_[sourceIndex] >> bitOffset) |
                                  (words_[sourceIndex + 1U] << (kBitsPerWord - bitOffset)));
    }

    const unsigned endShift = trailingShiftMask(static_cast<unsigned>(clampedTo));
    const std::uint64_t lastWordMask = kWordMask >> endShift;
    const unsigned lastBitCount = static_cast<unsigned>((clampedTo - 1) & 63);
    if (lastBitCount < bitOffset) {
        result.words_[targetWords - 1U] =
            (words_[sourceIndex] >> bitOffset) |
            ((words_[sourceIndex + 1U] & lastWordMask) << (kBitsPerWord - bitOffset));
    } else {
        result.words_[targetWords - 1U] = (words_[sourceIndex] & lastWordMask) >> bitOffset;
    }

    result.trimTrailingZeros();
    return result;
}

int BitSet::nextSetBit(int fromIndex) const {
    checkBitIndex(fromIndex);
    std::size_t u = wordIndex(fromIndex);
    if (u >= words_.size()) return -1;

    std::uint64_t word = words_[u] & (kWordMask << (static_cast<unsigned>(fromIndex) & 63U));
    while (true) {
        if (word != 0ULL) {
            return static_cast<int>(u * kBitsPerWord +
                                    static_cast<std::size_t>(std::countr_zero(word)));
        }
        ++u;
        if (u >= words_.size()) return -1;
        word = words_[u];
    }
}

int BitSet::nextClearBit(int fromIndex) const {
    checkBitIndex(fromIndex);
    std::size_t u = wordIndex(fromIndex);
    if (u >= words_.size()) return fromIndex;

    std::uint64_t word = (~words_[u]) & (kWordMask << (static_cast<unsigned>(fromIndex) & 63U));
    while (true) {
        if (word != 0ULL) {
            return static_cast<int>(u * kBitsPerWord +
                                    static_cast<std::size_t>(std::countr_zero(word)));
        }
        ++u;
        if (u >= words_.size()) {
            return static_cast<int>(words_.size() * kBitsPerWord);
        }
        word = ~words_[u];
    }
}

int BitSet::previousSetBit(int fromIndex) const {
    if (fromIndex < 0) {
        if (fromIndex == -1) return -1;
        throw std::out_of_range("fromIndex < -1: " + std::to_string(fromIndex));
    }
    if (words_.empty()) return -1;

    std::size_t u = wordIndex(fromIndex);
    if (u >= words_.size()) {
        return length() - 1;
    }

    const unsigned shift = trailingShiftMask(static_cast<unsigned>(fromIndex) + 1U);
    std::uint64_t word = words_[u] & (kWordMask >> shift);
    while (true) {
        if (word != 0ULL) {
            return static_cast<int>((u + 1U) * kBitsPerWord - 1U -
                                    static_cast<std::size_t>(std::countl_zero(word)));
        }
        if (u == 0U) return -1;
        --u;
        word = words_[u];
    }
}

int BitSet::previousClearBit(int fromIndex) const {
    if (fromIndex < 0) {
        if (fromIndex == -1) return -1;
        throw std::out_of_range("fromIndex < -1: " + std::to_string(fromIndex));
    }
    std::size_t u = wordIndex(fromIndex);
    if (u >= words_.size()) return fromIndex;

    const unsigned shift = trailingShiftMask(static_cast<unsigned>(fromIndex) + 1U);
    std::uint64_t word = (~words_[u]) & (kWordMask >> shift);
    while (true) {
        if (word != 0ULL) {
            return static_cast<int>((u + 1U) * kBitsPerWord - 1U -
                                    static_cast<std::size_t>(std::countl_zero(word)));
        }
        if (u == 0U) return -1;
        --u;
        word = ~words_[u];
    }
}

bool BitSet::isEmpty() const noexcept {
    return words_.empty();
}

int BitSet::length() const noexcept {
    if (words_.empty()) return 0;
    const std::size_t lastIdx = words_.size() - 1U;
    return static_cast<int>(kBitsPerWord * lastIdx +
                            (kBitsPerWord - static_cast<std::size_t>(std::countl_zero(words_[lastIdx]))));
}

int BitSet::size() const noexcept {
    return static_cast<int>(words_.capacity() * kBitsPerWord);
}

int BitSet::cardinality() const noexcept {
    int sum = 0;
    for (std::uint64_t w : words_) {
        sum += std::popcount(w);
    }
    return sum;
}

bool BitSet::intersects(const BitSet& other) const noexcept {
    const std::size_t common = std::min(words_.size(), other.words_.size());
    for (std::size_t i = common; i > 0U; --i) {
        if ((words_[i - 1U] & other.words_[i - 1U]) != 0ULL) {
            return true;
        }
    }
    return false;
}

void BitSet::andWith(const BitSet& other) {
    if (this == &other) return;
    const std::size_t common = std::min(words_.size(), other.words_.size());
    words_.resize(common);
    for (std::size_t i = 0; i < common; ++i) {
        words_[i] &= other.words_[i];
    }
    trimTrailingZeros();
}

void BitSet::orWith(const BitSet& other) {
    if (this == &other) return;
    if (other.words_.size() > words_.size()) {
        words_.resize(other.words_.size(), 0ULL);
    }
    for (std::size_t i = 0; i < other.words_.size(); ++i) {
        words_[i] |= other.words_[i];
    }
    trimTrailingZeros();
}

void BitSet::xorWith(const BitSet& other) {
    if (this == &other) {
        words_.clear();
        return;
    }
    if (other.words_.size() > words_.size()) {
        words_.resize(other.words_.size(), 0ULL);
    }
    for (std::size_t i = 0; i < other.words_.size(); ++i) {
        words_[i] ^= other.words_[i];
    }
    trimTrailingZeros();
}

void BitSet::andNot(const BitSet& other) {
    const std::size_t common = std::min(words_.size(), other.words_.size());
    for (std::size_t i = 0; i < common; ++i) {
        words_[i] &= ~other.words_[i];
    }
    trimTrailingZeros();
}

bool BitSet::operator==(const BitSet& other) const noexcept {
    return words_ == other.words_;
}

bool BitSet::operator!=(const BitSet& other) const noexcept {
    return words_ != other.words_;
}

} // namespace unciv::utils
