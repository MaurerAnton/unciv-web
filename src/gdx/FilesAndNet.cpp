#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"

#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace gdx {

FileHandle::FileHandle(std::string path, FileType type)
    : path_(std::move(path)), type_(type) {}

std::string FileHandle::name() const {
    return fs::path(path_).filename().string();
}

std::string FileHandle::nameWithoutExtension() const {
    return fs::path(path_).stem().string();
}

std::string FileHandle::extension() const {
    std::string ext = fs::path(path_).extension().string();
    if (!ext.empty() && ext[0] == '.') ext.erase(0, 1);
    return ext;
}

FileHandle FileHandle::child(const std::string& childName) const {
    if (path_.empty()) return FileHandle(childName, type_);
    return FileHandle((fs::path(path_) / childName).generic_string(), type_);
}

FileHandle FileHandle::sibling(const std::string& siblingName) const {
    return FileHandle((fs::path(path_).parent_path() / siblingName).generic_string(), type_);
}

FileHandle FileHandle::parent() const {
    return FileHandle(fs::path(path_).parent_path().generic_string(), type_);
}

std::filesystem::path FileHandle::resolvedPath() const {
    return fs::path(path_);
}

bool FileHandle::exists() const {
    std::error_code ec;
    return fs::exists(resolvedPath(), ec);
}

bool FileHandle::isDirectory() const {
    std::error_code ec;
    return fs::is_directory(resolvedPath(), ec);
}

std::vector<FileHandle> FileHandle::list() const {
    std::vector<FileHandle> out;
    std::error_code ec;
    if (!fs::is_directory(resolvedPath(), ec)) return out;
    for (const auto& entry : fs::directory_iterator(resolvedPath(), ec)) {
        out.emplace_back(entry.path().generic_string(), type_);
    }
    return out;
}

std::vector<FileHandle> FileHandle::list(const std::string& suffix) const {
    std::vector<FileHandle> out;
    for (auto& fh : list()) {
        if (str::endsWith(fh.name(), suffix)) out.push_back(std::move(fh));
    }
    return out;
}

std::string FileHandle::readString(const std::string&) const {
    std::ifstream in(resolvedPath(), std::ios::binary);
    if (!in) return "";
    std::ostringstream oss;
    oss << in.rdbuf();
    std::string text = oss.str();
    // Strip UTF-8 BOM if present.
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }
    return text;
}

std::vector<std::uint8_t> FileHandle::readBytes() const {
    std::ifstream in(resolvedPath(), std::ios::binary);
    if (!in) return {};
    return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)),
                                     std::istreambuf_iterator<char>());
}

void FileHandle::writeString(const std::string& text, bool append, const std::string&) const {
    std::error_code ec;
    auto p = resolvedPath();
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary | (append ? std::ios::app : std::ios::trunc));
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

void FileHandle::writeBytes(const std::vector<std::uint8_t>& bytes, bool append) const {
    std::error_code ec;
    auto p = resolvedPath();
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary | (append ? std::ios::app : std::ios::trunc));
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
}

bool FileHandle::mkdirs() const {
    std::error_code ec;
    return fs::create_directories(resolvedPath(), ec);
}

bool FileHandle::deleteFile() const {
    std::error_code ec;
    return fs::remove(resolvedPath(), ec);
}

bool FileHandle::deleteDirectory() const {
    std::error_code ec;
    return fs::remove_all(resolvedPath(), ec) > 0;
}

void FileHandle::copyTo(const FileHandle& dest) const {
    std::error_code ec;
    if (dest.resolvedPath().has_parent_path())
        fs::create_directories(dest.resolvedPath().parent_path(), ec);
    fs::copy(resolvedPath(), dest.resolvedPath(),
             fs::copy_options::overwrite_existing | fs::copy_options::recursive, ec);
}

void FileHandle::moveTo(const FileHandle& dest) const {
    std::error_code ec;
    if (dest.resolvedPath().has_parent_path())
        fs::create_directories(dest.resolvedPath().parent_path(), ec);
    fs::rename(resolvedPath(), dest.resolvedPath(), ec);
}

std::int64_t FileHandle::length() const {
    std::error_code ec;
    auto sz = fs::file_size(resolvedPath(), ec);
    return ec ? 0 : static_cast<std::int64_t>(sz);
}

std::int64_t FileHandle::lastModified() const {
    std::error_code ec;
    auto ft = fs::last_write_time(resolvedPath(), ec);
    if (ec) return 0;
    return static_cast<std::int64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(ft.time_since_epoch()).count());
}

Files::Files() {
    std::error_code ec;
    localRoot_ = fs::current_path(ec).generic_string();
    externalRoot_ = localRoot_;
    // Prefer assets/ when running from repository root.
    if (fs::exists(fs::path(localRoot_) / "assets", ec)) {
        internalRoot_ = (fs::path(localRoot_) / "assets").generic_string();
    } else {
        internalRoot_ = localRoot_;
    }
}

FileHandle Files::internal(const std::string& path) const {
    if (fs::path(path).is_absolute() || path.rfind("assets/", 0) == 0)
        return FileHandle(path, FileType::Internal);
    return FileHandle((fs::path(internalRoot_) / path).generic_string(), FileType::Internal);
}

FileHandle Files::local(const std::string& path) const {
    if (fs::path(path).is_absolute()) return FileHandle(path, FileType::Local);
    return FileHandle((fs::path(localRoot_) / path).generic_string(), FileType::Local);
}

FileHandle Files::external(const std::string& path) const {
    if (fs::path(path).is_absolute()) return FileHandle(path, FileType::External);
    return FileHandle((fs::path(externalRoot_) / path).generic_string(), FileType::External);
}

