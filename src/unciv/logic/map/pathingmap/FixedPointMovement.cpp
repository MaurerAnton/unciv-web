#include "unciv/logic/map/pathingmap/FixedPointMovement.hpp"

#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace unciv::logic::map::pathingmap {

static_assert(sizeof(FixedPointMovement) == sizeof(std::int32_t),
              "FixedPointMovement must remain a single 32-bit packed value");

namespace {

std::int32_t floatToKotlinInt(float value) noexcept {
    if (std::isnan(value)) {
        return 0;
    }
    // 2147483648.0f is 2^31 (exact in IEEE-754 float); values >= 2^31 saturate to INT32_MAX,
    // and values <= -2^31 saturate to INT32_MIN, matching JVM/Kotlin Float.toInt().
    if (value >= 2147483648.0f) {
        return std::numeric_limits<std::int32_t>::max();
    }
    if (value <= -2147483648.0f) {
        return std::numeric_limits<std::int32_t>::min();
    }
    return static_cast<std::int32_t>(value);
}

std::string formatFloatKotlin(float value) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::setprecision(7) << value;
    std::string text = oss.str();
    if (text.find('.') == std::string::npos && text.find('e') == std::string::npos &&
        text.find('E') == std::string::npos && !std::isnan(value) && !std::isinf(value)) {
        text += ".0";
    }
    return text;
}

} // namespace

const FixedPointMovement FixedPointMovement::FPM_ZERO =
    FixedPointMovement::fpmFromFixedPointBits(0);
const FixedPointMovement FixedPointMovement::FPM_POINT_FIVE =
    FixedPointMovement::fpmFromFixedPointBits(FixedPointMovement::MOVE_SPEED_BASE / 2);
const FixedPointMovement FixedPointMovement::FPM_ONE =
    FixedPointMovement::fpmFromFixedPointBits(FixedPointMovement::MOVE_SPEED_BASE);

FixedPointMovement FixedPointMovement::fpmFromMovement(float move) noexcept {
    // HALF_UP rounding matching Kotlin:
    // val plusOneBit = (move * (MOVE_SPEED_BASE * 2)).toInt()
    // return FixedPointMovement((plusOneBit shr 1) + (plusOneBit and 1))
    const float scaled = move * static_cast<float>(MOVE_SPEED_BASE * 2);
    const std::int32_t plusOneBit = floatToKotlinInt(scaled);
    return FixedPointMovement((plusOneBit >> 1) + (plusOneBit & 1));
}

FixedPointMovement FixedPointMovement::plus(float value) const noexcept {
    return FixedPointMovement(bits + fpmFromMovement(value).bits);
}

FixedPointMovement FixedPointMovement::operator+(float value) const noexcept {
    return plus(value);
}

FixedPointMovement& FixedPointMovement::operator+=(float value) noexcept {
    bits += fpmFromMovement(value).bits;
    return *this;
}

FixedPointMovement FixedPointMovement::minus(float value) const noexcept {
    return FixedPointMovement(bits - fpmFromMovement(value).bits);
}

FixedPointMovement FixedPointMovement::operator-(float value) const noexcept {
    return minus(value);
}

FixedPointMovement& FixedPointMovement::operator-=(float value) noexcept {
    bits -= fpmFromMovement(value).bits;
    return *this;
}

FixedPointMovement FixedPointMovement::times(float multiplier) const noexcept {
    // Mirrors upstream FixedPointMovement.kt verbatim: fpmFromMovement(bits * multiplier).
    return fpmFromMovement(static_cast<float>(bits) * multiplier);
}

FixedPointMovement FixedPointMovement::operator*(float multiplier) const noexcept {
    return times(multiplier);
}

FixedPointMovement& FixedPointMovement::operator*=(float multiplier) noexcept {
    *this = times(multiplier);
    return *this;
}

FixedPointMovement FixedPointMovement::div(float divisor) const noexcept {
    // Mirrors upstream FixedPointMovement.kt verbatim: fpmFromMovement(bits / divisor).
    return fpmFromMovement(static_cast<float>(bits) / divisor);
}

FixedPointMovement FixedPointMovement::operator/(float divisor) const noexcept {
    return div(divisor);
}

FixedPointMovement& FixedPointMovement::operator/=(float divisor) noexcept {
    *this = div(divisor);
    return *this;
}

std::int32_t FixedPointMovement::compareTo(float other) const noexcept {
    return compareTo(fpmFromMovement(other));
}

bool FixedPointMovement::operator<(float other) const noexcept {
    return compareTo(other) < 0;
}

bool FixedPointMovement::operator<=(float other) const noexcept {
    return compareTo(other) <= 0;
}

bool FixedPointMovement::operator>(float other) const noexcept {
    return compareTo(other) > 0;
}

bool FixedPointMovement::operator>=(float other) const noexcept {
    return compareTo(other) >= 0;
}

FixedPointMovement FixedPointMovement::coerceIn(FixedPointMovement minValue,
                                                FixedPointMovement maxValue) const {
    if (minValue.bits > maxValue.bits) {
        throw std::invalid_argument(
            "Cannot coerce value to an empty range: maximum " + std::to_string(maxValue.bits) +
            " is less than minimum " + std::to_string(minValue.bits) + ".");
    }
    if (bits < minValue.bits) {
        return minValue;
    }
    if (bits > maxValue.bits) {
        return maxValue;
    }
    return *this;
}

std::string FixedPointMovement::toString() const {
    return "FPM{" + std::to_string(bits) + "/30=" + formatFloatKotlin(toFloat()) + "}";
}

std::ostream& operator<<(std::ostream& os, FixedPointMovement value) {
    return os << value.toString();
}

} // namespace unciv::logic::map::pathingmap
