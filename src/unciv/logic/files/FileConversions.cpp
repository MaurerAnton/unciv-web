#include "unciv/logic/files/FileConversions.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace unciv::logic::files {

namespace {

// ============================================================================
// CRC-32 (IEEE 802.3)
// ============================================================================

const std::array<std::uint32_t, 256>& crc32Table() noexcept {
    static const std::array<std::uint32_t, 256> kTable = []() {
        std::array<std::uint32_t, 256> table{};
        for (std::uint32_t i = 0; i < 256U; ++i) {
            std::uint32_t c = i;
            for (int bit = 0; bit < 8; ++bit) {
                if ((c & 1U) != 0U) {
                    c = 0xEDB88320U ^ (c >> 1U);
                } else {
                    c >>= 1U;
                }
            }
            table[i] = c;
        }
        return table;
    }();
    return kTable;
}

// ============================================================================
// Base64 (RFC 4648)
// ============================================================================

constexpr char kBase64Alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int base64DecodeChar(unsigned char c) noexcept {
    if (c >= 'A' && c <= 'Z') return static_cast<int>(c - 'A');
    if (c >= 'a' && c <= 'z') return static_cast<int>(c - 'a') + 26;
    if (c >= '0' && c <= '9') return static_cast<int>(c - '0') + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

// ============================================================================
// RFC 1951 DEFLATE / INFLATE tables and helpers
// ============================================================================

constexpr std::array<int, 29> kLengthBase = {
    3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};

constexpr std::array<int, 29> kLengthExtraBits = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
    2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};

constexpr std::array<int, 30> kDistanceBase = {
    1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
    33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
    1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
};

constexpr std::array<int, 30> kDistanceExtraBits = {
    0, 0, 0,  0,  1,  1,  2,  2,  3,  3,
    4, 4, 5,  5,  6,  6,  7,  7,  8,  8,
    9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

constexpr std::array<int, 19> kCodeLengthOrder = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
};

constexpr int kMaxBits = 15;

class BitReader {
public:
    BitReader(const std::uint8_t* data, std::size_t length) noexcept
        : data_(data), length_(length) {}

    std::uint32_t readBits(int count) {
        if (count == 0) return 0U;
        while (bitCount_ < count) {
            if (bytePos_ >= length_) {
                throw std::runtime_error("Unexpected end of DEFLATE bitstream");
            }
            bitBuf_ |= static_cast<std::uint64_t>(data_[bytePos_++]) << bitCount_;
            bitCount_ += 8;
        }
        const std::uint32_t mask = (1U << count) - 1U;
        const std::uint32_t val = static_cast<std::uint32_t>(bitBuf_) & mask;
        bitBuf_ >>= count;
        bitCount_ -= count;
        return val;
    }

    int readBit() {
        if (bitCount_ == 0) {
            if (bytePos_ >= length_) {
                throw std::runtime_error("Unexpected end of DEFLATE bitstream");
            }
            bitBuf_ = static_cast<std::uint64_t>(data_[bytePos_++]);
            bitCount_ = 8;
        }
        const int bit = static_cast<int>(bitBuf_ & 1ULL);
        bitBuf_ >>= 1;
        --bitCount_;
        return bit;
    }

    void alignToByte() noexcept {
        const int discard = bitCount_ & 7;
        if (discard > 0) {
            bitBuf_ >>= discard;
            bitCount_ -= discard;
        }
    }

    std::uint8_t readAlignedByte() {
        alignToByte();
        if (bitCount_ >= 8) {
            const auto b = static_cast<std::uint8_t>(bitBuf_ & 0xFFULL);
            bitBuf_ >>= 8;
            bitCount_ -= 8;
            return b;
        }
        if (bytePos_ >= length_) {
            throw std::runtime_error("Unexpected end of DEFLATE stream");
        }
        return data_[bytePos_++];
    }

