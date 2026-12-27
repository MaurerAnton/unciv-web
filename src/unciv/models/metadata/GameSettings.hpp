#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/LocaleCode.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"

namespace unciv::models::metadata {

// Mirrors com.unciv.utils.ScreenOrientation without cross-package header coupling.
enum class ScreenOrientation {
    Landscape,
    Portrait,
    Auto
};

const std::string& screenOrientationName(ScreenOrientation orientation);
const std::string& screenOrientationDescription(ScreenOrientation orientation);
std::optional<ScreenOrientation> screenOrientationFromName(std::string_view name);

// Mirrors com.unciv.ui.components.fonts.FontFamilyData.
// Equality and hash contract compare strictly by `invariantName`.
struct FontFamilyData {
    std::string localName;
    std::string invariantName;
    std::optional<std::string> filePath = std::nullopt;

    FontFamilyData();
    explicit FontFamilyData(std::string localNameValue);
    FontFamilyData(std::string localNameValue,
                   std::string invariantNameValue,
                   std::optional<std::string> filePathValue = std::nullopt);

    static const FontFamilyData& defaultFont();

    bool operator==(const FontFamilyData& other) const {
        return invariantName == other.invariantName;
    }
    bool operator!=(const FontFamilyData& other) const { return !(*this == other); }
    std::size_t hashCode() const;
    const std::string& toString() const { return localName; }

    nlohmann::json toJson() const;
    static FontFamilyData fromJson(const nlohmann::json& j);
};

// Mirrors com.unciv.ui.components.input.KeyboardBindings serialization & lookup contract.
class KeyboardBindings {
public:
    KeyboardBindings() = default;

    // Inserts or replaces a binding; an empty value removes the override (resets to default).
    void put(const std::string& bindingName, const std::string& keySpec);
    std::optional<std::string> get(const std::string& bindingName) const;
    std::string getOrDefault(const std::string& bindingName,
                             const std::string& defaultKey) const;
    bool remove(const std::string& bindingName);
    bool contains(const std::string& bindingName) const { return bindings_.contains(bindingName); }
    bool empty() const { return bindings_.empty(); }
    std::size_t size() const { return bindings_.size(); }
    void clear() { bindings_.clear(); }

    const gdx::OrderedMap<std::string, std::string>& entries() const { return bindings_; }

    bool operator==(const KeyboardBindings& other) const { return bindings_ == other.bindings_; }
    bool operator!=(const KeyboardBindings& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static KeyboardBindings fromJson(const nlohmann::json& j);

private:
    gdx::OrderedMap<std::string, std::string> bindings_;
};

// Locale-aware string collator mirroring java.text.Collator usage in GameSettings.
class LocaleCollator {
public:
    explicit LocaleCollator(Locale locale = Locale::getDefault());

    const Locale& getLocale() const { return locale_; }
    int compare(std::string_view a, std::string_view b) const;
    bool operator()(std::string_view a, std::string_view b) const { return compare(a, b) < 0; }

private:
    Locale locale_;
};

// Locale-aware number formatter mirroring java.text.DecimalFormat usage in GameSettings.
class DecimalFormat {
public:
    char decimalSeparator = '.';
    char groupingSeparator = ',';
    std::string percentSymbol = "%";
    std::string positivePrefix;
    std::string positiveSuffix;
    std::string negativePrefix = "-";
    std::string negativeSuffix;
    bool groupingUsed = true;
    int groupingSize = 3;
    int minimumIntegerDigits = 1;
    int minimumFractionDigits = 0;
    int maximumFractionDigits = 3;
    int multiplier = 1;

    DecimalFormat() = default;
    static DecimalFormat forLocale(const Locale& locale);
    static DecimalFormat percentInstance(const Locale& locale);

    std::string format(double value) const;
    std::string format(std::int64_t value) const;
    std::string toPattern() const;
    void applyPattern(std::string_view pattern);
};

// ISO-8601 duration serialization matching java.time.Duration / Unciv DurationSerializer.
std::string formatIsoDuration(gdx::Duration duration);
std::optional<gdx::Duration> parseIsoDuration(std::string_view text);

// Standard RFC 4648 Base64 encoding matching LibGDX Base64Coder.encodeString.
std::string base64Encode(std::string_view input);

// Settings that apply across all games, stored in GameSettings.json.
// Mirrors com.unciv.models.metadata.GameSettings 1:1.
class GameSettings {
public:
    // Constants mirroring Constants.kt & Fonts.kt defaults used by GameSettings.
    static constexpr const char* kDefaultTileset = "HexaRealm";
    static constexpr const char* kDefaultUnitset = "AbsoluteUnits";
    static constexpr const char* kDefaultSkin = "Minimal";
    static constexpr const char* kDefaultLanguage = "English";
    static constexpr const char* kDefaultNotificationScroll = "Visible";
    static constexpr const char* kUncivXyzServer = "https://uncivserver.xyz";
    static constexpr float kOriginalFontSize = 100.0f;
    static constexpr const char* kSettingsFileName = "GameSettings.json";

