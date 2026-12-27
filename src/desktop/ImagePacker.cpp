#include "desktop/ImagePacker.hpp"

#include "desktop/DesktopLauncher.hpp"
#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/utils/Concurrency.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <utility>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <sys/stat.h>
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
#include <fcntl.h>
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;

namespace unciv::app::desktop {

namespace {

std::mutex& processHookMutex() {
    static std::mutex mtx;
    return mtx;
}

TexturePacker::ProcessFunction& processHookStorage() {
    static TexturePacker::ProcessFunction fn;
    return fn;
}

std::string kotlinFileNameWithoutExtension(const std::string& fileName) {
    const std::size_t dot = fileName.rfind('.');
    if (dot == std::string::npos) {
        return fileName;
    }
    return fileName.substr(0, dot);
}

std::string kotlinFileExtension(const std::string& fileName) {
    const std::size_t dot = fileName.rfind('.');
    if (dot == std::string::npos) {
        return "";
    }
    return fileName.substr(dot + 1);
}

bool isFileHidden(const fs::path& path) {
#if defined(_WIN32)
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_HIDDEN) != 0;
#else
    const std::string name = path.filename().string();
    return !name.empty() && name[0] == '.';
#endif
}

bool getFileTimestampsMillis(const fs::path& path,
                             std::int64_t& outLastModifiedMs,
                             std::int64_t& outCreatedAtMs) {
    outLastModifiedMs = 0;
    outCreatedAtMs = 0;

#if defined(_WIN32)
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
        return false;
    }
    auto fileTimeToUnixMs = [](const FILETIME& ft) -> std::int64_t {
        const std::uint64_t ticks =
            (static_cast<std::uint64_t>(ft.dwHighDateTime) << 32) |
            static_cast<std::uint64_t>(ft.dwLowDateTime);
        // 100-nanosecond intervals between 1601-01-01 and 1970-01-01.
        constexpr std::uint64_t kEpochDiff = 116444736000000000ULL;
        if (ticks < kEpochDiff) return 0;
        return static_cast<std::int64_t>((ticks - kEpochDiff) / 10000ULL);
    };
    outLastModifiedMs = fileTimeToUnixMs(data.ftLastWriteTime);
    outCreatedAtMs = fileTimeToUnixMs(data.ftCreationTime);
    return true;
#elif defined(__APPLE__)
    struct stat st {};
    if (::stat(path.c_str(), &st) != 0) {
        return false;
    }
    outLastModifiedMs =
        static_cast<std::int64_t>(st.st_mtimespec.tv_sec) * 1000LL +
        static_cast<std::int64_t>(st.st_mtimespec.tv_nsec) / 1000000LL;
    outCreatedAtMs =
        static_cast<std::int64_t>(st.st_birthtimespec.tv_sec) * 1000LL +
        static_cast<std::int64_t>(st.st_birthtimespec.tv_nsec) / 1000000LL;
    return true;
#elif defined(__linux__) && !defined(__EMSCRIPTEN__) && \
      defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 28)) && \
      defined(STATX_BTIME)
    struct statx stx {};
    if (::statx(AT_FDCWD, path.c_str(), 0, STATX_MTIME | STATX_BTIME, &stx) == 0) {
        outLastModifiedMs =
            static_cast<std::int64_t>(stx.stx_mtime.tv_sec) * 1000LL +
            static_cast<std::int64_t>(stx.stx_mtime.tv_nsec) / 1000000LL;
        if ((stx.stx_mask & STATX_BTIME) != 0) {
            outCreatedAtMs =
                static_cast<std::int64_t>(stx.stx_btime.tv_sec) * 1000LL +
                static_cast<std::int64_t>(stx.stx_btime.tv_nsec) / 1000000LL;
        } else {
            outCreatedAtMs = outLastModifiedMs;
        }
        return true;
    }
    struct stat st {};
    if (::stat(path.c_str(), &st) != 0) {
        return false;
    }
    outLastModifiedMs =
        static_cast<std::int64_t>(st.st_mtim.tv_sec) * 1000LL +
        static_cast<std::int64_t>(st.st_mtim.tv_nsec) / 1000000LL;
    outCreatedAtMs = outLastModifiedMs;
    return true;
#else
    std::error_code ec;
    const auto ftime = fs::last_write_time(path, ec);
    if (ec) {
        return false;
    }
    outLastModifiedMs = static_cast<std::int64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(ftime.time_since_epoch()).count());
    outCreatedAtMs = outLastModifiedMs;
    return true;
#endif
}

void collectFileTree(const fs::path& root, std::vector<fs::path>& outFiles) {
    std::error_code ec;
    if (fs::is_regular_file(root, ec)) {
        outFiles.push_back(root);
        return;
    }
    if (!fs::is_directory(root, ec)) {
        return;
    }
    for (const auto& entry :
         fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec)) {
        std::error_code fileEc;
        if (entry.is_regular_file(fileEc)) {
            outFiles.push_back(entry.path());
        }
    }
}

std::string findInnermostExceptionMessage(const std::exception& ex, int depth = 0) {
    if (depth >= 16) {
        return ex.what() ? std::string(ex.what()) : std::string();
    }
    try {
        std::rethrow_if_nested(ex);
    } catch (const std::exception& nested) {
        return findInnermostExceptionMessage(nested, depth + 1);
    } catch (...) {
        return "unknown exception";
    }
    return ex.what() ? std::string(ex.what()) : std::string();
}

