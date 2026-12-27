#pragma once

#include "gdx/FilesAndNet.hpp"
#include "gdx/Gdx.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"

#include <cmath>
#include <concepts>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::json {

/**
 * Exception thrown when JSON parsing, serialization, or deserialization fails.
 * Mirrors com.badlogic.gdx.utils.SerializationException.
 */
class SerializationException : public std::runtime_error {
public:
    explicit SerializationException(const std::string& message);
    SerializationException(const std::string& message, const std::string& cause);
};

/**
 * Output formatting modes mirroring com.badlogic.gdx.utils.JsonWriter.OutputType.
 */
enum class OutputType {
    /** Standard RFC 8259 JSON with all object keys and strings quoted. */
    Json,
    /** JavaScript object literal format with unquoted identifier keys. */
    Javascript,
    /** LibGDX minimal format with unquoted keys and simple string values. */
    Minimal
};

class UncivJson;

/** Convenience alias matching Kotlin's LibGDX Json type name. */
using Json = UncivJson;

/**
 * Interface for objects with custom imperative JSON serialization/deserialization.
 * Mirrors com.badlogic.gdx.utils.Json.Serializable.
 */
class JsonSerializable {
public:
    virtual ~JsonSerializable() = default;
    virtual void write(UncivJson& json) const = 0;
    virtual void read(const UncivJson& json, const nlohmann::json& jsonData) = 0;
};

/**
 * Non-templated polymorphic base for type-erased custom serializer storage.
 */
class JsonSerializerBase {
public:
    virtual ~JsonSerializerBase() = default;
};

/**
 * Typed custom serializer interface mirroring com.badlogic.gdx.utils.Json.Serializer<T>.
 */
template <typename T>
class JsonSerializer : public JsonSerializerBase {
public:
    ~JsonSerializer() override = default;
    virtual nlohmann::json write(const UncivJson& json, const T& value) const = 0;
    virtual T read(const UncivJson& json, const nlohmann::json& jsonData) const = 0;
};

/**
 * Interns a string into a process-wide thread-safe pool and returns a stable
 * reference to the canonical string instance.
 */
const std::string& internStringRef(std::string_view value);

/**
 * Interns a string into the global pool and returns its value.
 */
std::string internString(std::string_view value);

/**
 * Returns the number of distinct strings currently stored in the interning pool.
 */
std::size_t internedStringCount();

/**
 * String serializer mirroring UncivJson.kt's StringInterningSerializer.
 *
 * Writes plain JSON strings and reads plain strings, legacy LibGDX wrapped
 * {"class":"java.lang.String","value":"..."} objects, or primitive values,
 * interning non-null strings via the shared string pool.
 */
class StringInterningSerializer : public JsonSerializer<std::string> {
public:
    nlohmann::json write(const UncivJson& json, const std::string& value) const override;
    std::string read(const UncivJson& json, const nlohmann::json& jsonData) const override;

    /** Nullable read variant returning std::nullopt when jsonData is null. */
    std::optional<std::string> readNullable(const UncivJson& json,
                                            const nlohmann::json& jsonData) const;
};

/**
 * Vector2 serializer mirroring HexCoord.Serializer / LibGDX Vector2 serialization:
 * omits zero x/y fields on write and accepts plain numbers, omitted zero fields,
 * legacy {"class":"java.lang.Float","value":...} wrappers, or "(x,y)" strings on read.
 */
class Vector2Serializer : public JsonSerializer<gdx::Vector2> {
public:
    nlohmann::json write(const UncivJson& json, const gdx::Vector2& value) const override;
    gdx::Vector2 read(const UncivJson& json, const nlohmann::json& jsonData) const override;
};

