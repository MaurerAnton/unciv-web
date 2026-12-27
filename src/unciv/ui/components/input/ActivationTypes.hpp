#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::ui::components::input {

/** Formal encapsulation of the input interaction types. */
enum class ActivationTypes {
    Keystroke,

    Tap,
    Doubletap,
    Tripletap, // Just to clarify it ends here

    RightClick,
    DoubleRightClick,
    Longpress
};

inline constexpr std::size_t ACTIVATION_TYPES_COUNT = 7;

/** Static metadata describing an [ActivationTypes] enumerator. */
struct ActivationTypeMetadata {
    ActivationTypes type;
    std::string_view name;
    int tapCount;
    int button;
    bool isGesture;
    std::optional<ActivationTypes> equivalentTo;
};

/** Companion and metadata utilities mirroring `ActivationTypes` methods and companion object. */
class ActivationTypesUtil {
public:
    static const std::array<ActivationTypes, ACTIVATION_TYPES_COUNT>& entries();

    static const ActivationTypeMetadata& metadata(ActivationTypes type);
    static int tapCount(ActivationTypes type);
    static int button(ActivationTypes type);
    static bool isGesture(ActivationTypes type);
    static std::optional<ActivationTypes> equivalentTo(ActivationTypes type);
    static std::string_view name(ActivationTypes type);

    /** Checks whether two [ActivationTypes] are declared equivalent, e.g. [RightClick] and [Longpress]. */
    static bool isEquivalent(ActivationTypes a, ActivationTypes b);

    /** Returns all activation types equivalent to [type]. */
    static std::vector<ActivationTypes> equivalentValues(ActivationTypes type);

    /** Returns all gesture-based activation types. */
    static std::vector<ActivationTypes> gestures();
};

// Free helper functions mirroring Kotlin enum properties/methods for ergonomic call-site syntax.
inline int tapCount(ActivationTypes type) { return ActivationTypesUtil::tapCount(type); }
inline int button(ActivationTypes type) { return ActivationTypesUtil::button(type); }
inline bool isGesture(ActivationTypes type) { return ActivationTypesUtil::isGesture(type); }
inline bool isEquivalent(ActivationTypes a, ActivationTypes b) {
    return ActivationTypesUtil::isEquivalent(a, b);
}

} // namespace unciv::ui::components::input