// ============================================================================
// Built-in image dimension parsing, rectangle packing, and PNG/atlas output
// ============================================================================

struct PackedInputImage {
    fs::path filePath;
    std::string regionName;
    int index = -1;
    bool isNinePatch = false;
    int width = 0;
    int height = 0;
    int originalWidth = 0;
    int originalHeight = 0;
};

struct PlacedRegion {
    PackedInputImage image;
    int x = 0;
    int y = 0;
    bool rotated = false;
};

struct PackedPage {
    int width = 0;
    int height = 0;
    std::vector<PlacedRegion> regions;
};

std::uint32_t readBigEndian32(const std::uint8_t* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

std::uint16_t readBigEndian16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) |
                                      static_cast<std::uint16_t>(p[1]));
}

void readImageDimensions(const fs::path& filePath, int& outWidth, int& outHeight) {
    std::ifstream in(filePath, std::ios::binary);
    if (!in) {
        throw std::runtime_error("Unable to open image file: " + filePath.string());
    }
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                          std::istreambuf_iterator<char>());
    if (bytes.size() < 8) {
        throw std::runtime_error("Corrupt or truncated image file: " + filePath.string());
    }

    // PNG signature check: 89 50 4E 47 0D 0A 1A 0A
    static constexpr std::array<std::uint8_t, 8> kPngSig = {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A
    };
    if (std::equal(kPngSig.begin(), kPngSig.end(), bytes.begin())) {
        if (bytes.size() < 24 ||
            bytes[12] != 'I' || bytes[13] != 'H' || bytes[14] != 'D' || bytes[15] != 'R') {
            throw std::runtime_error("Corrupt PNG header (missing IHDR): " + filePath.string());
        }
        const std::uint32_t w = readBigEndian32(&bytes[16]);
        const std::uint32_t h = readBigEndian32(&bytes[20]);
        if (w == 0 || h == 0 || w > 65536 || h > 65536) {
            throw std::runtime_error("Invalid PNG dimensions in: " + filePath.string());
        }
        outWidth = static_cast<int>(w);
        outHeight = static_cast<int>(h);
        return;
    }

    // JPEG SOI check: FF D8
    if (bytes[0] == 0xFF && bytes[1] == 0xD8) {
        std::size_t pos = 2;
        while (pos + 4 <= bytes.size()) {
            while (pos < bytes.size() && bytes[pos] != 0xFF) {
                ++pos;
            }
            while (pos < bytes.size() && bytes[pos] == 0xFF) {
                ++pos;
            }
            if (pos >= bytes.size()) break;
            const std::uint8_t marker = bytes[pos++];
            if (marker == 0xD8 || marker == 0x01) continue;
            if (marker == 0xD9 || marker == 0xDA) break;
            if (pos + 2 > bytes.size()) break;
            const std::uint16_t segmentLen = readBigEndian16(&bytes[pos]);
            if (segmentLen < 2 || pos + segmentLen > bytes.size()) {
                throw std::runtime_error("Corrupt JPEG segment length in: " + filePath.string());
            }
            const bool isSof =
                (marker >= 0xC0 && marker <= 0xC3) ||
                (marker >= 0xC5 && marker <= 0xC7) ||
                (marker >= 0xC9 && marker <= 0xCB) ||
                (marker >= 0xCD && marker <= 0xCF);
            if (isSof) {
                if (segmentLen < 7) {
                    throw std::runtime_error("Corrupt JPEG SOF segment in: " + filePath.string());
                }
                const std::uint16_t h = readBigEndian16(&bytes[pos + 3]);
                const std::uint16_t w = readBigEndian16(&bytes[pos + 5]);
                if (w == 0 || h == 0) {
                    throw std::runtime_error("Invalid JPEG dimensions in: " + filePath.string());
                }
                outWidth = static_cast<int>(w);
                outHeight = static_cast<int>(h);
                return;
            }
            pos += segmentLen;
        }
        throw std::runtime_error("Corrupt JPEG (missing SOF marker): " + filePath.string());
    }

    throw std::runtime_error("Unsupported or corrupt image format: " + filePath.string());
}

int nextPowerOfTwo(int v) {
    if (v <= 1) return 1;
    int p = 1;
    while (p < v && p < (1 << 30)) {
        p <<= 1;
    }
    return p;
}

int adjustPageDimension(int used, int minDim, int maxDim, bool pot, bool multipleOfFour) {
    int dim = std::max(used, std::max(1, minDim));
    if (pot) {
        dim = nextPowerOfTwo(dim);
    } else if (multipleOfFour && (dim % 4) != 0) {
        dim += 4 - (dim % 4);
    }
    return std::min(dim, std::max(1, maxDim));
}

void writeBigEndian32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
}

