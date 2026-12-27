#include "unciv/logic/multiplayer/storage/UncivServerFileStorage.hpp"

#include "unciv/logic/multiplayer/storage/SimpleHttp.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/utils/Log.hpp"

#include <stdexcept>

namespace unciv::logic::multiplayer::storage {

UncivServerFileStorage& UncivServerFileStorage::instance() {
    static UncivServerFileStorage singleton;
    return singleton;
}

std::string UncivServerFileStorage::fileUrl(const std::string& fileName) const {
    return serverUrl + "/files/" + fileName;
}

void UncivServerFileStorage::saveFileData(const std::string& fileName, const std::string& data) {
    SimpleHttp::sendRequest(
        SimpleHttp::kMethodPut,
        fileUrl(fileName),
        data,
        timeout,
        authHeader,
        [](bool success, const std::string& result, std::optional<int> code) {
            if (!success) {
                utils::debug("Error from UncivServer during save: %s", result);
                if (code.has_value() && *code == 401) {
                    throw MultiplayerAuthException(std::runtime_error(result));
                }
                const std::string codeStr =
                    code.has_value() ? std::to_string(*code) : std::string("null");
                throw std::runtime_error(codeStr + " " + result);
            }
        });
}

std::unique_ptr<std::istream> UncivServerFileStorage::loadFileData(const std::string& fileName) {
    try {
        return SimpleHttp::openStream(SimpleHttp::kMethodGet,
                                      fileUrl(fileName),
                                      "",
                                      timeout,
                                      authHeader)
            .body;
    } catch (const SimpleHttp::HttpStatusException& ex) {
        utils::debug("Error from UncivServer during load: %s", ex.message());
        if (ex.code.has_value() && *ex.code == 404) {
            throw MultiplayerFileNotFoundException(std::runtime_error(ex.message()));
        }
        throw std::runtime_error(ex.message());
    }
}

std::unique_ptr<FileMetaData> UncivServerFileStorage::getFileMetaData(const std::string&) {
    throw std::logic_error("UncivServerFileStorage::getFileMetaData is not implemented");
}

void UncivServerFileStorage::deleteFile(const std::string& fileName) {
    SimpleHttp::sendRequest(
        SimpleHttp::kMethodDelete,
        fileUrl(fileName),
        "",
        timeout,
        authHeader,
        [](bool success, const std::string& result, std::optional<int> code) {
            if (!success) {
                if (code.has_value() && *code == 404) {
                    throw MultiplayerFileNotFoundException(std::runtime_error(result));
                }
                throw std::runtime_error(result);
            }
        });
}

bool UncivServerFileStorage::authenticate(const std::string& userId, const std::string& password) {
    bool authenticated = false;
    const std::string preEncodedAuthValue = userId + ":" + password;
    HeaderMap header;
    header.insertOrAssign("Authorization",
                          "Basic " + models::metadata::base64Encode(preEncodedAuthValue));
    authHeader = header;

    SimpleHttp::sendGetRequest(
        serverUrl + "/auth",
        timeout,
        authHeader,
        [this, &authenticated](bool success, const std::string& result, std::optional<int> code) {
            if (!success) {
                utils::debug("Error from UncivServer during authentication: %s", result);
                authHeader.reset();
                if (code.has_value() && *code == 401) {
                    throw MultiplayerAuthException(std::runtime_error(result));
                }
                throw std::runtime_error(result);
            } else {
                authenticated = true;
            }
        });
    return authenticated;
}

AuthStatus UncivServerFileStorage::checkAuthStatus(const std::string& userId,
                                                   const std::string& password) {
    AuthStatus authStatus = AuthStatus::UNKNOWN;
    const std::string preEncodedAuthValue = userId + ":" + password;
    HeaderMap header;
    header.insertOrAssign("Authorization",
                          "Basic " + models::metadata::base64Encode(preEncodedAuthValue));
    authHeader = header;

    SimpleHttp::sendGetRequest(
        serverUrl + "/auth",
        timeout,
        authHeader,
        [&authStatus](bool, const std::string&, std::optional<int> code) {
            if (!code.has_value()) {
                authStatus = AuthStatus::UNKNOWN;
                return;
            }
            switch (*code) {
                case 200: authStatus = AuthStatus::VERIFIED; break;
                case 204: authStatus = AuthStatus::UNREGISTERED; break;
                case 401: authStatus = AuthStatus::UNAUTHORIZED; break;
                default: authStatus = AuthStatus::UNKNOWN; break;
            }
        });
    return authStatus;
}

bool UncivServerFileStorage::setPassword(const std::string& newPassword) {
    if (!authHeader.has_value()) {
        return false;
    }

    bool setSuccessful = false;
    SimpleHttp::sendRequest(
        SimpleHttp::kMethodPut,
        serverUrl + "/auth",
        newPassword,
        timeout,
        authHeader,
        [&setSuccessful](bool success, const std::string& result, std::optional<int> code) {
            if (!success) {
                utils::debug("Error from UncivServer during password set: %s", result);
                if (code.has_value() && *code == 401) {
                    throw MultiplayerAuthException(std::runtime_error(result));
                }
                throw std::runtime_error(result);
            } else {
                setSuccessful = true;
            }
        });
    return setSuccessful;
}

} // namespace unciv::logic::multiplayer::storage
