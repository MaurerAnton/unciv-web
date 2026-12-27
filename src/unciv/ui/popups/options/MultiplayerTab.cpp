#include "unciv/ui/popups/options/MultiplayerTab.hpp"

#include "gdx/Gdx.hpp"
#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/files/IMediaFinder.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/logic/multiplayer/storage/FileStorage.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/SoundPlayer.hpp"
#include "unciv/ui/components/extensions/FormattingExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::ui::popups::options {

namespace {

bool isBlankString(std::string_view s) {
    for (const unsigned char ch : s) {
        if (!std::isspace(ch)) {
            return false;
        }
    }
    return true;
}

std::string trimTrailingSlashes(std::string s) {
    while (!s.empty() && s.back() == '/') {
        s.pop_back();
    }
    return s;
}

bool isUnreservedOrValidHostChar(unsigned char c) {
    return std::isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~';
}

} // namespace

MultiplayerTab::MultiplayerTab(OptionsPopup& optionsPopup)
    : OptionsPopupTab(optionsPopup), mpSettings_(settings.multiplayer) {}

logic::multiplayer::storage::MultiplayerServer* MultiplayerTab::getMpServer() const {
    return game.onlineMultiplayer ? &game.onlineMultiplayer->multiplayerServer : nullptr;
}

void MultiplayerTab::lateInitialize() {
    using components::extensions::ChronoUnit;

    addCheckbox("Enable multiplayer status button in singleplayer games",
                mpSettings_.statusButtonInSinglePlayer,
                /*updateWorld=*/true);

    components::extensions::addSeparator(*this);

    auto curRefreshSelect = std::make_shared<RefreshSelectOptions>(
        mpSettings_.currentGameRefreshDelay,
        createRefreshOptions(ChronoUnit::Seconds, {3, 5}),
        createRefreshOptions(ChronoUnit::Seconds, {10, 20, 30, 60}));
    curRefreshSelect->selectBox = addSelectBox(
        "Update status of currently played game every:",
        curRefreshSelect->asProperty(),
        curRefreshSelect->getItems());

    auto allRefreshSelect = std::make_shared<RefreshSelectOptions>(
        mpSettings_.allGameRefreshDelay,
        createRefreshOptions(ChronoUnit::Seconds, {15, 30}),
        createRefreshOptions(ChronoUnit::Minutes, {1, 2, 5, 15}));
    allRefreshSelect->selectBox = addSelectBox(
        "In-game, update status of all games every:",
        allRefreshSelect->asProperty(),
        allRefreshSelect->getItems());

    components::extensions::addSeparator(*this);

    auto turnCheckerSelect = addTurnCheckerOptions();

    // Cache labeled sounds only while populating the async SelectBoxes.
    auto labeledSounds = std::make_shared<logic::files::IMediaFinder::LabeledSounds>();
    auto labeledSoundsMutex = std::make_shared<std::mutex>();
    auto soundsProvider = [labeledSounds, labeledSoundsMutex]() -> std::vector<UncivSoundLabeled> {
        std::lock_guard<std::mutex> lock(*labeledSoundsMutex);
        const auto entries = labeledSounds->getLabeledSounds();
        std::vector<UncivSoundLabeled> result;
        result.reserve(entries.size());
        for (const auto& entry : entries) {
            result.emplace_back(entry);
        }
        return result;
    };

    UncivSoundProxy currentSoundProxy(mpSettings_.currentGameTurnNotificationSound);
    UncivSoundProxy otherSoundProxy(mpSettings_.otherGameTurnNotificationSound);

    addAsyncSelectBox<UncivSoundLabeled>(
        "Sound notification for when it's your turn in your currently open game:",
        currentSoundProxy.asProperty(),
        soundsProvider,
        utils::Dispatcher::DAEMON(),
        [](const UncivSoundLabeled& sound) { audio::SoundPlayer::play(sound.value); });

    addAsyncSelectBox<UncivSoundLabeled>(
        "Sound notification for when it's your turn in any other game:",
        otherSoundProxy.asProperty(),
        soundsProvider,
        utils::Dispatcher::DAEMON(),
        [](const UncivSoundLabeled& sound) { audio::SoundPlayer::play(sound.value); });

    components::extensions::addSeparator(*this);

    std::vector<std::shared_ptr<RefreshSelectOptions>> toUpdate;
    toUpdate.push_back(curRefreshSelect);
    toUpdate.push_back(allRefreshSelect);
    if (turnCheckerSelect) {
        toUpdate.push_back(turnCheckerSelect);
    }
    addMultiplayerServerOptions(toUpdate);

    OptionsPopupTab::lateInitialize();
}