namespace detail {

template <typename T>
struct is_optional : std::false_type {};
template <typename U>
struct is_optional<std::optional<U>> : std::true_type {};

template <typename T>
struct is_vector : std::false_type {};
template <typename U, typename Alloc>
struct is_vector<std::vector<U, Alloc>> : std::true_type {};

template <typename T>
struct is_string_map : std::false_type {};
template <typename V, typename Comp, typename Alloc>
struct is_string_map<std::map<std::string, V, Comp, Alloc>> : std::true_type {};
template <typename V, typename Hash, typename Eq, typename Alloc>
struct is_string_map<std::unordered_map<std::string, V, Hash, Eq, Alloc>> : std::true_type {};
template <typename V>
struct is_string_map<gdx::OrderedMap<std::string, V>> : std::true_type {};

template <typename T>
concept HasToJsonMethod = requires(const T& value) {
    { value.toJson() } -> std::convertible_to<nlohmann::json>;
};

template <typename T>
concept HasStaticFromJson = requires(const nlohmann::json& j) {
    { T::fromJson(j) } -> std::convertible_to<T>;
};

template <typename T>
concept HasMemberFromJson =
    std::default_initializable<T> &&
    requires(T& value, const nlohmann::json& j) {
        value.fromJson(j);
    };

/**
 * Unwraps legacy LibGDX typed wrapper objects of the form
 * {"class": "...", "value": <inner>} or {"value": <inner>}.
 */
const nlohmann::json& unwrapGdxValue(const nlohmann::json& j);

} // namespace detail

/**
 * Unciv JSON serializer/deserializer wrapping gdx::JsonParser and nlohmann::json.
 *
 * Mirrors com.badlogic.gdx.utils.Json configured by UncivJson.kt.
 * Instances are not thread-safe while writing; create a new instance via json()
 * for each parse or write operation.
 */
class UncivJson {
public:
    explicit UncivJson(OutputType outputType = OutputType::Minimal);

    OutputType getOutputType() const noexcept { return outputType_; }
    void setOutputType(OutputType outputType) noexcept { outputType_ = outputType; }

    bool getIgnoreUnknownFields() const noexcept { return ignoreUnknownFields_; }
    void setIgnoreUnknownFields(bool ignore) noexcept { ignoreUnknownFields_ = ignore; }

    bool getIgnoreDeprecated() const noexcept { return ignoreDeprecated_; }
    void setIgnoreDeprecated(bool ignore) noexcept { ignoreDeprecated_ = ignore; }

    bool getReadDeprecated() const noexcept { return readDeprecated_; }
    void setReadDeprecated(bool read) noexcept { readDeprecated_ = read; }

    bool getUsePrototypes() const noexcept { return usePrototypes_; }
    void setUsePrototypes(bool use) noexcept { usePrototypes_ = use; }

    bool getEnumNames() const noexcept { return enumNames_; }
    void setEnumNames(bool enumNames) noexcept { enumNames_ = enumNames; }

    /** Registers a custom serializer for type T on this UncivJson instance. */
    template <typename T>
    void setSerializer(std::shared_ptr<JsonSerializer<std::remove_cvref_t<T>>> serializer) {
        using CleanT = std::remove_cvref_t<T>;
        const std::type_index key(typeid(CleanT));
        if (serializer) {
            serializers_[key] = std::move(serializer);
        } else {
            serializers_.erase(key);
        }
    }

    /** Returns the registered custom serializer for type T, or nullptr if none. */
    template <typename T>
    std::shared_ptr<JsonSerializer<std::remove_cvref_t<T>>> getSerializer() const {
        using CleanT = std::remove_cvref_t<T>;
        const std::type_index key(typeid(CleanT));
        auto it = serializers_.find(key);
        if (it == serializers_.end()) return nullptr;
        return std::dynamic_pointer_cast<JsonSerializer<CleanT>>(it->second);
    }

    template <typename T>
    bool hasSerializer() const {
        return getSerializer<T>() != nullptr;
    }

    /**
     * Registers a global default serializer automatically applied by json().
     * Higher-layer types (such as KeyCharAndCode and HexCoord) can register
     * their serializers here without introducing circular header dependencies.
     */
    template <typename T>
    static void registerDefaultSerializer(
        std::shared_ptr<JsonSerializer<std::remove_cvref_t<T>>> serializer) {
        using CleanT = std::remove_cvref_t<T>;
        registerDefaultSerializerErased(
            std::type_index(typeid(CleanT)),
            std::static_pointer_cast<JsonSerializerBase>(std::move(serializer)));
    }