    std::size_t bytesConsumed() const noexcept {
        // Any unread full bytes still buffered in bitBuf_ have not been consumed yet.
        return bytePos_ - static_cast<std::size_t>(bitCount_ / 8);
    }

private:
    const std::uint8_t* data_ = nullptr;
    std::size_t length_ = 0;
    std::size_t bytePos_ = 0;
    std::uint64_t bitBuf_ = 0;
    int bitCount_ = 0;
};

class BitWriter {
public:
    explicit BitWriter(std::size_t reserveBytes = 256) {
        out_.reserve(reserveBytes);
    }

    void writeBitsLsb(std::uint32_t value, int count) {
        if (count <= 0) return;
        bitBuf_ |= (static_cast<std::uint64_t>(value) & ((1ULL << count) - 1ULL)) << bitCount_;
        bitCount_ += count;
        while (bitCount_ >= 8) {
            out_.push_back(static_cast<std::uint8_t>(bitBuf_ & 0xFFULL));
            bitBuf_ >>= 8;
            bitCount_ -= 8;
        }
    }

    void writeBitsMsb(std::uint32_t code, int count) {
        // Huffman codes are emitted MSB-first into the LSB-first DEFLATE bitstream.
        std::uint32_t reversed = 0U;
        for (int i = 0; i < count; ++i) {
            reversed = (reversed << 1U) | ((code >> i) & 1U);
        }
        writeBitsLsb(reversed, count);
    }

    std::vector<std::uint8_t> finish() {
        if (bitCount_ > 0) {
            out_.push_back(static_cast<std::uint8_t>(bitBuf_ & 0xFFULL));
            bitBuf_ = 0;
            bitCount_ = 0;
        }
        return std::move(out_);
    }

private:
    std::vector<std::uint8_t> out_;
    std::uint64_t bitBuf_ = 0;
    int bitCount_ = 0;
};

struct HuffmanTree {
    std::array<int, kMaxBits + 1> counts{};
    std::vector<int> symbols;

    void build(const int* lengths, int numSymbols, bool allowEmpty = false) {
        counts.fill(0);
        int maxLen = 0;
        for (int i = 0; i < numSymbols; ++i) {
            const int len = lengths[i];
            if (len < 0 || len > kMaxBits) {
                throw std::runtime_error("Invalid Huffman code length");
            }
            if (len > 0) {
                ++counts[static_cast<std::size_t>(len)];
                if (len > maxLen) maxLen = len;
            }
        }

        if (maxLen == 0) {
            if (!allowEmpty) {
                throw std::runtime_error("Empty Huffman tree in DEFLATE stream");
            }
            symbols.clear();
            return;
        }

        // Check for over-subscribed code length distribution.
        int left = 1;
        for (int len = 1; len <= kMaxBits; ++len) {
            left <<= 1;
            left -= counts[static_cast<std::size_t>(len)];
            if (left < 0) {
                throw std::runtime_error("Over-subscribed Huffman code tree in DEFLATE stream");
            }
        }

        std::array<int, kMaxBits + 1> offsets{};
        int totalSymbols = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            offsets[static_cast<std::size_t>(len)] = totalSymbols;
            totalSymbols += counts[static_cast<std::size_t>(len)];
        }

        symbols.assign(static_cast<std::size_t>(totalSymbols), 0);
        for (int sym = 0; sym < numSymbols; ++sym) {
            const int len = lengths[sym];
            if (len != 0) {
                symbols[static_cast<std::size_t>(offsets[static_cast<std::size_t>(len)]++)] = sym;
            }
        }
    }

    int decode(BitReader& reader) const {
        int code = 0;
        int first = 0;
        int index = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            code |= reader.readBit();
            const int count = counts[static_cast<std::size_t>(len)];
            if (code - count < first) {
                return symbols[static_cast<std::size_t>(index + (code - first))];
            }
            index += count;
            first += count;
            first <<= 1;
            code <<= 1;
        }
        throw std::runtime_error("Invalid Huffman code encountered in DEFLATE stream");
    }
};