void MultiplayerTab::addMultiplayerServerOptions(
    const std::vector<std::shared_ptr<RefreshSelectOptions>>& toUpdate) {
    using logic::multiplayer::Multiplayer;
    using logic::multiplayer::storage::AuthStatus;

    auto connectionToServerButton = components::extensions::toTextButton("Check connection");

    const std::string textToShowForOnlineMultiplayerAddress =
        Multiplayer::usesCustomServer() ? mpSettings_.getServer() : std::string("https://");

    auto multiplayerServerTextField = std::make_shared<components::widgets::UncivTextField>(
        "Server address", textToShowForOnlineMultiplayerAddress);
    multiplayerServerTextField->setTextFieldFilter(
        [](const components::widgets::TextFieldWithFixes&, char c) {
            return c != ' ' && c != '\r' && c != '\n' && c != '\t' && c != '\\';
        });

    auto serverIpTable = std::make_shared<gdx::Table>();

    auto serverAddressLabel = components::extensions::toLabel("Server address");
    std::weak_ptr<components::widgets::UncivTextField> weakServerField = multiplayerServerTextField;
    components::input::onClick(*serverAddressLabel, [weakServerField]() {
        if (!gdx::Gdx::isInitialized()) {
            return;
        }
        if (auto field = weakServerField.lock()) {
            field->setText(gdx::Gdx::app().getClipboard().getContents());
        }
    });
    serverIpTable->add(serverAddressLabel)
        .colspan(2)
        .padBottom(static_cast<float>(Constants::defaultFontSize) / 2.0f)
        .row();

    auto errorTextField = components::extensions::toLabel("", gdx::Color::RED);
    errorTextField->setVisible(false);
    serverIpTable->add(errorTextField).colspan(2).row();

    auto inFixUrl = std::make_shared<bool>(false);
    std::weak_ptr<gdx::Label> weakErrorLabel = errorTextField;
    std::weak_ptr<gdx::TextButton> weakConnectButton = connectionToServerButton;

    components::input::onChange(
        *multiplayerServerTextField,
        [this, weakServerField, weakErrorLabel, weakConnectButton, inFixUrl,
         toUpdate](gdx::ChangeEvent*) {
            if (*inFixUrl) {
                return;
            }
            auto field = weakServerField.lock();
            if (!field) {
                return;
            }
            {
                *inFixUrl = true;
                struct ResetGuard {
                    bool& flag;
                    ~ResetGuard() { flag = false; }
                } guard{*inFixUrl};
                fixTextFieldUrlOnType(*field);
            }

            auto errLabel = weakErrorLabel.lock();
            try {
                // Trim trailing slashes only during URI validation, not while typing.
                const std::string normalizedUrl =
                    validateAndNormalizeServerUrl(trimTrailingSlashes(field->getText()));
                settings.multiplayer.setServer(normalizedUrl);
                if (errLabel) {
                    errLabel->setVisible(false);
                }
                field->setColor(gdx::Color::GREEN);
            } catch (const std::exception& ex) {
                if (errLabel) {
                    errLabel->setText(ex.what());
                    errLabel->setVisible(true);
                }
                field->setColor(gdx::Color::RED);
            }

            const bool isCustomServer = Multiplayer::usesCustomServer();
            if (auto btn = weakConnectButton.lock()) {
                components::extensions::setEnabled(*btn, isCustomServer);
            }

            for (const auto& refreshSelect : toUpdate) {
                if (refreshSelect) {
                    refreshSelect->update(isCustomServer);
                }
            }
        });

    const float thirdStageWidth =
        optionsPopup.stageToShowOn != nullptr ? optionsPopup.stageToShowOn->getWidth() / 3.0f
                                              : 260.0f;
    serverIpTable->add(multiplayerServerTextField)
        .minWidth(thirdStageWidth)
        .padRight(static_cast<float>(Constants::defaultFontSize))
        .growX();

    components::input::onClick(*connectionToServerButton, [this, weakServerField]() {
        auto popup = OptionsPopupHelpers::openMessagePopup(
            optionsPopup.stageToShowOn,
            "Awaiting response...",
            gdx::Color::WHITE,
            /*withCloseButton=*/false,
            /*force=*/true);

        successfullyConnectedToServer(
            [this, popup, weakServerField](bool connectionSuccess,
                                           std::optional<bool> authSuccess) {
                if (authSuccess.has_value() && !(*authSuccess)) {
                    if (popup) {
                        popup->close();
                    }
                    OptionsPopupHelpers::openAuthPopup(
                        optionsPopup.stageToShowOn,
                        [popup](bool success) {
                            if (popup) {
                                popup->reuseWith(success ? "Success!" : "Failed!", true);
                                popup->open(true);
                            }
                        },
                        /*force=*/true);
                } else if (connectionSuccess) {
                    if (popup) {
                        if (authSuccess.has_value() && *authSuccess) {
                            popup->reuseWith("Success!", true);
                        } else {
                            popup->reuseWith(
                                "Auth rejected for unknown reasons, please try again.", true);
                        }
                    }
                } else {
                    if (popup) {
                        popup->reuseWith("Failed!", true);
                    }
                }

                if (connectionSuccess) {
                    // Multiplayer server URL may be auto-patched during checkServerStatus.
                    if (auto field = weakServerField.lock()) {
                        field->setText(settings.multiplayer.getServer());
                    }
                }
            });
    });

    serverIpTable->add(connectionToServerButton).row();

    auto* mpServer = getMpServer();
    if (mpServer != nullptr && mpServer->getFeatureSet().authVersion > 0) {
        const std::optional<std::string> currentPassword =
            mpSettings_.getCurrentServerPassword();
        auto passwordTextField = std::make_shared<components::widgets::UncivTextField>(
            "Password", currentPassword.value_or(""));
        passwordTextField->setPasswordMode(true);

        auto setPasswordButton = components::extensions::toTextButton("Set password");

        serverIpTable->add(components::extensions::toLabel("Set password"))
            .padTop(16.0f)
            .colspan(2)
            .row();
        serverIpTable->add(passwordTextField).colspan(2).growX().padBottom(8.0f).row();

        // Initially assume no password is set.
        auto authStatusLabel =
            components::extensions::toLabel("Set a password to secure your userId");

        if (currentPassword.has_value()) {
            authStatusLabel->setText(
                models::translations::tr("Validating your authentication status..."));
            const std::string passwordValue = *currentPassword;
            std::weak_ptr<gdx::Label> weakAuthLabel = authStatusLabel;

            utils::Concurrency::run([this, passwordValue, weakAuthLabel]() {
                auto* server = getMpServer();
                AuthStatus authStatus = AuthStatus::UNKNOWN;
                if (server != nullptr) {
                    const std::string userId = mpSettings_.getUserId();
                    authStatus = server->fileStorage().checkAuthStatus(userId, passwordValue);
                }

                std::string newAuthStatusText;
                switch (authStatus) {
                    case AuthStatus::UNAUTHORIZED:
                        newAuthStatusText =
                            "Your current password was rejected from the server";
                        break;
                    case AuthStatus::UNREGISTERED:
                        newAuthStatusText =
                            "You userId is unregistered! Set password to secure your userId";
                        break;
                    case AuthStatus::VERIFIED:
                        newAuthStatusText =
                            "Your current password has been succesfully verified";
                        break;
                    case AuthStatus::UNKNOWN:
                        newAuthStatusText =
                            "Your authentication status could not be determined";
                        break;
                }

                utils::Concurrency::runOnGLThread([weakAuthLabel, newAuthStatusText]() {
                    if (auto label = weakAuthLabel.lock()) {
                        label->setText(models::translations::tr(newAuthStatusText));
                    }
                });
            });
        }

        std::weak_ptr<components::widgets::UncivTextField> weakPasswordField = passwordTextField;
        components::input::onClick(*setPasswordButton, [this, weakPasswordField]() {
            if (auto field = weakPasswordField.lock()) {
                setPassword(field->getText(), optionsPopup);
            }
        });

        auto passwordStatusTable = std::make_shared<gdx::Table>();
        passwordStatusTable->add(authStatusLabel);
        passwordStatusTable->add(setPasswordButton).padLeft(16.0f);

        serverIpTable->add(passwordStatusTable).colspan(2).row();
    }

    add(serverIpTable).colspan(2).fillX().row();
}

