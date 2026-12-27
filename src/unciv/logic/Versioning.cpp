#include "unciv/logic/Versioning.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/utils/Randomness.hpp"

#include <mutex>
#include <string_view>

namespace unciv::logic {

namespace {

std::mutex& versionProviderMutex() {
    static std::mutex mtx;
    return mtx;
}

CompatibilityVersion::GameVersionProvider& versionProviderSlot() {
    static CompatibilityVersion::GameVersionProvider provider;
    return provider;
}

std::int32_t javaStringHashCode(std::string_view s) noexcept {
    std::uint32_t h = 0U;
    for (unsigned char ch : s) {
        h = h * 31U + static_cast<std::uint32_t>(ch);
    }
    return static_cast<std::int32_t>(h);
}

int readIntField(const nlohmann::json& obj, const char* key, int defaultValue) {
    if (!obj.is_object() || !obj.contains(key) || obj.at(key).is_null()) {
        return defaultValue;
    }
    const nlohmann::json& field = json::detail::unwrapGdxValue(obj.at(key));
    if (field.is_number_integer()) return field.get<int>();
    if (field.is_number_float()) return static_cast<int>(field.get<double>());
    if (field.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(field.get_ref<const std::string&>());
            parsed.has_value()) {
            return *parsed;
        }
    }
    return defaultValue;
}

std::string readStringField(const nlohmann::json& obj, const char* key, std::string defaultValue) {
    if (!obj.is_object() || !obj.contains(key) || obj.at(key).is_null()) {
        return defaultValue;
    }
    const nlohmann::json& field = json::detail::unwrapGdxValue(obj.at(key));
    if (field.is_string()) return field.get<std::string>();
    return defaultValue;
}

} // namespace

// ============================================================================
// Version implementation
// ============================================================================

std::string Version::toNiceString() const {
    return models::translations::tr("[" + text + "] (Build [" + std::to_string(number) + "])");
}

std::string Version::toSerializeString() const {
    return text + " (Build " + std::to_string(number) + ")";
}

std::string Version::toString() const {
    return "Version(text=" + text + ", number=" + std::to_string(number) + ")";
}

std::int32_t Version::hashCode() const noexcept {
    return utils::withHash(javaStringHashCode(text), static_cast<std::int32_t>(number));
}

nlohmann::json Version::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["text"] = text;
    j["number"] = number;
    return j;
}

Version Version::fromJson(const nlohmann::json& j) {
    Version result;
    if (!j.is_object()) {
        return result;
    }
    result.text = readStringField(j, "text", "");
    result.number = readIntField(j, "number", -1);
    return result;
}

// ============================================================================
// CompatibilityVersion implementation
// ============================================================================

const CompatibilityVersion CompatibilityVersion::CURRENT_COMPATIBILITY_VERSION(
    CompatibilityVersion::CURRENT_COMPATIBILITY_NUMBER,
    Version("5.0.10", 1295));

const CompatibilityVersion CompatibilityVersion::FIRST_WITHOUT(
    1,
    Version("4.1.14", 731));

const Version& CompatibilityVersion::defaultGameVersion() {
    static const Version kDefaultVersion("5.0.10", 1295);
    return kDefaultVersion;
}

Version CompatibilityVersion::currentGameVersion() {
    GameVersionProvider provider;
    {
        std::lock_guard<std::mutex> lock(versionProviderMutex());
        provider = versionProviderSlot();
    }
    if (provider) {
        return provider();
    }
    return defaultGameVersion();
}

CompatibilityVersion CompatibilityVersion::currentCompatibilityVersion() {
    return CompatibilityVersion(CURRENT_COMPATIBILITY_NUMBER, currentGameVersion());
}

const CompatibilityVersion& CompatibilityVersion::firstWithout() {
    static const CompatibilityVersion kFirstWithout(1, Version("4.1.14", 731));
    return kFirstWithout;
}

void CompatibilityVersion::setGameVersionProvider(GameVersionProvider provider) {
    std::lock_guard<std::mutex> lock(versionProviderMutex());
    versionProviderSlot() = std::move(provider);
}

void CompatibilityVersion::resetGameVersionProvider() {
    std::lock_guard<std::mutex> lock(versionProviderMutex());
    versionProviderSlot() = nullptr;
}

int CompatibilityVersion::compareTo(const CompatibilityVersion& other) const noexcept {
    if (number < other.number) return -1;
    if (number > other.number) return 1;
    return 0;
}

std::string CompatibilityVersion::toString() const {
    return "CompatibilityVersion(number=" + std::to_string(number) +
           ", createdWith=" + createdWith.toString() + ")";
}

std::int32_t CompatibilityVersion::hashCode() const noexcept {
    return utils::withHash(static_cast<std::int32_t>(number), createdWith.hashCode());
}

nlohmann::json CompatibilityVersion::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["number"] = number;
    j["createdWith"] = createdWith.toJson();
    return j;
}

CompatibilityVersion CompatibilityVersion::fromJson(const nlohmann::json& j) {
    CompatibilityVersion result;
    if (!j.is_object()) {
        return result;
    }
    result.number = readIntField(j, "number", -1);
    if (j.contains("createdWith") && j.at("createdWith").is_object()) {
        result.createdWith = Version::fromJson(j.at("createdWith"));
    }
    return result;
}

// ============================================================================
// GameInfoSerializationVersion implementation
// ============================================================================

GameInfoSerializationVersion::GameInfoSerializationVersion()
    : version(CompatibilityVersion::firstWithout()) {}

nlohmann::json GameInfoSerializationVersion::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["version"] = version.toJson();
    return j;
}

GameInfoSerializationVersion GameInfoSerializationVersion::fromJson(const nlohmann::json& j) {
    GameInfoSerializationVersion result;
    if (j.is_object() && j.contains("version") && j.at("version").is_object()) {
        result.version = CompatibilityVersion::fromJson(j.at("version"));
    }
    return result;
}

// ============================================================================
// nlohmann::json ADL hooks
// ============================================================================

void to_json(nlohmann::json& j, const Version& version) {
    j = version.toJson();
}

void from_json(const nlohmann::json& j, Version& version) {
    version = Version::fromJson(j);
}

void to_json(nlohmann::json& j, const CompatibilityVersion& compatVersion) {
    j = compatVersion.toJson();
}

void from_json(const nlohmann::json& j, CompatibilityVersion& compatVersion) {
    compatVersion = CompatibilityVersion::fromJson(j);
}

void to_json(nlohmann::json& j, const GameInfoSerializationVersion& infoVersion) {
    j = infoVersion.toJson();
}

void from_json(const nlohmann::json& j, GameInfoSerializationVersion& infoVersion) {
    infoVersion = GameInfoSerializationVersion::fromJson(j);
}

} // namespace unciv::logic
