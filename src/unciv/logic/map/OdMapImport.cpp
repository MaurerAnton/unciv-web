#include "unciv/logic/map/OdMapImport.hpp"

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/MapSize.hpp"
#include "unciv/logic/map/OdTerrain.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::map {

namespace {

// --- Tile feature helper ---

template <typename TileT>
void assignTileTerrainFeatures(TileT& tile, const std::vector<std::string>& features) {
    if constexpr (requires { tile.setTerrainFeatures(features); }) {
        tile.setTerrainFeatures(features);
    } else if constexpr (requires { tile.terrainFeatures = features; }) {
        tile.terrainFeatures = features;
    }
}

// --- Endian helpers & checksums ---

std::uint16_t readLe16(const std::uint8_t* p) noexcept {
    return static_cast<std::uint16_t>(p[0]) |
           (static_cast<std::uint16_t>(p[1]) << 8);
}

std::uint32_t readLe32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint32_t readBe32(const std::uint8_t* p) noexcept {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

std::uint32_t computeCrc32(const std::uint8_t* data, std::size_t len) noexcept {
    static const std::array<std::uint32_t, 256> kTable = []() {
        std::array<std::uint32_t, 256> table{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        return table;
    }();
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        crc = kTable[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

std::uint32_t computeAdler32(const std::uint8_t* data, std::size_t len) noexcept {
    constexpr std::uint32_t kMod = 65521u;
    std::uint32_t a = 1u;
    std::uint32_t b = 0u;
    for (std::size_t i = 0; i < len; ++i) {
        a = (a + data[i]) % kMod;
        b = (b + a) % kMod;
    }
    return (b << 16) | a;
}

// --- Pure C++20 RFC 1951 INFLATE Decompressor (Stored, Fixed & Dynamic Huffman) ---

struct BitReader {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    std::size_t bytePos = 0;
    std::uint32_t bitBuf = 0;
    int bitCount = 0;

    std::uint32_t readBits(int count) {
        while (bitCount < count) {
            if (bytePos >= size) {
                throw std::runtime_error("Unexpected end of deflate stream");
            }
            bitBuf |= static_cast<std::uint32_t>(data[bytePos++]) << bitCount;
            bitCount += 8;
        }
        const std::uint32_t mask = (count == 32) ? 0xFFFFFFFFu : ((1u << count) - 1u);
        const std::uint32_t val = bitBuf & mask;
        bitBuf >>= count;
        bitCount -= count;
        return val;
    }

    void alignToByte() noexcept {
        const int discard = bitCount & 7;
        bitBuf >>= discard;
        bitCount -= discard;
    }

    std::uint8_t readAlignedByte() {
        alignToByte();
        if (bitCount >= 8) {
            const std::uint8_t b = static_cast<std::uint8_t>(bitBuf & 0xFFu);
            bitBuf >>= 8;
            bitCount -= 8;
            return b;
        }
        if (bytePos >= size) {
            throw std::runtime_error("Unexpected end of deflate stream");
        }
        return data[bytePos++];
    }
};

struct HuffmanTable {
    static constexpr int kMaxBits = 15;
    std::array<int, kMaxBits + 1> count{};
    std::vector<int> symbols;

    void build(const std::vector<int>& lengths, std::size_t startIdx, std::size_t numSymbols) {
        count.fill(0);
        for (std::size_t i = 0; i < numSymbols; ++i) {
            const int len = lengths[startIdx + i];
            if (len < 0 || len > kMaxBits) {
                throw std::runtime_error("Invalid Huffman code length");
            }
            if (len > 0) {
                ++count[static_cast<std::size_t>(len)];
            }
        }

        std::array<int, kMaxBits + 1> offsets{};
        int total = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            offsets[static_cast<std::size_t>(len)] = total;
            total += count[static_cast<std::size_t>(len)];
        }
        symbols.assign(static_cast<std::size_t>(total), 0);

        for (std::size_t i = 0; i < numSymbols; ++i) {
            const int len = lengths[startIdx + i];
            if (len > 0) {
                symbols[static_cast<std::size_t>(offsets[static_cast<std::size_t>(len)]++)] =
                    static_cast<int>(i);
            }
        }
    }

    int decode(BitReader& reader) const {
        int code = 0;
        int first = 0;
        int index = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            code |= static_cast<int>(reader.readBits(1));
            const int cnt = count[static_cast<std::size_t>(len)];
            if (code - cnt < first) {
                return symbols[static_cast<std::size_t>(index + (code - first))];
            }
            index += cnt;
            first += cnt;
            first <<= 1;
            code <<= 1;
        }
        throw std::runtime_error("Invalid Huffman code in deflate stream");
    }
};

void decodeHuffmanBlock(BitReader& reader,
                        const HuffmanTable& litLenTable,
                        const HuffmanTable& distTable,
                        std::vector<std::uint8_t>& out) {
    static constexpr std::array<int, 29> kLenBase = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static constexpr std::array<int, 29> kLenExtra = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static constexpr std::array<int, 30> kDistBase = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static constexpr std::array<int, 30> kDistExtra = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };

    while (true) {
        const int sym = litLenTable.decode(reader);
        if (sym < 256) {
            out.push_back(static_cast<std::uint8_t>(sym));
        } else if (sym == 256) {
            break;
        } else if (sym <= 285) {
            const std::size_t lenIdx = static_cast<std::size_t>(sym - 257);
            const int length = kLenBase[lenIdx] +
                               static_cast<int>(reader.readBits(kLenExtra[lenIdx]));
            const int distSym = distTable.decode(reader);
            if (distSym < 0 || distSym >= 30) {
                throw std::runtime_error("Invalid distance symbol in deflate stream");
            }
            const std::size_t distIdx = static_cast<std::size_t>(distSym);
            const std::size_t distance =
                static_cast<std::size_t>(kDistBase[distIdx]) +
                static_cast<std::size_t>(reader.readBits(kDistExtra[distIdx]));
            if (distance == 0 || distance > out.size()) {
                throw std::runtime_error("Invalid back-reference distance in deflate stream");
            }
            // Copy byte-by-byte to support overlapping RLE back-references.
            for (int k = 0; k < length; ++k) {
                out.push_back(out[out.size() - distance]);
            }
        } else {
            throw std::runtime_error("Invalid literal/length symbol in deflate stream");
        }
    }
}

std::vector<std::uint8_t> inflateRaw(const std::uint8_t* data, std::size_t size) {
    BitReader reader{data, size, 0, 0, 0};
    std::vector<std::uint8_t> out;

    static const HuffmanTable kFixedLitLen = []() {
        std::vector<int> lengths(288, 0);
        for (int i = 0; i <= 143; ++i) lengths[static_cast<std::size_t>(i)] = 8;
        for (int i = 144; i <= 255; ++i) lengths[static_cast<std::size_t>(i)] = 9;
        for (int i = 256; i <= 279; ++i) lengths[static_cast<std::size_t>(i)] = 7;
        for (int i = 280; i <= 287; ++i) lengths[static_cast<std::size_t>(i)] = 8;
        HuffmanTable tbl;
        tbl.build(lengths, 0, 288);
        return tbl;
    }();
    static const HuffmanTable kFixedDist = []() {
        std::vector<int> lengths(32, 5);
        HuffmanTable tbl;
        tbl.build(lengths, 0, 32);
        return tbl;
    }();

    bool isFinal = false;
    while (!isFinal) {
        isFinal = (reader.readBits(1) != 0);
        const std::uint32_t blockType = reader.readBits(2);

        if (blockType == 0u) {
            // Stored (uncompressed) block
            const std::uint16_t lo = reader.readAlignedByte();
            const std::uint16_t hi = reader.readAlignedByte();
            const std::uint16_t len = static_cast<std::uint16_t>(lo | (hi << 8));
            const std::uint16_t nlo = reader.readAlignedByte();
            const std::uint16_t nhi = reader.readAlignedByte();
            const std::uint16_t nlen = static_cast<std::uint16_t>(nlo | (nhi << 8));
            if (static_cast<std::uint16_t>(len ^ 0xFFFFu) != nlen) {
                throw std::runtime_error("Corrupt stored block length in deflate stream");
            }
            out.reserve(out.size() + len);
            for (std::uint16_t i = 0; i < len; ++i) {
                out.push_back(reader.readAlignedByte());
            }
        } else if (blockType == 1u) {
            decodeHuffmanBlock(reader, kFixedLitLen, kFixedDist, out);
        } else if (blockType == 2u) {
            // Dynamic Huffman block
            const std::size_t hlit = static_cast<std::size_t>(reader.readBits(5)) + 257;
            const std::size_t hdist = static_cast<std::size_t>(reader.readBits(5)) + 1;
            const std::size_t hclen = static_cast<std::size_t>(reader.readBits(4)) + 4;
            if (hlit > 286 || hdist > 30) {
                throw std::runtime_error("Invalid dynamic Huffman header counts");
            }

            static constexpr std::array<std::size_t, 19> kOrder = {
                16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
            };
            std::vector<int> codeLenLengths(19, 0);
            for (std::size_t i = 0; i < hclen; ++i) {
                codeLenLengths[kOrder[i]] = static_cast<int>(reader.readBits(3));
            }
            HuffmanTable codeLenTable;
            codeLenTable.build(codeLenLengths, 0, 19);

            std::vector<int> allLengths;
            allLengths.reserve(hlit + hdist);
            while (allLengths.size() < hlit + hdist) {
                const int sym = codeLenTable.decode(reader);
                if (sym < 16) {
                    allLengths.push_back(sym);
                } else if (sym == 16) {
                    if (allLengths.empty()) {
                        throw std::runtime_error("Repeat code 16 with no previous length");
                    }
                    const int prevLen = allLengths.back();
                    const std::size_t repeat = static_cast<std::size_t>(reader.readBits(2)) + 3;
                    for (std::size_t r = 0; r < repeat; ++r) {
                        allLengths.push_back(prevLen);
                    }
                } else if (sym == 17) {
                    const std::size_t repeat = static_cast<std::size_t>(reader.readBits(3)) + 3;
                    for (std::size_t r = 0; r < repeat; ++r) {
                        allLengths.push_back(0);
                    }
                } else if (sym == 18) {
                    const std::size_t repeat = static_cast<std::size_t>(reader.readBits(7)) + 11;
                    for (std::size_t r = 0; r < repeat; ++r) {
                        allLengths.push_back(0);
                    }
                } else {
                    throw std::runtime_error("Invalid code-length symbol");
                }
            }
            if (allLengths.size() != hlit + hdist) {
                throw std::runtime_error("Code-length table overflow");
            }

            HuffmanTable litLenTable;
            litLenTable.build(allLengths, 0, hlit);
            HuffmanTable distTable;
            distTable.build(allLengths, hlit, hdist);
            decodeHuffmanBlock(reader, litLenTable, distTable, out);
        } else {
            throw std::runtime_error("Reserved deflate block type 3");
        }
    }

    return out;
}

std::vector<std::uint8_t> zlibDecompress(const std::vector<std::uint8_t>& zlibData) {
    if (zlibData.size() < 6) {
        throw std::runtime_error("Zlib stream too short");
    }
    const std::uint8_t cmf = zlibData[0];
    const std::uint8_t flg = zlibData[1];
    if ((cmf & 0x0Fu) != 8u || ((static_cast<std::uint32_t>(cmf) * 256u + flg) % 31u) != 0u) {
        throw std::runtime_error("Invalid zlib header");
    }
    std::size_t offset = 2;
    if ((flg & 0x20u) != 0u) {
        if (zlibData.size() < 10) {
            throw std::runtime_error("Truncated zlib FDICT");
        }
        offset += 4;
    }
    const std::size_t deflateSize = zlibData.size() - offset - 4;
    std::vector<std::uint8_t> out = inflateRaw(zlibData.data() + offset, deflateSize);

    const std::uint32_t expectedAdler = readBe32(zlibData.data() + zlibData.size() - 4);
    const std::uint32_t actualAdler = computeAdler32(out.data(), out.size());
    if (expectedAdler != actualAdler) {
        throw std::runtime_error("Zlib Adler-32 checksum mismatch");
    }
    return out;
}

// --- Pure C++20 PKZIP Reader ---

struct ZipEntryRecord {
    std::uint16_t method = 0;
    std::uint32_t crc32 = 0;
    std::uint32_t compSize = 0;
    std::uint32_t uncompSize = 0;
    std::uint32_t localHeaderOffset = 0;
};

class ZipReader {
public:
    explicit ZipReader(const std::vector<std::uint8_t>& bytes) : data_(bytes) {
        if (data_.size() < 22) {
            throw std::runtime_error("Invalid ZIP archive: file too short");
        }
        // Scan backwards for End of Central Directory signature 0x06054b50.
        const std::size_t minOffset = (data_.size() > 65557) ? (data_.size() - 65557) : 0;
        std::size_t eocdPos = std::string::npos;
        for (std::size_t i = data_.size() - 22;; --i) {
            if (readLe32(data_.data() + i) == 0x06054B50u) {
                const std::uint16_t commentLen = readLe16(data_.data() + i + 20);
                if (i + 22 + commentLen == data_.size()) {
                    eocdPos = i;
                    break;
                }
            }
            if (i == minOffset) break;
        }
        if (eocdPos == std::string::npos) {
            throw std::runtime_error("Invalid ZIP archive: EOCD record not found");
        }

        const std::uint16_t totalEntries = readLe16(data_.data() + eocdPos + 10);
        const std::uint32_t cdSize = readLe32(data_.data() + eocdPos + 12);
        const std::uint32_t cdOffset = readLe32(data_.data() + eocdPos + 16);
        if (static_cast<std::size_t>(cdOffset) + static_cast<std::size_t>(cdSize) > data_.size()) {
            throw std::runtime_error("Invalid ZIP archive: central directory out of bounds");
        }

        std::size_t pos = cdOffset;
        for (std::uint16_t i = 0; i < totalEntries; ++i) {
            if (pos + 46 > data_.size() || readLe32(data_.data() + pos) != 0x02014B50u) {
                throw std::runtime_error("Invalid ZIP archive: corrupt central directory entry");
            }
            ZipEntryRecord rec;
            rec.method = readLe16(data_.data() + pos + 10);
            rec.crc32 = readLe32(data_.data() + pos + 16);
            rec.compSize = readLe32(data_.data() + pos + 20);
            rec.uncompSize = readLe32(data_.data() + pos + 24);
            const std::uint16_t nameLen = readLe16(data_.data() + pos + 28);
            const std::uint16_t extraLen = readLe16(data_.data() + pos + 30);
            const std::uint16_t commentLen = readLe16(data_.data() + pos + 32);
            rec.localHeaderOffset = readLe32(data_.data() + pos + 42);

            const std::size_t nameStart = pos + 46;
            if (nameStart + nameLen + extraLen + commentLen > data_.size()) {
                throw std::runtime_error("Invalid ZIP archive: truncated central directory entry");
            }
            std::string name(reinterpret_cast<const char*>(data_.data() + nameStart), nameLen);
            entries_[std::move(name)] = rec;
            pos = nameStart + nameLen + extraLen + commentLen;
        }
    }

    bool hasEntry(const std::string& name) const {
        return entries_.find(name) != entries_.end();
    }

    std::vector<std::uint8_t> readEntry(const std::string& name) const {
        const auto it = entries_.find(name);
        if (it == entries_.end()) {
            throw std::runtime_error("ZIP entry not found: " + name);
        }
        const ZipEntryRecord& rec = it->second;
        const std::size_t off = rec.localHeaderOffset;
        if (off + 30 > data_.size() || readLe32(data_.data() + off) != 0x04034B50u) {
            throw std::runtime_error("Corrupt ZIP local file header for: " + name);
        }
        const std::uint16_t localNameLen = readLe16(data_.data() + off + 26);
        const std::uint16_t localExtraLen = readLe16(data_.data() + off + 28);
        const std::size_t payloadStart = off + 30 + localNameLen + localExtraLen;
        if (payloadStart + rec.compSize > data_.size()) {
            throw std::runtime_error("Truncated ZIP payload for: " + name);
        }

        std::vector<std::uint8_t> out;
        if (rec.method == 0u) {
            out.assign(data_.begin() + static_cast<std::ptrdiff_t>(payloadStart),
                       data_.begin() + static_cast<std::ptrdiff_t>(payloadStart + rec.compSize));
        } else if (rec.method == 8u) {
            out = inflateRaw(data_.data() + payloadStart, rec.compSize);
        } else {
            throw std::runtime_error("Unsupported ZIP compression method: " +
                                     std::to_string(rec.method));
        }

        const std::uint32_t actualCrc = computeCrc32(out.data(), out.size());
        if (actualCrc != rec.crc32) {
            throw std::runtime_error("ZIP CRC-32 mismatch for: " + name);
        }
        return out;
    }

private:
    const std::vector<std::uint8_t>& data_;
    std::unordered_map<std::string, ZipEntryRecord> entries_;
};

// --- Pure C++20 PNG Decoder (color types 0, 2, 3, 4, 6; bit depths 1..16; Adam7 supported) ---

struct DecodedPngRaster {
    int width = 0;
    int height = 0;
    std::vector<int> rgb24; // (r << 16) | (g << 8) | b
};

std::uint8_t paethPredictor(int a, int b, int c) noexcept {
    const int p = a + b - c;
    const int pa = std::abs(p - a);
    const int pb = std::abs(p - b);
    const int pc = std::abs(p - c);
    if (pa <= pb && pa <= pc) return static_cast<std::uint8_t>(a);
    if (pb <= pc) return static_cast<std::uint8_t>(b);
    return static_cast<std::uint8_t>(c);
}

int pngChannelsForColorType(std::uint8_t colorType) {
    switch (colorType) {
        case 0: return 1; // Grayscale
        case 2: return 3; // RGB
        case 3: return 1; // Indexed palette
        case 4: return 2; // Grayscale + Alpha
        case 6: return 4; // RGBA
        default:
            throw std::runtime_error("Unsupported PNG color type: " + std::to_string(colorType));
    }
}

int extractPixelRgb24(const std::vector<std::uint8_t>& row,
                      int x,
                      std::uint8_t colorType,
                      std::uint8_t bitDepth,
                      const std::vector<std::uint8_t>& palette) {
    if (colorType == 6) {
        if (bitDepth == 8) {
            const std::size_t i = static_cast<std::size_t>(x) * 4;
            return (static_cast<int>(row[i]) << 16) | (static_cast<int>(row[i + 1]) << 8) |
                   static_cast<int>(row[i + 2]);
        }
        if (bitDepth == 16) {
            const std::size_t i = static_cast<std::size_t>(x) * 8;
            return (static_cast<int>(row[i]) << 16) | (static_cast<int>(row[i + 2]) << 8) |
                   static_cast<int>(row[i + 4]);
        }
    } else if (colorType == 2) {
        if (bitDepth == 8) {
            const std::size_t i = static_cast<std::size_t>(x) * 3;
            return (static_cast<int>(row[i]) << 16) | (static_cast<int>(row[i + 1]) << 8) |
                   static_cast<int>(row[i + 2]);
        }
        if (bitDepth == 16) {
            const std::size_t i = static_cast<std::size_t>(x) * 6;
            return (static_cast<int>(row[i]) << 16) | (static_cast<int>(row[i + 2]) << 8) |
                   static_cast<int>(row[i + 4]);
        }
    } else if (colorType == 3) {
        const int bitPos = x * static_cast<int>(bitDepth);
        const std::size_t byteIdx = static_cast<std::size_t>(bitPos / 8);
        const int shift = 8 - static_cast<int>(bitDepth) - (bitPos % 8);
        const int mask = (1 << bitDepth) - 1;
        const std::size_t palIdx = static_cast<std::size_t>((row[byteIdx] >> shift) & mask);
        if (palIdx * 3 + 2 >= palette.size()) {
            return 0;
        }
        return (static_cast<int>(palette[palIdx * 3]) << 16) |
               (static_cast<int>(palette[palIdx * 3 + 1]) << 8) |
               static_cast<int>(palette[palIdx * 3 + 2]);
    } else if (colorType == 0) {
        int g = 0;
        if (bitDepth == 8) {
            g = row[static_cast<std::size_t>(x)];
        } else if (bitDepth == 16) {
            g = row[static_cast<std::size_t>(x) * 2];
        } else {
            const int bitPos = x * static_cast<int>(bitDepth);
            const std::size_t byteIdx = static_cast<std::size_t>(bitPos / 8);
            const int shift = 8 - static_cast<int>(bitDepth) - (bitPos % 8);
            const int maxVal = (1 << bitDepth) - 1;
            const int sample = (row[byteIdx] >> shift) & maxVal;
            g = (sample * 255) / maxVal;
        }
        return (g << 16) | (g << 8) | g;
    } else if (colorType == 4) {
        const int g = (bitDepth == 16) ? row[static_cast<std::size_t>(x) * 4]
                                       : row[static_cast<std::size_t>(x) * 2];
        return (g << 16) | (g << 8) | g;
    }
    throw std::runtime_error("Unsupported PNG bit depth/color type combination");
}

DecodedPngRaster decodePngToRgb24(const std::vector<std::uint8_t>& pngBytes) {
    static constexpr std::array<std::uint8_t, 8> kSig = {
        0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au
    };
    if (pngBytes.size() < 33 || !std::equal(kSig.begin(), kSig.end(), pngBytes.begin())) {
        throw std::runtime_error("Invalid PNG signature");
    }

    int width = 0;
    int height = 0;
    std::uint8_t bitDepth = 0;
    std::uint8_t colorType = 0;
    std::uint8_t interlace = 0;
    bool hasIhdr = false;
    std::vector<std::uint8_t> palette;
    std::vector<std::uint8_t> idatData;

    std::size_t pos = 8;
    while (pos + 12 <= pngBytes.size()) {
        const std::uint32_t chunkLen = readBe32(pngBytes.data() + pos);
        const char* chunkType = reinterpret_cast<const char*>(pngBytes.data() + pos + 4);
        const std::size_t dataStart = pos + 8;
        if (dataStart + chunkLen + 4 > pngBytes.size()) {
            throw std::runtime_error("Truncated PNG chunk");
        }

        if (std::memcmp(chunkType, "IHDR", 4) == 0) {
            if (chunkLen != 13) throw std::runtime_error("Invalid PNG IHDR length");
            width = static_cast<int>(readBe32(pngBytes.data() + dataStart));
            height = static_cast<int>(readBe32(pngBytes.data() + dataStart + 4));
            bitDepth = pngBytes[dataStart + 8];
            colorType = pngBytes[dataStart + 9];
            const std::uint8_t compression = pngBytes[dataStart + 10];
            const std::uint8_t filter = pngBytes[dataStart + 11];
            interlace = pngBytes[dataStart + 12];
            if (compression != 0 || filter != 0 || (interlace != 0 && interlace != 1)) {
                throw std::runtime_error("Unsupported PNG IHDR parameters");
            }
            hasIhdr = true;
        } else if (std::memcmp(chunkType, "PLTE", 4) == 0) {
            palette.assign(pngBytes.begin() + static_cast<std::ptrdiff_t>(dataStart),
                           pngBytes.begin() + static_cast<std::ptrdiff_t>(dataStart + chunkLen));
        } else if (std::memcmp(chunkType, "IDAT", 4) == 0) {
            idatData.insert(idatData.end(),
                            pngBytes.begin() + static_cast<std::ptrdiff_t>(dataStart),
                            pngBytes.begin() + static_cast<std::ptrdiff_t>(dataStart + chunkLen));
        } else if (std::memcmp(chunkType, "IEND", 4) == 0) {
            break;
        }
        pos = dataStart + chunkLen + 4;
    }

    if (!hasIhdr || width <= 0 || height <= 0) {
        return DecodedPngRaster{width, height, {}};
    }

    const int channels = pngChannelsForColorType(colorType);
    const std::size_t bpp =
        static_cast<std::size_t>(std::max(1, (channels * static_cast<int>(bitDepth) + 7) / 8));
    const std::vector<std::uint8_t> raw = zlibDecompress(idatData);

    DecodedPngRaster result;
    result.width = width;
    result.height = height;
    result.rgb24.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0);

    std::size_t rawOffset = 0;
    auto decodePass = [&](int passW, int passH, int xStart, int xStep, int yStart, int yStep) {
        if (passW <= 0 || passH <= 0) return;
        const std::size_t stride = static_cast<std::size_t>(
            (passW * channels * static_cast<int>(bitDepth) + 7) / 8);
        std::vector<std::uint8_t> prevRow(stride, 0u);
        std::vector<std::uint8_t> curRow(stride, 0u);

        for (int y = 0; y < passH; ++y) {
            if (rawOffset + 1 + stride > raw.size()) {
                throw std::runtime_error("Truncated PNG scanline data");
            }
            const std::uint8_t filterType = raw[rawOffset++];
            const std::uint8_t* src = raw.data() + rawOffset;
            rawOffset += stride;

            for (std::size_t i = 0; i < stride; ++i) {
                const int a = (i >= bpp) ? curRow[i - bpp] : 0;
                const int b = prevRow[i];
                const int c = (i >= bpp) ? prevRow[i - bpp] : 0;
                int val = src[i];
                switch (filterType) {
                    case 0: break;
                    case 1: val += a; break;
                    case 2: val += b; break;
                    case 3: val += (a + b) >> 1; break;
                    case 4: val += paethPredictor(a, b, c); break;
                    default:
                        throw std::runtime_error("Invalid PNG scanline filter type");
                }
                curRow[i] = static_cast<std::uint8_t>(val & 0xFF);
            }

            const int dstY = yStart + y * yStep;
            for (int x = 0; x < passW; ++x) {
                const int dstX = xStart + x * xStep;
                result.rgb24[static_cast<std::size_t>(dstY) * static_cast<std::size_t>(width) +
                             static_cast<std::size_t>(dstX)] =
                    extractPixelRgb24(curRow, x, colorType, bitDepth, palette);
            }
            prevRow.swap(curRow);
        }
    };

    if (interlace == 0) {
        decodePass(width, height, 0, 1, 0, 1);
    } else {
        static constexpr std::array<int, 7> kXStart = {0, 4, 0, 2, 0, 1, 0};
        static constexpr std::array<int, 7> kXStep = {8, 8, 4, 4, 2, 2, 1};
        static constexpr std::array<int, 7> kYStart = {0, 0, 4, 0, 2, 0, 1};
        static constexpr std::array<int, 7> kYStep = {8, 8, 8, 4, 4, 2, 2};
        for (int p = 0; p < 7; ++p) {
            const int pw = (width > kXStart[static_cast<std::size_t>(p)])
                               ? (width - kXStart[static_cast<std::size_t>(p)] +
                                  kXStep[static_cast<std::size_t>(p)] - 1) /
                                     kXStep[static_cast<std::size_t>(p)]
                               : 0;
            const int ph = (height > kYStart[static_cast<std::size_t>(p)])
                               ? (height - kYStart[static_cast<std::size_t>(p)] +
                                  kYStep[static_cast<std::size_t>(p)] - 1) /
                                     kYStep[static_cast<std::size_t>(p)]
                               : 0;
            decodePass(pw, ph, kXStart[static_cast<std::size_t>(p)],
                       kXStep[static_cast<std::size_t>(p)], kYStart[static_cast<std::size_t>(p)],
                       kYStep[static_cast<std::size_t>(p)]);
        }
    }

    return result;
}

} // namespace

