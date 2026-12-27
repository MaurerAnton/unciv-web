#include "unciv/logic/multiplayer/FriendList.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/json/UncivJson.hpp"

#include <algorithm>
#include <ostream>

namespace unciv::logic::multiplayer {

FriendList::FriendList()
    : FriendList(UncivGame::current().settings) {}

FriendList::FriendList(models::metadata::GameSettings& settings)
    : listOfFriends(settings.multiplayer.friendList),
      settings_(settings) {}

FriendList::ErrorType FriendList::add(const std::string& friendName, const std::string& playerID) {
    for (std::size_t index = 0; index < listOfFriends.size(); ++index) {
        if (listOfFriends[index].name == friendName) {
            return ErrorType::NAME;
        } else if (listOfFriends[index].playerID == playerID) {
            return ErrorType::ID;
        }
    }
    if (friendName.empty()) {
        return ErrorType::NONAME;
    } else if (playerID.empty()) {
        return ErrorType::NOID;
    } else if (playerID == settings_.multiplayer.getUserId()) {
        return ErrorType::YOURSELF;
    }
    listOfFriends.emplace_back(friendName, playerID);
    settings_.save();
    return ErrorType::NOERROR;
}

void FriendList::edit(const Friend& friendEntry,
                      const std::string& name,
                      const std::string& playerID) {
    const auto it = std::find(listOfFriends.begin(), listOfFriends.end(), friendEntry);
    if (it != listOfFriends.end()) {
        listOfFriends.erase(it);
    }
    listOfFriends.emplace_back(name, playerID);
    settings_.save();
}

void FriendList::deleteFriend(const Friend& friendEntry) {
    const auto it = std::find(listOfFriends.begin(), listOfFriends.end(), friendEntry);
    if (it != listOfFriends.end()) {
        listOfFriends.erase(it);
    }
    settings_.save();
}

FriendList::ErrorType FriendList::isFriendNameInFriendList(const std::string& name) const {
    const bool found = std::any_of(listOfFriends.begin(), listOfFriends.end(),
                                   [&name](const Friend& f) { return f.name == name; });
    return found ? ErrorType::ALREADYINLIST : ErrorType::NOERROR;
}

FriendList::ErrorType FriendList::isFriendIDInFriendList(const std::string& id) const {
    const bool found = std::any_of(listOfFriends.begin(), listOfFriends.end(),
                                   [&id](const Friend& f) { return f.playerID == id; });
    return found ? ErrorType::ALREADYINLIST : ErrorType::NOERROR;
}

std::optional<FriendList::Friend> FriendList::getFriendById(const std::string& id) const {
    for (const auto& entry : listOfFriends) {
        if (entry.playerID == id) {
            return entry;
        }
    }
    return std::nullopt;
}

std::optional<FriendList::Friend> FriendList::getFriendByName(const std::string& name) const {
    for (const auto& entry : listOfFriends) {
        if (entry.name == name) {
            return entry;
        }
    }
    return std::nullopt;
}

const std::array<FriendList::ErrorType, FriendList::ERROR_TYPE_COUNT>&
FriendList::errorTypeEntries() {
    static const std::array<ErrorType, ERROR_TYPE_COUNT> kEntries = {
        ErrorType::NOERROR,
        ErrorType::NAME,
        ErrorType::ID,
        ErrorType::NONAME,
        ErrorType::NOID,
        ErrorType::YOURSELF,
        ErrorType::ALREADYINLIST
    };
    return kEntries;
}

const std::string& FriendList::errorTypeName(ErrorType errorType) {
    static const std::string kNoError = "NOERROR";
    static const std::string kName = "NAME";
    static const std::string kId = "ID";
    static const std::string kNoName = "NONAME";
    static const std::string kNoId = "NOID";
    static const std::string kYourself = "YOURSELF";
    static const std::string kAlreadyInList = "ALREADYINLIST";
    switch (errorType) {
        case ErrorType::NOERROR: return kNoError;
        case ErrorType::NAME: return kName;
        case ErrorType::ID: return kId;
        case ErrorType::NONAME: return kNoName;
        case ErrorType::NOID: return kNoId;
        case ErrorType::YOURSELF: return kYourself;
        case ErrorType::ALREADYINLIST: return kAlreadyInList;
    }
    return kNoError;
}

std::optional<FriendList::ErrorType> FriendList::errorTypeFromName(std::string_view name) {
    for (const ErrorType entry : errorTypeEntries()) {
        if (errorTypeName(entry) == name) {
            return entry;
        }
    }
    return std::nullopt;
}

std::ostream& operator<<(std::ostream& os, FriendList::ErrorType errorType) {
    return os << FriendList::errorTypeName(errorType);
}

void to_json(nlohmann::json& j, FriendList::ErrorType errorType) {
    j = FriendList::errorTypeName(errorType);
}

void from_json(const nlohmann::json& j, FriendList::ErrorType& errorType) {
    if (!j.is_string()) {
        throw json::SerializationException("Expected string for FriendList::ErrorType");
    }
    const auto parsed = FriendList::errorTypeFromName(j.get_ref<const std::string&>());
    if (!parsed.has_value()) {
        throw json::SerializationException("Unknown FriendList::ErrorType: " +
                                           j.get<std::string>());
    }
    errorType = *parsed;
}

} // namespace unciv::logic::multiplayer
