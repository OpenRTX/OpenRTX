/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * SPDX-FileCopyrightText: Copyright (c) 2026 The RadioFoundry Authors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later AND MIT
 */

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "MD3x0_discFilter.hpp"
#ifdef __ARM_FEATURE_DSP
#include "stm32f4xx.h"
#endif

static constexpr int16_t ADC_MID = 2048;
static constexpr int GAIN_SHIFT = 10;

// Levels past which 2T/5T is cut when it stands still, and how still that is
static constexpr int32_t CUT_LOW = 900 - ADC_MID;
static constexpr int32_t CUT_HIGH = 4080 - ADC_MID;
static constexpr int32_t CUT_STEP = 20;

// Shortest and longest cut to fill in, and the highest peak
static constexpr size_t CUT_MIN = 3;
static constexpr size_t CUT_MAX = 20;
static constexpr int32_t PEAK_MAX = 4000;

/*
 * How far past the cut the cubic of each length goes, in 64ths. A long cut is
 * two peaks side by side, much lower than the cubic.
 */
static constexpr std::array<uint8_t, CUT_MAX - CUT_MIN + 1> PEAK_HEIGHT = {
    36, 53, 68, 75, 85, 93, 87, 55, 47, 37, 25, 25, 25, 25, 25, 25, 25, 25,
};

const std::array<MD3x0_DiscFilter::Pair, MD3x0_DiscFilter::TAPS>
    MD3x0_DiscFilter::taps = { {
        { -751, -14460 }, { 1145, -3862 },  { -187, 2528 },   { 49, 6648 },
        { -812, 8675 },   { -382, 7874 },   { 167, 5392 },    { 849, 3302 },
        { 515, 1987 },    { -424, 547 },    { -1227, -1059 }, { -847, -2247 },
        { 462, -3144 },   { 1492, -4138 },  { 1002, -4862 },  { -803, -4778 },
        { -2253, -3975 }, { -1701, -2877 }, { 770, -1817 },   { 3009, -1001 },
        { 2696, -226 },   { -506, 885 },    { -4145, 1946 },  { -5019, 2055 },
        { -1829, 1406 },  { 3323, 1195 },   { 6687, 1616 },   { 5746, 1707 },
        { 1420, 1342 },   { -3005, 1235 },  { -4473, 997 },   { -2697, -372 },
        { 189, -2064 },   { 1584, -2152 },  { 778, -663 },    { -974, 536 },
        { -1797, 719 },   { -1093, 713 },   { 281, 770 },     { 960, 456 },
        { 510, 275 },     { -424, 1165 },   { -846, 2697 },   { -451, 3514 },
        { 249, 3161 },    { 559, 2206 },    { 264, 1190 },    { -189, 330 },
        { -363, -331 },   { -75, -1039 },   { 233, -1985 },   { 374, -2987 },
        { 103, -4010 },   { -46, -5353 },   { -217, -6631 },  { 97, -6757 },
        { 6, -5601 },     { 380, -4282 },   { -261, -3093 },  { 529, -1056 },
        { -949, 2022 },   { 1396, 5245 },   { -1452, 9151 },  { 720, 15542 },
    } };

// Add the products of the two samples of a pair, in one instruction on the radio
template <typename T>
static inline int32_t addProducts(const int32_t sum, const T &a, const T &b)
{
#ifdef __ARM_FEATURE_DSP
    uint32_t wa, wb;
    static_assert(sizeof(T) == sizeof(wa), "Not a pair of 16 bit samples");
    memcpy(&wa, &a, sizeof(wa));
    memcpy(&wb, &b, sizeof(wb));
    return __SMLAD(wa, wb, sum);
#else
    return sum + a.high * b.high + a.low * b.low;
#endif
}

void MD3x0_DiscFilter::reset()
{
    line.fill({ 0, 0 });
}

void MD3x0_DiscFilter::process(const int16_t *in, int16_t *out)
{
    std::copy(line.end() - KEPT, line.end(), line.begin());
    for (size_t i = 0; i < BLOCK; i++) {
        line[KEPT + i].high = in[2 * i] - ADC_MID;
        line[KEPT + i].low = in[2 * i + 1] - ADC_MID;
    }

    fillPeaks();

    for (size_t i = 0; i < BLOCK; i++) {
        const Pair *x = &line[i];
        int32_t sum = 0;
        for (size_t t = 0; t < TAPS; t++)
            sum = addProducts(sum, taps[t], x[t]);

        sum >>= GAIN_SHIFT;
        out[i] = std::min<int32_t>(std::max<int32_t>(sum, INT16_MIN),
                                   INT16_MAX);
    }
}

void MD3x0_DiscFilter::fillPeaks()
{
    const auto isCut = [this](size_t i) {
        return (line[i].high < CUT_LOW) || (line[i].high > CUT_HIGH);
    };
    const auto isStill = [this](size_t i) {
        return std::abs(line[i].high - line[i - 1].high) <= CUT_STEP;
    };

    // Go back enough for a cut that had not ended in the last block, and past
    // one that was already filled in or is too long
    size_t i = KEPT - (CUT_MAX + 3);
    while ((i < line.size()) && isCut(i) && isCut(i - 1) && isStill(i))
        i++;

    while (i + CUT_MIN + 1 < line.size()) {
        if (!isCut(i)) {
            i++;
            continue;
        }

        size_t end = i + 1;
        while ((end < line.size()) && isCut(end) && isStill(end))
            end++;

        // Not over yet: left for the next block
        if (end + 1 >= line.size())
            break;

        const size_t len = end - i;
        if ((len >= CUT_MIN) && (len <= CUT_MAX)) {
            // Cubic through the samples beside the cut, with their slopes
            const int32_t a = line[i - 1].high;
            const int32_t b = line[end].high;
            const int32_t slopeA = a - line[i - 2].high;
            const int32_t slopeB = line[end + 1].high - b;
            const bool below = line[i].high < CUT_LOW;
            const int32_t l = len + 1;
            const int32_t l2 = l * l;
            const int32_t l3 = l2 * l;

            for (int32_t k = 1; k < l; k++) {
                int16_t &sample = line[i + k - 1].high;
                const int32_t cut = sample;
                const int32_t k2 = k * k;
                const int32_t k3 = k2 * k;
                const int32_t up = 3 * k2 * l - 2 * k3;
                int32_t peak = ((l3 - up) * a + up * b) / l3
                             + ((k3 - 2 * k2 * l + k * l2) * slopeA
                                + (k3 - k2 * l) * slopeB)
                                   / l2;

                // A peak is past its cut, never short of it
                peak = below ? std::min(peak, cut) : std::max(peak, cut);
                peak = cut + (peak - cut) * PEAK_HEIGHT[len - CUT_MIN] / 64;
                sample = std::min(std::max(peak, -PEAK_MAX), PEAK_MAX);
            }
        }

        i = end;
    }
}