TileMap OdMapImport::read(const gdx::FileHandle& file,
                          const models::ruleset::Ruleset& ruleset,
                          int columns,
                          int rows) {
    const std::vector<std::uint8_t> zipBytes = file.readBytes();
    if (zipBytes.empty()) {
        throw std::runtime_error("That map's provinces.png could not be read");
    }
    return readFromBytes(zipBytes, ruleset, columns, rows);
}

TileMap OdMapImport::readFromBytes(const std::vector<std::uint8_t>& zipBytes,
                                   const models::ruleset::Ruleset& ruleset,
                                   int columns,
                                   int rows) {
    std::unordered_map<int, Province> provinces;
    std::optional<std::vector<int>> ids;
    int width = 0;
    int height = 0;

    ZipReader zip(zipBytes);
    if (!zip.hasEntry("provinces.png")) {
        throw std::runtime_error(
            "That is not an Open Doctrines map - it has no provinces.png");
    }

    const std::vector<std::uint8_t> pngBytes = zip.readEntry("provinces.png");
    try {
        DecodedPngRaster decoded = decodePngToRgb24(pngBytes);
        width = decoded.width;
        height = decoded.height;
        ids = std::move(decoded.rgb24);
    } catch (const std::exception&) {
        throw std::runtime_error("That map's provinces.png could not be read");
    }

    if (zip.hasEntry("provinces.json")) {
        const std::vector<std::uint8_t> jsonBytes = zip.readEntry("provinces.json");
        const std::string text(reinterpret_cast<const char*>(jsonBytes.data()), jsonBytes.size());
        const nlohmann::json parsed = gdx::JsonParser::parse(text);
        if (parsed.is_object()) {
            for (const auto& [key, child] : parsed.items()) {
                if (!child.is_object()) continue;
                int id = gdx::str::toIntOrNull(key).value_or(0);
                if (child.contains("id") && child.at("id").is_number_integer()) {
                    id = child.at("id").get<int>();
                }
                if (id == 0) continue;

                std::optional<std::string> terrain;
                if (child.contains("terrain") && child.at("terrain").is_string()) {
                    terrain = child.at("terrain").get<std::string>();
                }
                bool isSea = false;
                if (child.contains("is_sea") && child.at("is_sea").is_boolean()) {
                    isSea = child.at("is_sea").get<bool>();
                }
                provinces[id] = Province{std::move(terrain), isSea};
            }
        }
    }

    if (!ids.has_value()) {
        throw std::runtime_error("That map's provinces.png could not be read");
    }
    if (width <= 0 || height <= 0) {
        throw std::runtime_error("That map's provinces.png is empty");
    }

    return build(*ids, width, height, provinces, ruleset, columns, rows);
}