    //region <Nested enums and classes>

    enum class AutomaticPromotions {
        ForAllUnits,
        ForAutomatedUnits,
        Off
    };

    enum class LongPressIndicatorSetting {
        Default,
        Off,
        On,
        Debug
    };

    enum class WidgetPosition {
        Right,
        Bottom
    };

    enum class PathfindingAlgorithm {
        ClassicPathfinding,
        AStarPathfinding
    };

    enum class NationPickerListMode {
        Icons,
        List
    };

    // Integer rectangle equivalent of java.awt.Rectangle for WindowState APIs.
    struct WindowBounds {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
    };

    // Mirrors GameSettings.WindowState.
    struct WindowState {
        static constexpr int minimumWidth = 120;
        static constexpr int minimumHeight = 80;

        int width = 900;
        int height = 600;

        constexpr WindowState() = default;
        constexpr WindowState(int w, int h) : width(w), height(h) {}
        explicit constexpr WindowState(const WindowBounds& bounds)
            : width(bounds.width), height(bounds.height) {}
        explicit WindowState(const gdx::Rectangle& bounds)
            : width(static_cast<int>(bounds.width)), height(static_cast<int>(bounds.height)) {}

        static WindowState current();

        WindowState coerceIn(int maximumWidth = std::numeric_limits<int>::max(),
                             int maximumHeight = std::numeric_limits<int>::max()) const;
        WindowState coerceIn(const WindowBounds& maximumWindowBounds) const {
            return coerceIn(maximumWindowBounds.width, maximumWindowBounds.height);
        }
        WindowState coerceIn(const gdx::Rectangle& maximumWindowBounds) const {
            return coerceIn(static_cast<int>(maximumWindowBounds.width),
                            static_cast<int>(maximumWindowBounds.height));
        }

        bool operator==(const WindowState& other) const {
            return width == other.width && height == other.height;
        }
        bool operator!=(const WindowState& other) const { return !(*this == other); }

        nlohmann::json toJson() const;
        static WindowState fromJson(const nlohmann::json& j);
    };

    enum class ScreenSize {
        Auto,
        Micro,
        Tiny,
        Small,
        Medium,
        Large,
        Huge,
        FullHD,
        QuadHD
    };

    // Mirrors GameSettings.GameSettingsAutoPlay.
    class GameSettingsAutoPlay {
    public:
        bool showAutoPlayButton = false;
        bool autoPlayUntilEnd = false;
        int autoPlayMaxTurns = 10;
        bool fullAutoPlayAI = true;
        bool autoPlayMilitary = true;
        bool autoPlayCivilian = true;
        bool autoPlayEconomy = true;
        bool autoPlayTechnology = true;
        bool autoPlayPolicies = true;
        bool autoPlayReligion = true;
        bool autoPlayDiplomacy = true;

        bool operator==(const GameSettingsAutoPlay& other) const;
        bool operator!=(const GameSettingsAutoPlay& other) const { return !(*this == other); }

        nlohmann::json toJson() const;
        static GameSettingsAutoPlay fromJson(const nlohmann::json& j);
    };

    // Mirrors GameSettings.GameSettingsMultiplayer.
    class GameSettingsMultiplayer {
    public:
        // Mirrors FriendList.Friend.
        struct Friend {
            std::string name;
            std::string playerID;

            Friend() = default;
            Friend(std::string friendName, std::string id)
                : name(std::move(friendName)), playerID(std::move(id)) {}

            bool operator==(const Friend& other) const {
                return name == other.name && playerID == other.playerID;
            }
            bool operator!=(const Friend& other) const { return !(*this == other); }

            nlohmann::json toJson() const;
            static Friend fromJson(const nlohmann::json& j);
        };