std::uint32_t computeCrc32(const std::uint8_t* data, std::size_t len) {
    static const std::array<std::uint32_t, 256> kTable = []() {
        std::array<std::uint32_t, 256> tbl{};
        for (std::uint32_t n = 0; n < 256; ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            tbl[n] = c;
        }
        return tbl;
    }();

    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        crc = kTable[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

void appendPngChunk(std::vector<std::uint8_t>& png,
                    const char type[4],
                    const std::vector<std::uint8_t>& data) {
    writeBigEndian32(png, static_cast<std::uint32_t>(data.size()));
    const std::size_t typeOffset = png.size();
    png.push_back(static_cast<std::uint8_t>(type[0]));
    png.push_back(static_cast<std::uint8_t>(type[1]));
    png.push_back(static_cast<std::uint8_t>(type[2]));
    png.push_back(static_cast<std::uint8_t>(type[3]));
    png.insert(png.end(), data.begin(), data.end());
    const std::uint32_t crc = computeCrc32(png.data() + typeOffset, 4 + data.size());
    writeBigEndian32(png, crc);
}

// Writes a compact RFC 1950/1951 compliant RGBA PNG page of dimensions (width, height).
void writeMinimalPngPage(const fs::path& filePath, int width, int height) {
    const int safeW = std::max(1, width);
    const int safeH = std::max(1, height);
    const std::uint64_t totalRawBytes =
        static_cast<std::uint64_t>(safeH) * (1ULL + static_cast<std::uint64_t>(safeW) * 4ULL);

    // Build zlib stream using fixed Huffman codes (RFC 1951 section 3.2.6).
    std::vector<std::uint8_t> zlibData;
    zlibData.reserve(static_cast<std::size_t>(totalRawBytes / 150ULL) + 64U);
    zlibData.push_back(0x78u); // CMF: deflate, 32K window
    zlibData.push_back(0x01u); // FLG: no dict, fastest level ((0x78*256+0x01)%31 == 0)

    std::uint8_t curByte = 0;
    int bitCount = 0;
    auto pushBit = [&](int bit) {
        if (bit) {
            curByte = static_cast<std::uint8_t>(curByte | (1u << bitCount));
        }
        ++bitCount;
        if (bitCount == 8) {
            zlibData.push_back(curByte);
            curByte = 0;
            bitCount = 0;
        }
    };
    auto pushCodeMsbFirst = [&](std::uint32_t code, int numBits) {
        for (int b = numBits - 1; b >= 0; --b) {
            pushBit(static_cast<int>((code >> b) & 1u));
        }
    };

    // BFINAL=1 (1 bit), BTYPE=01 (2 bits, LSB first -> 1 then 0).
    pushBit(1);
    pushBit(1);
    pushBit(0);

    // First byte: literal 0 (fixed Huffman code 00110000, 8 bits).
    pushCodeMsbFirst(0x30u, 8);
    std::uint64_t remaining = totalRawBytes - 1ULL;

    // Repeat with match length 258 (symbol 285 -> 11000101, 8 bits), distance 1 (symbol 0 -> 00000, 5 bits).
    while (remaining >= 258ULL) {
        pushCodeMsbFirst(0xC5u, 8);
        pushCodeMsbFirst(0x00u, 5);
        remaining -= 258ULL;
    }
    while (remaining > 0ULL) {
        pushCodeMsbFirst(0x30u, 8);
        --remaining;
    }

    // End of block: symbol 256 (0000000, 7 bits).
    pushCodeMsbFirst(0x00u, 7);
    if (bitCount > 0) {
        zlibData.push_back(curByte);
    }

    // Adler-32 of N zero bytes: s1 = 1, s2 = N mod 65521.
    constexpr std::uint32_t kModAdler = 65521u;
    const std::uint32_t s1 = 1u;
    const std::uint32_t s2 = static_cast<std::uint32_t>(totalRawBytes % kModAdler);
    writeBigEndian32(zlibData, (s2 << 16) | s1);

    std::vector<std::uint8_t> png;
    png.reserve(zlibData.size() + 128U);
    static constexpr std::array<std::uint8_t, 8> kPngSig = {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A
    };
    png.insert(png.end(), kPngSig.begin(), kPngSig.end());

    std::vector<std::uint8_t> ihdr;
    ihdr.reserve(13);
    writeBigEndian32(ihdr, static_cast<std::uint32_t>(safeW));
    writeBigEndian32(ihdr, static_cast<std::uint32_t>(safeH));
    ihdr.push_back(8u); // bit depth
    ihdr.push_back(6u); // RGBA
    ihdr.push_back(0u); // deflate
    ihdr.push_back(0u); // adaptive filter
    ihdr.push_back(0u); // no interlace
    appendPngChunk(png, "IHDR", ihdr);
    appendPngChunk(png, "IDAT", zlibData);
    appendPngChunk(png, "IEND", {});

    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("Failed to write atlas page PNG: " + filePath.string());
    }
    out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    if (!out) {
        throw std::runtime_error("I/O error writing atlas page PNG: " + filePath.string());
    }
}

void removeStaleAtlasFiles(const fs::path& outputDir,
                           const std::string& packFileName,
                           const TexturePackerSettings& settings) {
    std::error_code ec;
    fs::remove(outputDir / (packFileName + settings.atlasExtension), ec);
    const std::string extSuffix = "." + settings.outputFormat;
    fs::remove(outputDir / (packFileName + extSuffix), ec);
    for (int pageIdx = 2; pageIdx <= 1024; ++pageIdx) {
        const fs::path pagePath =
            outputDir / (packFileName + std::to_string(pageIdx) + extSuffix);
        if (!fs::exists(pagePath, ec)) {
            break;
        }
        fs::remove(pagePath, ec);
    }
}

std::vector<PackedPage> packRectanglesIntoPages(std::vector<PackedInputImage> images,
                                                const TexturePackerSettings& settings) {
    const int padX = std::max(0, settings.paddingX);
    const int padY = std::max(0, settings.paddingY);
    const int edgeX = settings.edgePadding ? padX : 0;
    const int edgeY = settings.edgePadding ? padY : 0;
    const int maxW = std::max(1, settings.maxWidth);
    const int maxH = std::max(1, settings.maxHeight);

    // With pot + fast enabled, LibGDX sorts by width descending (otherwise height descending).
    if (settings.fast && settings.pot) {
        std::sort(images.begin(), images.end(),
                  [](const PackedInputImage& a, const PackedInputImage& b) {
                      if (a.width != b.width) return a.width > b.width;
                      if (a.height != b.height) return a.height > b.height;
                      return a.regionName < b.regionName;
                  });
    } else {
        std::sort(images.begin(), images.end(),
                  [](const PackedInputImage& a, const PackedInputImage& b) {
                      if (a.height != b.height) return a.height > b.height;
                      if (a.width != b.width) return a.width > b.width;
                      return a.regionName < b.regionName;
                  });
    }

    struct Shelf {
        int y = 0;
        int height = 0;
        int cursorX = 0;
    };
    struct OpenPage {
        std::vector<Shelf> shelves;
        int nextShelfY = 0;
        int usedW = 0;
        int usedH = 0;
        std::vector<PlacedRegion> regions;
    };

    std::vector<OpenPage> openPages;

    for (const auto& img : images) {
        const bool fitsNormal = (edgeX + img.width + edgeX <= maxW) &&
                                (edgeY + img.height + edgeY <= maxH);
        const bool fitsRotated = settings.rotation &&
                                 (edgeX + img.height + edgeX <= maxW) &&
                                 (edgeY + img.width + edgeY <= maxH);
        if (!fitsNormal && !fitsRotated) {
            throw std::runtime_error("Image is too large for max atlas dimensions (" +
                                     std::to_string(maxW) + "x" + std::to_string(maxH) + "): " +
                                     img.filePath.string());
        }

        const bool rotate = !fitsNormal && fitsRotated;
        const int placeW = rotate ? img.height : img.width;
        const int placeH = rotate ? img.width : img.height;
        const int stepW = placeW + padX;
        const int stepH = placeH + padY;

        bool placed = false;
        for (auto& page : openPages) {
            for (auto& shelf : page.shelves) {
                if (placeH <= shelf.height && shelf.cursorX + placeW + edgeX <= maxW) {
                    PlacedRegion reg;
                    reg.image = img;
                    reg.x = shelf.cursorX;
                    reg.y = shelf.y;
                    reg.rotated = rotate;
                    page.regions.push_back(std::move(reg));
                    shelf.cursorX += stepW;
                    page.usedW = std::max(page.usedW, shelf.cursorX - padX + edgeX);
                    page.usedH = std::max(page.usedH, shelf.y + shelf.height + edgeY);
                    placed = true;
                    break;
                }
            }
            if (placed) break;

            const int shelfY = page.shelves.empty() ? edgeY : page.nextShelfY;
            if (shelfY + placeH + edgeY <= maxH && edgeX + placeW + edgeX <= maxW) {
                Shelf shelf;
                shelf.y = shelfY;
                shelf.height = placeH;
                shelf.cursorX = edgeX + stepW;
                page.shelves.push_back(shelf);
                page.nextShelfY = shelfY + stepH;

                PlacedRegion reg;
                reg.image = img;
                reg.x = edgeX;
                reg.y = shelfY;
                reg.rotated = rotate;
                page.regions.push_back(std::move(reg));
                page.usedW = std::max(page.usedW, edgeX + placeW + edgeX);
                page.usedH = std::max(page.usedH, shelfY + placeH + edgeY);
                placed = true;
                break;
            }
        }

        if (!placed) {
            OpenPage page;
            Shelf shelf;
            shelf.y = edgeY;
            shelf.height = placeH;
            shelf.cursorX = edgeX + stepW;
            page.shelves.push_back(shelf);
            page.nextShelfY = edgeY + stepH;

            PlacedRegion reg;
            reg.image = img;
            reg.x = edgeX;
            reg.y = edgeY;
            reg.rotated = rotate;
            page.regions.push_back(std::move(reg));
            page.usedW = edgeX + placeW + edgeX;
            page.usedH = edgeY + placeH + edgeY;
            openPages.push_back(std::move(page));
        }
    }

    std::vector<PackedPage> pages;
    pages.reserve(openPages.size());
    for (auto& op : openPages) {
        PackedPage page;
        page.width = adjustPageDimension(op.usedW, settings.minWidth, maxW,
                                         settings.pot, settings.multipleOfFour);
        page.height = adjustPageDimension(op.usedH, settings.minHeight, maxH,
                                          settings.pot, settings.multipleOfFour);
        if (settings.square) {
            const int side = std::min(std::max(page.width, page.height), std::min(maxW, maxH));
            page.width = side;
            page.height = side;
        }
        page.regions = std::move(op.regions);
        pages.push_back(std::move(page));
    }
    return pages;
}

void defaultTexturePackerProcess(const TexturePackerSettings& settings,
                                 const std::string& input,
                                 const std::string& output,
                                 const std::string& packFileName) {
    const fs::path inputDir(input);
    const fs::path outputDir(output);
    std::error_code ec;
    if (!fs::exists(inputDir, ec) || !fs::is_directory(inputDir, ec)) {
        throw std::runtime_error("Input image directory does not exist: " + input);
    }

    fs::create_directories(outputDir, ec);
    removeStaleAtlasFiles(outputDir, packFileName, settings);

    std::vector<fs::path> allFiles;
    collectFileTree(inputDir, allFiles);
    std::sort(allFiles.begin(), allFiles.end());

    std::vector<PackedInputImage> images;
    for (const fs::path& filePath : allFiles) {
        const std::string fileName = filePath.filename().string();
        const std::string ext = gdx::str::toLower(kotlinFileExtension(fileName));
        if (ext != "png" && ext != "jpg" && ext != "jpeg") {
            continue;
        }

        int imgW = 0;
        int imgH = 0;
        readImageDimensions(filePath, imgW, imgH);

        fs::path relPath = fs::relative(filePath, inputDir, ec);
        if (ec) {
            relPath = filePath.filename();
        }
        std::string relGeneric = settings.flattenPaths
                                     ? fileName
                                     : relPath.generic_string();
        if (!settings.combineSubdirectories && relGeneric.find('/') != std::string::npos) {
            continue;
        }

        // Strip file extension.
        const std::size_t dotPos = relGeneric.rfind('.');
        std::string regionName =
            (dotPos == std::string::npos) ? relGeneric : relGeneric.substr(0, dotPos);

        bool isNinePatch = false;
        if (ext == "png" && gdx::str::endsWith(regionName, ".9")) {
            isNinePatch = true;
            regionName = regionName.substr(0, regionName.size() - 2);
        }

        int regionIndex = -1;
        if (settings.useIndexes) {
            const std::size_t underscore = regionName.rfind('_');
            if (underscore != std::string::npos && underscore + 1 < regionName.size()) {
                const std::string suffix = regionName.substr(underscore + 1);
                const bool allDigits = std::all_of(suffix.begin(), suffix.end(), [](unsigned char ch) {
                    return std::isdigit(ch) != 0;
                });
                if (allDigits) {
                    if (auto parsedIdx = gdx::str::toIntOrNull(suffix)) {
                        regionIndex = *parsedIdx;
                        regionName = regionName.substr(0, underscore);
                    }
                }
            }
        }

        PackedInputImage entry;
        entry.filePath = filePath;
        entry.regionName = std::move(regionName);
        entry.index = regionIndex;
        entry.isNinePatch = isNinePatch;
        entry.originalWidth = isNinePatch ? std::max(1, imgW - 2) : imgW;
        entry.originalHeight = isNinePatch ? std::max(1, imgH - 2) : imgH;
        entry.width = entry.originalWidth;
        entry.height = entry.originalHeight;
        images.push_back(std::move(entry));
    }

    if (images.empty()) {
        return;
    }

    const std::vector<PackedPage> pages = packRectanglesIntoPages(std::move(images), settings);

    const std::string filterMinStr = settings.filterMinName.empty()
                                         ? TexturePackerSettings::textureFilterName(settings.filterMin)
                                         : settings.filterMinName;
    const std::string filterMagStr = settings.filterMagName.empty()
                                         ? TexturePackerSettings::textureFilterName(settings.filterMag)
                                         : settings.filterMagName;
    const std::string repeatStr =
        (settings.wrapX == "Repeat" && settings.wrapY == "Repeat")
            ? "xy"
            : (settings.wrapX == "Repeat" ? "x" : (settings.wrapY == "Repeat" ? "y" : "none"));

    std::ostringstream atlasOut;
    for (std::size_t i = 0; i < pages.size(); ++i) {
        const PackedPage& page = pages[i];
        const std::string pageImageName =
            (i == 0 ? packFileName : (packFileName + std::to_string(i + 1))) + "." +
            settings.outputFormat;

        writeMinimalPngPage(outputDir / pageImageName, page.width, page.height);

        atlasOut << "\n" << pageImageName << "\n";
        atlasOut << "size: " << page.width << "," << page.height << "\n";
        atlasOut << "format: " << settings.format << "\n";
        atlasOut << "filter: " << filterMinStr << "," << filterMagStr << "\n";
        atlasOut << "repeat: " << repeatStr << "\n";

        for (const auto& reg : page.regions) {
            atlasOut << reg.image.regionName << "\n";
            atlasOut << "  rotate: " << (reg.rotated ? "true" : "false") << "\n";
            atlasOut << "  xy: " << reg.x << ", " << reg.y << "\n";
            atlasOut << "  size: " << reg.image.width << ", " << reg.image.height << "\n";
            if (reg.image.isNinePatch) {
                atlasOut << "  split: 0, 0, 0, 0\n";
            }
            atlasOut << "  orig: " << reg.image.originalWidth << ", "
                     << reg.image.originalHeight << "\n";
            atlasOut << "  offset: 0, 0\n";
            atlasOut << "  index: " << reg.image.index << "\n";
        }
    }

    const fs::path atlasPath = outputDir / (packFileName + settings.atlasExtension);
    std::ofstream atlasFile(atlasPath, std::ios::binary | std::ios::trunc);
    if (!atlasFile) {
        throw std::runtime_error("Failed to write atlas file: " + atlasPath.string());
    }
    const std::string atlasText = atlasOut.str();
    atlasFile.write(atlasText.data(), static_cast<std::streamsize>(atlasText.size()));
    if (!atlasFile) {
        throw std::runtime_error("I/O error writing atlas file: " + atlasPath.string());
    }
}

} // namespace

