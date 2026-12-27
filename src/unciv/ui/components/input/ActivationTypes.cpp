#include "unciv/ui/components/input/ActivationTypes.hpp"

#include <stdexcept>

namespace unciv::ui::components::input {

namespace {

constexpr std::size_t typeIndex(ActivationTypes type) {
    return static_cast<std::size_t>(type);
}

const std::array<ActivationTypeMetadata, ACTIVATION_TYPES_COUNT>& metadataTable() {
    // Values mirror upstream ActivationTypes.kt 1:1 (including DoubleRightClick(1, 1)).
    static const std::array<ActivationTypeMetadata, ACTIVATION_TYPES_COUNT> kTable = {{
        {ActivationTypes::Keystroke, "Keystroke", 0, 0, false, std::nullopt},
        {ActivationTypes::Tap, "Tap", 1, 0, true, ActivationTypes::Keystroke},
        {ActivationTypes::Doubletap, "Doubletap", 2, 0, true, std::nullopt},
        {ActivationTypes::Tripletap, "Tripletap", 3, 0, true, std::nullopt},
        {ActivationTypes::RightClick, "RightClick", 1, 1, true, std::nullopt},
        {ActivationTypes::DoubleRightClick, "DoubleRightClick", 1, 1, true, std::nullopt},
        {ActivationTypes::Longpress, "Longpress", 0, 0, true, ActivationTypes::RightClick},
    }};
    return kTable;
}

} // namespace

const std::array<ActivationTypes, ACTIVATION_TYPES_COUNT>& ActivationTypesUtil::entries() {
    static const std::array<ActivationTypes, ACTIVATION_TYPES_COUNT> kEntries = {{
        ActivationTypes::Keystroke,
        ActivationTypes::Tap,
        ActivationTypes::Doubletap,
        ActivationTypes::Tripletap,
        ActivationTypes::RightClick,
        ActivationTypes::DoubleRightClick,
        ActivationTypes::Longpress,
    }};
    return kEntries;
}

const ActivationTypeMetadata& ActivationTypesUtil::metadata(ActivationTypes type) {
    const std::size_t idx = typeIndex(type);
    if (idx >= ACTIVATION_TYPES_COUNT) {
        throw std::out_of_range("Invalid ActivationTypes value");
    }
    return metadataTable()[idx];
}

int ActivationTypesUtil::tapCount(ActivationTypes type) {
    return metadata(type).tapCount;
}

int ActivationTypesUtil::button(ActivationTypes type) {
    return metadata(type).button;
}

bool ActivationTypesUtil::isGesture(ActivationTypes type) {
    return metadata(type).isGesture;
}

std::optional<ActivationTypes> ActivationTypesUtil::equivalentTo(ActivationTypes type) {
    return metadata(type).equivalentTo;
}

std::string_view ActivationTypesUtil::name(ActivationTypes type) {
    return metadata(type).name;
}

bool ActivationTypesUtil::isEquivalent(ActivationTypes a, ActivationTypes b) {
    const auto aEq = equivalentTo(a);
    const auto bEq = equivalentTo(b);
    return (bEq.has_value() && a == *bEq) || (aEq.has_value() && b == *aEq);
}

std::vector<ActivationTypes> ActivationTypesUtil::equivalentValues(ActivationTypes type) {
    std::vector<ActivationTypes> out;
    for (ActivationTypes candidate : entries()) {
        if (isEquivalent(candidate, type)) {
            out.push_back(candidate);
        }
    }
    return out;
}

std::vector<ActivationTypes> ActivationTypesUtil::gestures() {
    std::vector<ActivationTypes> out;
    out.reserve(ACTIVATION_TYPES_COUNT);
    for (ActivationTypes candidate : entries()) {
        if (isGesture(candidate)) {
            out.push_back(candidate);
        }
    }
    return out;
}

} // namespace unciv::ui::components::input
