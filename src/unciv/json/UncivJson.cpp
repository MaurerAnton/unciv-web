#include "unciv/json/UncivJson.hpp"
#include "unciv/json/DurationSerializer.hpp"

#include <cctype>
#include <cmath>
#include <limits>
#include <mutex>
#include <unordered_set>

namespace unciv::json {

namespace {

struct StringInternPool {
    std::mutex mutex;
    std::unordered_set<std::string> pool;
};

StringInternPool& stringInternPool() {
    static StringInternPool instance;
    return instance;
}

struct DefaultSerializerRegistry {
    std::mutex mutex;
    std::unordered_map<std::type_index, std::shared_ptr<JsonSerializerBase>> serializers;
};

DefaultSerializerRegistry& defaultSerializerRegistry() {
    static DefaultSerializerRegistry instance;
    return instance;
}

bool isValidJavascriptIdentifier(std::string_view key) {
    if (key.empty()) return false;
    const unsigned char first = static_cast<unsigned char>(key[0]);
    if (!(std::isalpha(first) || first == '_' || first == '$')) return false;
    for (std::size_t i = 1; i < key.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(key[i]);
        if (!(std::isalnum(c) || c == '_' || c == '$')) return false;
    }
    return true;
}

bool needsMinimalQuoting(std::string_view text) {
    if (text.empty()) return true;
    if (text == "true" || text == "false" || text == "null") return true;
    const unsigned char first = static_cast<unsigned char>(text.front());
    const unsigned char last = static_cast<unsigned char>(text.back());
    if (std::isspace(first) || std::isspace(last)) return true;
    if (first == '-' || first == '+' || std::isdigit(first)) {
        if (gdx::str::toDoubleOrNull(text).has_value()) return true;
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x20 || c == '"' || c == '\\' || c == '{' || c == '}' || c == '[' || c == ']' ||
            c == ',' || c == ':') {
            return true;
        }
        if (c == '/' && i + 1 < text.size() && (text[i + 1] == '/' || text[i + 1] == '*')) {
            return true;
        }
    }
    return false;
}

void writeFormattedJson(const nlohmann::json& value, OutputType outputType, std::string& out) {
    if (value.is_object()) {
        out.push_back('{');
        bool first = true;
        for (const auto& [k, v] : value.items()) {
            if (!first) out.push_back(',');
            first = false;
            if (outputType == OutputType::Javascript && isValidJavascriptIdentifier(k)) {
                out.append(k);
            } else if (outputType == OutputType::Minimal && !needsMinimalQuoting(k)) {
                out.append(k);
            } else {
                out.append(nlohmann::json(k).dump());
            }
            out.push_back(':');
            writeFormattedJson(v, outputType, out);
        }
        out.push_back('}');
        return;
    }

    if (value.is_array()) {
        out.push_back('[');
        bool first = true;
        for (const auto& elem : value) {
            if (!first) out.push_back(',');
            first = false;
            writeFormattedJson(elem, outputType, out);
        }
        out.push_back(']');
        return;
    }

    if (value.is_string()) {
        const std::string& s = value.get_ref<const std::string&>();
        if (outputType == OutputType::Minimal && !needsMinimalQuoting(s)) {
            out.append(s);
        } else {
            out.append(value.dump());
        }
        return;
    }

    out.append(value.dump());
}

} // namespace

// --- SerializationException ---

SerializationException::SerializationException(const std::string& message)
    : std::runtime_error(message) {}

SerializationException::SerializationException(const std::string& message, const std::string& cause)
    : std::runtime_error(cause.empty() ? message : message + ": " + cause) {}

// --- String interning ---

const std::string& internStringRef(std::string_view value) {
    auto& state = stringInternPool();
    std::lock_guard<std::mutex> lock(state.mutex);
    auto [it, inserted] = state.pool.emplace(value);
    (void)inserted;
    return *it;
}

std::string internString(std::string_view value) {
    return internStringRef(value);
}

std::size_t internedStringCount() {
    auto& state = stringInternPool();
    std::lock_guard<std::mutex> lock(state.mutex);
    return state.pool.size();
}

// --- StringInterningSerializer ---

nlohmann::json StringInterningSerializer::write(const UncivJson&, const std::string& value) const {
    return nlohmann::json(value);
}

std::string StringInterningSerializer::read(const UncivJson& jsonInstance,
                                            const nlohmann::json& jsonData) const {
    auto result = readNullable(jsonInstance, jsonData);
    return result.value_or(std::string{});
}

std::optional<std::string> StringInterningSerializer::readNullable(
    const UncivJson& jsonInstance, const nlohmann::json& jsonData) const {
    if (jsonData.is_null()) {
        return std::nullopt;
    }
    if (jsonData.is_object()) {
        if (!jsonData.contains("value") || jsonData.at("value").is_null()) {
            return std::nullopt;
        }
        return readNullable(jsonInstance, jsonData.at("value"));
    }
    if (jsonData.is_string()) {
        return internString(jsonData.get_ref<const std::string&>());
    }
    return internString(jsonData.dump());
}

