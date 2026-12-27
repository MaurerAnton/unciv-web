#include "unciv/models/translations/TranslationFileReader.hpp"

#include "gdx/Gdx.hpp"

#include <cctype>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace unciv::models::translations {

namespace {

// Decodes one UTF-8 codepoint starting at `pos` and advances `pos`.
char32_t decodeUtf8At(std::string_view s, std::size_t& pos) noexcept {
    const unsigned char b0 = static_cast<unsigned char>(s[pos]);
    if (b0 < 0x80U) {
        ++pos;
        return static_cast<char32_t>(b0);
    }
    if ((b0 & 0xE0U) == 0xC0U && pos + 1 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        if ((b1 & 0xC0U) == 0x80U) {
            pos += 2;
            return ((static_cast<char32_t>(b0 & 0x1FU) << 6) | static_cast<char32_t>(b1 & 0x3FU));
        }
    } else if ((b0 & 0xF0U) == 0xE0U && pos + 2 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(s[pos + 2]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U) {
            pos += 3;
            return ((static_cast<char32_t>(b0 & 0x0FU) << 12) |
                    (static_cast<char32_t>(b1 & 0x3FU) << 6) |
                    static_cast<char32_t>(b2 & 0x3FU));
        }
    } else if ((b0 & 0xF8U) == 0xF0U && pos + 3 < s.size()) {
        const unsigned char b1 = static_cast<unsigned char>(s[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(s[pos + 2]);
        const unsigned char b3 = static_cast<unsigned char>(s[pos + 3]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U && (b3 & 0xC0U) == 0x80U) {
            pos += 4;
            return ((static_cast<char32_t>(b0 & 0x07U) << 18) |
                    (static_cast<char32_t>(b1 & 0x3FU) << 12) |
                    (static_cast<char32_t>(b2 & 0x3FU) << 6) |
                    static_cast<char32_t>(b3 & 0x3FU));
        }
    }
    ++pos;
    return static_cast<char32_t>(b0);
}

// Mirrors Kotlin Char.isWhitespace() (Java Character.isWhitespace + Unicode space separators).
bool isUnicodeWhitespace(char32_t cp) noexcept {
    if (cp <= 0x20U) {
        return cp == 0x09U || cp == 0x0AU || cp == 0x0BU || cp == 0x0CU || cp == 0x0DU ||
               cp == 0x1CU || cp == 0x1DU || cp == 0x1EU || cp == 0x1FU || cp == 0x20U;
    }
    if (cp == 0x85U || cp == 0xA0U || cp == 0x1680U || cp == 0x2028U || cp == 0x2029U ||
        cp == 0x202FU || cp == 0x205FU || cp == 0x3000U) {
        return true;
    }
    return cp >= 0x2000U && cp <= 0x200AU;
}

bool isUnicodeBlank(std::string_view line) noexcept {
    std::size_t pos = 0;
    while (pos < line.size()) {
        const char32_t cp = decodeUtf8At(line, pos);
        if (!isUnicodeWhitespace(cp)) return false;
    }
    return true;
}

// Strips a leading UTF-8 BOM (EF BB BF) if present.
std::string_view stripUtf8Bom(std::string_view text) noexcept {
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEFU &&
        static_cast<unsigned char>(text[1]) == 0xBBU &&
        static_cast<unsigned char>(text[2]) == 0xBFU) {
        return text.substr(3);
    }
    return text;
}

// Splits text into lines identically to Java BufferedReader.readLine() / lineSequence():
// recognizes "\r\n", "\n", and "\r", and does not emit an extra empty line after a final terminator.
std::vector<std::string> splitBufferedReaderLines(std::string_view content) {
    std::vector<std::string> lines;
    std::size_t pos = 0;
    const std::size_t len = content.size();
    while (pos < len) {
        const std::size_t lineStart = pos;
        while (pos < len && content[pos] != '\n' && content[pos] != '\r') {
            ++pos;
        }
        lines.emplace_back(content.substr(lineStart, pos - lineStart));
        if (pos < len) {
            if (content[pos] == '\r') {
                ++pos;
                if (pos < len && content[pos] == '\n') {
                    ++pos;
                }
            } else if (content[pos] == '\n') {
                ++pos;
            }
        }
    }
    return lines;
}

// Reads raw bytes from a FileHandle into a UTF-8 string, throwing if the file cannot be opened.
std::string readRawFileStrict(const gdx::FileHandle& file) {
    std::ifstream in(file.resolvedPath(), std::ios::binary);
    if (!in.is_open()) {
        throw std::runtime_error("Error reading file: " + file.path());
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    return oss.str();
}

} // namespace

bool TranslationFileReader::isCommentLine(std::string_view line) {
    return isUnicodeBlank(line) ||
           gdx::str::startsWith(line, "#") ||
           gdx::str::startsWith(line, " #") ||
           !gdx::str::contains(line, keyValueSeparator);
}

gdx::OrderedMap<std::string, std::string> TranslationFileReader::read(const gdx::FileHandle& file) {
    const std::string raw = readRawFileStrict(file);
    return readFromString(raw);
}

gdx::OrderedMap<std::string, std::string> TranslationFileReader::readFromString(
    std::string_view content) {
    gdx::OrderedMap<std::string, std::string> translations;
    // Skip a leading UTF-8 BOM (EF BB BF / U+FEFF); editors such as Notepad can write one.
    const std::string_view stripped = stripUtf8Bom(content);
    const std::vector<std::string> lines = splitBufferedReaderLines(stripped);

    for (const std::string& line : lines) {
        if (isCommentLine(line)) continue;
        const std::size_t sepPos = line.find(keyValueSeparator);
        if (sepPos == std::string::npos) continue;

        const std::string_view rawKey(line.data(), sepPos);
        const std::string_view rawValue(
            line.data() + sepPos + keyValueSeparator.size(),
            line.size() - sepPos - keyValueSeparator.size());

        // If the value is empty, this means the entry has not been translated yet.
        if (!rawValue.empty()) {
            // A literal "" means the translation is intentionally the empty string.
            std::string value = (rawValue == "\"\"")
                                    ? std::string()
                                    : gdx::str::replaceAll(rawValue, "\\n", "\n");
            std::string key = gdx::str::replaceAll(rawKey, "\\n", "\n");
            translations.insertOrAssign(std::move(key), std::move(value));
        }
    }

    // TranslationFileWriter avoids offering the template for UniqueType.Comment, so hardcode this:
    translations.insertOrAssign(std::string(commentUniqueText), "[comment]");
    return translations;
}

std::unordered_map<std::string, CompletionPercentage> TranslationFileReader::readLanguagePercentages() {
    const gdx::FileHandle percentageFile =
        gdx::Gdx::files().internal(std::string(percentagesFileLocation));
    return readLanguagePercentages(percentageFile);
}

std::unordered_map<std::string, CompletionPercentage> TranslationFileReader::readLanguagePercentages(
    const gdx::FileHandle& percentageFile) {
    std::unordered_map<std::string, CompletionPercentage> hashmap;
    hashmap.reserve(50);
    if (!percentageFile.exists()) return hashmap;

    const std::string raw = percentageFile.readString(std::string(charset));
    const std::vector<std::string> lines = splitBufferedReaderLines(stripUtf8Bom(raw));
    for (const std::string& line : lines) {
        if (isCommentLine(line)) continue;
        const std::vector<std::string> splitLine = gdx::str::split(line, keyValueSeparator);
        const auto value = (splitLine.size() > 1)
                               ? CompletionPercentage::parse(splitLine[1])
                               : std::nullopt;
        if (value.has_value()) {
            hashmap[splitLine[0]] = *value;
        }
    }
    return hashmap;
}

std::optional<std::vector<std::string>> TranslationFileReader::readTemplateLines() {
    const gdx::FileHandle templateFile =
        gdx::Gdx::files().internal(std::string(templateFileLocation));
    return readTemplateLines(templateFile);
}

std::optional<std::vector<std::string>> TranslationFileReader::readTemplateLines(
    const gdx::FileHandle& templateFile) {
    if (!templateFile.exists()) return std::nullopt;
    const std::string raw = templateFile.readString(std::string(charset));
    return splitBufferedReaderLines(stripUtf8Bom(raw));
}

bool isCommentLine(std::string_view line) {
    return TranslationFileReader::isCommentLine(line);
}

} // namespace unciv::models::translations