const HuffmanTree& fixedLitLenTree() {
    static const HuffmanTree kTree = []() {
        std::array<int, 288> lengths{};
        for (int i = 0; i <= 143; ++i) lengths[static_cast<std::size_t>(i)] = 8;
        for (int i = 144; i <= 255; ++i) lengths[static_cast<std::size_t>(i)] = 9;
        for (int i = 256; i <= 279; ++i) lengths[static_cast<std::size_t>(i)] = 7;
        for (int i = 280; i <= 287; ++i) lengths[static_cast<std::size_t>(i)] = 8;
        HuffmanTree tree;
        tree.build(lengths.data(), static_cast<int>(lengths.size()));
        return tree;
    }();
    return kTree;
}

const HuffmanTree& fixedDistTree() {
    static const HuffmanTree kTree = []() {
        std::array<int, 32> lengths{};
        lengths.fill(5);
        HuffmanTree tree;
        tree.build(lengths.data(), static_cast<int>(lengths.size()));
        return tree;
    }();
    return kTree;
}

void decodeHuffmanBlock(BitReader& reader,
                        const HuffmanTree& litLenTree,
                        const HuffmanTree& distTree,
                        std::vector<std::uint8_t>& out) {
    while (true) {
        const int sym = litLenTree.decode(reader);
        if (sym < 256) {
            out.push_back(static_cast<std::uint8_t>(sym));
            continue;
        }
        if (sym == 256) {
            return;
        }
        if (sym > 285) {
            throw std::runtime_error("Invalid literal/length symbol in DEFLATE stream");
        }

        const std::size_t lenIdx = static_cast<std::size_t>(sym - 257);
        const int matchLen =
            kLengthBase[lenIdx] + static_cast<int>(reader.readBits(kLengthExtraBits[lenIdx]));

        if (distTree.symbols.empty()) {
            throw std::runtime_error("Back-reference encountered with empty distance tree");
        }
        const int distSym = distTree.decode(reader);
        if (distSym < 0 || distSym > 29) {
            throw std::runtime_error("Invalid distance symbol in DEFLATE stream");
        }

        const std::size_t distIdx = static_cast<std::size_t>(distSym);
        const std::size_t dist = static_cast<std::size_t>(
            kDistanceBase[distIdx] + static_cast<int>(reader.readBits(kDistanceExtraBits[distIdx])));
        if (dist == 0 || dist > out.size()) {
            throw std::runtime_error("DEFLATE back-reference distance exceeds output buffer");
        }

        const std::size_t copyStart = out.size() - dist;
        out.reserve(out.size() + static_cast<std::size_t>(matchLen));
        // Byte-by-byte copy handles overlapping RLE-style matches (dist < matchLen).
        for (int i = 0; i < matchLen; ++i) {
            out.push_back(out[copyStart + static_cast<std::size_t>(i)]);
        }
    }
}

void writeFixedLitLen(BitWriter& writer, int sym) {
    if (sym <= 143) {
        writer.writeBitsMsb(static_cast<std::uint32_t>(sym + 48), 8);
    } else if (sym <= 255) {
        writer.writeBitsMsb(static_cast<std::uint32_t>((sym - 144) + 400), 9);
    } else if (sym <= 279) {
        writer.writeBitsMsb(static_cast<std::uint32_t>(sym - 256), 7);
    } else {
        writer.writeBitsMsb(static_cast<std::uint32_t>((sym - 280) + 192), 8);
    }
}

void writeFixedLengthMatch(BitWriter& writer, int length, int distance) {
    // Encode length (3..258).
    int lenCode = 285;
    int lenExtraBits = 0;
    int lenExtraVal = 0;
    if (length < 258) {
        for (int i = 0; i < 28; ++i) {
            const int base = kLengthBase[static_cast<std::size_t>(i)];
            const int extra = kLengthExtraBits[static_cast<std::size_t>(i)];
            const int maxVal = base + ((1 << extra) - 1);
            if (length >= base && length <= maxVal) {
                lenCode = 257 + i;
                lenExtraBits = extra;
                lenExtraVal = length - base;
                break;
            }
        }
    }
    writeFixedLitLen(writer, lenCode);
    if (lenExtraBits > 0) {
        writer.writeBitsLsb(static_cast<std::uint32_t>(lenExtraVal), lenExtraBits);
    }

    // Encode distance (1..32768).
    int distCode = 0;
    int distExtraBits = 0;
    int distExtraVal = 0;
    for (int i = 0; i < 30; ++i) {
        const int base = kDistanceBase[static_cast<std::size_t>(i)];
        const int extra = kDistanceExtraBits[static_cast<std::size_t>(i)];
        const int maxVal = base + ((1 << extra) - 1);
        if (distance >= base && distance <= maxVal) {
            distCode = i;
            distExtraBits = extra;
            distExtraVal = distance - base;
            break;
        }
    }
    writer.writeBitsMsb(static_cast<std::uint32_t>(distCode), 5);
    if (distExtraBits > 0) {
        writer.writeBitsLsb(static_cast<std::uint32_t>(distExtraVal), distExtraBits);
    }
}

