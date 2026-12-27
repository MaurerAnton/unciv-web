#include "unciv/logic/map/OdMapExport.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/OdTerrain.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace unciv::logic::map {

namespace {

// --- Tile interop helpers ---

template <typename TileT>
bool tileIsWater(const TileT& tile) {
    if constexpr (requires { { tile.isWater() } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isWater());
    } else if constexpr (requires { { tile.isWater } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(tile.isWater);
    } else if constexpr (requires { tile.getBaseTerrain(); }) {
        const auto& bt = tile.getBaseTerrain();
        if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(bt)>>) {
            return bt != nullptr && bt->type == models::ruleset::tile::TerrainType::Water;
        } else {
            return bt.type == models::ruleset::tile::TerrainType::Water;
        }
    } else {
        return false;
    }
}

template <typename TileT>
int tileGetContinent(const TileT& tile) {
    if constexpr (requires { { tile.getContinent() } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.getContinent());
    } else if constexpr (requires { { tile.continent } -> std::convertible_to<int>; }) {
        return static_cast<int>(tile.continent);
    } else {
        return -1;
    }
}

// --- Pure C++20 Checksums (IEEE CRC-32 & RFC 1950 Adler-32) ---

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

// --- Pure C++20 RFC 1951 DEFLATE Compressor (LZ77 + Fixed Huffman, Stored fallback) ---

struct BitWriter {
    std::vector<std::uint8_t> out;
    std::uint64_t buffer = 0;
    int bitCount = 0;

    void writeBits(std::uint32_t value, int count) {
        buffer |= (static_cast<std::uint64_t>(value) << bitCount);
        bitCount += count;
        while (bitCount >= 8) {
            out.push_back(static_cast<std::uint8_t>(buffer & 0xFFu));
            buffer >>= 8;
            bitCount -= 8;
        }
    }