std::shared_ptr<MultiplayerSelectBoxHelpers::RefreshSelectOptions>
MultiplayerTab::addTurnCheckerOptions() {
    using components::extensions::ChronoUnit;

    // At the moment the turn notification background service only exists on Android.
    if (!gdx::Gdx::isInitialized() ||
        gdx::Gdx::app().getType() != gdx::ApplicationType::Android) {
        return nullptr;
    }

    addCheckbox("Enable out-of-game turn notifications", mpSettings_.turnCheckerEnabled,
                /*updateWorld=*/false,
                [this](bool /*enabled*/) { reopenOptions(/*force=*/true); });

    if (!mpSettings_.turnCheckerEnabled) {
        return nullptr;
    }

    auto turnCheckerSelect = std::make_shared<RefreshSelectOptions>(
        mpSettings_.turnCheckerDelay,
        createRefreshOptions(ChronoUnit::Seconds, {30}),
        createRefreshOptions(ChronoUnit::Minutes, {1, 2, 5, 15}));
    turnCheckerSelect->selectBox = addSelectBox(
        "Out-of-game, update status of all games every:",
        turnCheckerSelect->asProperty(),
        turnCheckerSelect->getItems());

    addCheckbox("Show persistent notification for turn notifier service",
                mpSettings_.turnCheckerPersistentNotificationEnabled);

    components::extensions::addSeparator(*this);
    return turnCheckerSelect;
}