std::string stripUtf8Bom(std::string text) {
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEFU &&
        static_cast<unsigned char>(text[1]) == 0xBBU &&
        static_cast<unsigned char>(text[2]) == 0xBFU) {
        text.erase(0, 3);
    }
    return text;
}

std::string decodeBase64GzipOrPlainText(const std::string& rawBytes) {
    if (rawBytes.empty()) {
        return {};
    }
    // Try gunzip+base64 first (mirrors FileConversions.kt).
    // On failure (invalid base64 or missing gzip header), fall back to plain UTF-8 text.
    try {
        return FileConversions::unzip(rawBytes);
    } catch (...) {
        return stripUtf8Bom(rawBytes);
    }
}

std::uint32_t readLe32(const std::uint8_t* ptr) noexcept {
    return static_cast<std::uint32_t>(ptr[0]) |
           (static_cast<std::uint32_t>(ptr[1]) << 8U) |
           (static_cast<std::uint32_t>(ptr[2]) << 16U) |
           (static_cast<std::uint32_t>(ptr[3]) << 24U);
}

void appendLe32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
}

} // namespace

// ============================================================================
// Public FileConversions API
// ============================================================================

std::uint32_t FileConversions::crc32(const std::uint8_t* data,
                                     std::size_t length,
                                     std::uint32_t initial) noexcept {
    const auto& table = crc32Table();
    std::uint32_t c = initial ^ 0xFFFFFFFFU;
    for (std::size_t i = 0; i < length; ++i) {
        c = table[(c ^ data[i]) & 0xFFU] ^ (c >> 8U);
    }
    return c ^ 0xFFFFFFFFU;
}

std::string FileConversions::encode(const std::vector<std::uint8_t>& bytes) {
    return encode(bytes.data(), bytes.size());
}

std::string FileConversions::encode(const std::uint8_t* bytes, std::size_t length) {
    std::string out;
    out.reserve(((length + 2U) / 3U) * 4U);

    std::size_t i = 0;
    while (i + 3U <= length) {
        const std::uint32_t triple = (static_cast<std::uint32_t>(bytes[i]) << 16U) |
                                     (static_cast<std::uint32_t>(bytes[i + 1U]) << 8U) |
                                     static_cast<std::uint32_t>(bytes[i + 2U]);
        out.push_back(kBase64Alphabet[(triple >> 18U) & 0x3FU]);
        out.push_back(kBase64Alphabet[(triple >> 12U) & 0x3FU]);
        out.push_back(kBase64Alphabet[(triple >> 6U) & 0x3FU]);
        out.push_back(kBase64Alphabet[triple & 0x3FU]);
        i += 3U;
    }

    const std::size_t rem = length - i;
    if (rem == 1U) {
        const std::uint32_t triple = static_cast<std::uint32_t>(bytes[i]) << 16U;
        out.push_back(kBase64Alphabet[(triple >> 18U) & 0x3FU]);
        out.push_back(kBase64Alphabet[(triple >> 12U) & 0x3FU]);
        out.push_back('=');
        out.push_back('=');
    } else if (rem == 2U) {
        const std::uint32_t triple = (static_cast<std::uint32_t>(bytes[i]) << 16U) |
                                     (static_cast<std::uint32_t>(bytes[i + 1U]) << 8U);
        out.push_back(kBase64Alphabet[(triple >> 18U) & 0x3FU]);
        out.push_back(kBase64Alphabet[(triple >> 12U) & 0x3FU]);
        out.push_back(kBase64Alphabet[(triple >> 6U) & 0x3FU]);
        out.push_back('=');
    }
    return out;
}