// ============================================================================
// TexturePackerSettings
// ============================================================================

gdx::Texture::TextureFilter TexturePackerSettings::parseTextureFilter(
    std::string_view name,
    gdx::Texture::TextureFilter fallback) {
    if (gdx::str::equalsIgnoreCase(name, "Nearest")) {
        return gdx::Texture::TextureFilter::Nearest;
    }
    if (gdx::str::equalsIgnoreCase(name, "Linear")) {
        return gdx::Texture::TextureFilter::Linear;
    }
    if (gdx::str::startsWith(name, "MipMap", true)) {
        return gdx::Texture::TextureFilter::MipMapLinearLinear;
    }
    return fallback;
}

std::string TexturePackerSettings::textureFilterName(gdx::Texture::TextureFilter filter) {
    switch (filter) {
        case gdx::Texture::TextureFilter::Nearest:
            return "Nearest";
        case gdx::Texture::TextureFilter::Linear:
            return "Linear";
        case gdx::Texture::TextureFilter::MipMapLinearLinear:
            return "MipMapLinearLinear";
    }
    return "MipMapLinearLinear";
}

nlohmann::json TexturePackerSettings::toJson() const {
    return nlohmann::json{
        {"pot", pot},
        {"multipleOfFour", multipleOfFour},
        {"paddingX", paddingX},
        {"paddingY", paddingY},
        {"edgePadding", edgePadding},
        {"duplicatePadding", duplicatePadding},
        {"rotation", rotation},
        {"minWidth", minWidth},
        {"minHeight", minHeight},
        {"maxWidth", maxWidth},
        {"maxHeight", maxHeight},
        {"square", square},
        {"stripWhitespaceX", stripWhitespaceX},
        {"stripWhitespaceY", stripWhitespaceY},
        {"alphaThreshold", alphaThreshold},
        {"filterMin", filterMinName.empty() ? textureFilterName(filterMin) : filterMinName},
        {"filterMag", filterMagName.empty() ? textureFilterName(filterMag) : filterMagName},
        {"wrapX", wrapX},
        {"wrapY", wrapY},
        {"format", format},
        {"alias", alias},
        {"outputFormat", outputFormat},
        {"jpegQuality", jpegQuality},
        {"ignoreBlankImages", ignoreBlankImages},
        {"fast", fast},
        {"debug", debug},
        {"combineSubdirectories", combineSubdirectories},
        {"flattenPaths", flattenPaths},
        {"premultiplyAlpha", premultiplyAlpha},
        {"useIndexes", useIndexes},
        {"bleed", bleed},
        {"bleedIterations", bleedIterations},
        {"limitMemory", limitMemory},
        {"grid", grid},
        {"scale", scale},
        {"atlasExtension", atlasExtension},
        {"prettyPrint", prettyPrint},
        {"legacyOutput", legacyOutput}
    };
}