// --- Vector2Serializer ---

nlohmann::json Vector2Serializer::write(const UncivJson&, const gdx::Vector2& value) const {
    nlohmann::json obj = nlohmann::json::object();
    const auto writeCoord = [&obj](const char* key, float coord) {
        if (coord == 0.0f) return;
        const double asDouble = static_cast<double>(coord);
        if (std::isfinite(coord) && std::trunc(coord) == coord &&
            asDouble >= static_cast<double>(std::numeric_limits<int>::min()) &&
            asDouble <= static_cast<double>(std::numeric_limits<int>::max())) {
            obj[key] = static_cast<int>(coord);
        } else {
            obj[key] = coord;
        }
    };
    writeCoord("x", value.x);
    writeCoord("y", value.y);
    return obj;
}

gdx::Vector2 Vector2Serializer::read(const UncivJson& jsonInstance,
                                     const nlohmann::json& jsonData) const {
    if (jsonData.is_null()) {
        return gdx::Vector2::Zero;
    }
    if (jsonData.is_string()) {
        std::string_view text = jsonData.get_ref<const std::string&>();
        if (text.size() >= 2 && text.front() == '(' && text.back() == ')') {
            text = text.substr(1, text.size() - 2);
        }
        const std::size_t comma = text.find(',');
        if (comma == std::string_view::npos) {
            throw SerializationException("Invalid Vector2 string representation: " +
                                         jsonData.get<std::string>());
        }
        const auto fx = gdx::str::toFloatOrNull(text.substr(0, comma));
        const auto fy = gdx::str::toFloatOrNull(text.substr(comma + 1));
        if (!fx || !fy) {
            throw SerializationException("Invalid Vector2 coordinates: " +
                                         jsonData.get<std::string>());
        }
        const float nx = (*fx == 0.0f) ? 0.0f : *fx;
        const float ny = (*fy == 0.0f) ? 0.0f : *fy;
        return gdx::Vector2(nx, ny);
    }
    if (!jsonData.is_object()) {
        throw SerializationException("Expected JSON object for Vector2, got: " + jsonData.dump());
    }
    const float x = jsonInstance.readValue<float>("x", 0.0f, jsonData);
    const float y = jsonInstance.readValue<float>("y", 0.0f, jsonData);
    return gdx::Vector2(x == 0.0f ? 0.0f : x, y == 0.0f ? 0.0f : y);
}

// --- detail::unwrapGdxValue ---

namespace detail {

const nlohmann::json& unwrapGdxValue(const nlohmann::json& j) {
    if (j.is_object() && j.contains("value") &&
        (j.size() == 1 || (j.size() == 2 && j.contains("class")))) {
        return j.at("value");
    }
    return j;
}

} // namespace detail

// --- UncivJson ---

UncivJson::UncivJson(OutputType outputType) : outputType_(outputType) {}

void UncivJson::registerDefaultSerializerErased(std::type_index typeKey,
                                                std::shared_ptr<JsonSerializerBase> serializer) {
    auto& reg = defaultSerializerRegistry();
    std::lock_guard<std::mutex> lock(reg.mutex);
    if (serializer) {
        reg.serializers[typeKey] = std::move(serializer);
    } else {
        reg.serializers.erase(typeKey);
    }
}

void UncivJson::applyDefaultSerializers() {
    auto& reg = defaultSerializerRegistry();
    std::lock_guard<std::mutex> lock(reg.mutex);
    for (const auto& [typeKey, serializer] : reg.serializers) {
        serializers_[typeKey] = serializer;
    }
}

void UncivJson::writeObjectStart() {
    writerStack_.push_back(WriterFrame{nlohmann::json::object(), std::nullopt});
}

void UncivJson::writeObjectStart(const std::string& name) {
    writerStack_.push_back(WriterFrame{nlohmann::json::object(), name});
}

void UncivJson::writeObjectEnd() {
    if (writerStack_.empty() || !writerStack_.back().node.is_object()) {
        throw SerializationException("writeObjectEnd() called without matching writeObjectStart()");
    }
    WriterFrame completed = std::move(writerStack_.back());
    writerStack_.pop_back();

    if (writerStack_.empty()) {
        lastWritten_ = std::move(completed.node);
        return;
    }
    auto& parent = writerStack_.back().node;
    if (parent.is_array()) {
        parent.push_back(std::move(completed.node));
    } else if (parent.is_object()) {
        if (!completed.pendingName.has_value()) {
            throw SerializationException("Nested JSON object written into object without field name");
        }
        parent[*completed.pendingName] = std::move(completed.node);
    }
}

void UncivJson::writeArrayStart() {
    writerStack_.push_back(WriterFrame{nlohmann::json::array(), std::nullopt});
}

void UncivJson::writeArrayStart(const std::string& name) {
    writerStack_.push_back(WriterFrame{nlohmann::json::array(), name});
}