std::vector<std::uint8_t> FileConversions::decode(std::string_view base64Text) {
    if (base64Text.empty()) {
        return {};
    }

    std::vector<std::uint8_t> out;
    out.reserve((base64Text.size() / 4U) * 3U);

    std::uint32_t quad = 0U;
    int quadCount = 0;
    bool seenPadding = false;

    for (std::size_t i = 0; i < base64Text.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(base64Text[i]);
        if (ch == '=') {
            if (quadCount < 2) {
                throw std::runtime_error("Invalid Base64 padding position");
            }
            seenPadding = true;
            if (quadCount == 2) {
                // Expect one more '='.
                if (i + 1U >= base64Text.size() || base64Text[i + 1U] != '=') {
                    throw std::runtime_error("Invalid Base64 double padding");
                }
                ++i;
                out.push_back(static_cast<std::uint8_t>((quad >> 4U) & 0xFFU));
            } else if (quadCount == 3) {
                out.push_back(static_cast<std::uint8_t>((quad >> 10U) & 0xFFU));
                out.push_back(static_cast<std::uint8_t>((quad >> 2U) & 0xFFU));
            }
            quad = 0U;
            quadCount = 0;
            continue;
        }

        if (seenPadding) {
            throw std::runtime_error("Unexpected characters after Base64 padding");
        }

        const int val = base64DecodeChar(ch);
        if (val < 0) {
            throw std::runtime_error("Invalid Base64 character");
        }
        quad = (quad << 6U) | static_cast<std::uint32_t>(val);
        ++quadCount;
        if (quadCount == 4) {
            out.push_back(static_cast<std::uint8_t>((quad >> 16U) & 0xFFU));
            out.push_back(static_cast<std::uint8_t>((quad >> 8U) & 0xFFU));
            out.push_back(static_cast<std::uint8_t>(quad & 0xFFU));
            quad = 0U;
            quadCount = 0;
        }
    }

    if (quadCount == 1) {
        throw std::runtime_error("Truncated Base64 sequence");
    } else if (quadCount == 2) {
        out.push_back(static_cast<std::uint8_t>((quad >> 4U) & 0xFFU));
    } else if (quadCount == 3) {
        out.push_back(static_cast<std::uint8_t>((quad >> 10U) & 0xFFU));
        out.push_back(static_cast<std::uint8_t>((quad >> 2U) & 0xFFU));
    }
    return out;
}