TileMap OdMapImport::build(const std::vector<int>& raster,
                           int rasterWidth,
                           int rasterHeight,
                           const std::unordered_map<int, Province>& provinces,
                           const models::ruleset::Ruleset& ruleset,
                           int columns,
                           int rows) {
    // worldWrap = true: an Open Doctrines map is a globe. Using this constructor keeps
    // the grid centered on the origin so subsequent TileMap.setTransients checks succeed.
    TileMap map(columns, rows, ruleset, true);
    map.mapParameters.type = MapType::empty;
    map.mapParameters.shape = MapShape::rectangular;
    map.mapParameters.mapSize = MapSize(columns, rows);

    const int colMin = -columns / 2;
    const int rowMin = -rows / 2;
    for (int ri = 0; ri < rows; ++ri) {
        for (int ci = 0; ci < columns; ++ci) {
            const int px = std::clamp(
                static_cast<int>((static_cast<double>(ci) + 0.5) *
                                 static_cast<double>(rasterWidth) /
                                 static_cast<double>(columns)),
                0, rasterWidth - 1);
            const int py = std::clamp(
                static_cast<int>((static_cast<double>(ri) + 0.5) *
                                 static_cast<double>(rasterHeight) /
                                 static_cast<double>(rows)),
                0, rasterHeight - 1);
            const int id = raster[static_cast<std::size_t>(py) *
                                      static_cast<std::size_t>(rasterWidth) +
                                  static_cast<std::size_t>(px)];

            const auto provIt = provinces.find(id);
            const Province* province = (provIt != provinces.end()) ? &provIt->second : nullptr;

            // std::nullopt when the province names no terrain, or names one not among the 13 tokens.
            const std::optional<OdTerrain> stated =
                (province != nullptr && province->terrain.has_value())
                    ? OdTerrainUtil::forToken(*province->terrain)
                    : std::nullopt;

            std::string base;
            std::optional<std::string> feature;
            if (id == 0 || (province != nullptr && province->isSea)) {
                base = "Ocean";
            } else if (stated.has_value()) {
                base = OdTerrainUtil::baseTerrain(*stated);
                feature = OdTerrainUtil::feature(*stated);
            } else {
                const double latitude =
                    90.0 - 180.0 * (static_cast<double>(py) + 0.5) /
                               static_cast<double>(rasterHeight);
                base = climateFor(latitude);
                if (std::abs(latitude) < 12.0) {
                    feature = "Jungle";
                }
            }

            const HexCoord position = HexMath::getTileCoordsFromColumnRow(ci + colMin, ri + rowMin);
            if (!map.contains(position)) continue;
            tile::Tile& tile = map[position];
            tile.baseTerrain = base;
            if (feature.has_value()) {
                assignTileTerrainFeatures(tile, std::vector<std::string>{*feature});
            } else {
                assignTileTerrainFeatures(tile, std::vector<std::string>{});
            }
        }
    }

    map.setTransients(&ruleset, true);
    return map;
}

std::string OdMapImport::climateFor(double latitude) {
    const double a = std::abs(latitude);
    if (a >= 75.0) return "Snow";
    if (a >= 60.0) return "Tundra";
    if (a >= 35.0) return "Plains";
    if (a >= 30.0) return "Desert";    // the horse latitudes, roughly
    if (a >= 23.0) return "Plains";
    return "Grassland";                // the tropics; Jungle is added as a feature
}

} // namespace unciv::logic::map
