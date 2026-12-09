/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include "drivers/baseband/radioUtils.h"
#include "interfaces/platform.h"

static constexpr freq_t MHZ = 1000000;

TEST_CASE("Band detection follows the radio's frequency limits", "[radio]")
{
    const hwInfo_t *hwInfo = platform_getHwInfo();
    const freq_t vhfMin = hwInfo->vhf_minFreq * MHZ;
    const freq_t vhfMax = hwInfo->vhf_maxFreq * MHZ;
    const freq_t uhfMin = hwInfo->uhf_minFreq * MHZ;
    const freq_t uhfMax = hwInfo->uhf_maxFreq * MHZ;

    REQUIRE(getBandFromFrequency(vhfMin) == BND_VHF);
    REQUIRE(getBandFromFrequency(vhfMax) == BND_VHF);
    REQUIRE(getBandFromFrequency(uhfMin) == BND_UHF);
    REQUIRE(getBandFromFrequency(uhfMax) == BND_UHF);

    REQUIRE(getBandFromFrequency(vhfMin - 1) == BND_NONE);
    REQUIRE(getBandFromFrequency(vhfMax + 1) == BND_NONE);
    REQUIRE(getBandFromFrequency(uhfMin - 1) == BND_NONE);
    REQUIRE(getBandFromFrequency(uhfMax + 1) == BND_NONE);

    // The Linux target goes to 480 MHz, past the old fixed 470 MHz edge
    REQUIRE(getBandFromFrequency(475 * MHZ) == BND_UHF);
}