TexturePackerSettings TexturePackerSettings::fromJson(const nlohmann::json& j) {
    TexturePackerSettings s;
    if (!j.is_object()) {
        return s;
    }

    auto readBool = [&](const char* key, bool& target) {
        if (j.contains(key) && j[key].is_boolean()) {
            target = j[key].get<bool>();
        }
    };
    auto readInt = [&](const char* key, int& target) {
        if (j.contains(key) && j[key].is_number()) {
            target = j[key].get<int>();
        }
    };
    auto readFloat = [&](const char* key, float& target) {
        if (j.contains(key) && j[key].is_number()) {
            target = j[key].get<float>();
        }
    };
    auto readString = [&](const char* key, std::string& target) {
        if (j.contains(key) && j[key].is_string()) {
            target = j[key].get<std::string>();
        }
    };

    readBool("pot", s.pot);
    readBool("multipleOfFour", s.multipleOfFour);
    readInt("paddingX", s.paddingX);
    readInt("paddingY", s.paddingY);
    readBool("edgePadding", s.edgePadding);
    readBool("duplicatePadding", s.duplicatePadding);
    readBool("rotation", s.rotation);
    readInt("minWidth", s.minWidth);
    readInt("minHeight", s.minHeight);
    readInt("maxWidth", s.maxWidth);
    readInt("maxHeight", s.maxHeight);
    readBool("square", s.square);
    readBool("stripWhitespaceX", s.stripWhitespaceX);
    readBool("stripWhitespaceY", s.stripWhitespaceY);
    readInt("alphaThreshold", s.alphaThreshold);
    if (j.contains("filterMin") && j["filterMin"].is_string()) {
        s.filterMinName = j["filterMin"].get<std::string>();
        s.filterMin = parseTextureFilter(s.filterMinName, s.filterMin);
    }
    if (j.contains("filterMag") && j["filterMag"].is_string()) {
        s.filterMagName = j["filterMag"].get<std::string>();
        s.filterMag = parseTextureFilter(s.filterMagName, s.filterMag);
    }
    readString("wrapX", s.wrapX);
    readString("wrapY", s.wrapY);
    readString("format", s.format);
    readBool("alias", s.alias);
    readString("outputFormat", s.outputFormat);
    readFloat("jpegQuality", s.jpegQuality);
    readBool("ignoreBlankImages", s.ignoreBlankImages);
    readBool("fast", s.fast);
    readBool("debug", s.debug);
    readBool("combineSubdirectories", s.combineSubdirectories);
    readBool("flattenPaths", s.flattenPaths);
    readBool("premultiplyAlpha", s.premultiplyAlpha);
    readBool("useIndexes", s.useIndexes);
    readBool("bleed", s.bleed);
    readInt("bleedIterations", s.bleedIterations);
    readBool("limitMemory", s.limitMemory);
    readBool("grid", s.grid);
    if (j.contains("scale")) {
        if (j["scale"].is_number()) {
            s.scale = j["scale"].get<float>();
        } else if (j["scale"].is_array() && !j["scale"].empty() && j["scale"][0].is_number()) {
            s.scale = j["scale"][0].get<float>();
        }
    }
    readString("atlasExtension", s.atlasExtension);
    readBool("prettyPrint", s.prettyPrint);
    readBool("legacyOutput", s.legacyOutput);
    return s;
}