FileHandle Files::absolute(const std::string& path) const {
    return FileHandle(path, FileType::Absolute);
}

FileHandle Files::classpath(const std::string& path) const {
    return internal(path);
}

Preferences::Preferences(std::string name) : name_(std::move(name)) {}

std::string Preferences::getString(const std::string& key, const std::string& def) const {
    return data_.contains(key) && data_[key].is_string() ? data_[key].get<std::string>() : def;
}
void Preferences::putString(const std::string& key, const std::string& val) { data_[key] = val; }

int Preferences::getInteger(const std::string& key, int def) const {
    return data_.contains(key) && data_[key].is_number_integer() ? data_[key].get<int>() : def;
}
void Preferences::putInteger(const std::string& key, int val) { data_[key] = val; }

float Preferences::getFloat(const std::string& key, float def) const {
    return data_.contains(key) && data_[key].is_number() ? data_[key].get<float>() : def;
}
void Preferences::putFloat(const std::string& key, float val) { data_[key] = val; }

bool Preferences::getBoolean(const std::string& key, bool def) const {
    return data_.contains(key) && data_[key].is_boolean() ? data_[key].get<bool>() : def;
}
void Preferences::putBoolean(const std::string& key, bool val) { data_[key] = val; }

std::int64_t Preferences::getLong(const std::string& key, std::int64_t def) const {
    return data_.contains(key) && data_[key].is_number_integer()
               ? data_[key].get<std::int64_t>()
               : def;
}
void Preferences::putLong(const std::string& key, std::int64_t val) { data_[key] = val; }

bool Preferences::contains(const std::string& key) const { return data_.contains(key); }
void Preferences::remove(const std::string& key) { data_.erase(key); }
void Preferences::clear() { data_ = nlohmann::json::object(); }
void Preferences::flush() {}

std::shared_ptr<Sound> Audio::newSound(const FileHandle& file) {
    return std::make_shared<Sound>(file.path());
}

std::shared_ptr<Music> Audio::newMusic(const FileHandle& file) {
    return std::make_shared<Music>(file.path());
}

void Net::sendHttpRequest(const HttpRequest&, const HttpResponseListener& listener) {
    if (listener.failed) listener.failed("Network transport not configured in offline mode");
}

bool Net::openURI(const std::string&) { return false; }

namespace JsonParser {

// Converts LibGDX lenient JSON (comments, trailing commas, unquoted keys) into strict JSON.
std::string sanitizeGdxJson(const std::string& raw) {
    // Pass 1: strip // and /* */ comments while preserving string literals.
    std::string noComments;
    noComments.reserve(raw.size());
    bool inStr = false;
    bool escaped = false;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        char c = raw[i];
        if (inStr) {
            noComments.push_back(c);
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') inStr = false;
            continue;
        }
        if (c == '"') {
            inStr = true;
            noComments.push_back(c);
            continue;
        }
        if (c == '/' && i + 1 < raw.size() && raw[i + 1] == '/') {
            while (i < raw.size() && raw[i] != '\n') ++i;
            if (i < raw.size()) noComments.push_back('\n');
            continue;
        }
        if (c == '/' && i + 1 < raw.size() && raw[i + 1] == '*') {
            i += 2;
            while (i + 1 < raw.size() && !(raw[i] == '*' && raw[i + 1] == '/')) ++i;
            ++i;
            continue;
        }
        noComments.push_back(c);
    }

    // Pass 2: remove trailing commas before '}' or ']' and quote unquoted object keys.
    std::string out;
    out.reserve(noComments.size() + 64);
    inStr = false;
    escaped = false;
    for (std::size_t i = 0; i < noComments.size(); ++i) {
        char c = noComments[i];
        if (inStr) {
            out.push_back(c);
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') inStr = false;
            continue;
        }
        if (c == '"') {
            inStr = true;
            out.push_back(c);
            continue;
        }
        if (c == ',') {
            std::size_t j = i + 1;
            while (j < noComments.size() &&
                   std::isspace(static_cast<unsigned char>(noComments[j])))
                ++j;
            if (j < noComments.size() && (noComments[j] == '}' || noComments[j] == ']')) {
                continue; // skip trailing comma
            }
            out.push_back(c);
            continue;
        }
        // Check for unquoted identifier key followed by ':' right after '{' or ','.
        if ((std::isalpha(static_cast<unsigned char>(c)) || c == '_')) {
            // Look back in `out` skipping whitespace.
            std::size_t k = out.size();
            while (k > 0 && std::isspace(static_cast<unsigned char>(out[k - 1]))) --k;
            if (k > 0 && (out[k - 1] == '{' || out[k - 1] == ',')) {
                std::size_t end = i;
                while (end < noComments.size() &&
                       (std::isalnum(static_cast<unsigned char>(noComments[end])) ||
                        noComments[end] == '_' || noComments[end] == '-' || noComments[end] == '.'))
                    ++end;
                std::size_t after = end;
                while (after < noComments.size() &&
                       std::isspace(static_cast<unsigned char>(noComments[after])))
                    ++after;
                if (after < noComments.size() && noComments[after] == ':') {
                    out.push_back('"');
                    out.append(noComments, i, end - i);
                    out.push_back('"');
                    i = end - 1;
                    continue;
                }
            }
        }
        out.push_back(c);
    }
    return out;
}

nlohmann::json parse(const std::string& raw) {
    const std::string clean = sanitizeGdxJson(raw);
    return nlohmann::json::parse(clean, nullptr, false);
}

nlohmann::json parseFile(const FileHandle& file) {
    return parse(file.readString());
}

std::string prettyPrint(const nlohmann::json& j, int indent) {
    return j.dump(indent);
}

} // namespace JsonParser

} // namespace gdx