        // Value representation of UncivSound (serialized as {"fileName": "..."}).
        struct SoundSetting {
            std::string fileName;

            SoundSetting() = default;
            explicit SoundSetting(std::string name) : fileName(std::move(name)) {}

            static SoundSetting Bombard() { return SoundSetting("bombard"); }
            static SoundSetting Chimes() { return SoundSetting("chimes"); }
            static SoundSetting Choir() { return SoundSetting("choir"); }
            static SoundSetting Click() { return SoundSetting("click"); }
            static SoundSetting Coin() { return SoundSetting("coin"); }
            static SoundSetting Construction() { return SoundSetting("construction"); }
            static SoundSetting Fire() { return SoundSetting("fire"); }
            static SoundSetting Fortify() { return SoundSetting("fortify"); }
            static SoundSetting Notification1() { return SoundSetting("notification1"); }
            static SoundSetting Notification2() { return SoundSetting("notification2"); }
            static SoundSetting Paper() { return SoundSetting("paper"); }
            static SoundSetting Policy() { return SoundSetting("policy"); }
            static SoundSetting Promote() { return SoundSetting("promote"); }
            static SoundSetting Setup() { return SoundSetting("setup"); }
            static SoundSetting Silent() { return SoundSetting(""); }
            static SoundSetting Slider() { return SoundSetting("slider"); }
            static SoundSetting Swap() { return SoundSetting("swap"); }
            static SoundSetting Upgrade() { return SoundSetting("upgrade"); }
            static SoundSetting Whoosh() { return SoundSetting("whoosh"); }

            bool operator==(const SoundSetting& other) const { return fileName == other.fileName; }
            bool operator!=(const SoundSetting& other) const { return !(*this == other); }

            nlohmann::json toJson() const;
            static SoundSetting fromJson(const nlohmann::json& j);
        };

        using ChatRestartCallback = std::function<void(bool force)>;

        const std::string& getUserId() const { return userId_; }
        void setUserId(const std::string& value);

        // Passwords map remains private to match upstream security/restart invariant.
        std::optional<std::string> getPassword(const std::string& serverUrl) const;
        std::optional<std::string> getCurrentServerPassword() const;
        void setCurrentServerPassword(const std::string& password);

        std::string userName;

        const std::string& getServer() const { return server_; }
        void setServer(const std::string& value);

        std::vector<Friend> friendList;
        bool turnCheckerEnabled = true;
        bool turnCheckerPersistentNotificationEnabled = true;
        gdx::Duration turnCheckerDelay = std::chrono::duration_cast<gdx::Duration>(std::chrono::minutes(5));
        bool statusButtonInSinglePlayer = false;
        gdx::Duration currentGameRefreshDelay = std::chrono::duration_cast<gdx::Duration>(std::chrono::seconds(10));
        gdx::Duration allGameRefreshDelay = std::chrono::duration_cast<gdx::Duration>(std::chrono::minutes(5));
        SoundSetting currentGameTurnNotificationSound = SoundSetting::Silent();
        SoundSetting otherGameTurnNotificationSound = SoundSetting::Silent();
        bool hideDropboxWarning = false;

        std::string getAuthHeader() const;

        static void setChatWebSocketRestartCallback(ChatRestartCallback callback);

        bool operator==(const GameSettingsMultiplayer& other) const;
        bool operator!=(const GameSettingsMultiplayer& other) const { return !(*this == other); }

        nlohmann::json toJson() const;
        static GameSettingsMultiplayer fromJson(const nlohmann::json& j);

    private:
        std::string userId_;
        gdx::OrderedMap<std::string, std::string> passwords_;
        std::string server_ = kUncivXyzServer;
    };

    //endregion

    //region 1: Display

    // Screen
    ScreenSize screenSize = ScreenSize::Small;
    ScreenOrientation displayOrientation = ScreenOrientation::Landscape;
    int screenMode = 0;
    bool mapAutoScroll = false;
    float mapPanningSpeed = 6.0f;

    // Graphics
    std::string tileSet = kDefaultTileset;
    std::optional<std::string> unitSet = std::string(kDefaultUnitset);
    std::string skin = kDefaultSkin;

    // UI
    std::string notificationScroll = kDefaultNotificationScroll;
    bool showMinimap = true;
    bool showTutorials = true;
    gdx::OrderedSet<std::string> tutorialsShown;
    gdx::OrderedSet<std::string> tutorialTasksCompleted;