// ============================================================================
// TexturePacker
// ============================================================================

void TexturePacker::process(const TexturePackerSettings& settings,
                            const std::string& input,
                            const std::string& output,
                            const std::string& packFileName) {
    ProcessFunction customFn;
    {
        std::lock_guard<std::mutex> lock(processHookMutex());
        customFn = processHookStorage();
    }
    if (customFn) {
        customFn(settings, input, output, packFileName);
        return;
    }
    defaultTexturePackerProcess(settings, input, output, packFileName);
}

void TexturePacker::setProcessFunction(ProcessFunction fn) {
    std::lock_guard<std::mutex> lock(processHookMutex());
    processHookStorage() = std::move(fn);
}

void TexturePacker::resetProcessFunction() {
    std::lock_guard<std::mutex> lock(processHookMutex());
    processHookStorage() = {};
}

// ============================================================================
// ImagePacker
// ============================================================================

const std::vector<std::string>& ImagePacker::imageExtensions() {
    static const std::vector<std::string> kExtensions = {"png", "jpg", "jpeg"};
    return kExtensions;
}

TexturePackerSettings ImagePacker::getDefaultSettings() {
    TexturePackerSettings settings;

    // Some chipsets (e.g. NVIDIA Tegra 3) do not support non-power-of-two texture sizes,
    // and certain chipsets only support up to 2048x2048 textures.
    settings.maxWidth = 2048;
    settings.maxHeight = 2048;

    // Trying to disable the subdirectory combine led to worse results.
    settings.combineSubdirectories = true;
    settings.pot = true; // powers of two only for width/height, default anyway, repeat for clarity
    settings.fast = true; // with pot on this just sorts by width
    // settings.rotation - do not set. Allows rotation, potentially packing tighter.
    //     Proper rendering is mostly automatic - except borders which overwrite rotation.

    // Set additional padding and enable duplicatePadding to prevent image edges from bleeding
    // into each other due to mipmapping.
    settings.paddingX = 8;
    settings.paddingY = 8;
    settings.duplicatePadding = true;
    settings.filterMin = gdx::Texture::TextureFilter::MipMapLinearLinear;
    settings.filterMinName = "MipMapLinearLinear";
    // This is changed to Linear if the folder name ends in `Icons` - see `suffixUsingLinear`.
    settings.filterMag = gdx::Texture::TextureFilter::MipMapLinearLinear;
    settings.filterMagName = "MipMapLinearLinear";
    return settings;
}

