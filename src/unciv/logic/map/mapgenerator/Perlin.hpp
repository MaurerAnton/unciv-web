#pragma once

namespace unciv::logic::map::mapgenerator {

/**
 * 3D Perlin noise generator (Improved Perlin Noise / Ken Perlin permutation table).
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.Perlin` 1:1 (version 1.1.3,
 * adapted from Rosetta Code Perlin noise Kotlin implementation).
 */
class Perlin {
public:
    Perlin() = delete;

    /**
     * Multi-octave fractal Perlin noise normalized by the sum of octave amplitudes.
     *
     * Mirrors `Perlin.noise3d`.
     */
    static double noise3d(double x,
                          double y,
                          double z,
                          int nOctaves = 3,
                          double persistence = 0.5,
                          double lacunarity = 2.0,
                          double scale = 10.0) noexcept;

    /**
     * Multi-octave ridged Perlin noise (`abs(noise(...))` per octave),
     * normalized by the sum of octave amplitudes.
     *
     * Mirrors `Perlin.ridgedNoise3d`.
     */
    static double ridgedNoise3d(double x,
                                double y,
                                double z,
                                int nOctaves = 3,
                                double persistence = 0.5,
                                double lacunarity = 2.0,
                                double scale = 10.0) noexcept;

    /**
     * Single-octave 3D Perlin gradient noise at `(x, y, z)`.
     *
     * Mirrors `Perlin.noise`.
     */
    static double noise(double x, double y, double z) noexcept;

private:
    static constexpr double fade(double t) noexcept {
        return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
    }

    static constexpr double lerp(double t, double a, double b) noexcept {
        return a + t * (b - a);
    }

    static double grad3(int hash, double x, double y, double z) noexcept;
};

} // namespace unciv::logic::map::mapgenerator
