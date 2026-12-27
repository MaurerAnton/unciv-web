#include "desktop/UiElementDocsWriter.hpp"

#include "desktop/DesktopLauncher.hpp"
#include "gdx/KotlinCompat.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

namespace fs = std::filesystem;

namespace unciv::app::desktop {

namespace {

// Read lines mirroring Kotlin/Java File.readLines() (strips trailing '\r', omits empty trailing sentinel).
std::vector<std::string> readFileLines(const fs::path& filePath) {
    std::vector<std::string> lines;
    std::ifstream in(filePath, std::ios::binary);
    if (!in) {
        return lines;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(std::move(line));
    }
    return lines;
}

std::string readFileText(const fs::path& filePath) {
    std::ifstream in(filePath, std::ios::binary);
    if (!in) {
        return "";
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    return oss.str();
}

void writeFileText(const fs::path& filePath, const std::string& content) {
    std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
    if (!out) {
        return;
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

std::string takeLastWhileNotSlash(std::string_view path) {
    const std::size_t slash = path.rfind('/');
    if (slash == std::string_view::npos) {
        return std::string(path);
    }
    return std::string(path.substr(slash + 1));
}

// Maximum slice length fed into match_continuous regex checks around a keyword hit.
// Bounds backtracking depth so std::regex never overflows the stack on large source files.
constexpr std::size_t kRegexWindowSize = 4096;

} // namespace

std::vector<UiElementDocsWriter::ElementEntry> UiElementDocsWriter::extractElementsFromSource(
    std::string_view sourceText) {
    std::vector<ElementEntry> results;

    // 1. getUiBackground( [path =] "<path>" [, [default =] [[BaseScreen.]skinStrings.]<default>Shape ] [,)
    static const std::regex kBackgroundRegex(
        R"REGEX(getUiBackground\s*\(\s*(?:path\s*=\s*)?"([^"]*)"\s*(?:,\s*(?:default\s*=\s*)?(?:(?:BaseScreen\.)?skinStrings\.)?(.*)Shape\s*)?[,)])REGEX");

    // 2. getUIColor( [path =] "<path>" [, [default =] (Color(|colorFromRGB(|Color.valueOf(|Color.)<default> ] )
    static const std::regex kColorRegex(
        R"REGEX(getUIColor\s*\(\s*(?:path\s*=\s*)?"([^"]*)"\s*(?:,\s*(?:default\s*=\s*)?(?:Color\s*\(|colorFromRGB\s*\(|Color\.valueOf\(|Color\.)([^)]*)\s*)?\))REGEX");

    // 3. BorderedTable( [path =] "<path>" [, (?!defaultBgBorder =) [defaultBgShape =] [[BaseScreen.]skinStrings.]<defaultBgShape>Shape ] [, [defaultBgBorder =] [[BaseScreen.]skinStrings.]<defaultBgBorder>Shape ] )
    // Negative lookbehind `(?<!class )` is verified explicitly at each match position below.
    static const std::regex kBorderedTableRegex(
        R"REGEX(BorderedTable\s*\(\s*(?:path\s*=\s*)?"([^"]*)"\s*(?:,(?!\s*defaultBgBorder\s*=)\s*(?:defaultBgShape\s*=\s*)?(?:(?:BaseScreen\.)?skinStrings\.)?(.*)Shape\s*)?(?:,\s*(?:defaultBgBorder\s*=\s*)?(?:(?:BaseScreen\.)?skinStrings\.)?(.*)Shape\s*)?\))REGEX");

    const char* const beginPtr = sourceText.data();
    const std::size_t totalLen = sourceText.size();

    // Scan getUiBackground calls
    {
        std::size_t pos = 0;
        while ((pos = sourceText.find("getUiBackground", pos)) != std::string_view::npos) {
            const std::size_t sliceEnd = std::min(totalLen, pos + kRegexWindowSize);
            std::cmatch match;
            if (std::regex_search(beginPtr + pos, beginPtr + sliceEnd, match, kBackgroundRegex,
                                  std::regex_constants::match_continuous)) {
                std::optional<std::string> pathVal;
                std::optional<std::string> defaultVal;
                if (match[1].matched) pathVal = match[1].str();
                if (match[2].matched) defaultVal = match[2].str();
                results.emplace_back(std::move(pathVal), std::move(defaultVal));
                pos += std::max<std::size_t>(1, static_cast<std::size_t>(match.length()));
            } else {
                pos += 15; // length of "getUiBackground"
            }
        }
    }

    // Scan getUIColor calls
    {
        std::size_t pos = 0;
        while ((pos = sourceText.find("getUIColor", pos)) != std::string_view::npos) {
            const std::size_t sliceEnd = std::min(totalLen, pos + kRegexWindowSize);
            std::cmatch match;
            if (std::regex_search(beginPtr + pos, beginPtr + sliceEnd, match, kColorRegex,
                                  std::regex_constants::match_continuous)) {
                std::optional<std::string> pathVal;
                std::optional<std::string> defaultVal;
                if (match[1].matched) pathVal = match[1].str();
                if (match[2].matched) defaultVal = match[2].str();
                results.emplace_back(std::move(pathVal), std::move(defaultVal));
                pos += std::max<std::size_t>(1, static_cast<std::size_t>(match.length()));
            } else {
                pos += 10; // length of "getUIColor"
            }
        }
    }

    // Scan BorderedTable calls (ignoring `class BorderedTable(...)` declarations)
    {
        std::size_t pos = 0;
        while ((pos = sourceText.find("BorderedTable", pos)) != std::string_view::npos) {
            // Mirror `(?<!class )` negative lookbehind.
            if (pos >= 6 && sourceText.substr(pos - 6, 6) == "class ") {
                pos += 13; // length of "BorderedTable"
                continue;
            }
            const std::size_t sliceEnd = std::min(totalLen, pos + kRegexWindowSize);
            std::cmatch match;
            if (std::regex_search(beginPtr + pos, beginPtr + sliceEnd, match, kBorderedTableRegex,
                                  std::regex_constants::match_continuous)) {
                const std::optional<std::string> pathVal =
                    match[1].matched ? std::optional<std::string>(match[1].str()) : std::nullopt;
                const std::string bgShape =
                    match[2].matched ? match[2].str() : std::string("rectangleWithOutline");
                const std::string bgBorder =
                    match[3].matched ? match[3].str() : std::string("rectangleWithOutline");

                results.emplace_back(pathVal, bgShape);
                results.emplace_back(pathVal.value_or("null") + "Border", bgBorder);
                pos += std::max<std::size_t>(1, static_cast<std::size_t>(match.length()));
            } else {
                pos += 13; // length of "BorderedTable"
            }
        }
    }

    return results;
}

void UiElementDocsWriter::write() const {
    write(docPath, srcPath);
}

void UiElementDocsWriter::write(const std::string& targetDocPath,
                                const std::string& sourceRootPath) const {
    const fs::path docFile(targetDocPath);
    const fs::path srcFile(sourceRootPath);
    std::error_code ec;
    if (!fs::exists(srcFile, ec) || !docFile.has_parent_path() ||
        !fs::exists(docFile.parent_path(), ec)) {
        return;
    }

    const std::vector<std::string> originalLines =
        fs::exists(docFile, ec) ? readFileLines(docFile) : std::vector<std::string>{};

    const auto findLineIndex = [&](std::string_view marker) -> std::ptrdiff_t {
        for (std::size_t i = 0; i < originalLines.size(); ++i) {
            if (originalLines[i] == marker) {
                return static_cast<std::ptrdiff_t>(i);
            }
        }
        return -1;
    };

    const std::ptrdiff_t lineCount = static_cast<std::ptrdiff_t>(originalLines.size());
    const std::ptrdiff_t rawEnd = findLineIndex(endMarker);
    const std::ptrdiff_t endIndex = (rawEnd != -1) ? rawEnd : (lineCount - 1);
    const std::ptrdiff_t rawStart = findLineIndex(startMarker);
    const std::ptrdiff_t startIndex = (rawStart != -1) ? rawStart : (endIndex + 1);

    std::vector<std::string> elements;
    for (const auto& entry :
         fs::recursive_directory_iterator(srcFile, fs::directory_options::skip_permission_denied, ec)) {
        std::error_code fileEc;
        if (!entry.is_regular_file(fileEc)) continue;

        const std::string filePathStr = entry.path().string();
        if (!gdx::str::endsWith(filePathStr, ".kt")) continue;

        const std::string sourceText = readFileText(entry.path());
        const auto extractedPairs = extractElementsFromSource(sourceText);

        for (const auto& [pathOpt, defaultOpt] : extractedPairs) {
            const std::string name = pathOpt.has_value() ? takeLastWhileNotSlash(*pathOpt) : "";
            if (gdx::str::isBlank(name)) continue;

            const std::string& fullPath = *pathOpt;
            const std::string basePath = fullPath.substr(0, fullPath.size() - name.size());
            const std::string defaultStr = defaultOpt.value_or("null");
            elements.push_back("| " + basePath + " | " + name + " | " + defaultStr + " | |");
        }
    }

    // FileTreeWalk guarantees no specific order as it uses directory iteration.
    std::sort(elements.begin(), elements.end());
    elements.erase(std::unique(elements.begin(), elements.end()), elements.end());

    const std::size_t clampedStart = static_cast<std::size_t>(
        std::clamp<std::ptrdiff_t>(startIndex, 0, lineCount));
    const std::size_t clampedAfterEnd = static_cast<std::size_t>(
        std::clamp<std::ptrdiff_t>(endIndex + 1, 0, lineCount));

    std::vector<std::string> newLines;
    newLines.reserve(originalLines.size() + elements.size() + 4);
    newLines.insert(newLines.end(), originalLines.begin(),
                    originalLines.begin() + static_cast<std::ptrdiff_t>(clampedStart));
    newLines.emplace_back(startMarker);
    newLines.emplace_back("| Directory | Name | Default shape | Image |");
    newLines.emplace_back("|---|:---:|:---:|---|");
    newLines.insert(newLines.end(), elements.begin(), elements.end());
    newLines.emplace_back(endMarker);
    newLines.insert(newLines.end(),
                    originalLines.begin() + static_cast<std::ptrdiff_t>(clampedAfterEnd),
                    originalLines.end());

    writeFileText(docFile, gdx::str::join(newLines, "\n"));
}

void UiElementDocsWriter::registerDesktopLauncherHooks() {
    auto hooks = DesktopLauncher::getRuntimeHooks();
    if (!hooks.writeUiElementDocs) {
        hooks.writeUiElementDocs = []() { UiElementDocsWriter().write(); };
    }
    DesktopLauncher::setRuntimeHooks(std::move(hooks));
}

namespace {
struct UiElementDocsWriterHookRegistrar {
    UiElementDocsWriterHookRegistrar() { UiElementDocsWriter::registerDesktopLauncherHooks(); }
};
const UiElementDocsWriterHookRegistrar kUiElementDocsWriterHookRegistrar{};
} // namespace

} // namespace unciv::app::desktop