    /** Copies all globally registered default serializers into this instance. */
    void applyDefaultSerializers();

    // --- Imperative LibGDX-style writer API ---

    void writeObjectStart();
    void writeObjectStart(const std::string& name);
    void writeObjectEnd();

    void writeArrayStart();
    void writeArrayStart(const std::string& name);
    void writeArrayEnd();

    void writeNull();
    void writeNull(const std::string& name);

    template <typename T>
    void writeValue(const T& value) {
        writeRawValue(toJsonValue(value));
    }

    template <typename T>
    void writeValue(const std::string& name, const T& value) {
        writeRawValue(name, toJsonValue(value));
    }

    /** Returns and resets the root JSON value produced by imperative write calls. */
    nlohmann::json takeWrittenValue();
    void resetWriter();

    // --- Value conversion & formatting ---

    template <typename T>
    nlohmann::json toJsonValue(const T& value) const {
        using CleanT = std::remove_cvref_t<T>;

        if constexpr (std::is_same_v<CleanT, const char*> || std::is_same_v<CleanT, char*>) {
            if (value == nullptr) return nlohmann::json(nullptr);
            return toJsonValue(std::string(value));
        } else if constexpr (std::is_same_v<CleanT, std::string_view>) {
            return toJsonValue(std::string(value));
        } else if constexpr (std::is_array_v<CleanT> &&
                             std::is_same_v<std::remove_cv_t<std::remove_extent_t<CleanT>>, char>) {
            return toJsonValue(std::string(value));
        } else {
            if (auto ser = getSerializer<CleanT>()) {
                return ser->write(*this, value);
            }
            if constexpr (std::is_same_v<CleanT, nlohmann::json>) {
                return value;
            } else if constexpr (std::is_base_of_v<JsonSerializable, CleanT>) {
                UncivJson child = cloneConfiguration();
                child.writeObjectStart();
                value.write(child);
                child.writeObjectEnd();
                return child.takeWrittenValue();
            } else if constexpr (detail::HasToJsonMethod<CleanT>) {
                return value.toJson();
            } else if constexpr (detail::is_optional<CleanT>::value) {
                if (!value.has_value()) return nlohmann::json(nullptr);
                return toJsonValue(*value);
            } else if constexpr (detail::is_vector<CleanT>::value) {
                nlohmann::json arr = nlohmann::json::array();
                for (const auto& elem : value) {
                    arr.push_back(toJsonValue(elem));
                }
                return arr;
            } else if constexpr (detail::is_string_map<CleanT>::value) {
                nlohmann::json obj = nlohmann::json::object();
                for (const auto& [k, v] : value) {
                    obj[k] = toJsonValue(v);
                }
                return obj;
            } else {
                return nlohmann::json(value);
            }
        }
    }

    template <typename T>
    std::string toJson(const T& value) const {
        return formatOutput(toJsonValue(value));
    }

    std::string formatOutput(const nlohmann::json& value) const;

    std::string prettyPrint(const nlohmann::json& value, int indent = 2) const;
    std::string prettyPrint(const std::string& rawJson, int indent = 2) const;

    template <typename T>
    std::string prettyPrint(const T& value, int indent = 2) const {
        return prettyPrint(toJsonValue(value), indent);
    }

    // --- Lenient parsing & typed deserialization ---

    /**
     * Parses raw LibGDX/Unciv JSON text (supporting comments, trailing commas,
     * and unquoted keys) via gdx::JsonParser::sanitizeGdxJson.
     * @throws SerializationException on malformed JSON.
     */
    nlohmann::json parse(const std::string& raw) const;

    /**
     * Reads and parses a JSON file handle.
     * @throws SerializationException if the file does not exist or cannot be parsed.
     */
    nlohmann::json parseFile(const gdx::FileHandle& file) const;