void ImagePacker::packImages(bool isRunFromJAR, const std::string& dataDirectory) {
    const std::int64_t startTime = gdx::currentTimeMillis();

    std::vector<std::function<void()>> packingJobs;

    // Scan for Image folders and build one atlas each
    if (!isRunFromJAR) {
        packingJobs.emplace_back([]() {
            packImagesPerMod(builtinImageSourcePath, builtinAtlasDestinationPath,
                             getDefaultSettings());
        });
    }

    // Pack for mods
    const fs::path modDirectory = fs::path(dataDirectory) / modsBasePath;
    std::error_code ec;
    if (fs::exists(modDirectory, ec) && fs::is_directory(modDirectory, ec)) {
        for (const auto& entry : fs::directory_iterator(modDirectory, ec)) {
            const fs::path modPath = entry.path();
            if (isFileHidden(modPath)) continue;

            const std::string modPathStr = modPath.string();
            const std::string modName = modPath.filename().string();
            packingJobs.emplace_back([modPathStr, modName]() {
                try {
                    packImagesPerMod(modPathStr, modPathStr, getDefaultSettings());
                } catch (const std::exception& ex) {
                    const std::string topMsg = ex.what() ? std::string(ex.what()) : std::string();
                    const std::string innerMsg = findInnermostExceptionMessage(ex);
                    if (innerMsg.empty() || innerMsg == topMsg) {
                        utils::Log::error("Exception in ImagePacker for mod " + modName + ": " +
                                          topMsg);
                    } else {
                        utils::Log::error("Exception in ImagePacker for mod " + modName + ": " +
                                          topMsg + " (" + innerMsg + ")");
                    }
                } catch (...) {
                    utils::Log::error("Exception in ImagePacker for mod " + modName +
                                      ": unknown exception");
                }
            });
        }
    }

    utils::Concurrency::parallelize(packingJobs, true);

    const std::int64_t texturePackingTime = gdx::currentTimeMillis() - startTime;
    utils::debug("Packing textures - %sms", texturePackingTime);
}

void ImagePacker::packImagesPerMod(const std::string& input, const std::string& output) {
    packImagesPerMod(input, output, getDefaultSettings());
}