void MultiplayerTab::successfullyConnectedToServer(
    std::function<void(bool connectionSuccess, std::optional<bool> authSuccess)> action) {
    utils::Concurrency::run(
        "TestIsAlive",
        [this, cb = std::move(action)](utils::CoroutineScope& scope) mutable {
            try {
                auto* server = getMpServer();
                const bool connectionSuccess =
                    server != nullptr ? server->checkServerStatus() : false;
                std::optional<bool> authSuccess = std::nullopt;
                if (connectionSuccess && server != nullptr) {
                    try {
                        authSuccess = server->authenticate(std::nullopt);
                    } catch (const logic::multiplayer::storage::MultiplayerAuthException&) {
                        authSuccess = false;
                    } catch (...) {
                        // Ignore non-auth exceptions; handled as unknown auth failure on GL thread.
                    }
                }
                scope.launchOnGLThread(
                    [cb = std::move(cb), connectionSuccess, authSuccess]() {
                        if (cb) {
                            cb(connectionSuccess, authSuccess);
                        }
                    });
            } catch (const std::exception&) {
                scope.launchOnGLThread([cb = std::move(cb)]() {
                    if (cb) {
                        cb(false, false);
                    }
                });
            }
        });
}

void MultiplayerTab::setPassword(const std::string& password, OptionsPopup& popupHost) {
    if (isBlankString(password)) {
        return;
    }

    auto popup = OptionsPopupHelpers::openMessagePopup(
        popupHost.stageToShowOn,
        "Awaiting response...",
        gdx::Color::WHITE,
        /*withCloseButton=*/false,
        /*force=*/true);

    if (password.size() < 6) {
        if (popup) {
            popup->reuseWith("Password must be at least 6 characters long", true);
        }
        return;
    }

    auto* server = getMpServer();
    if (server == nullptr || server->getFeatureSet().authVersion == 0) {
        if (popup) {
            popup->reuseWith("This server does not support authentication", true);
        }
        return;
    }

    successfullySetPassword(
        password,
        [this, password, &popupHost, popup](bool success, std::exception_ptr error) {
            if (success) {
                if (popup) {
                    popup->reuseWith(
                        "Password set successfully for server [" + mpSettings_.getServer() + "]",
                        true);
                }
                return;
            }

            if (error) {
                try {
                    std::rethrow_exception(error);
                } catch (const logic::multiplayer::storage::MultiplayerAuthException&) {
                    OptionsPopupHelpers::openAuthPopup(
                        popupHost.stageToShowOn,
                        [this, password, &popupHost, popup](bool authSuccess) {
                            // If auth succeeded, retry setting the password.
                            if (authSuccess) {
                                if (popup) {
                                    popup->close();
                                }
                                setPassword(password, popupHost);
                            } else if (popup) {
                                popup->reuseWith("Failed to set password!", true);
                            }
                        },
                        /*force=*/true);
                    return;
                } catch (const logic::multiplayer::storage::FileStorageRateLimitReached& rateEx) {
                    if (popup) {
                        popup->reuseWith(
                            "Server limit reached! Please wait for [" +
                                std::to_string(rateEx.limitRemainingSeconds) + "] seconds",
                            true);
                    }
                    return;
                } catch (...) {
                    // Fall through to generic failure message below.
                }
            }

            if (popup) {
                popup->reuseWith("Failed to set password!", true);
            }
        });
}