std::vector<std::uint8_t> FileConversions::deflateRaw(const std::uint8_t* data, std::size_t length) {
    constexpr std::size_t kWindowSize = 32768U;
    constexpr std::size_t kWindowMask = kWindowSize - 1U;
    constexpr std::size_t kHashBits = 15U;
    constexpr std::size_t kHashSize = 1U << kHashBits;
    constexpr std::size_t kHashMask = kHashSize - 1U;
    constexpr int kMinMatch = 3;
    constexpr int kMaxMatch = 258;
    constexpr int kMaxChainSteps = 32;

    BitWriter writer(length / 2U + 16U);
    // Emit a single final fixed-Huffman block: BFINAL = 1, BTYPE = 01 (bits: 1, 1, 0 -> LSB first).
    writer.writeBitsLsb(1U, 1); // BFINAL = 1
    writer.writeBitsLsb(1U, 2); // BTYPE = 01 (fixed Huffman)

    if (length == 0U) {
        writeFixedLitLen(writer, 256); // End of block
        return writer.finish();
    }

    std::vector<int> head(kHashSize, -1);
    std::vector<int> prev(kWindowSize, -1);

    auto computeHash = [data](std::size_t pos) noexcept -> std::size_t {
        const std::size_t h = (static_cast<std::size_t>(data[pos]) << 10U) ^
                              (static_cast<std::size_t>(data[pos + 1U]) << 5U) ^
                              static_cast<std::size_t>(data[pos + 2U]);
        return h & kHashMask;
    };

    auto insertHash = [&](std::size_t pos) noexcept {
        if (pos + 2U >= length) return;
        const std::size_t h = computeHash(pos);
        prev[pos & kWindowMask] = head[h];
        head[h] = static_cast<int>(pos);
    };

    std::size_t pos = 0;
    while (pos < length) {
        int bestLen = 0;
        int bestDist = 0;

        if (pos + static_cast<std::size_t>(kMinMatch) <= length) {
            const std::size_t h = computeHash(pos);
            int candidate = head[h];
            const std::size_t minPos = pos > kWindowSize ? (pos - kWindowSize) : 0U;
            const int maxAllowedLen =
                static_cast<int>(std::min<std::size_t>(kMaxMatch, length - pos));

            int steps = 0;
            while (candidate >= 0 && static_cast<std::size_t>(candidate) >= minPos &&
                   steps < kMaxChainSteps) {
                const std::size_t cPos = static_cast<std::size_t>(candidate);
                if (data[cPos + static_cast<std::size_t>(bestLen)] ==
                        data[pos + static_cast<std::size_t>(bestLen)] &&
                    data[cPos] == data[pos]) {
                    int matchLen = 0;
                    while (matchLen < maxAllowedLen &&
                           data[cPos + static_cast<std::size_t>(matchLen)] ==
                               data[pos + static_cast<std::size_t>(matchLen)]) {
                        ++matchLen;
                    }
                    if (matchLen > bestLen) {
                        bestLen = matchLen;
                        bestDist = static_cast<int>(pos - cPos);
                        if (bestLen == maxAllowedLen) {
                            break;
                        }
                    }
                }
                const int nextCandidate = prev[cPos & kWindowMask];
                if (nextCandidate >= candidate) {
                    break;
                }
                candidate = nextCandidate;
                ++steps;
            }
        }

        if (bestLen >= kMinMatch) {
            writeFixedLengthMatch(writer, bestLen, bestDist);
            for (int k = 0; k < bestLen; ++k) {
                insertHash(pos + static_cast<std::size_t>(k));
            }
            pos += static_cast<std::size_t>(bestLen);
        } else {
            writeFixedLitLen(writer, static_cast<int>(data[pos]));
            insertHash(pos);
            ++pos;
        }
    }

    writeFixedLitLen(writer, 256); // End of block
    return writer.finish();
}

