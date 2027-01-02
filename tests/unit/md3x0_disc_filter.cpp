/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "drivers/audio/MD3x0_discFilter.hpp"

static constexpr size_t BLOCK = MD3x0_DiscFilter::BLOCK;
static constexpr size_t BLOCKS = 50; // 200 ms
static constexpr double RATE = 24000.0;
static constexpr double PI = 3.14159265358979;

/**
 * Tone on one of the two inputs, as the ADC gives it, through the filter.
 *
 * @param freq: frequency of the tone, in Hz.
 * @param amp: its amplitude, in ADC counts.
 * @param input: 0 for 2T/5T, 1 for QT_DQT_IN. The other stays at mid scale.
 * @param low: lowest value the input can take.
 * @return the output, without the filter's start.
 */
static std::vector<int16_t> filterTone(const double freq, const double amp,
                                       const size_t input, const int low = 0)
{
    MD3x0_DiscFilter filter;
    std::vector<int16_t> out(BLOCKS * BLOCK);

    for (size_t b = 0; b < BLOCKS; b++) {
        std::array<int16_t, 2 * BLOCK> in;
        in.fill(2048);
        for (size_t i = 0; i < BLOCK; i++) {
            const double t = static_cast<double>(b * BLOCK + i) / RATE;
            const long x = 2048 + std::lrint(amp * std::sin(2 * PI * freq * t));
            in[2 * i + input] = std::max<long>(x, low);
        }

        filter.process(in.data(), &out[b * BLOCK]);
    }

    out.erase(out.begin(), out.begin() + 2 * BLOCK);
    return out;
}

static double rms(const std::vector<int16_t> &x)
{
    double sum = 0;
    for (const double v : x)
        sum += v * v;

    return std::sqrt(sum / x.size());
}

TEST_CASE("MD-3x0 discriminator filter weighs each input by its own response",
          "[md3x0]")
{
    // Gains of RadioFoundry's filter: swapped inputs would swap them
    const double level = 500.0 / std::sqrt(2.0);
    using Catch::Matchers::WithinRel;

    REQUIRE_THAT(rms(filterTone(100, 500, 0)) / level, WithinRel(1.58, 0.02));
    REQUIRE_THAT(rms(filterTone(100, 500, 1)) / level, WithinRel(3.92, 0.02));
    REQUIRE_THAT(rms(filterTone(2400, 500, 0)) / level, WithinRel(19.2, 0.02));
}

TEST_CASE("MD-3x0 discriminator filter fills in the peaks the ADC cuts",
          "[md3x0]")
{
    // The lower peaks go 500 counts past the range, in runs of 6 samples
    const auto whole = filterTone(1000, 1900, 0);
    const auto cut = filterTone(1000, 1900, 0, 648);

    std::vector<int16_t> error(whole.size());
    for (size_t i = 0; i < whole.size(); i++)
        error[i] = cut[i] - whole[i];

    // Left as they are, the error is 0.3 of the signal
    REQUIRE(rms(error) < rms(whole) / 10);
}

TEST_CASE("MD-3x0 discriminator filter starts over after a reset", "[md3x0]")
{
    MD3x0_DiscFilter filter;
    std::array<int16_t, 2 * BLOCK> in;
    std::array<int16_t, BLOCK> out;

    in.fill(3000);
    filter.process(in.data(), out.data());
    filter.reset();
    in.fill(2048);
    filter.process(in.data(), out.data());

    REQUIRE(std::all_of(out.begin(), out.end(),
                        [](const int16_t x) { return x == 0; }));
}
