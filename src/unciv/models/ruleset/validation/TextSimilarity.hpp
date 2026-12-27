#pragma once

#include <string_view>

namespace unciv::models::ruleset::validation {

/**
 * Algorithm:
 *  - Keep an index for each string.
 *  - Iteratively advance by one character in each string.
 *      - If the character at the index of each string is not the same, then pause.
 *          - Try to find the minimum number of characters to skip in the first string to find
 *            the current character of the second string.
 *          - Try to find the minimum number of characters to skip in the second string to find
 *            the current character of the first string.
 *          - If the above condition cannot be satisfied for either string, then skip both by one
 *            character and continue advancing them together.
 *          - Otherwise, skip ahead in either the first string or the second string, depending on
 *            which requires the lowest offset, and continue advancing both strings together.
 *      - Stop when either one of the above steps cannot be completed or the end of either string
 *        has been reached.
 *  - The distance returned is the approximately total number of characters skipped, plus half the
 *    total number of characters unaccounted for at the end.
 *
 * Meant to run in linear-ish time.
 * Order of comparands should not matter too much, but does a little.
 * This seemed simpler than a thorough implementation of other string comparison algorithms, and
 * maybe more performant than a naive implementation of other string comparisons, as well as
 * sufficient for the fairly simple use case.
 *
 * Mirrors `com.unciv.models.ruleset.validation.getTextDistance` 1:1.
 *
 * @param text1 String to compare.
 * @param text2 String to compare.
 * @return Approximate distance between them.
 */
int getTextDistance(std::string_view text1, std::string_view text2);

/**
 * @return the [getTextDistance] of two strings relative to their average length.
 * The original algorithm is very weak to short strings with errors at the start
 * (cannot figure out that "on [] tiles" and "in [] tiles" are the same),
 * so we run it twice, once with the strings reversed.
 *
 * Mirrors `com.unciv.models.ruleset.validation.getRelativeTextDistance` 1:1.
 */
double getRelativeTextDistance(std::string_view text1, std::string_view text2);

} // namespace unciv::models::ruleset::validation