void MultiplayerTab::successfullySetPassword(
    const std::string& password,
    std::function<void(bool success, std::exception_ptr error)> action) {
    utils::Concurrency::run(
        "SetPassword",
        [this, password, cb = std::move(action)](utils::CoroutineScope& scope) mutable {
            try {
                auto* server = getMpServer();
                const bool setSuccess = server != nullptr ? server->setPassword(password) : false;
                scope.launchOnGLThread([cb = std::move(cb), setSuccess]() {
                    if (cb) {
                        cb(setSuccess, nullptr);
                    }
                });
            } catch (...) {
                std::exception_ptr ex = std::current_exception();
                scope.launchOnGLThread([cb = std::move(cb), ex]() {
                    if (cb) {
                        cb(false, ex);
                    }
                });
            }
        });
}

std::string MultiplayerTab::collapseMultipleSlashes(const std::string& input) {
    // Equivalent to Kotlin `Regex("(?<!:)/{2,}").replace(input, "/")` without ECMAScript lookbehind.
    std::string out;
    out.reserve(input.size());
    const std::size_t len = input.size();
    std::size_t i = 0;
    while (i < len) {
        if (input[i] != '/') {
            out.push_back(input[i]);
            ++i;
            continue;
        }
        const bool precededByColon = (i > 0 && input[i - 1] == ':');
        std::size_t j = i;
        while (j < len && input[j] == '/') {
            ++j;
        }
        const std::size_t slashRun = j - i;
        if (precededByColon && slashRun >= 2) {
            out.append("//");
        } else {
            out.push_back('/');
        }
        i = j;
    }
    return out;
}

void MultiplayerTab::fixTextFieldUrlOnType(components::widgets::TextFieldWithFixes& textField) {
    const std::string originalText = textField.getText();
    const int rawCursor = textField.getCursorPosition();
    const int clampedCursor =
        std::clamp(rawCursor, 0, static_cast<int>(originalText.size()));

    const std::string textBeforeCursor =
        originalText.substr(0, static_cast<std::size_t>(clampedCursor));

    const std::string fixedText = collapseMultipleSlashes(originalText);
    const int updatedCursor =
        static_cast<int>(collapseMultipleSlashes(textBeforeCursor).size());

    if (fixedText != originalText) {
        textField.setText(fixedText);
        textField.setCursorPosition(updatedCursor);
    }
}