    template <typename T>
    T readValue(const nlohmann::json& jsonData) const {
        using CleanT = std::remove_cvref_t<T>;

        if (auto ser = getSerializer<CleanT>()) {
            return ser->read(*this, jsonData);
        }

        if constexpr (std::is_same_v<CleanT, nlohmann::json>) {
            return jsonData;
        } else if constexpr (std::is_base_of_v<JsonSerializable, CleanT> &&
                             std::default_initializable<CleanT>) {
            CleanT obj;
            obj.read(*this, jsonData);
            return obj;
        } else if constexpr (detail::HasStaticFromJson<CleanT>) {
            return CleanT::fromJson(jsonData);
        } else if constexpr (detail::HasMemberFromJson<CleanT>) {
            CleanT obj;
            obj.fromJson(jsonData);
            return obj;
        } else if constexpr (detail::is_optional<CleanT>::value) {
            using InnerT = typename CleanT::value_type;
            if (jsonData.is_null()) return std::nullopt;
            return readValue<InnerT>(jsonData);
        } else if constexpr (detail::is_vector<CleanT>::value) {
            using ElemT = typename CleanT::value_type;
            CleanT result;
            if (jsonData.is_null()) return result;
            if (!jsonData.is_array()) {
                throw SerializationException("Expected JSON array while deserializing vector");
            }
            result.reserve(jsonData.size());
            for (const auto& elem : jsonData) {
                result.push_back(readValue<ElemT>(elem));
            }
            return result;
        } else if constexpr (detail::is_string_map<CleanT>::value) {
            using ValT = typename CleanT::mapped_type;
            CleanT result;
            if (jsonData.is_null()) return result;
            if (!jsonData.is_object()) {
                throw SerializationException("Expected JSON object while deserializing map");
            }
            for (const auto& [k, v] : jsonData.items()) {
                ValT parsed = readValue<ValT>(v);
                if constexpr (requires { result.insertOrAssign(k, std::move(parsed)); }) {
                    result.insertOrAssign(k, std::move(parsed));
                } else {
                    result.insert_or_assign(k, std::move(parsed));
                }
            }
            return result;
        } else if constexpr (std::is_same_v<CleanT, bool>) {
            const nlohmann::json& unwrapped = detail::unwrapGdxValue(jsonData);
            if (unwrapped.is_boolean()) return unwrapped.get<bool>();
            if (unwrapped.is_string()) {
                const std::string s = gdx::str::trim(unwrapped.get_ref<const std::string&>());
                if (gdx::str::equalsIgnoreCase(s, "true")) return true;
                if (gdx::str::equalsIgnoreCase(s, "false")) return false;
            }
            if (unwrapped.is_number()) return unwrapped.get<double>() != 0.0;
            throw SerializationException("Cannot convert JSON value to bool: " + jsonData.dump());
        } else if constexpr (std::is_integral_v<CleanT>) {
            const nlohmann::json& unwrapped = detail::unwrapGdxValue(jsonData);
            if (unwrapped.is_number_integer()) return unwrapped.get<CleanT>();
            if (unwrapped.is_number_float()) {
                return static_cast<CleanT>(unwrapped.get<double>());
            }
            if (unwrapped.is_string()) {
                const std::string& s = unwrapped.get_ref<const std::string&>();
                if (auto iv = gdx::str::toLongOrNull(s)) return static_cast<CleanT>(*iv);
                if (auto dv = gdx::str::toDoubleOrNull(s)) return static_cast<CleanT>(*dv);
            }
            throw SerializationException("Cannot convert JSON value to integer: " + jsonData.dump());
        } else if constexpr (std::is_floating_point_v<CleanT>) {
            const nlohmann::json& unwrapped = detail::unwrapGdxValue(jsonData);
            if (unwrapped.is_number()) return static_cast<CleanT>(unwrapped.get<double>());
            if (unwrapped.is_string()) {
                if (auto dv = gdx::str::toDoubleOrNull(unwrapped.get_ref<const std::string&>())) {
                    return static_cast<CleanT>(*dv);
                }
            }
            throw SerializationException("Cannot convert JSON value to floating-point: " +
                                         jsonData.dump());
        } else {
            try {
                return jsonData.get<CleanT>();
            } catch (const nlohmann::json::exception& e) {
                throw SerializationException("Failed to deserialize JSON value", e.what());
            }
        }
    }

