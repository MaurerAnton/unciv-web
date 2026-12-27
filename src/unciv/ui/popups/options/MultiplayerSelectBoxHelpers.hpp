#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/FormattingExtensions.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::popups::options {

/**
 * Helper types and builders for multiplayer SelectBox controls (sound pickers and
 * custom-server vs Dropbox refresh-interval pickers).
 *
 * Mirrors `com.unciv.ui.popups.options.MultiplayerSelectBoxHelpers` 1:1.
 */
class MultiplayerSelectBoxHelpers {
public:
    virtual ~MultiplayerSelectBoxHelpers() = default;

    /** Wraps a [value] with a translated display [label] for use in a [gdx::SelectBox]. */
    template <typename T>
    class SelectItem {
    public:
        std::string label;
        T value{};

        SelectItem() = default;
        SelectItem(std::string itemLabel, T itemValue)
            : label(std::move(itemLabel)), value(std::move(itemValue)) {}
        virtual ~SelectItem() = default;

        virtual std::string toString() const { return models::translations::tr(label); }

        bool operator==(const SelectItem<T>& other) const { return value == other.value; }
        bool operator!=(const SelectItem<T>& other) const { return !(*this == other); }
    };

    /** Holds an [models::UncivSound] with a prettified UI label for use in a SelectBox. */
    class UncivSoundLabeled : public SelectItem<models::UncivSound> {
    public:
        UncivSoundLabeled() = default;
        UncivSoundLabeled(std::string itemLabel, models::UncivSound itemValue);
        explicit UncivSoundLabeled(const std::pair<std::string, std::string>& entry);
        ~UncivSoundLabeled() override = default;

        std::size_t hashCode() const noexcept;
    };

    /**
     * Translates a reference to an `UncivSound` (or `GameSettingsMultiplayer::SoundSetting`)
     * into an [UncivSoundLabeled] property suitable for `addSelectBox` / `addAsyncSelectBox`.
     */
    class UncivSoundProxy {
    public:
        explicit UncivSoundProxy(MutableProperty<models::UncivSound> property);
        explicit UncivSoundProxy(models::UncivSound& soundField);
        explicit UncivSoundProxy(
            models::metadata::GameSettings::GameSettingsMultiplayer::SoundSetting& settingField);

        UncivSoundLabeled getValue() const;
        void setValue(const UncivSoundLabeled& newValue);

        MutableProperty<UncivSoundLabeled> asProperty();

    private:
        MutableProperty<models::UncivSound> property_;
    };

    /** Holds a [gdx::Duration] paired with its formatted display label. */
    class DurationItem : public SelectItem<gdx::Duration> {
    public:
        DurationItem() = default;
        DurationItem(std::string itemLabel, gdx::Duration itemValue);
        explicit DurationItem(gdx::Duration duration);
        ~DurationItem() override = default;

        std::size_t hashCode() const noexcept;
    };

    /** Helper converting a numeric count and [ChronoUnit] into a [gdx::Duration]. */
    static gdx::Duration durationOf(std::int64_t amount,
                                    components::extensions::ChronoUnit unit);

    /** Mirrors `createRefreshOptions(unit: ChronoUnit, vararg options: Long)`. */
    std::vector<DurationItem> createRefreshOptions(
        components::extensions::ChronoUnit unit,
        std::initializer_list<std::int64_t> options) const;

    std::vector<DurationItem> createRefreshOptions(
        components::extensions::ChronoUnit unit,
        const std::vector<std::int64_t>& options) const;

    /**
     * Helper to initialize and connect a standard SelectBox for `gdx::Duration` properties,
     * switching dynamically between custom-server and Dropbox refresh intervals.
     *
     * Mirrors `MultiplayerSelectBoxHelpers.RefreshSelectOptions` 1:1.
     */
    class RefreshSelectOptions {
    public:
        std::shared_ptr<gdx::SelectBox<DurationItem>> selectBox;

        RefreshSelectOptions(MutableProperty<gdx::Duration> property,
                             const std::vector<DurationItem>& extraCustomServerOptions,
                             const std::vector<DurationItem>& dropboxOptions);

        RefreshSelectOptions(gdx::Duration& durationField,
                             const std::vector<DurationItem>& extraCustomServerOptions,
                             const std::vector<DurationItem>& dropboxOptions);

        DurationItem getValue() const;
        void setValue(const DurationItem& newValue);

        MutableProperty<DurationItem> asProperty();

        const std::vector<DurationItem>& getItems(
            bool isCustomServer = logic::multiplayer::Multiplayer::usesCustomServer()) const;

        /** Maintains the currently selected item if possible, otherwise resets to the first item. */
        void update(bool isCustomServer);

    private:
        MutableProperty<gdx::Duration> property_;
        std::vector<DurationItem> customServerItems_;
        std::vector<DurationItem> dropboxItems_;
    };
};

} // namespace unciv::ui::popups::options

namespace std {

template <>
struct hash<unciv::ui::popups::options::MultiplayerSelectBoxHelpers::UncivSoundLabeled> {
    std::size_t operator()(
        const unciv::ui::popups::options::MultiplayerSelectBoxHelpers::UncivSoundLabeled& item)
        const noexcept {
        return item.hashCode();
    }
};

template <>
struct hash<unciv::ui::popups::options::MultiplayerSelectBoxHelpers::DurationItem> {
    std::size_t operator()(
        const unciv::ui::popups::options::MultiplayerSelectBoxHelpers::DurationItem& item)
        const noexcept {
        return item.hashCode();
    }
};

} // namespace std