std::string MultiplayerTab::validateAndNormalizeServerUrl(const std::string& rawUrl) {
    if (rawUrl.empty()) {
        throw std::invalid_argument(
            models::translations::tr("URL must start with http:// or https://"));
    }

    // Check for illegal URI characters (whitespace, control chars, backslash, quotes, etc.).
    for (const unsigned char c : rawUrl) {
        if (c <= 0x20 || c >= 0x7F || c == '\\' || c == '"' || c == '<' || c == '>' ||
            c == '{' || c == '}' || c == '|' || c == '^' || c == '`') {
            throw std::invalid_argument("Illegal character in URI");
        }
    }

    const std::size_t schemeEnd = rawUrl.find("://");
    if (schemeEnd == std::string::npos) {
        throw std::invalid_argument(
            models::translations::tr("URL must start with http:// or https://"));
    }

    std::string scheme = rawUrl.substr(0, schemeEnd);
    for (char& ch : scheme) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    if (scheme != "http" && scheme != "https") {
        throw std::invalid_argument(
            models::translations::tr("URL must start with http:// or https://"));
    }

    const std::size_t authorityStart = schemeEnd + 3;
    const std::size_t pathStart = rawUrl.find_first_of("/?#", authorityStart);
    const std::string authority =
        (pathStart == std::string::npos)
            ? rawUrl.substr(authorityStart)
            : rawUrl.substr(authorityStart, pathStart - authorityStart);

    if (authority.empty()) {
        throw std::invalid_argument("URI is missing host");
    }

    // Optional userinfo before '@'.
    const std::size_t atPos = authority.rfind('@');
    const std::string hostPort =
        (atPos == std::string::npos) ? authority : authority.substr(atPos + 1);

    if (hostPort.empty()) {
        throw std::invalid_argument("URI is missing host");
    }

    std::string host;
    std::string portStr;
    if (hostPort.front() == '[') {
        // IPv6 literal authority: [::1] or [::1]:8080
        const std::size_t closeBracket = hostPort.find(']');
        if (closeBracket == std::string::npos || closeBracket == 1) {
            throw std::invalid_argument("Malformed IPv6 host in URI");
        }
        host = hostPort.substr(1, closeBracket - 1);
        for (const unsigned char c : host) {
            if (!std::isxdigit(c) && c != ':' && c != '.') {
                throw std::invalid_argument("Illegal character in IPv6 host");
            }
        }
        if (closeBracket + 1 < hostPort.size()) {
            if (hostPort[closeBracket + 1] != ':') {
                throw std::invalid_argument("Illegal character after IPv6 host");
            }
            portStr = hostPort.substr(closeBracket + 2);
        }
    } else {
        const std::size_t colonPos = hostPort.find(':');
        if (colonPos != std::string::npos) {
            if (hostPort.find(':', colonPos + 1) != std::string::npos) {
                throw std::invalid_argument("Invalid port specification in URI");
            }
            host = hostPort.substr(0, colonPos);
            portStr = hostPort.substr(colonPos + 1);
        } else {
            host = hostPort;
        }
        if (host.empty()) {
            throw std::invalid_argument("URI is missing host");
        }
        for (const unsigned char c : host) {
            if (!isUnreservedOrValidHostChar(c)) {
                throw std::invalid_argument("Illegal character in host name");
            }
        }
    }

    if (!portStr.empty()) {
        int portVal = 0;
        for (const unsigned char c : portStr) {
            if (!std::isdigit(c)) {
                throw std::invalid_argument("Invalid port number in URI");
            }
            portVal = portVal * 10 + static_cast<int>(c - '0');
            if (portVal > 65535) {
                throw std::invalid_argument("Port number out of range");
            }
        }
    }

    return rawUrl;
}

} // namespace unciv::ui::popups::options
