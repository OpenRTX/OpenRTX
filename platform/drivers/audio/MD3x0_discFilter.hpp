/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * SPDX-FileCopyrightText: Copyright (c) 2026 The RadioFoundry Authors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later AND MIT
 */

#ifndef MD3X0_DISCFILTER_H
#define MD3X0_DISCFILTER_H

#ifndef __cplusplus
#error This header is C++ only!
#endif

#include <array>
#include <cstddef>
#include <cstdint>

/**
 * Puts the MD-3x0's FM discriminator signal together again from the two MCU
 * inputs its audio filters split it between: 2T/5T has about 300 Hz to 3 kHz,
 * QT_DQT_IN what is below. The sum is flat within 0.5 dB from 40 Hz to 3.6 kHz.
 *
 * A long run of outer symbols drives 2T/5T out of the ADC's range: the peaks
 * cut there are filled in first.
 *
 * Filter and peak repair are RadioFoundry's, measured on a UHF MD-380:
 * boards/md380/disc_md380.c, boards/md380/disc_fir_md380.h and
 * core/dsp/flatfill.h, https://github.com/radiofoundry/radiofoundry
 */
class MD3x0_DiscFilter
{
public:
    static constexpr size_t BLOCK = 96; ///< Samples processed at a time

    /**
     * Constructor.
     */
    MD3x0_DiscFilter()
    {
        reset();
    }

    /**
     * Forget the past samples.
     */
    void reset();

    /**
     * Process one block of samples at 24 kHz.
     *
     * @param in: ADC samples, 12 bit, 2T/5T and QT_DQT_IN in turn.
     * @param out: BLOCK samples, nominally 4 counts per Hz of deviation.
     */
    void process(const int16_t *in, int16_t *out);

private:
    static constexpr size_t TAPS = 64;
    static constexpr size_t AHEAD = 24; ///< For a cut peak to end before use
    static constexpr size_t KEPT = TAPS - 1 + AHEAD;

    /// One sample of each input, without the ADC's offset
    struct Pair {
        int16_t high; ///< 2T/5T
        int16_t low;  ///< QT_DQT_IN
    };

    /**
     * Fill in the peaks of 2T/5T that end in the newest block.
     */
    void fillPeaks();

    static const std::array<Pair, TAPS> taps;
    std::array<Pair, KEPT + BLOCK> line; ///< Oldest first
};

#endif /* MD3X0_DISCFILTER_H */