void ImagePacker::packImagesPerMod(const std::string& input,
                                   const std::string& output,
                                   TexturePackerSettings defaultSettings) {
    const fs::path baseDir(input);
    std::error_code ec;
    // So we don't run this from within a packaged distribution without source Image folders.
    if (!fs::exists(baseDir / imagesPathBase, ec) && !fs::exists(baseDir / existCheck2, ec)) {
        return;
    }

    std::vector<std::string> atlasList;
    for (const auto& [folder, packFileName] : imageFolders(input)) {
        atlasList.push_back(packFileName);
        if (gdx::str::endsWith(folder, suffixUsingLinear)) {
            defaultSettings.filterMag = gdx::Texture::TextureFilter::Linear;
            defaultSettings.filterMagName = "Linear";
        } else {
            defaultSettings.filterMag = gdx::Texture::TextureFilter::MipMapLinearLinear;
            defaultSettings.filterMagName = "MipMapLinearLinear";
        }
        packImagesIfOutdated(defaultSettings, folder, output, packFileName);
    }

    const fs::path listFile = fs::path(output) / atlasListFileName;
    if (atlasList.empty()) {
        fs::remove(listFile, ec);
    } else {
        std::sort(atlasList.begin(), atlasList.end());
        // Emit standard JSON array (quoted strings) so both strict nlohmann::json readers
        // (ImageGetter / RulesetValidator / AtlasPreview) and LibGDX Json parse it cleanly.
        const std::string serialized = nlohmann::json(atlasList).dump();
        gdx::FileHandle(listFile.string(), gdx::FileType::Absolute).writeString(serialized, false, "UTF-8");
    }
}

void ImagePacker::packImagesIfOutdated(const TexturePackerSettings& defaultSettings,
                                       const std::string& input,
                                       const std::string& output,
                                       const std::string& packFileName) {
    const fs::path outputDir(output);
    const fs::path atlasFile = outputDir / (packFileName + ".atlas");
    const fs::path pngFile = outputDir / (packFileName + ".png");

    std::error_code ec;
    if (fs::exists(atlasFile, ec) && fs::exists(pngFile, ec)) {
        std::int64_t atlasModTime = 0;
        std::int64_t atlasCreateTime = 0;
        getFileTimestampsMillis(atlasFile, atlasModTime, atlasCreateTime);

        std::vector<fs::path> treeFiles;
        collectFileTree(fs::path(input), treeFiles);

        const auto& exts = imageExtensions();
        const bool anyNewer = std::any_of(treeFiles.begin(), treeFiles.end(), [&](const fs::path& it) {
            const std::string fileName = it.filename().string();
            const std::string ext = kotlinFileExtension(fileName);
            const bool isRelevant = gdx::contains(exts, ext) || fileName == settingsFileName;
            if (!isRelevant) return false;

            std::int64_t modTime = 0;
            std::int64_t createdAt = 0;
            if (!getFileTimestampsMillis(it, modTime, createdAt)) {
                return false;
            }
            return modTime > atlasModTime || createdAt > atlasModTime;
        });

        if (!anyNewer) {
            return;
        }
    }

    // An image folder can optionally have a TexturePacker settings file
    const fs::path settingsFile = fs::path(input) / settingsFileName;
    TexturePackerSettings settings = defaultSettings;
    if (fs::exists(settingsFile, ec)) {
        const gdx::FileHandle handle(settingsFile.string(), gdx::FileType::Absolute);
        const nlohmann::json parsed = unciv::json::json().parseFile(handle);
        settings = TexturePackerSettings::fromJson(parsed);
    }

    TexturePacker::process(settings, input, output, packFileName);
}

std::vector<ImagePacker::ImageFolderResult> ImagePacker::imageFolders(const std::string& parentPath) {
    std::vector<ImageFolderResult> results;
    const fs::path parent(parentPath);
    std::error_code ec;
    if (!fs::exists(parent, ec) || !fs::is_directory(parent, ec)) {
        return results;
    }

    for (const auto& entry : fs::directory_iterator(parent, ec)) {
        std::error_code dirEc;
        if (!entry.is_directory(dirEc)) continue;

        const std::string folderName = entry.path().filename().string();
        if (kotlinFileNameWithoutExtension(folderName) != imagesPathBase) continue;

        const std::string atlasName =
            (folderName == imagesPathBase) ? std::string("game") : kotlinFileExtension(folderName);
        results.push_back(ImageFolderResult{entry.path().string(), atlasName});
    }
    return results;
}

void ImagePacker::registerDesktopLauncherHooks() {
    auto hooks = DesktopLauncher::getRuntimeHooks();
    if (!hooks.packImagesPerMod) {
        hooks.packImagesPerMod = [](const std::string& input, const std::string& output) {
            ImagePacker::packImagesPerMod(input, output);
        };
    }
    if (!hooks.packImages) {
        hooks.packImages = [](bool isRunFromJar, const std::string& dataDirectory) {
            ImagePacker::packImages(isRunFromJar, dataDirectory);
        };
    }
    DesktopLauncher::setRuntimeHooks(std::move(hooks));
}

namespace {
struct ImagePackerHookRegistrar {
    ImagePackerHookRegistrar() { ImagePacker::registerDesktopLauncherHooks(); }
};
const ImagePackerHookRegistrar kImagePackerHookRegistrar{};
} // namespace

} // namespace unciv::app::desktop
