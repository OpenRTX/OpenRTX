/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "core/dsp.h"

static constexpr uint16_t RATIO = 6;
static constexpr double FS_IN = 8000.0;
static constexpr double FS_OUT = FS_IN * RATIO;
static constexpr double PI = 3.14159265358979;
static constexpr double AMP = 10000.0;

// Input samples skipped at the start, past the filter's 16 taps
static constexpr size_t SETTLE = 64;

/**
 * Interpolate one second of a tone.
 *
 * @param freq: tone frequency at the input rate, in Hz.
 * @return the interpolated samples after the filter's start.
 */
static std::vector<int16_t> interpolateTone(double freq)
{
    struct lowPassInterpolator lpi;
    REQUIRE(dsp_lowPassInterpolatorInit(&lpi, RATIO) == 0);

    std::vector<int16_t> out;
    for (size_t i = 0; i < static_cast<size_t>(FS_IN); i++) {
        const int16_t sample = static_cast<int16_t>(
            std::lrint(AMP * std::sin(2.0 * PI * freq * i / FS_IN)));

        for (uint16_t k = 0; k < RATIO; k++) {
            const int16_t y = dsp_lowPassInterpolate(&lpi, sample);
            if (i >= SETTLE)
                out.push_back(y);
        }
    }

    dsp_lowPassInterpolatorTerminate(&lpi);

    return out;
}

/**
 * Level of one frequency in the interpolator output, relative to the input
 * tone.
 *
 * @param out: interpolated samples.
 * @param freq: frequency to measure at the output rate, in Hz.
 * @return the level in dB.
 */
static double levelDb(const std::vector<int16_t> &out, double freq)
{
    double re = 0.0;
    double im = 0.0;
    for (size_t n = 0; n < out.size(); n++) {
        re += out[n] * std::cos(2.0 * PI * freq * n / FS_OUT);
        im += out[n] * std::sin(2.0 * PI * freq * n / FS_OUT);
    }

    const double amp = 2.0 * std::hypot(re, im) / out.size();
    return 20.0 * std::log10(amp / AMP + 1e-12);
}

TEST_CASE("Low pass interpolator supports ratio 6", "[dsp][interpolator]")
{
    struct lowPassInterpolator lpi;

    REQUIRE(dsp_lowPassInterpolatorInit(&lpi, 6) == 0);
    dsp_lowPassInterpolatorTerminate(&lpi);

    REQUIRE(dsp_lowPassInterpolatorInit(&lpi, 3) == -ENOTSUP);
}

TEST_CASE("Low pass interpolator is safe to terminate when not set up",
          "[dsp][interpolator]")
{
    struct lowPassInterpolator lpi;
    REQUIRE(dsp_lowPassInterpolatorInit(&lpi, 3) == -ENOTSUP);
    REQUIRE(dsp_lowPassInterpolate(&lpi, 1000) == 1000);
    dsp_lowPassInterpolatorTerminate(&lpi);

    REQUIRE(dsp_lowPassInterpolatorInit(&lpi, 6) == 0);
    dsp_lowPassInterpolatorTerminate(&lpi);
    dsp_lowPassInterpolatorTerminate(&lpi);
    REQUIRE(dsp_lowPassInterpolate(&lpi, 1000) == 1000);
}

TEST_CASE("Low pass interpolator starts settled on a DC level",
          "[dsp][interpolator]")
{
    struct lowPassInterpolator lpi;
    REQUIRE(dsp_lowPassInterpolatorInit(&lpi, RATIO) == 0);

    for (size_t i = 0; i < 4 * SETTLE * RATIO; i++)
        REQUIRE(std::abs(dsp_lowPassInterpolate(&lpi, 16384) - 16384) <= 1);

    dsp_lowPassInterpolatorTerminate(&lpi);
}

TEST_CASE("Low pass interpolator passes the voice band", "[dsp][interpolator]")
{
    REQUIRE(std::fabs(levelDb(interpolateTone(1000.0), 1000.0)) < 0.5);
    REQUIRE(std::fabs(levelDb(interpolateTone(3000.0), 3000.0)) < 0.5);
    REQUIRE(levelDb(interpolateTone(3400.0), 3400.0) > -1.5);
}

TEST_CASE("Low pass interpolator removes the images", "[dsp][interpolator]")
{
    // A tone at f leaves images at k * 8 kHz +/- f with sample repetition
    SECTION("1 kHz")
    {
        const std::vector<int16_t> out = interpolateTone(1000.0);
        REQUIRE(levelDb(out, 7000.0) < -60.0);
        REQUIRE(levelDb(out, 9000.0) < -60.0);
        REQUIRE(levelDb(out, 15000.0) < -60.0);
        REQUIRE(levelDb(out, 17000.0) < -60.0);
    }

    SECTION("3 kHz")
    {
        const std::vector<int16_t> out = interpolateTone(3000.0);
        REQUIRE(levelDb(out, 5000.0) < -45.0);
        REQUIRE(levelDb(out, 11000.0) < -60.0);
        REQUIRE(levelDb(out, 13000.0) < -60.0);
    }
}
