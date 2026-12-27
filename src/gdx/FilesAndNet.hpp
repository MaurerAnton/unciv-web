#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>

namespace gdx {

enum class FileType { Classpath, Internal, External, Absolute, Local };

class FileHandle {
public:
    FileHandle() = default;
    FileHandle(std::string path, FileType type = FileType::Local);

    std::string path() const { return path_; }
    std::string name() const;
    std::string nameWithoutExtension() const;
    std::string extension() const;
    FileType type() const { return type_; }

    FileHandle child(const std::string& childName) const;
    FileHandle sibling(const std::string& siblingName) const;
    FileHandle parent() const;

    bool exists() const;
    bool isDirectory() const;
    std::vector<FileHandle> list() const;
    std::vector<FileHandle> list(const std::string& suffix) const;

    std::string readString(const std::string& charset = "UTF-8") const;
    std::vector<std::uint8_t> readBytes() const;
    void writeString(const std::string& text, bool append = false,
                     const std::string& charset = "UTF-8") const;
    void writeBytes(const std::vector<std::uint8_t>& bytes, bool append = false) const;

    bool mkdirs() const;
    bool deleteFile() const;
    bool deleteDirectory() const;
    void copyTo(const FileHandle& dest) const;
    void moveTo(const FileHandle& dest) const;
    std::int64_t length() const;
    std::int64_t lastModified() const;

    std::filesystem::path resolvedPath() const;

private:
    std::string path_;
    FileType type_ = FileType::Local;
};

class Files {
public:
    Files();
    FileHandle internal(const std::string& path) const;
    FileHandle local(const std::string& path) const;
    FileHandle external(const std::string& path) const;
    FileHandle absolute(const std::string& path) const;
    FileHandle classpath(const std::string& path) const;

    const std::string& getLocalStoragePath() const { return localRoot_; }
    const std::string& getExternalStoragePath() const { return externalRoot_; }
    void setInternalRoot(const std::string& root) { internalRoot_ = root; }
    void setLocalRoot(const std::string& root) { localRoot_ = root; }

private:
    std::string internalRoot_;
    std::string localRoot_;
    std::string externalRoot_;
};

class Preferences {
public:
    explicit Preferences(std::string name);
    std::string getString(const std::string& key, const std::string& def = "") const;
    void putString(const std::string& key, const std::string& val);
    int getInteger(const std::string& key, int def = 0) const;
    void putInteger(const std::string& key, int val);
    float getFloat(const std::string& key, float def = 0.0f) const;
    void putFloat(const std::string& key, float val);
    bool getBoolean(const std::string& key, bool def = false) const;
    void putBoolean(const std::string& key, bool val);
    std::int64_t getLong(const std::string& key, std::int64_t def = 0) const;
    void putLong(const std::string& key, std::int64_t val);
    bool contains(const std::string& key) const;
    void remove(const std::string& key);
    void clear();
    void flush();

private:
    std::string name_;
    nlohmann::json data_ = nlohmann::json::object();
};

class Sound {
public:
    explicit Sound(std::string path = "") : path_(std::move(path)) {}
    std::int64_t play(float volume = 1.0f, float pitch = 1.0f, float pan = 0.0f) {
        (void)volume; (void)pitch; (void)pan;
        return ++nextId_;
    }
    void stop() {}
    void pause() {}
    void resume() {}
    void dispose() {}
    const std::string& path() const { return path_; }

private:
    std::string path_;
    std::int64_t nextId_ = 0;
};

class Music {
public:
    explicit Music(std::string path = "") : path_(std::move(path)) {}
    void play() { playing_ = true; }
    void pause() { playing_ = false; }
    void stop() { playing_ = false; position_ = 0.0f; }
    bool isPlaying() const { return playing_; }
    void setLooping(bool loop) { looping_ = loop; }
    bool isLooping() const { return looping_; }
    void setVolume(float v) { volume_ = v; }
    float getVolume() const { return volume_; }
    void setPosition(float pos) { position_ = pos; }
    float getPosition() const { return position_; }
    void setOnCompletionListener(std::function<void()> cb) { onComplete_ = std::move(cb); }
    void dispose() { playing_ = false; }
    const std::string& path() const { return path_; }

private:
    std::string path_;
    bool playing_ = false;
    bool looping_ = false;
    float volume_ = 1.0f;
    float position_ = 0.0f;
    std::function<void()> onComplete_;
};

class Audio {
public:
    std::shared_ptr<Sound> newSound(const FileHandle& file);
    std::shared_ptr<Music> newMusic(const FileHandle& file);
};

class Clipboard {
public:
    std::string getContents() const { return text_; }
    void setContents(const std::string& content) { text_ = content; }
    bool hasContents() const { return !text_.empty(); }
private:
    std::string text_;
};

class Net {
public:
    struct HttpRequest {
        std::string method = "GET";
        std::string url;
        std::string content;
        int timeOut = 10000;
        std::unordered_map<std::string, std::string> headers;
    };
    struct HttpResponse {
        int statusCode = 0;
        std::string body;
        std::unordered_map<std::string, std::string> headers;
    };
    struct HttpResponseListener {
        std::function<void(const HttpResponse&)> handleHttpResponse;
        std::function<void(const std::string&)> failed;
        std::function<void()> cancelled;
    };

    void sendHttpRequest(const HttpRequest& req, const HttpResponseListener& listener);
    bool openURI(const std::string& uri);
};

// Lenient JSON parser mirroring LibGDX Json (supports // comments, /* */ comments,
// trailing commas, and unquoted keys used throughout Unciv JSON files).
namespace JsonParser {
std::string sanitizeGdxJson(const std::string& raw);
nlohmann::json parse(const std::string& raw);
nlohmann::json parseFile(const FileHandle& file);
std::string prettyPrint(const nlohmann::json& j, int indent = 2);
} // namespace JsonParser

} // namespace gdx