    void flushToByte() {
        if (bitCount > 0) {
            out.push_back(static_cast<std::uint8_t>(buffer & 0xFFu));
            buffer = 0;
            bitCount = 0;
        }
    }
};

constexpr std::uint32_t reverseBits(std::uint32_t value, int bits) noexcept {
    std::uint32_t result = 0;
    for (int i = 0; i < bits; ++i) {
        result = (result << 1) | (value & 1u);
        value >>= 1;
    }
    return result;
}

void writeFixedLitLen(BitWriter& bw, std::uint32_t symbol) {
    if (symbol <= 143u) {
        bw.writeBits(reverseBits(0x30u + symbol, 8), 8);
    } else if (symbol <= 255u) {
        bw.writeBits(reverseBits(0x190u + (symbol - 144u), 9), 9);
    } else if (symbol <= 279u) {
        bw.writeBits(reverseBits(symbol - 256u, 7), 7);
    } else {
        bw.writeBits(reverseBits(0xC0u + (symbol - 280u), 8), 8);
    }
}

void writeFixedMatch(BitWriter& bw, int length, int distance) {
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

    int lenIdx = 28;
    if (length < 258) {
        for (int i = 0; i < 28; ++i) {
            if (length >= kLenBase[static_cast<std::size_t>(i)] &&
                length < kLenBase[static_cast<std::size_t>(i + 1)]) {
                lenIdx = i;
                break;
            }
        }
    }
    writeFixedLitLen(bw, static_cast<std::uint32_t>(257 + lenIdx));
    const int lExtra = kLenExtra[static_cast<std::size_t>(lenIdx)];
    if (lExtra > 0) {
        bw.writeBits(
            static_cast<std::uint32_t>(length - kLenBase[static_cast<std::size_t>(lenIdx)]),
            lExtra);
    }

    int distIdx = 29;
    for (int i = 0; i < 29; ++i) {
        if (distance >= kDistBase[static_cast<std::size_t>(i)] &&
            distance < kDistBase[static_cast<std::size_t>(i + 1)]) {
            distIdx = i;
            break;
        }
    }
    bw.writeBits(reverseBits(static_cast<std::uint32_t>(distIdx), 5), 5);
    const int dExtra = kDistExtra[static_cast<std::size_t>(distIdx)];
    if (dExtra > 0) {
        bw.writeBits(
            static_cast<std::uint32_t>(distance - kDistBase[static_cast<std::size_t>(distIdx)]),
            dExtra);
    }
}

std::vector<std::uint8_t> deflateStored(const std::uint8_t* data, std::size_t len) {
    std::vector<std::uint8_t> out;
    const std::size_t blockCount = std::max<std::size_t>(1, (len + 65534) / 65535);
    out.reserve(len + blockCount * 5);

    std::size_t offset = 0;
    do {
        const std::size_t chunk = std::min<std::size_t>(65535, len - offset);
        const bool isFinal = (offset + chunk >= len);
        out.push_back(isFinal ? 0x01u : 0x00u); // BFINAL | BTYPE=00
        const std::uint16_t len16 = static_cast<std::uint16_t>(chunk);
        const std::uint16_t nlen16 = static_cast<std::uint16_t>(~len16);
        out.push_back(static_cast<std::uint8_t>(len16 & 0xFFu));
        out.push_back(static_cast<std::uint8_t>((len16 >> 8) & 0xFFu));
        out.push_back(static_cast<std::uint8_t>(nlen16 & 0xFFu));
        out.push_back(static_cast<std::uint8_t>((nlen16 >> 8) & 0xFFu));
        if (chunk > 0) {
            out.insert(out.end(), data + offset, data + offset + chunk);
        }
        offset += chunk;
    } while (offset < len);

    return out;
}

std::vector<std::uint8_t> deflateRaw(const std::uint8_t* data, std::size_t len) {
    if (len == 0) {
        return deflateStored(data, 0);
    }

    constexpr std::size_t kHashSize = 32768;
    constexpr std::size_t kHashMask = kHashSize - 1;
    constexpr std::size_t kWindowSize = 32768;
    constexpr std::size_t kWindowMask = kWindowSize - 1;
    constexpr int kMaxChain = 32;

    std::vector<int> head(kHashSize, -1);
    std::vector<int> prev(kWindowSize, -1);

    auto hash3 = [&](std::size_t pos) noexcept -> std::size_t {
        const std::uint32_t v =
            (static_cast<std::uint32_t>(data[pos]) << 16) ^
            (static_cast<std::uint32_t>(data[pos + 1]) << 8) ^
            static_cast<std::uint32_t>(data[pos + 2]);
        return ((v * 2654435761u) >> 17) & kHashMask;
    };

    BitWriter bw;
    bw.out.reserve(len / 2 + 64);
    bw.writeBits(1u, 1); // BFINAL = 1
    bw.writeBits(1u, 2); // BTYPE = 01 (fixed Huffman)

    std::size_t pos = 0;
    while (pos < len) {
        int bestLen = 0;
        int bestDist = 0;

        if (pos + 2 < len) {
            const std::size_t h = hash3(pos);
            int candidate = head[h];
            prev[pos & kWindowMask] = candidate;
            head[h] = static_cast<int>(pos);

            const int maxLen = static_cast<int>(std::min<std::size_t>(258, len - pos));
            int steps = 0;
            while (candidate >= 0 && steps++ < kMaxChain) {
                const std::size_t dist = pos - static_cast<std::size_t>(candidate);
                if (dist == 0 || dist > kWindowSize) break;
                if (data[static_cast<std::size_t>(candidate) + static_cast<std::size_t>(bestLen)] ==
                        data[pos + static_cast<std::size_t>(bestLen)] &&
                    data[static_cast<std::size_t>(candidate)] == data[pos]) {
                    int matchLen = 0;
                    while (matchLen < maxLen &&
                           data[static_cast<std::size_t>(candidate) +
                                static_cast<std::size_t>(matchLen)] ==
                               data[pos + static_cast<std::size_t>(matchLen)]) {
                        ++matchLen;
                    }
                    if (matchLen >= 3 && matchLen > bestLen) {
                        bestLen = matchLen;
                        bestDist = static_cast<int>(dist);
                        if (bestLen == maxLen) break;
                    }
                }
                const int nextCand = prev[static_cast<std::size_t>(candidate) & kWindowMask];
                if (nextCand >= candidate) break;
                candidate = nextCand;
            }
        }

        if (bestLen >= 3) {
            writeFixedMatch(bw, bestLen, bestDist);
            // Insert intermediate positions into hash chain for stronger compression.
            const std::size_t endPos = pos + static_cast<std::size_t>(bestLen);
            for (std::size_t p = pos + 1; p < endPos && p + 2 < len; ++p) {
                const std::size_t h = hash3(p);
                prev[p & kWindowMask] = head[h];
                head[h] = static_cast<int>(p);
            }
            pos = endPos;
        } else {
            writeFixedLitLen(bw, data[pos]);
            ++pos;
        }
    }

    writeFixedLitLen(bw, 256u); // end-of-block
    bw.flushToByte();

    std::vector<std::uint8_t> stored = deflateStored(data, len);
    if (stored.size() < bw.out.size()) {
        return stored;
    }
    return bw.out;
}

std::vector<std::uint8_t> zlibCompress(const std::vector<std::uint8_t>& raw) {
    const std::vector<std::uint8_t> deflated = deflateRaw(raw.data(), raw.size());
    const std::uint32_t adler = computeAdler32(raw.data(), raw.size());

    std::vector<std::uint8_t> out;
    out.reserve(2 + deflated.size() + 4);
    // Zlib header: CMF=0x78 (DEFLATE, 32K window), FLG=0x9C (default compression, valid FCHECK).
    out.push_back(0x78u);
    out.push_back(0x9Cu);
    out.insert(out.end(), deflated.begin(), deflated.end());
    out.push_back(static_cast<std::uint8_t>((adler >> 24) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((adler >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((adler >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(adler & 0xFFu));
    return out;
}

// --- Pure C++20 PNG Encoder (RGBA8888, RFC 2083) ---

void appendBe32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
}

void appendPngChunk(std::vector<std::uint8_t>& out,
                    const char type[4],
                    const std::uint8_t* payload,
                    std::size_t payloadSize) {
    appendBe32(out, static_cast<std::uint32_t>(payloadSize));
    const std::size_t typeOffset = out.size();
    out.push_back(static_cast<std::uint8_t>(type[0]));
    out.push_back(static_cast<std::uint8_t>(type[1]));
    out.push_back(static_cast<std::uint8_t>(type[2]));
    out.push_back(static_cast<std::uint8_t>(type[3]));
    if (payloadSize > 0) {
        out.insert(out.end(), payload, payload + payloadSize);
    }
    const std::uint32_t crc = computeCrc32(out.data() + typeOffset, 4 + payloadSize);
    appendBe32(out, crc);
}

std::vector<std::uint8_t> encodeRgbaPng(int width,
                                        int height,
                                        const std::vector<std::uint8_t>& rgbaPixels) {
    std::vector<std::uint8_t> png;
    static constexpr std::array<std::uint8_t, 8> kSignature = {
        0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au
    };
    png.insert(png.end(), kSignature.begin(), kSignature.end());

    // IHDR chunk
    std::vector<std::uint8_t> ihdr;
    ihdr.reserve(13);
    appendBe32(ihdr, static_cast<std::uint32_t>(width));
    appendBe32(ihdr, static_cast<std::uint32_t>(height));
    ihdr.push_back(8u); // bit depth = 8
    ihdr.push_back(6u); // color type = 6 (RGBA)
    ihdr.push_back(0u); // compression method = 0 (deflate)
    ihdr.push_back(0u); // filter method = 0
    ihdr.push_back(0u); // interlace method = 0 (none)
    appendPngChunk(png, "IHDR", ihdr.data(), ihdr.size());

    // Scanlines with PNG filter type 0 (None)
    const std::size_t rowBytes = static_cast<std::size_t>(width) * 4;
    std::vector<std::uint8_t> rawScanlines;
    rawScanlines.reserve(static_cast<std::size_t>(height) * (rowBytes + 1));
    for (int y = 0; y < height; ++y) {
        rawScanlines.push_back(0u); // filter = None
        const std::size_t rowStart = static_cast<std::size_t>(y) * rowBytes;
        rawScanlines.insert(rawScanlines.end(),
                            rgbaPixels.begin() + static_cast<std::ptrdiff_t>(rowStart),
                            rgbaPixels.begin() + static_cast<std::ptrdiff_t>(rowStart + rowBytes));
    }

    const std::vector<std::uint8_t> idatPayload = zlibCompress(rawScanlines);
    appendPngChunk(png, "IDAT", idatPayload.data(), idatPayload.size());
    appendPngChunk(png, "IEND", nullptr, 0);
    return png;
}

// --- Pure C++20 PKZIP 2.0 Archive Writer ---

void appendLe16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
}

void appendLe32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
}

class ZipWriter {
public:
    void putEntry(const std::string& name, const std::vector<std::uint8_t>& data) {
        const std::uint32_t crc = computeCrc32(data.data(), data.size());
        const std::vector<std::uint8_t> deflated = deflateRaw(data.data(), data.size());

        std::uint16_t method = 0; // STORED
        const std::vector<std::uint8_t>* payload = &data;
        if (deflated.size() < data.size()) {
            method = 8; // DEFLATE
            payload = &deflated;
        }

        const std::uint32_t localHeaderOffset = static_cast<std::uint32_t>(archive_.size());
        const std::uint32_t compSize = static_cast<std::uint32_t>(payload->size());
        const std::uint32_t uncompSize = static_cast<std::uint32_t>(data.size());
        const std::uint16_t nameLen = static_cast<std::uint16_t>(name.size());

        // Local file header (signature 0x04034b50)
        appendLe32(archive_, 0x04034B50u);
        appendLe16(archive_, 20u); // version needed to extract (2.0)
        appendLe16(archive_, 0u);  // general purpose bit flag
        appendLe16(archive_, method);
        appendLe16(archive_, 0u);  // last mod file time
        appendLe16(archive_, 0u);  // last mod file date
        appendLe32(archive_, crc);
        appendLe32(archive_, compSize);
        appendLe32(archive_, uncompSize);
        appendLe16(archive_, nameLen);
        appendLe16(archive_, 0u);  // extra field length
        archive_.insert(archive_.end(), name.begin(), name.end());
        archive_.insert(archive_.end(), payload->begin(), payload->end());

        entries_.push_back(CentralEntry{
            name, method, crc, compSize, uncompSize, localHeaderOffset
        });
    }

    void putEntry(const std::string& name, const std::string& text) {
        std::vector<std::uint8_t> bytes(text.begin(), text.end());
        putEntry(name, bytes);
    }

    std::vector<std::uint8_t> finish() {
        const std::uint32_t centralDirOffset = static_cast<std::uint32_t>(archive_.size());

        for (const CentralEntry& entry : entries_) {
            const std::uint16_t nameLen = static_cast<std::uint16_t>(entry.name.size());
            // Central directory file header (signature 0x02014b50)
            appendLe32(archive_, 0x02014B50u);
            appendLe16(archive_, 20u); // version made by
            appendLe16(archive_, 20u); // version needed to extract
            appendLe16(archive_, 0u);  // general purpose bit flag
            appendLe16(archive_, entry.method);
            appendLe16(archive_, 0u);  // mod time
            appendLe16(archive_, 0u);  // mod date
            appendLe32(archive_, entry.crc);
            appendLe32(archive_, entry.compSize);
            appendLe32(archive_, entry.uncompSize);
            appendLe16(archive_, nameLen);
            appendLe16(archive_, 0u);  // extra field length
            appendLe16(archive_, 0u);  // file comment length
            appendLe16(archive_, 0u);  // disk number start
            appendLe16(archive_, 0u);  // internal file attributes
            appendLe32(archive_, 0u);  // external file attributes
            appendLe32(archive_, entry.localHeaderOffset);
            archive_.insert(archive_.end(), entry.name.begin(), entry.name.end());
        }

        const std::uint32_t centralDirSize =
            static_cast<std::uint32_t>(archive_.size()) - centralDirOffset;
        const std::uint16_t entryCount = static_cast<std::uint16_t>(entries_.size());

        // End of central directory record (signature 0x06054b50)
        appendLe32(archive_, 0x06054B50u);
        appendLe16(archive_, 0u); // disk number
        appendLe16(archive_, 0u); // disk with central directory
        appendLe16(archive_, entryCount);
        appendLe16(archive_, entryCount);
        appendLe32(archive_, centralDirSize);
        appendLe32(archive_, centralDirOffset);
        appendLe16(archive_, 0u); // comment length

        return archive_;
    }

private:
    struct CentralEntry {
        std::string name;
        std::uint16_t method;
        std::uint32_t crc;
        std::uint32_t compSize;
        std::uint32_t uncompSize;
        std::uint32_t localHeaderOffset;
    };

    std::vector<std::uint8_t> archive_;
    std::vector<CentralEntry> entries_;
};

// --- Helper: Paint solid cells into bit-exact RGBA8888 PNG ---

template <typename RgbaFn>
std::vector<std::uint8_t> paintCellsToPng(int columns, int rows, int cellSize, RgbaFn&& rgbaOf) {
    const int width = columns * cellSize;
    const int height = rows * cellSize;
    std::vector<std::uint8_t> pixels(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 0u);

    for (int ri = 0; ri < rows; ++ri) {
        for (int ci = 0; ci < columns; ++ci) {
            const std::uint32_t rgba = rgbaOf(ci, ri);
            const std::uint8_t r = static_cast<std::uint8_t>((rgba >> 24) & 0xFFu);
            const std::uint8_t g = static_cast<std::uint8_t>((rgba >> 16) & 0xFFu);
            const std::uint8_t b = static_cast<std::uint8_t>((rgba >> 8) & 0xFFu);
            const std::uint8_t a = static_cast<std::uint8_t>(rgba & 0xFFu);

            for (int dy = 0; dy < cellSize; ++dy) {
                const int py = ri * cellSize + dy;
                const std::size_t rowOffset =
                    (static_cast<std::size_t>(py) * static_cast<std::size_t>(width) +
                     static_cast<std::size_t>(ci * cellSize)) *
                    4;
                for (int dx = 0; dx < cellSize; ++dx) {
                    const std::size_t idx = rowOffset + static_cast<std::size_t>(dx) * 4;
                    pixels[idx + 0] = r;
                    pixels[idx + 1] = g;
                    pixels[idx + 2] = b;
                    pixels[idx + 3] = a;
                }
            }
        }
    }
    return encodeRgbaPng(width, height, pixels);
}

std::string formatHex6Upper(int value) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::uppercase << std::hex << std::setfill('0') << std::setw(6)
        << (static_cast<std::uint32_t>(value) & 0xFFFFFFu);
    return oss.str();
}

std::string formatHex2Upper(int value) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::uppercase << std::hex << std::setfill('0') << std::setw(2)
        << (static_cast<std::uint32_t>(value) & 0xFFu);
    return oss.str();
}

} // namespace