std::vector<std::uint8_t> FileConversions::inflateRaw(const std::uint8_t* data,
                                                      std::size_t length,
                                                      std::size_t* bytesConsumed) {
    BitReader reader(data, length);
    std::vector<std::uint8_t> out;
    out.reserve(length * 2U);

    bool isFinal = false;
    while (!isFinal) {
        isFinal = (reader.readBits(1) != 0U);
        const std::uint32_t btype = reader.readBits(2);

        if (btype == 0U) {
            // Uncompressed stored block.
            reader.alignToByte();
            const std::uint16_t lenLo = reader.readAlignedByte();
            const std::uint16_t lenHi = reader.readAlignedByte();
            const std::uint16_t nlenLo = reader.readAlignedByte();
            const std::uint16_t nlenHi = reader.readAlignedByte();
            const std::uint16_t len = static_cast<std::uint16_t>(lenLo | (lenHi << 8U));
            const std::uint16_t nlen = static_cast<std::uint16_t>(nlenLo | (nlenHi << 8U));
            if (static_cast<std::uint16_t>(len ^ 0xFFFFU) != nlen) {
                throw std::runtime_error("Corrupt uncompressed block length in DEFLATE stream");
            }
            out.reserve(out.size() + len);
            for (std::uint16_t i = 0; i < len; ++i) {
                out.push_back(reader.readAlignedByte());
            }
        } else if (btype == 1U) {
            // Fixed Huffman codes.
            decodeHuffmanBlock(reader, fixedLitLenTree(), fixedDistTree(), out);
        } else if (btype == 2U) {
            // Dynamic Huffman codes.
            const int hlit = static_cast<int>(reader.readBits(5)) + 257;
            const int hdist = static_cast<int>(reader.readBits(5)) + 1;
            const int hclen = static_cast<int>(reader.readBits(4)) + 4;
            if (hlit > 286 || hdist > 32) {
                throw std::runtime_error("Invalid dynamic Huffman table sizes in DEFLATE stream");
            }

            std::array<int, 19> codeLenLengths{};
            for (int i = 0; i < hclen; ++i) {
                codeLenLengths[static_cast<std::size_t>(
                    kCodeLengthOrder[static_cast<std::size_t>(i)])] =
                    static_cast<int>(reader.readBits(3));
            }

            HuffmanTree codeLenTree;
            codeLenTree.build(codeLenLengths.data(), static_cast<int>(codeLenLengths.size()));

            const int totalCodes = hlit + hdist;
            std::vector<int> lengths(static_cast<std::size_t>(totalCodes), 0);
            int idx = 0;
            while (idx < totalCodes) {
                const int sym = codeLenTree.decode(reader);
                if (sym < 16) {
                    lengths[static_cast<std::size_t>(idx++)] = sym;
                } else if (sym == 16) {
                    if (idx == 0) {
                        throw std::runtime_error("Repeat code 16 with no previous length");
                    }
                    const int repeatCount = static_cast<int>(reader.readBits(2)) + 3;
                    const int prevLen = lengths[static_cast<std::size_t>(idx - 1)];
                    if (idx + repeatCount > totalCodes) {
                        throw std::runtime_error("Code length repeat exceeds table size");
                    }
                    for (int r = 0; r < repeatCount; ++r) {
                        lengths[static_cast<std::size_t>(idx++)] = prevLen;
                    }
                } else if (sym == 17) {
                    const int repeatCount = static_cast<int>(reader.readBits(3)) + 3;
                    if (idx + repeatCount > totalCodes) {
                        throw std::runtime_error("Zero repeat (17) exceeds table size");
                    }
                    idx += repeatCount;
                } else if (sym == 18) {
                    const int repeatCount = static_cast<int>(reader.readBits(7)) + 11;
                    if (idx + repeatCount > totalCodes) {
                        throw std::runtime_error("Zero repeat (18) exceeds table size");
                    }
                    idx += repeatCount;
                } else {
                    throw std::runtime_error("Invalid code-length symbol in DEFLATE stream");
                }
            }

            HuffmanTree litLenTree;
            litLenTree.build(lengths.data(), hlit);
            HuffmanTree distTree;
            distTree.build(lengths.data() + hlit, hdist, true);

            decodeHuffmanBlock(reader, litLenTree, distTree, out);
        } else {
            throw std::runtime_error("Reserved DEFLATE block type (3)");
        }
    }

    if (bytesConsumed != nullptr) {
        *bytesConsumed = reader.bytesConsumed();
    }
    return out;
}

std::vector<std::uint8_t> FileConversions::gzipCompress(const std::uint8_t* data,
                                                        std::size_t length) {
    const std::vector<std::uint8_t> deflated = deflateRaw(data, length);
    const std::uint32_t checksum = crc32(data, length);
    const std::uint32_t isize = static_cast<std::uint32_t>(length & 0xFFFFFFFFULL);

    std::vector<std::uint8_t> out;
    out.reserve(10U + deflated.size() + 8U);

    // RFC 1952 10-byte GZIP header.
    out.push_back(0x1FU); // ID1
    out.push_back(0x8BU); // ID2
    out.push_back(0x08U); // CM = deflate
    out.push_back(0x00U); // FLG = none
    out.push_back(0x00U); // MTIME[0..3]
    out.push_back(0x00U);
    out.push_back(0x00U);
    out.push_back(0x00U);
    out.push_back(0x00U); // XFL
    out.push_back(0xFFU); // OS = unknown

    out.insert(out.end(), deflated.begin(), deflated.end());
    appendLe32(out, checksum);
    appendLe32(out, isize);
    return out;
}

