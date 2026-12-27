#include "unciv/models/ruleset/unique/expressions/Tokenizer.hpp"

#include "unciv/models/ruleset/unique/expressions/Node.hpp"
#include "unciv/models/ruleset/unique/expressions/Operator.hpp"
#include "unciv/models/ruleset/unique/expressions/Parser.hpp"

#include <atomic>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <locale>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::models::ruleset::unique::expressions {

namespace {

struct ProviderState {
    std::mutex mutex;
    CountableProvider provider;
    std::atomic<std::uint64_t> generation{0};
};

ProviderState& providerState() {
    static ProviderState state;
    return state;
}

char32_t decodeNextUtf8(std::string_view text, std::size_t& pos) noexcept {
    if (pos >= text.size()) return 0;
    const unsigned char b0 = static_cast<unsigned char>(text[pos]);
    if (b0 < 0x80U) {
        ++pos;
        return static_cast<char32_t>(b0);
    }
    if ((b0 & 0xE0U) == 0xC0U && pos + 1 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        if ((b1 & 0xC0U) == 0x80U) {
            pos += 2;
            return ((static_cast<char32_t>(b0 & 0x1FU) << 6) |
                    static_cast<char32_t>(b1 & 0x3FU));
        }
    }
    if ((b0 & 0xF0U) == 0xE0U && pos + 2 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U) {
            pos += 3;
            return ((static_cast<char32_t>(b0 & 0x0FU) << 12) |
                    (static_cast<char32_t>(b1 & 0x3FU) << 6) |
                    static_cast<char32_t>(b2 & 0x3FU));
        }
    }
    if ((b0 & 0xF8U) == 0xF0U && pos + 3 < text.size()) {
        const unsigned char b1 = static_cast<unsigned char>(text[pos + 1]);
        const unsigned char b2 = static_cast<unsigned char>(text[pos + 2]);
        const unsigned char b3 = static_cast<unsigned char>(text[pos + 3]);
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

bool isUnicodeLetter(char32_t cp) noexcept {
    // ASCII Latin letters
    if ((cp >= U'A' && cp <= U'Z') || (cp >= U'a' && cp <= U'z')) return true;
    if (cp < 0x80U) return false;

    // Latin-1 Supplement letters (excludes multiplication sign U+00D7 and division sign U+00F7)
    if (cp == 0x00AAU || cp == 0x00B5U || cp == 0x00BAU ||
        (cp >= 0x00C0U && cp <= 0x00D6U) ||
        (cp >= 0x00D8U && cp <= 0x00F6U) ||
        (cp >= 0x00F8U && cp <= 0x00FFU)) {
        return true;
    }

    // Latin Extended-A, Latin Extended-B, IPA Extensions, Spacing Modifier Letters
    if ((cp >= 0x0100U && cp <= 0x02C1U) ||
        (cp >= 0x02C6U && cp <= 0x02D1U) ||
        (cp >= 0x02E0U && cp <= 0x02E4U) ||
        cp == 0x02ECU || cp == 0x02EEU) {
        return true;
    }

    // Greek and Coptic (includes U+03C0 Greek small letter pi)
    if ((cp >= 0x0370U && cp <= 0x0374U) ||
        cp == 0x0376U || cp == 0x0377U ||
        (cp >= 0x037AU && cp <= 0x037DU) ||
        cp == 0x037FU || cp == 0x0386U ||
        (cp >= 0x0388U && cp <= 0x038AU) ||
        cp == 0x038CU ||
        (cp >= 0x038EU && cp <= 0x03A1U) ||
        (cp >= 0x03A3U && cp <= 0x03F5U) ||
        (cp >= 0x03F7U && cp <= 0x03FFU)) {
        return true;
    }

    // Cyrillic & Cyrillic Supplement
    if ((cp >= 0x0400U && cp <= 0x0481U) ||
        (cp >= 0x048AU && cp <= 0x052FU)) {
        return true;
    }

    // Armenian
    if ((cp >= 0x0531U && cp <= 0x0556U) ||
        cp == 0x0559U ||
        (cp >= 0x0560U && cp <= 0x0588U)) {
        return true;
    }

    // Hebrew
    if ((cp >= 0x05D0U && cp <= 0x05EAU) ||
        (cp >= 0x05EFU && cp <= 0x05F2U)) {
        return true;
    }

    // Arabic
    if ((cp >= 0x0620U && cp <= 0x064AU) ||
        cp == 0x066EU || cp == 0x066FU ||
        (cp >= 0x0671U && cp <= 0x06D3U) ||
        cp == 0x06D5U || cp == 0x06E5U || cp == 0x06E6U ||
        cp == 0x06EEU || cp == 0x06EFU ||
        (cp >= 0x06FAU && cp <= 0x06FCU) ||
        cp == 0x06FFU) {
        return true;
    }

    // Devanagari, Bengali, Gurmukhi, Gujarati, Oriya, Tamil, Telugu, Kannada, Malayalam, Thai
    if ((cp >= 0x0904U && cp <= 0x0939U) ||
        (cp >= 0x0958U && cp <= 0x0961U) ||
        (cp >= 0x0971U && cp <= 0x0980U) ||
        (cp >= 0x0E01U && cp <= 0x0E30U) ||
        (cp >= 0x0E40U && cp <= 0x0E46U)) {
        return true;
    }

    // Georgian
    if ((cp >= 0x10A0U && cp <= 0x10C5U) ||
        cp == 0x10C7U || cp == 0x10CDU ||
        (cp >= 0x10D0U && cp <= 0x10FAU) ||
        (cp >= 0x10FCU && cp <= 0x10FFU)) {
        return true;
    }

    // Latin Extended Additional
    if (cp >= 0x1E00U && cp <= 0x1EFFU) {
        return true;
    }

    // Greek Extended letters
    if ((cp >= 0x1F00U && cp <= 0x1F15U) ||
        (cp >= 0x1F18U && cp <= 0x1F1DU) ||
        (cp >= 0x1F20U && cp <= 0x1F45U) ||
        (cp >= 0x1F48U && cp <= 0x1F4DU) ||
        (cp >= 0x1F50U && cp <= 0x1F57U) ||
        cp == 0x1F59U || cp == 0x1F5BU || cp == 0x1F5DU ||
        (cp >= 0x1F5FU && cp <= 0x1F7DU) ||
        (cp >= 0x1F80U && cp <= 0x1FB4U) ||
        (cp >= 0x1FB6U && cp <= 0x1FBCU) ||
        cp == 0x1FBEU ||
        (cp >= 0x1FC2U && cp <= 0x1FC4U) ||
        (cp >= 0x1FC6U && cp <= 0x1FCCU) ||
        (cp >= 0x1FD0U && cp <= 0x1FD3U) ||
        (cp >= 0x1FD6U && cp <= 0x1FDBU) ||
        (cp >= 0x1FE0U && cp <= 0x1FECU) ||
        (cp >= 0x1FF2U && cp <= 0x1FF4U) ||
        (cp >= 0x1FF6U && cp <= 0x1FFCU)) {
        return true;
    }

    // Hiragana, Katakana, Bopomofo, Hangul, CJK Unified Ideographs, Fullwidth Latin
    if ((cp >= 0x3041U && cp <= 0x3096U) ||
        (cp >= 0x30A1U && cp <= 0x30FAU) ||
        (cp >= 0x3105U && cp <= 0x312FU) ||
        (cp >= 0x3131U && cp <= 0x318EU) ||
        (cp >= 0x3400U && cp <= 0x4DBFU) ||
        (cp >= 0x4E00U && cp <= 0x9FFFU) ||
        (cp >= 0xAC00U && cp <= 0xD7A3U) ||
        (cp >= 0xF900U && cp <= 0xFAFFU) ||
        (cp >= 0xFF21U && cp <= 0xFF3AU) ||
        (cp >= 0xFF41U && cp <= 0xFF5AU)) {
        return true;
    }

    return false;
}

bool isUnicodeDigit(char32_t cp) noexcept {
    return (cp >= U'0' && cp <= U'9') ||
           (cp >= 0x0660U && cp <= 0x0669U) || // Arabic-Indic
           (cp >= 0x06F0U && cp <= 0x06F9U) || // Extended Arabic-Indic
           (cp >= 0x0966U && cp <= 0x096FU) || // Devanagari
           (cp >= 0x09E6U && cp <= 0x09EFU) || // Bengali
           (cp >= 0x0E50U && cp <= 0x0E59U) || // Thai
           (cp >= 0xFF10U && cp <= 0xFF19U);   // Fullwidth
}

bool isBlankUnicode(std::string_view text) noexcept {
    std::size_t pos = 0;
    while (pos < text.size()) {
        if (!Tokenizer::isWhitespace(decodeNextUtf8(text, pos))) {
            return false;
        }
    }
    return true;
}

} // namespace

// ============================================================================
// Global CountableProvider hooks
// ============================================================================

void setCountableProvider(CountableProvider provider) {
    auto& state = providerState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.provider = std::move(provider);
    state.generation.fetch_add(1, std::memory_order_release);
}

CountableProvider getCountableProvider() {
    auto& state = providerState();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.provider;
}

void clearCountableProvider() {
    auto& state = providerState();
    std::lock_guard<std::mutex> lock(state.mutex);
    state.provider = CountableProvider{};
    state.generation.fetch_add(1, std::memory_order_release);
}

std::uint64_t countableProviderGeneration() noexcept {
    return providerState().generation.load(std::memory_order_acquire);
}

// ============================================================================
// Token & CommaToken
// ============================================================================

bool Token::canBeUnary() const noexcept {
    return false;
}

bool Token::canBeBinary() const noexcept {
    return false;
}

const UnaryOperator& Token::fetchUnaryOperator() const {
    throw std::logic_error("Internal error: token is not a unary operator: " + toString());
}

const BinaryOperator& Token::fetchBinaryOperator() const {
    throw std::logic_error("Internal error: token is not a binary operator: " + toString());
}

std::string CommaToken::toString() const {
    return ",";
}

const CommaToken& CommaToken::instance() {
    static const CommaToken singleton;
    return singleton;
}

const TokenPtr& CommaToken::sharedInstance() {
    static const TokenPtr ptr(&instance(), [](const Token*) {});
    return ptr;
}

// ============================================================================
// Character classification & numeric literal parsing
// ============================================================================

bool Tokenizer::isNumberLiteral(char32_t cp) noexcept {
    // Intentionally ASCII digits only (decoupled from non-Latin Unicode digits, matching upstream).
    return cp == U'.' || (cp >= U'0' && cp <= U'9');
}

bool Tokenizer::isIdentifierStart(char32_t cp) noexcept {
    return isUnicodeLetter(cp);
}

bool Tokenizer::isIdentifierContinuation(char32_t cp) noexcept {
    return cp == U'_' || isUnicodeLetter(cp) || isUnicodeDigit(cp);
}

bool Tokenizer::isWhitespace(char32_t cp) noexcept {
    // Mirrors Java/Kotlin Character.isWhitespace.
    if (cp == 0x20U || (cp >= 0x09U && cp <= 0x0DU) || (cp >= 0x1CU && cp <= 0x1FU)) {
        return true;
    }
    return cp == 0x1680U ||
           (cp >= 0x2000U && cp <= 0x2006U) ||
           (cp >= 0x2008U && cp <= 0x200AU) ||
           cp == 0x2028U || cp == 0x2029U ||
           cp == 0x205FU || cp == 0x3000U;
}

std::optional<double> Tokenizer::parseDoubleLiteral(std::string_view text) {
    if (text.empty()) return std::nullopt;

    int dotCount = 0;
    int digitCount = 0;
    for (char c : text) {
        if (c == '.') {
            ++dotCount;
            if (dotCount > 1) return std::nullopt;
        } else if (c >= '0' && c <= '9') {
            ++digitCount;
        } else {
            return std::nullopt;
        }
    }
    if (digitCount == 0) return std::nullopt;

    std::istringstream iss{std::string(text)};
    iss.imbue(std::locale::classic());
    double value = 0.0;
    iss >> value;
    if (iss.fail()) {
        // Handle IEEE-754 overflow (+inf) and subnormal underflow (0.0) consistently with JVM Double.parseDouble.
        if (std::isinf(value)) return value;
        if (value == 0.0) return 0.0;
        return std::nullopt;
    }
    return value;
}

// ============================================================================
// RawTokenIterator (lazy tokenizer matching Kotlin Sequence)
// ============================================================================

Tokenizer::RawTokenIterator::RawTokenIterator(std::string_view text)
    : text_(text) {}

bool Tokenizer::RawTokenIterator::hasNext() {
    advance();
    return buffered_.has_value();
}

std::pair<int, std::string> Tokenizer::RawTokenIterator::next() {
    advance();
    if (!buffered_.has_value()) {
        throw std::out_of_range("Tokenizer::RawTokenIterator: no more tokens");
    }
    auto result = std::move(*buffered_);
    buffered_.reset();
    return result;
}

std::vector<std::pair<int, std::string>> Tokenizer::RawTokenIterator::toVector() {
    std::vector<std::pair<int, std::string>> tokens;
    while (hasNext()) {
        tokens.push_back(next());
    }
    return tokens;
}

void Tokenizer::RawTokenIterator::advance() {
    if (buffered_.has_value() || finished_) return;

    while (pos_ < text_.size()) {
        const std::size_t charStart = pos_;
        std::size_t nextPos = pos_;
        const char32_t cp = decodeNextUtf8(text_, nextPos);
        const int posInt = static_cast<int>(charStart);

        if (firstIdentifierPosition_ >= 0) {
            if (Tokenizer::isIdentifierContinuation(cp)) {
                pos_ = nextPos;
                continue;
            }
            assert(firstNumberPosition_ < 0);
            const int start = firstIdentifierPosition_;
            firstIdentifierPosition_ = -1;
            // Leave pos_ at charStart so the current code point is processed on the next step.
            buffered_.emplace(start, text_.substr(static_cast<std::size_t>(start),
                                                  charStart - static_cast<std::size_t>(start)));
            return;
        } else if (firstNumberPosition_ >= 0) {
            if (Tokenizer::isNumberLiteral(cp)) {
                pos_ = nextPos;
                continue;
            }
            assert(firstIdentifierPosition_ < 0);
            const int start = firstNumberPosition_;
            firstNumberPosition_ = -1;
            std::string token = text_.substr(static_cast<std::size_t>(start),
                                             charStart - static_cast<std::size_t>(start));
            if (!Tokenizer::parseDoubleLiteral(token).has_value()) {
                throw Parser::InvalidConstant(start, token);
            }
            // Leave pos_ at charStart so the current code point is processed on the next step.
            buffered_.emplace(start, std::move(token));
            return;
        }

        // Consume current code point.
        pos_ = nextPos;

        if (Tokenizer::isWhitespace(cp)) {
            continue;
        }

        if (openingBracePosition_ >= 0) {
            if (cp == U'[') {
                ++braceNestingLevel_;
            } else if (cp == U']') {
                --braceNestingLevel_;
            }
            if (braceNestingLevel_ == 0) {
                if (posInt - openingBracePosition_ <= 1) {
                    throw Parser::EmptyBraces(posInt);
                }
                const int openStart = openingBracePosition_;
                openingBracePosition_ = -1;
                // Keep outer braces intact; report closing brace position (matches upstream Kotlin).
                buffered_.emplace(posInt, text_.substr(static_cast<std::size_t>(openStart),
                                                       nextPos - static_cast<std::size_t>(openStart)));
                return;
            }
        } else if (Tokenizer::isIdentifierStart(cp)) {
            firstIdentifierPosition_ = posInt;
            continue;
        } else if (Tokenizer::isNumberLiteral(cp)) {
            firstNumberPosition_ = posInt;
            continue;
        } else if (cp == U'[') {
            openingBracePosition_ = posInt;
            assert(braceNestingLevel_ == 0);
            ++braceNestingLevel_;
        } else if (cp == U']') {
            throw Parser::UnmatchedBraces(posInt);
        } else {
            buffered_.emplace(posInt, text_.substr(charStart, nextPos - charStart));
            return;
        }
    }

    // End of expression: flush any remaining identifier, number, or open brace.
    const int endPos = static_cast<int>(text_.size());
    if (firstIdentifierPosition_ >= 0) {
        assert(firstNumberPosition_ < 0);
        const int start = firstIdentifierPosition_;
        firstIdentifierPosition_ = -1;
        buffered_.emplace(start, text_.substr(static_cast<std::size_t>(start)));
        return;
    }
    if (firstNumberPosition_ >= 0) {
        assert(firstIdentifierPosition_ < 0);
        const int start = firstNumberPosition_;
        firstNumberPosition_ = -1;
        std::string token = text_.substr(static_cast<std::size_t>(start));
        if (!Tokenizer::parseDoubleLiteral(token).has_value()) {
            throw Parser::InvalidConstant(start, token);
        }
        buffered_.emplace(start, std::move(token));
        return;
    }
    if (braceNestingLevel_ > 0) {
        finished_ = true;
        throw Parser::UnmatchedBraces(endPos);
    }
    finished_ = true;
}

// ============================================================================
// TokenIterator & static entry points
// ============================================================================

Tokenizer::TokenIterator::TokenIterator(std::string_view text, const CountableProvider* provider)
    : raw_(text), provider_(provider) {}

bool Tokenizer::TokenIterator::hasNext() {
    return raw_.hasNext();
}

std::pair<int, TokenPtr> Tokenizer::TokenIterator::next() {
    return Tokenizer::toToken(raw_.next(), provider_);
}

std::vector<std::pair<int, TokenPtr>> Tokenizer::TokenIterator::toVector() {
    std::vector<std::pair<int, TokenPtr>> tokens;
    while (hasNext()) {
        tokens.push_back(next());
    }
    return tokens;
}

Tokenizer::RawTokenIterator Tokenizer::tokenize(std::string_view text) {
    return RawTokenIterator(text);
}

std::vector<std::pair<int, std::string>> Tokenizer::tokenizeToVector(std::string_view text) {
    return RawTokenIterator(text).toVector();
}

Tokenizer::TokenIterator Tokenizer::tokenizeToTokens(std::string_view text,
                                                     const CountableProvider* provider) {
    return TokenIterator(text, provider);
}

std::pair<int, TokenPtr> Tokenizer::toToken(const std::pair<int, std::string>& rawToken,
                                            const CountableProvider* provider) {
    return toToken(rawToken.first, rawToken.second, provider);
}

std::pair<int, TokenPtr> Tokenizer::toToken(int position,
                                            std::string_view text,
                                            const CountableProvider* provider) {
    if (text.empty()) {
        throw Parser::EmptyExpression();
    }
    assert(!isBlankUnicode(text));

    std::size_t firstPos = 0;
    const char32_t firstCp = decodeNextUtf8(text, firstPos);
    if (isNumberLiteral(firstCp)) {
        const auto parsed = parseDoubleLiteral(text);
        if (!parsed.has_value()) {
            throw Parser::InvalidConstant(position, std::string(text));
        }
        return {position, std::make_shared<Node::NumericConstant>(*parsed)};
    }

    if (text == ",") {
        return {position, CommaToken::sharedInstance()};
    }

    // Check operators, functions (identifier followed by parentheses handled during parsing),
    // named constants, and parentheses.
    if (auto op = Operator::of(text)) {
        return {position, std::move(op)};
    }

    // Countable tokens must arrive wrapped in square braces to avoid infinite recursion.
    if (text.size() < 2 || text.front() != '[' || text.back() != ']') {
        throw Parser::UnknownIdentifier(position, std::string(text));
    }

    std::string countableText(text.substr(1, text.size() - 2));

    std::optional<ResolvedCountable> rulesetInvariantCountable;
    if (provider != nullptr) {
        if (provider->getMatching) {
            rulesetInvariantCountable = provider->getMatching(countableText, nullptr);
        }
    } else {
        const CountableProvider globalProvider = getCountableProvider();
        if (globalProvider.getMatching) {
            rulesetInvariantCountable = globalProvider.getMatching(countableText, nullptr);
        }
    }

    return {position,
            std::make_shared<Node::Countable>(std::move(countableText),
                                              std::move(rulesetInvariantCountable))};
}

} // namespace unciv::models::ruleset::unique::expressions