void OdMapExport::write(TileMap& map,
                        const gdx::FileHandle& file,
                        const std::string& name,
                        int cellSize) {
    const std::vector<std::uint8_t> zipBytes = writeToBytes(map, name, cellSize);
    file.writeBytes(zipBytes, false);
}

std::vector<std::uint8_t> OdMapExport::writeToBytes(TileMap& map,
                                                    const std::string& name,
                                                    int cellSize) {
    const auto& tiles = map.values();
    if (tiles.empty()) {
        throw std::invalid_argument("a TileMap with no tiles");
    }

    // Walk the grid FORWARDS, matching OdMapImport and TileMap's rectangular constructor.
    const int columns = map.mapParameters.mapSize.width;
    const int rows = map.mapParameters.mapSize.height;
    const int colMin = -columns / 2;
    const int rowMin = -rows / 2;

    std::unordered_map<std::int64_t, tile::Tile*> byCell;
    byCell.reserve(tiles.size() * 2);
    for (int ri = 0; ri < rows; ++ri) {
        for (int ci = 0; ci < columns; ++ci) {
            const HexCoord position = HexMath::getTileCoordsFromColumnRow(ci + colMin, ri + rowMin);
            if (!map.contains(position)) continue;
            byCell[cellKey(ci + colMin, ri + rowMin)] = &map[position];
        }
    }
    if (byCell.size() != tiles.size()) {
        throw std::runtime_error(
            "That map's declared size [" + std::to_string(columns) + "x" + std::to_string(rows) +
            "] does not match its [" + std::to_string(tiles.size()) + "] tiles - [" +
            std::to_string(byCell.size()) + "] were found on the grid");
    }

    map.assignContinents(TileMap::AssignContinentsMode::Ensure);

    // One province per land hex, numbered from 1 (id 0 means unpainted / open sea).
    std::unordered_map<std::int64_t, int> provinceOf;
    gdx::OrderedSet<int> continents;
    int nextId = 1;
    for (int ri = 0; ri < rows; ++ri) {
        for (int ci = 0; ci < columns; ++ci) {
            const std::int64_t key = cellKey(ci + colMin, ri + rowMin);
            const auto it = byCell.find(key);
            if (it == byCell.end() || it->second == nullptr) continue;
            if (tileIsWater(*it->second)) continue;
            provinceOf[key] = nextId++;
            continents.insert(tileGetContinent(*it->second));
        }
    }
    if (provinceOf.empty()) {
        throw std::runtime_error("That map is all water - there is nothing to export");
    }

    std::unordered_map<int, int> countryOf;
    int countryIdx = 1;
    for (int continent : continents) {
        countryOf[continent] = countryIdx++;
    }

    const std::vector<std::uint8_t> provincePng =
        paintCellsToPng(columns, rows, cellSize, [&](int ci, int ri) -> std::uint32_t {
            const auto it = provinceOf.find(cellKey(ci + colMin, ri + rowMin));
            const std::uint32_t id = (it != provinceOf.end()) ? static_cast<std::uint32_t>(it->second) : 0u;
            return (id << 8) | 0xFFu; // RGBA8888; 24-bit id in top three bytes
        });

    const std::vector<std::uint8_t> landSeaPng =
        paintCellsToPng(columns, rows, cellSize, [&](int ci, int ri) -> std::uint32_t {
            const bool land = provinceOf.find(cellKey(ci + colMin, ri + rowMin)) != provinceOf.end();
            const std::uint32_t v = land ? 200u : 40u;
            return (v << 24) | (v << 16) | (v << 8) | 0xFFu;
        });

    // In grid order so the table reads the way the raster is laid out.
    std::string provincesJson = "{";
    bool firstProvince = true;
    for (int ri = 0; ri < rows; ++ri) {
        for (int ci = 0; ci < columns; ++ci) {
            const std::int64_t key = cellKey(ci + colMin, ri + rowMin);
            const auto pidIt = provinceOf.find(key);
            if (pidIt == provinceOf.end()) continue;
            const int id = pidIt->second;
            const tile::Tile* tile = byCell.at(key);
            const auto countryIt = countryOf.find(tileGetContinent(*tile));
            const int country = (countryIt != countryOf.end()) ? countryIt->second : 1;
            const OdTerrain odTerrain = OdTerrainUtil::forTileDirect(*tile);

            if (!firstProvince) provincesJson.push_back(',');
            firstProvince = false;
            provincesJson += "\"" + std::to_string(id) + "\":{\"id\":" + std::to_string(id) +
                             ",\"color\":\"#" + formatHex6Upper(id) + "\",\"country_id\":" +
                             std::to_string(country) + ",\"iso_a3\":\"" + isoFor(country) +
                             "\",\"name\":\"Province " + std::to_string(id) +
                             "\",\"terrain\":\"" + OdTerrainUtil::token(odTerrain) + "\"}";
        }
    }
    provincesJson.push_back('}');

    std::vector<int> sortedCountries;
    sortedCountries.reserve(countryOf.size());
    for (const auto& [cont, country] : countryOf) {
        (void)cont;
        sortedCountries.push_back(country);
    }
    std::sort(sortedCountries.begin(), sortedCountries.end());

    std::string countriesJson = "{";
    for (std::size_t idx = 0; idx < sortedCountries.size(); ++idx) {
        const int country = sortedCountries[idx];
        if (idx > 0) countriesJson.push_back(',');
        countriesJson += "\"" + std::to_string(country) + "\":{\"id\":" + std::to_string(country) +
                         ",\"color\":\"" + countryColour(country) + "\",\"iso_a3\":\"" +
                         isoFor(country) + "\",\"name\":\"Continent " + std::to_string(country) +
                         "\",\"treasury\":100.0}";
    }
    countriesJson.push_back('}');

    const std::string metadata =
        "{\"name\":" + quote(name) +
        ",\"description\":\"Exported from Unciv\",\"author\":\"Unciv\","
        "\"map_date\":\"January 2000 AD\",\"license\":\"\",\"has_scripts\":false}";

    ZipWriter zip;
    zip.putEntry("provinces.png", provincePng);
    zip.putEntry("land_sea.png", landSeaPng);
    zip.putEntry("provinces.json", provincesJson);
    zip.putEntry("countries.json", countriesJson);
    zip.putEntry("metadata.json", metadata);
    return zip.finish();
}

