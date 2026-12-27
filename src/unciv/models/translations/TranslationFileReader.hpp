#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/models/translations/CompletionPercentage.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::models::translations {

/**
 * Reads Unciv `.properties` translation files, completion percentages, and template lines.
 *
 * Mirrors com.unciv.models.translations.TranslationFileReader 1:1.
 */
class TranslationFileReader {
public:
    static constexpr std::string_view templateFileLocation = "jsons/translations/template.properties";
    static constexpr std::string_view percentagesFileLocation =
        "jsons/translations/completionPercentages.properties";
    static constexpr std::string_view charset = "UTF-8";
    static constexpr std::string_view keyValueSeparator = " = ";

    // Hardcoded UniqueType.Comment.text ("Comment [comment]") because TranslationFileWriter
    // intentionally omits offering a template for Comment uniques.
    static constexpr std::string_view commentUniqueText = "Comment [comment]";

    /**
     * Returns true if the line is blank, starts with '#' or " #", or lacks keyValueSeparator.
     * Mirrors String.isCommentLine().
     */
    static bool isCommentLine(std::string_view line);

    /**
     * Reads a translation `.properties` file into an insertion-ordered map of key -> value.
     * Skips a leading UTF-8 BOM (EF BB BF), ignores comment lines and empty untranslated values,
     * decodes literal `""` to an intentional empty string, unescapes `\\n` to `\n`,
     * and injects the hardcoded UniqueType.Comment translation.
     */
    static gdx::OrderedMap<std::string, std::string> read(const gdx::FileHandle& file);

    /**
     * Parses `.properties` translation content directly from an in-memory UTF-8 string.
     */
    static gdx::OrderedMap<std::string, std::string> readFromString(std::string_view content);

    /**
     * Reads language completion percentages from `jsons/translations/completionPercentages.properties`.
     */
    static std::unordered_map<std::string, CompletionPercentage> readLanguagePercentages();

    /**
     * Reads language completion percentages from an explicit FileHandle.
     */
    static std::unordered_map<std::string, CompletionPercentage> readLanguagePercentages(
        const gdx::FileHandle& percentageFile);

    /**
     * Reads all lines (including empty and comment lines) from `template.properties`,
     * or returns std::nullopt if the template file does not exist.
     */
    static std::optional<std::vector<std::string>> readTemplateLines();

    /**
     * Reads all lines (including empty and comment lines) from an explicit template FileHandle,
     * or returns std::nullopt if the file does not exist.
     */
    static std::optional<std::vector<std::string>> readTemplateLines(
        const gdx::FileHandle& templateFile);

    /**
     * Reads the template file and feeds all lines, including empty and comment ones, to `block`.
     * Mirrors `fun <T> readTemplates(block: (Sequence<String>) -> T): T?`.
     *
     * When `block` returns non-void `T`, returns `std::optional<T>` (`std::nullopt` if missing).
     * When `block` returns `void`, returns `bool` (`false` if missing, `true` if invoked).
     */
    template <typename Fn>
    static auto readTemplates(Fn&& block) {
        using ReturnType = std::invoke_result_t<Fn, const std::vector<std::string>&>;
        auto linesOpt = readTemplateLines();
        if constexpr (std::is_void_v<ReturnType>) {
            if (!linesOpt.has_value()) return false;
            std::forward<Fn>(block)(*linesOpt);
            return true;
        } else {
            if (!linesOpt.has_value()) return std::optional<ReturnType>{std::nullopt};
            return std::optional<ReturnType>{std::forward<Fn>(block)(*linesOpt)};
        }
    }
};

/**
 * Free helper mirroring Kotlin's `TranslationFileReader.isCommentLine` extension import.
 */
bool isCommentLine(std::string_view line);

} // namespace unciv::models::translations
