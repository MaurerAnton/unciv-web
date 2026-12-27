#pragma once

#include "unciv/models/metadata/GameSettings.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

// Prevent Windows <winerror.h> macro `NOERROR` from colliding with ErrorType::NOERROR.
#ifdef NOERROR
#undef NOERROR
#endif

namespace unciv::logic::multiplayer {

/**
 * Manages the user's multiplayer friends list backed by `GameSettings::multiplayer::friendList`.
 *
 * Mirrors `com.unciv.logic.multiplayer.FriendList` 1:1.
 */
class FriendList {
public:
    enum class ErrorType {
        NOERROR,
        NAME,
        ID,
        NONAME,
        NOID,
        YOURSELF,
        ALREADYINLIST
    };

    static constexpr std::size_t ERROR_TYPE_COUNT = 7;

    /** Canonical Friend data struct shared with `GameSettings::GameSettingsMultiplayer::Friend`. */
    using Friend = models::metadata::GameSettings::GameSettingsMultiplayer::Friend;

    /** Constructs a FriendList bound to `UncivGame::current().settings`. */
    FriendList();

    /** Constructs a FriendList bound to an explicit `GameSettings` instance. */
    explicit FriendList(models::metadata::GameSettings& settings);

    FriendList(const FriendList&) = delete;
    FriendList& operator=(const FriendList&) = delete;

    /** Direct reference to `settings.multiplayer.friendList`. */
    std::vector<Friend>& listOfFriends;

    ErrorType add(const std::string& friendName, const std::string& playerID);

    void edit(const Friend& friendEntry, const std::string& name, const std::string& playerID);

    /** Removes [friendEntry] from the friend list and saves settings (mirrors Kotlin `delete`). */
    void deleteFriend(const Friend& friendEntry);

    /** Alias for `deleteFriend` avoiding the C++ reserved `delete` keyword. */
    void remove(const Friend& friendEntry) { deleteFriend(friendEntry); }

    std::vector<Friend>& getFriendsList() noexcept { return listOfFriends; }
    const std::vector<Friend>& getFriendsList() const noexcept { return listOfFriends; }

    ErrorType isFriendNameInFriendList(const std::string& name) const;
    ErrorType isFriendIDInFriendList(const std::string& id) const;

    std::optional<Friend> getFriendById(const std::string& id) const;
    std::optional<Friend> getFriendByName(const std::string& name) const;

    // Enum metadata and JSON helpers for ErrorType
    static const std::array<ErrorType, ERROR_TYPE_COUNT>& errorTypeEntries();
    static const std::string& errorTypeName(ErrorType errorType);
    static std::optional<ErrorType> errorTypeFromName(std::string_view name);

private:
    models::metadata::GameSettings& settings_;
};

std::ostream& operator<<(std::ostream& os, FriendList::ErrorType errorType);
void to_json(nlohmann::json& j, FriendList::ErrorType errorType);
void from_json(const nlohmann::json& j, FriendList::ErrorType& errorType);

} // namespace unciv::logic::multiplayer
