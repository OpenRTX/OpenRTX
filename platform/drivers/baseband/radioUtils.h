/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * 
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef RADIO_UTILS_H
#define RADIO_UTILS_H

#include <stdint.h>
#include "core/datatypes.h"
#include "interfaces/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Enumeration type for bandwidth identification.
 */
enum Band
{
    BND_NONE = -1,
    BND_VHF  = 0,
    BND_UHF  = 1
};

/**
 * \internal
 * Function to identify the current band (VHF or UHF), given an input frequency.
 * The band limits are those of the radio, from platform_getHwInfo().
 *
 * @param freq frequency in Hz.
 * @return a value from @enum Band identifying the band to which the frequency
 * belong, BND_NONE if the radio does not support it.
 */
static inline enum Band getBandFromFrequency(const freq_t freq)
{
    // hwInfo_t frequencies are in MHz
    const freq_t MHz = 1000000;
    const hwInfo_t *hwInfo = platform_getHwInfo();

    if((hwInfo->vhf_band == 1) &&
       (freq >= (hwInfo->vhf_minFreq * MHz)) &&
       (freq <= (hwInfo->vhf_maxFreq * MHz)))
        return BND_VHF;

    if((hwInfo->uhf_band == 1) &&
       (freq >= (hwInfo->uhf_minFreq * MHz)) &&
       (freq <= (hwInfo->uhf_maxFreq * MHz)))
        return BND_UHF;

    return BND_NONE;
}

#ifdef __cplusplus
}
#endif

#endif /* RADIO_UTILS_H */