    template <typename T>
    T readValue(const std::string& name, const nlohmann::json& jsonData) const {
        if (!jsonData.is_object() || !jsonData.contains(name)) {
            throw SerializationException("Missing required JSON field: " + name);
        }
        return readValue<T>(jsonData.at(name));
    }

    template <typename T>
    T readValue(const std::string& name, const T& defaultValue,
                const nlohmann::json& jsonData) const {
        if (!jsonData.is_object() || !jsonData.contains(name) || jsonData.at(name).is_null()) {
            return defaultValue;
        }
        return readValue<T>(jsonData.at(name));
    }

    template <typename T>
    T fromJson(const std::string& jsonText) const {
        return readValue<T>(parse(jsonText));
    }

    template <typename T>
    T fromJson(const gdx::FileHandle& file) const {
        return readValue<T>(parseFile(file));
    }

    template <typename T>
    T fromJson(const nlohmann::json& jsonData) const {
        return readValue<T>(jsonData);
    }

    /**
     * Load a JSON file by filePath from Gdx::files().internal(filePath)
     * (for packaged built-in assets; not appropriate for mod files).
     * @throws SerializationException
     */
    template <typename T>
    T fromJsonFile(const std::string& filePath) const {
        return fromJsonFile<T>(gdx::Gdx::files().internal(filePath));
    }

    /**
     * Load a JSON file by handle (internal/local/external is caller's decision).
     * Mirrors Json.fromJsonFile in UncivJson.kt.
     * @throws SerializationException
     */
    template <typename T>
    T fromJsonFile(const gdx::FileHandle& file) const {
        try {
            return fromJson<T>(file);
        } catch (const std::exception& e) {
            throw SerializationException("Could not parse json of file " + file.name(), e.what());
        }
    }

    /** Non-template overload returning raw parsed nlohmann::json. */
    nlohmann::json fromJsonFile(const std::string& filePath) const;
    nlohmann::json fromJsonFile(const gdx::FileHandle& file) const;

private:
    struct WriterFrame {
        nlohmann::json node;
        std::optional<std::string> pendingName;
    };

    void writeRawValue(nlohmann::json value);
    void writeRawValue(const std::string& name, nlohmann::json value);
    UncivJson cloneConfiguration() const;

    static void registerDefaultSerializerErased(std::type_index typeKey,
                                                std::shared_ptr<JsonSerializerBase> serializer);

    OutputType outputType_ = OutputType::Minimal;
    bool ignoreUnknownFields_ = false;
    bool ignoreDeprecated_ = false;
    bool readDeprecated_ = false;
    bool usePrototypes_ = true;
    bool enumNames_ = true;

    std::unordered_map<std::type_index, std::shared_ptr<JsonSerializerBase>> serializers_;
    std::vector<WriterFrame> writerStack_;
    nlohmann::json lastWritten_;
};

/**
 * Creates a newly configured UncivJson instance matching UncivJson.kt's json().
 *
 * Configures OutputType::Json, ignores deprecated and unknown fields, and
 * registers DurationSerializer, StringInterningSerializer, Vector2Serializer,
 * and any additional globally registered default serializers.
 *
 * UncivJson is not thread-safe. Use a new instance for each parse/write.
 */
UncivJson json();

/**
 * Free-function equivalents of Kotlin's Json.fromJsonFile extension functions.
 */
template <typename T>
T fromJsonFile(const UncivJson& jsonInstance, const std::string& filePath) {
    return jsonInstance.fromJsonFile<T>(filePath);
}

template <typename T>
T fromJsonFile(const UncivJson& jsonInstance, const gdx::FileHandle& file) {
    return jsonInstance.fromJsonFile<T>(file);
}

nlohmann::json fromJsonFile(const UncivJson& jsonInstance, const std::string& filePath);
nlohmann::json fromJsonFile(const UncivJson& jsonInstance, const gdx::FileHandle& file);

} // namespace unciv::json