    LongPressIndicatorSetting showLongPressIndicators = LongPressIndicatorSetting::Default;

    bool showZoomButtons = false;
    bool forbidPopupClickBehindToClose = false;
    bool useCirclesToIndicateMovableTiles = false;
    float pediaUnitArtSize = 0.0f;

    WidgetPosition tileInfoPosition = WidgetPosition::Right;

    // Visual Hints
    bool showUnitMovements = false;
    bool showSettlersSuggestedCityLocations = true;
    bool showTileYields = false;
    bool showWorkedTiles = false;
    bool showResourcesAndImprovements = true;
    bool showPixelImprovements = true;
    float unitIconOpacity = 1.0f;

    // Performance
    bool continuousRendering = false;
    std::optional<bool> alternativeRendering = std::nullopt;

    // Experimental
    bool unitMovementButtonAnimation = false;
    bool unitActionsTableAnimation = false;

    //endregion

    //region 2: Gameplay
    bool checkForDueUnits = true;
    bool checkForDueUnitsCycles = false;
    bool smallUnitButton = true;
    bool autoUnitCycle = true;
    bool alternateUnitCycleOrder = false;
    bool singleTapMove = false;
    bool longTapMove = true;
    bool orderTradeOffersByAmount = true;
    bool confirmNextTurn = false;
    int notificationsLogMaxTurns = 5;
    //endregion

    //region 3: Automation

    // Automation
    bool autoAssignCityProduction = false;
    bool autoBuildingRoads = true;
    bool automatedWorkersReplaceImprovements = true;
    bool stopAutomatedWorkersRemoveVegetation = false;
    bool automatedUnitsMoveOnTurnStart = false;
    bool automatedUnitsCanUpgrade = false;
    // Superseded by automaticPromotions; retained for migration purposes.
    bool automatedUnitsChoosePromotions = false;
    AutomaticPromotions automaticPromotions = AutomaticPromotions::Off;
    bool citiesAutoBombardAtEndOfTurn = false;
    bool autoAssignSpecialistsInNewCities = true;

    // Autoplay
    GameSettingsAutoPlay autoPlay;

    //endregion

    //region 4: Language
    std::string language = kDefaultLanguage;
    // Transient cached Locale; excluded from JSON serialization.
    std::optional<Locale> locale = std::nullopt;
    //endregion

    //region 5: Sound
    float soundEffectsVolume = 0.5f;
    float citySoundsVolume = 0.5f;
    float musicVolume = 0.5f;
    float voicesVolume = 0.5f;
    int pauseBetweenTracks = 10;
    //endregion

    //region 6: Multiplayer
    GameSettingsMultiplayer multiplayer;
    //endregion

    //region 7: Keyboard
    KeyboardBindings keyBindings;
    //endregion

    //region 8: Advanced
    int maxAutosavesStored = 10;
    int turnsBetweenAutosaves = 1;

    bool androidCutout = false;
    bool androidHideSystemUi = true;
    FontFamilyData fontFamilyData = FontFamilyData::defaultFont();
    float fontSizeMultiplier = 1.0f;
    float longPressDelay = 1.1f;
    float multiTapInterval = 0.25f;

    float maxWorldZoomOut = 2.0f;
    bool enableEasterEggs = true;
    bool enlargeSelectedNotification = true;
    bool useAStarPathfinding = false;
    //endregion

    //region 9: Not in OptionsPopup
    int minimapSize = 6;
    WindowState windowState;
    bool isFreshlyCreated = false;
    gdx::OrderedSet<std::string> visualMods;
    bool showAutosaves = false;
    OverviewPersistableData overview;
    std::shared_ptr<GameSetupInfo> lastGameSetup;
    NationPickerListMode nationPickerListMode = NationPickerListMode::List;
    bool keepConsoleOpen = false;
    std::vector<std::string> consoleCommandHistory;
    //endregion

    // Used to migrate from older versions of GameSettings.json.
    std::optional<int> version = std::nullopt;

    GameSettings();
    GameSettings(const GameSettings& other);
    GameSettings& operator=(const GameSettings& other);
    GameSettings(GameSettings&& other) noexcept;
    GameSettings& operator=(GameSettings&& other) noexcept;
    ~GameSettings();

    // Computed property mirroring `val showPixelUnits get() = unitSet != null`.
    bool showPixelUnits() const { return unitSet.has_value(); }