void UncivJson::writeArrayEnd() {
    if (writerStack_.empty() || !writerStack_.back().node.is_array()) {
        throw SerializationException("writeArrayEnd() called without matching writeArrayStart()");
    }
    WriterFrame completed = std::move(writerStack_.back());
    writerStack_.pop_back();

    if (writerStack_.empty()) {
        lastWritten_ = std::move(completed.node);
        return;
    }
    auto& parent = writerStack_.back().node;
    if (parent.is_array()) {
        parent.push_back(std::move(completed.node));
    } else if (parent.is_object()) {
        if (!completed.pendingName.has_value()) {
            throw SerializationException("Nested JSON array written into object without field name");
        }
        parent[*completed.pendingName] = std::move(completed.node);
    }
}

void UncivJson::writeNull() {
    writeRawValue(nlohmann::json(nullptr));
}

void UncivJson::writeNull(const std::string& name) {
    writeRawValue(name, nlohmann::json(nullptr));
}

void UncivJson::writeRawValue(nlohmann::json value) {
    if (writerStack_.empty()) {
        lastWritten_ = std::move(value);
        return;
    }
    auto& top = writerStack_.back().node;
    if (top.is_array()) {
        top.push_back(std::move(value));
    } else {
        throw SerializationException("Unnamed writeValue() called inside a JSON object");
    }
}

void UncivJson::writeRawValue(const std::string& name, nlohmann::json value) {
    if (writerStack_.empty()) {
        if (!lastWritten_.is_object()) {
            lastWritten_ = nlohmann::json::object();
        }
        lastWritten_[name] = std::move(value);
        return;
    }
    auto& top = writerStack_.back().node;
    if (!top.is_object()) {
        throw SerializationException("Named writeValue() called inside a non-object JSON container");
    }
    top[name] = std::move(value);
}

nlohmann::json UncivJson::takeWrittenValue() {
    nlohmann::json result = std::move(lastWritten_);
    lastWritten_ = nlohmann::json();
    writerStack_.clear();
    return result;
}

void UncivJson::resetWriter() {
    writerStack_.clear();
    lastWritten_ = nlohmann::json();
}

UncivJson UncivJson::cloneConfiguration() const {
    UncivJson copy(outputType_);
    copy.ignoreUnknownFields_ = ignoreUnknownFields_;
    copy.ignoreDeprecated_ = ignoreDeprecated_;
    copy.readDeprecated_ = readDeprecated_;
    copy.usePrototypes_ = usePrototypes_;
    copy.enumNames_ = enumNames_;
    copy.serializers_ = serializers_;
    return copy;
}

std::string UncivJson::formatOutput(const nlohmann::json& value) const {
    if (outputType_ == OutputType::Json) {
        return value.dump();
    }
    std::string out;
    writeFormattedJson(value, outputType_, out);
    return out;
}

std::string UncivJson::prettyPrint(const nlohmann::json& value, int indent) const {
    return gdx::JsonParser::prettyPrint(value, indent);
}

std::string UncivJson::prettyPrint(const std::string& rawJson, int indent) const {
    return prettyPrint(parse(rawJson), indent);
}

nlohmann::json UncivJson::parse(const std::string& raw) const {
    const std::string clean = gdx::JsonParser::sanitizeGdxJson(raw);
    try {
        return nlohmann::json::parse(clean);
    } catch (const nlohmann::json::exception& e) {
        throw SerializationException("Could not parse JSON text", e.what());
    }
}

nlohmann::json UncivJson::parseFile(const gdx::FileHandle& file) const {
    if (!file.exists()) {
        throw SerializationException("JSON file does not exist: " + file.path());
    }
    return parse(file.readString());
}

nlohmann::json UncivJson::fromJsonFile(const std::string& filePath) const {
    return fromJsonFile(gdx::Gdx::files().internal(filePath));
}

nlohmann::json UncivJson::fromJsonFile(const gdx::FileHandle& file) const {
    try {
        return parseFile(file);
    } catch (const std::exception& e) {
        throw SerializationException("Could not parse json of file " + file.name(), e.what());
    }
}

// --- Factory & free-function helpers ---

UncivJson json() {
    // Gdx default output type is OutputType::Minimal, which generates non-standard JSON
    // (most quotes omitted). Passing OutputType::Json produces valid RFC 8259 JSON,
    // while still reading both standard and minimal/lenient LibGDX JSON.
    UncivJson instance(OutputType::Json);
    instance.setIgnoreDeprecated(true);
    instance.setIgnoreUnknownFields(true);

    instance.setSerializer<gdx::Duration>(std::make_shared<DurationSerializer>());
    instance.setSerializer<gdx::Vector2>(std::make_shared<Vector2Serializer>());
    instance.setSerializer<std::string>(std::make_shared<StringInterningSerializer>());
    instance.applyDefaultSerializers();

    return instance;
}

nlohmann::json fromJsonFile(const UncivJson& jsonInstance, const std::string& filePath) {
    return jsonInstance.fromJsonFile(filePath);
}

nlohmann::json fromJsonFile(const UncivJson& jsonInstance, const gdx::FileHandle& file) {
    return jsonInstance.fromJsonFile(file);
}

} // namespace unciv::json
