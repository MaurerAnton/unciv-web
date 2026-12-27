#include "unciv/logic/map/mapgenerator/Perlin.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace unciv::logic::map::mapgenerator {

namespace {

constexpr std::array<int, 256> kPermutation = {
    151, 160, 137,  91,  90,  15, 131,  13, 201,  95,  96,  53, 194, 233,   7, 225,
    140,  36, 103,  30,  69, 142,   8,  99,  37, 240,  21,  10,  23, 190,   6, 148,
    247, 120, 234,  75,   0,  26, 197,  62,  94, 252, 219, 203, 117,  35,  11,  32,
     57, 177,  33,  88, 237, 149,  56,  87, 174,  20, 125, 136, 171, 168,  68, 175,
     74, 165,  71, 134, 139,  48,  27, 166,  77, 146, 158, 231,  83, 111, 229, 122,
     60, 211, 133, 230, 220, 105,  92,  41,  55,  46, 245,  40, 244, 102, 143,  54,
     65,  25,  63, 161,   1, 216,  80,  73, 209,  76, 132, 187, 208,  89,  18, 169,
    200, 196, 135, 130, 116, 188, 159,  86, 164, 100, 109, 198, 173, 186,   3,  64,
     52, 217, 226, 250, 124, 123,   5, 202,  38, 147, 118, 126, 255,  82,  85, 212,
    207, 206,  59, 227,  47,  16,  58,  17, 182, 189,  28,  42, 223, 183, 170, 213,
    119, 248, 152,   2,  44, 154, 163,  70, 221, 153, 101, 155, 167,  43, 172,   9,
    129,  22,  39, 253,  19,  98, 108, 110,  79, 113, 224, 232, 178, 185, 112, 104,
    218, 246,  97, 228, 251,  34, 242, 193, 238, 210, 144,  12, 191, 179, 162, 241,
     81,  51, 145, 235, 249,  14, 239, 107,  49, 192, 214,  31, 181, 199, 106, 157,
    184,  84, 204, 176, 115, 121,  50,  45, 127,   4, 150, 254, 138, 236, 205,  93,
    222, 114,  67,  29,  24,  72, 243, 141, 128, 195,  78,  66, 215,  61, 156, 180
};

constexpr std::array<std::array<int, 3>, 16> kGrad3Table = {{
    { 1,  1,  0}, {-1,  1,  0}, { 1, -1,  0}, {-1, -1,  0},
    { 1,  0,  1}, {-1,  0,  1}, { 1,  0, -1}, {-1,  0, -1},
    { 0,  1,  1}, { 0, -1,  1}, { 0,  1, -1}, { 0, -1, -1},
    { 1,  0, -1}, {-1,  0, -1}, { 0, -1,  1}, { 0,  1,  1}
}};

constexpr std::array<int, 512> buildDoubledPermutation() noexcept {
    std::array<int, 512> table{};
    for (std::size_t i = 0; i < 512; ++i) {
        table[i] = (i < 256) ? kPermutation[i] : kPermutation[i - 256];
    }
    return table;
}

constexpr std::array<int, 512> kP = buildDoubledPermutation();

// Saturating conversion matching JVM Double.toInt() without signed overflow UB.
inline int doubleToJavaInt(double value) noexcept {
    if (std::isnan(value)) {
        return 0;
    }
    constexpr double kMaxInt = static_cast<double>(std::numeric_limits<std::int32_t>::max());
    constexpr double kMinInt = static_cast<double>(std::numeric_limits<std::int32_t>::min());
    if (value >= kMaxInt) {
        return std::numeric_limits<std::int32_t>::max();
    }
    if (value <= kMinInt) {
        return std::numeric_limits<std::int32_t>::min();
    }
    return static_cast<int>(static_cast<std::int32_t>(value));
}

} // namespace

double Perlin::noise3d(double x,
                       double y,
                       double z,
                       int nOctaves,
                       double persistence,
                       double lacunarity,
                       double scale) noexcept {
    double freq = 1.0;
    double amp = 1.0;
    double maxAmp = 0.0;
    double total = 0.0;
    for (int i = 0; i < nOctaves; ++i) {
        total += amp * noise(x * freq / scale, y * freq / scale, z * freq / scale);
        maxAmp += amp;
        freq *= lacunarity;
        amp *= persistence;
    }
    return total / maxAmp;
}

double Perlin::ridgedNoise3d(double x,
                             double y,
                             double z,
                             int nOctaves,
                             double persistence,
                             double lacunarity,
                             double scale) noexcept {
    double freq = 1.0;
    double amp = 1.0;
    double maxAmp = 0.0;
    double total = 0.0;
    for (int i = 0; i < nOctaves; ++i) {
        double value = noise(
            x * freq / scale,
            y * freq / scale,
            z * freq / scale);
        value = std::abs(value);
        total += amp * value;
        maxAmp += amp;
        freq *= lacunarity;
        amp *= persistence;
    }
    return total / maxAmp;
}

double Perlin::noise(double x, double y, double z) noexcept {
    // Find unit cube that contains point
    const double fx = std::floor(x);
    const double fy = std::floor(y);
    const double fz = std::floor(z);

    const int xi = doubleToJavaInt(fx) & 255;
    const int yi = doubleToJavaInt(fy) & 255;
    const int zi = doubleToJavaInt(fz) & 255;

    // Find relative x, y, z of point in cube
    const double xx = x - fx;
    const double yy = y - fy;
    const double zz = z - fz;

    // Compute fade curves for each of xx, yy, zz
    const double u = fade(xx);
    const double v = fade(yy);
    const double w = fade(zz);

    // Hash co-ordinates of the 8 cube corners
    // and add blended results from 8 corners of cube
    const int a = kP[static_cast<std::size_t>(xi)] + yi;
    const int aa = kP[static_cast<std::size_t>(a)] + zi;
    const int ab = kP[static_cast<std::size_t>(a + 1)] + zi;
    const int b = kP[static_cast<std::size_t>(xi + 1)] + yi;
    const int ba = kP[static_cast<std::size_t>(b)] + zi;
    const int bb = kP[static_cast<std::size_t>(b + 1)] + zi;

    return lerp(
        w,
        lerp(
            v,
            lerp(u,
                 grad3(kP[static_cast<std::size_t>(aa)], xx, yy, zz),
                 grad3(kP[static_cast<std::size_t>(ba)], xx - 1.0, yy, zz)),
            lerp(u,
                 grad3(kP[static_cast<std::size_t>(ab)], xx, yy - 1.0, zz),
                 grad3(kP[static_cast<std::size_t>(bb)], xx - 1.0, yy - 1.0, zz))),
        lerp(
            v,
            lerp(u,
                 grad3(kP[static_cast<std::size_t>(aa + 1)], xx, yy, zz - 1.0),
                 grad3(kP[static_cast<std::size_t>(ba + 1)], xx - 1.0, yy, zz - 1.0)),
            lerp(u,
                 grad3(kP[static_cast<std::size_t>(ab + 1)], xx, yy - 1.0, zz - 1.0),
                 grad3(kP[static_cast<std::size_t>(bb + 1)], xx - 1.0, yy - 1.0, zz - 1.0))));
}

double Perlin::grad3(int hash, double x, double y, double z) noexcept {
    const auto h = static_cast<std::size_t>(hash & 15);
    return x * kGrad3Table[h][0] + y * kGrad3Table[h][1] + z * kGrad3Table[h][2];
}

} // namespace unciv::logic::map::mapgenerator