    // Resolves alternativeRendering: explicit override wins, else Mali-G68 GPU auto-detect.
    bool isAlternativeRenderingEnabled() const;

    void save();
    void refreshWindowSize();
    bool addCompletedTutorialTask(const std::string& tutorialTask);
    void updateLocaleFromLanguage();
    int getFontSize() const;
    LocaleCollator getCollatorFromLocale();
    DecimalFormat getAndModifyCurrentNumberFormat(
        const std::function<void(DecimalFormat&)>& block = nullptr);
    std::string getCurrentPercentPattern();

    // Enum helper static methods mirroring nested Kotlin enum methods & companions.
    static const std::string& automaticPromotionsName(AutomaticPromotions value);
    static const std::string& automaticPromotionsLabel(AutomaticPromotions value);
    static std::optional<AutomaticPromotions> automaticPromotionsFromName(std::string_view name);

    static const std::string& longPressIndicatorName(LongPressIndicatorSetting value);
    static std::optional<LongPressIndicatorSetting> longPressIndicatorFromName(
        std::string_view name);
    static bool longPressIndicatorToBoolean(LongPressIndicatorSetting value);
    static LongPressIndicatorSetting longPressIndicatorOf(bool enabled);

    static const std::string& widgetPositionName(WidgetPosition value);
    static const std::string& widgetPositionLabel(WidgetPosition value);
    static std::optional<WidgetPosition> widgetPositionFromName(std::string_view name);

    static const std::string& pathfindingAlgorithmName(PathfindingAlgorithm value);
    static std::optional<PathfindingAlgorithm> pathfindingAlgorithmFromName(std::string_view name);

    static const std::string& nationPickerListModeName(NationPickerListMode value);
    static std::optional<NationPickerListMode> nationPickerListModeFromName(std::string_view name);

    static const std::string& screenSizeName(ScreenSize value);
    static std::optional<ScreenSize> screenSizeFromName(std::string_view name);
    static const std::array<ScreenSize, 9>& allScreenSizes();
    static float screenSizeVirtualWidth(ScreenSize value);
    static float screenSizeVirtualHeight(ScreenSize value);
    static float screenSizeGetWidth(ScreenSize value);
    static float screenSizeGetHeight(ScreenSize value);
    static ScreenSize guessScreenSize();

    // Platform integration hooks (optional; sensible defaults work standalone).
    using SaveCallback = std::function<void(const GameSettings&)>;
    using HasUserSelectableSizeCallback = std::function<bool(int screenMode)>;
    using TutorialTaskCompletedCallback = std::function<void()>;
    using GpuRendererProvider = std::function<std::string()>;
    using AndroidSdkVersionProvider = std::function<int()>;
    using DisplayPpiProvider = std::function<std::pair<float, float>()>;

    static void setSaveCallback(SaveCallback callback);
    static void setHasUserSelectableSizeCallback(HasUserSelectableSizeCallback callback);
    static void setOnTutorialTaskCompletedCallback(TutorialTaskCompletedCallback callback);
    static void setGpuRendererProvider(GpuRendererProvider provider);
    static void setAndroidSdkVersionProvider(AndroidSdkVersionProvider provider);
    static void setDisplayPpiProvider(DisplayPpiProvider provider);

    bool operator==(const GameSettings& other) const;
    bool operator!=(const GameSettings& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    static GameSettings fromJson(const nlohmann::json& j);

private:
    const Locale& getCurrentLocale();
};

void to_json(nlohmann::json& j, const GameSettings& settings);
void from_json(const nlohmann::json& j, GameSettings& settings);
void to_json(nlohmann::json& j, const GameSettings::WindowState& state);
void from_json(const nlohmann::json& j, GameSettings::WindowState& state);
void to_json(nlohmann::json& j, const GameSettings::GameSettingsAutoPlay& autoPlay);
void from_json(const nlohmann::json& j, GameSettings::GameSettingsAutoPlay& autoPlay);
void to_json(nlohmann::json& j, const GameSettings::GameSettingsMultiplayer& multiplayer);
void from_json(const nlohmann::json& j, GameSettings::GameSettingsMultiplayer& multiplayer);
void to_json(nlohmann::json& j, const FontFamilyData& font);
void from_json(const nlohmann::json& j, FontFamilyData& font);
void to_json(nlohmann::json& j, const KeyboardBindings& bindings);
void from_json(const nlohmann::json& j, KeyboardBindings& bindings);

} // namespace unciv::models::metadata
