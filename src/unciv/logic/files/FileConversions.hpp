#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"

#include <cstddef>
#include <cstdint>
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::logic::files {

/**
 * Compression, Base64 encoding, and transparent gzip+base64 / plain JSON I/O utilities.
 *
 * Mirrors `com.unciv.logic.files.FileConversions` 1:1 with self-contained RFC 1951 (DEFLATE),
 * RFC 1952 (GZIP), and RFC 4648 (Base64) codecs requiring no external native libraries.
 */
class FileConversions {
public:
    /** Gzip-compresses UTF-8 [data] and Base64-encodes the result. */
    static std::string zip(const std::string& data);

    /** Base64-decodes [data] and gzip-decompresses the resulting UTF-8 string. */
    static std::string unzip(const std::string& data);

    /** Plain RFC 4648 Base64 encoding (no gzip) - e.g. for encoding a checksum digest as text. */
    static std::string encode(const std::vector<std::uint8_t>& bytes);
    static std::string encode(const std::uint8_t* bytes, std::size_t length);

    /** Plain RFC 4648 Base64 decoding; throws `std::runtime_error` on invalid input. */
    static std::vector<std::uint8_t> decode(std::string_view base64Text);

    /** IEEE 802.3 CRC-32 checksum over [data] (used by GZIP and ZIP containers). */
    static std::uint32_t crc32(const std::uint8_t* data,
                               std::size_t length,
                               std::uint32_t initial = 0U) noexcept;

    /** Raw RFC 1951 DEFLATE compression (LZ77 + fixed Huffman). */
    static std::vector<std::uint8_t> deflateRaw(const std::uint8_t* data, std::size_t length);

    /**
     * Raw RFC 1951 INFLATE decompression supporting stored, fixed Huffman, and dynamic Huffman blocks.
     * If [bytesConsumed] is non-null, writes the exact number of input bytes consumed by the stream.
     * Throws `std::runtime_error` on malformed or truncated data.
     */
    static std::vector<std::uint8_t> inflateRaw(const std::uint8_t* data,
                                                std::size_t length,
                                                std::size_t* bytesConsumed = nullptr);

    /** RFC 1952 GZIP compression of raw bytes. */
    static std::vector<std::uint8_t> gzipCompress(const std::uint8_t* data, std::size_t length);

    /** RFC 1952 GZIP decompression of raw bytes; verifies header, CRC-32, and ISIZE. */
    static std::vector<std::uint8_t> gzipDecompress(const std::uint8_t* data, std::size_t length);

    /**
     * Reads [file] into plain JSON text, transparently gunzip+base64-decoding it if saved zipped,
     * otherwise falling back to reading it as plain UTF-8 JSON text.
     */
    static std::string readJsonText(const gdx::FileHandle& file);

    /**
     * Reads [input] into plain JSON text, transparently gunzip+base64-decoding it if encoded
     * that way, otherwise rolling back and interpreting the bytes as plain UTF-8 JSON text.
     */
    static std::string readJsonText(std::istream& input);

    /**
     * Reads [file] as JSON of type [T], transparently gunzip+base64-decoding it if that's how it
     * was saved - otherwise (or if that fails), falls back to reading it as plain JSON text.
     * Returns `std::nullopt` when the decoded input is empty.
     */
    template <typename T>
    static std::optional<T> readJson(const gdx::FileHandle& file) {
        const std::string text = readJsonText(file);
        if (gdx::str::trim(text).empty()) {
            return std::nullopt;
        }
        return unciv::json::json().fromJson<T>(text);
    }

    /**
     * Reads [input] as JSON of type [T], transparently gunzip+base64-decoding it if that's how it
     * was sent - otherwise (or if that fails), falls back to reading it as plain JSON text.
     * Returns `std::nullopt` when the decoded input is empty.
     */
    template <typename T>
    static std::optional<T> readJson(std::istream& input) {
        const std::string text = readJsonText(input);
        if (gdx::str::trim(text).empty()) {
            return std::nullopt;
        }
        return unciv::json::json().fromJson<T>(text);
    }

    /**
     * Writes [obj] as JSON to [file], gzip-compressing and base64-encoding it first if [shouldZip] is true.
     */
    template <typename T>
    static void writeJson(const gdx::FileHandle& file, const T& obj, bool shouldZip) {
        const std::string plainJson = unciv::json::json().toJson(obj);
        if (shouldZip) {
            file.writeString(zip(plainJson), false, "UTF-8");
        } else {
            file.writeString(plainJson, false, "UTF-8");
        }
    }
};

} // namespace unciv::logic::files