std::int64_t OdMapExport::cellKey(int column, int row) noexcept {
    const std::uint64_t hi = static_cast<std::uint64_t>(static_cast<std::int64_t>(column)) << 32;
    const std::uint64_t lo = static_cast<std::uint64_t>(static_cast<std::int64_t>(row)) &
                             0xFFFFFFFFULL;
    return static_cast<std::int64_t>(hi | lo);
}

std::string OdMapExport::isoFor(int country) {
    const int n = country - 1;
    std::string code(3, 'A');
    code[0] = static_cast<char>('A' + ((n / 676) % 26));
    code[1] = static_cast<char>('A' + ((n / 26) % 26));
    code[2] = static_cast<char>('A' + (n % 26));
    return code;
}

std::string OdMapExport::countryColour(int country) {
    const double h = std::fmod(static_cast<double>(country) * 137.508, 360.0) / 60.0;
    constexpr double s = 0.55;
    constexpr double v = 0.75;
    const int i = static_cast<int>(h);
    const double f = h - static_cast<double>(i);
    const double p = v * (1.0 - s);
    const double q = v * (1.0 - s * f);
    const double t = v * (1.0 - s * (1.0 - f));

    double r = v;
    double g = p;
    double b = q;
    switch (i % 6) {
        case 0:
            r = v; g = t; b = p;
            break;
        case 1:
            r = q; g = v; b = p;
            break;
        case 2:
            r = p; g = v; b = t;
            break;
        case 3:
            r = p; g = q; b = v;
            break;
        case 4:
            r = t; g = p; b = v;
            break;
        default:
            r = v; g = p; b = q;
            break;
    }

    return "#" + formatHex2Upper(static_cast<int>(r * 255.0)) +
           formatHex2Upper(static_cast<int>(g * 255.0)) +
           formatHex2Upper(static_cast<int>(b * 255.0));
}

std::string OdMapExport::quote(const std::string& s) {
    std::string escaped;
    escaped.reserve(s.size() + 2);
    escaped.push_back('"');
    for (char c : s) {
        if (c == '\\') {
            escaped += "\\\\";
        } else if (c == '"') {
            escaped += "\\\"";
        } else {
            escaped.push_back(c);
        }
    }
    escaped.push_back('"');
    return escaped;
}

} // namespace unciv::logic::map