std::vector<std::uint8_t> FileConversions::gzipDecompress(const std::uint8_t* data,
                                                          std::size_t length) {
    if (length < 18U) {
        throw std::runtime_error("GZIP stream too short");
    }
    if (data[0] != 0x1FU || data[1] != 0x8BU) {
        throw std::runtime_error("Not in GZIP format (invalid magic bytes)");
    }
    if (data[2] != 0x08U) {
        throw std::runtime_error("Unsupported GZIP compression method");
    }

    const std::uint8_t flg = data[3];
    if ((flg & 0xE0U) != 0U) {
        throw std::runtime_error("Unsupported reserved GZIP flags");
    }

    std::size_t pos = 10U;

    // Optional FEXTRA.
    if ((flg & 0x04U) != 0U) {
        if (pos + 2U > length) {
            throw std::runtime_error("Truncated GZIP FEXTRA header");
        }
        const std::size_t xlen =
            static_cast<std::size_t>(data[pos]) | (static_cast<std::size_t>(data[pos + 1U]) << 8U);
        pos += 2U;
        if (pos + xlen > length) {
            throw std::runtime_error("Truncated GZIP FEXTRA payload");
        }
        pos += xlen;
    }

    // Optional FNAME (zero-terminated string).
    if ((flg & 0x08U) != 0U) {
        while (pos < length && data[pos] != 0U) ++pos;
        if (pos >= length) {
            throw std::runtime_error("Unterminated GZIP FNAME");
        }
        ++pos;
    }

    // Optional FCOMMENT (zero-terminated string).
    if ((flg & 0x10U) != 0U) {
        while (pos < length && data[pos] != 0U) ++pos;
        if (pos >= length) {
            throw std::runtime_error("Unterminated GZIP FCOMMENT");
        }
        ++pos;
    }

    // Optional FHCRC (2 bytes).
    if ((flg & 0x02U) != 0U) {
        if (pos + 2U > length) {
            throw std::runtime_error("Truncated GZIP FHCRC");
        }
        pos += 2U;
    }

    if (pos + 8U > length) {
        throw std::runtime_error("Truncated GZIP payload/trailer");
    }

    std::size_t deflateConsumed = 0;
    std::vector<std::uint8_t> decompressed =
        inflateRaw(data + pos, length - pos - 8U, &deflateConsumed);

    const std::size_t trailerPos = pos + deflateConsumed;
    if (trailerPos + 8U > length) {
        throw std::runtime_error("Truncated GZIP trailer");
    }

    const std::uint32_t expectedCrc = readLe32(data + trailerPos);
    const std::uint32_t expectedSize = readLe32(data + trailerPos + 4U);
    const std::uint32_t actualCrc = crc32(decompressed.data(), decompressed.size());
    const std::uint32_t actualSize =
        static_cast<std::uint32_t>(decompressed.size() & 0xFFFFFFFFULL);

    if (actualCrc != expectedCrc) {
        throw std::runtime_error("GZIP CRC-32 mismatch");
    }
    if (actualSize != expectedSize) {
        throw std::runtime_error("GZIP ISIZE mismatch");
    }
    return decompressed;
}

std::string FileConversions::zip(const std::string& data) {
    const auto* rawPtr = reinterpret_cast<const std::uint8_t*>(data.data());
    const std::vector<std::uint8_t> compressed = gzipCompress(rawPtr, data.size());
    return encode(compressed);
}

std::string FileConversions::unzip(const std::string& data) {
    const std::vector<std::uint8_t> compressed = decode(data);
    const std::vector<std::uint8_t> decompressed =
        gzipDecompress(compressed.data(), compressed.size());
    return std::string(reinterpret_cast<const char*>(decompressed.data()), decompressed.size());
}

std::string FileConversions::readJsonText(const gdx::FileHandle& file) {
    std::ifstream in(file.resolvedPath(), std::ios::binary);
    if (!in) {
        throw unciv::json::SerializationException("Could not open file: " + file.path());
    }
    return readJsonText(in);
}

std::string FileConversions::readJsonText(std::istream& input) {
    std::ostringstream oss;
    oss << input.rdbuf();
    return decodeBase64GzipOrPlainText(oss.str());
}

} // namespace unciv::logic::files
