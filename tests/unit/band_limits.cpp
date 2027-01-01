/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include "core/utils.h"
#include "interfaces/platform.h"

/*
 * The Linux platform reports VHF 136-174 MHz and UHF 400-480 MHz. The UHF
 * upper limit is what matters here: it is wider than the 470 MHz that used to
 * be hard-coded, as on the MD-UV3x0 and the T-TWR Plus.
 */
static constexpr freq_t MHZ = 1000000;

TEST_CASE("Band limits come from the platform hardware info", "[radio]")
{
    const hwInfo_t *hwinfo = platform_getHwInfo();
    const freq_t vhfMin = hwinfo->vhf_minFreq * MHZ;
    const freq_t vhfMax = hwinfo->vhf_maxFreq * MHZ;
    const freq_t uhfMin = hwinfo->uhf_minFreq * MHZ;
    const freq_t uhfMax = hwinfo->uhf_maxFreq * MHZ;

    REQUIRE(hwinfo->vhf_band == 1);
    REQUIRE(hwinfo->uhf_band == 1);

    SECTION("VHF edges are inclusive")
    {
        REQUIRE(getBandFromFrequency(vhfMin - 1) == BND_NONE);
        REQUIRE(getBandFromFrequency(vhfMin) == BND_VHF);
        REQUIRE(getBandFromFrequency(vhfMax) == BND_VHF);
        REQUIRE(getBandFromFrequency(vhfMax + 1) == BND_NONE);
    }

    SECTION("UHF edges are inclusive")
    {
        REQUIRE(getBandFromFrequency(uhfMin - 1) == BND_NONE);
        REQUIRE(getBandFromFrequency(uhfMin) == BND_UHF);
        REQUIRE(getBandFromFrequency(uhfMax) == BND_UHF);
        REQUIRE(getBandFromFrequency(uhfMax + 1) == BND_NONE);
    }

    SECTION("UHF above 470 MHz is in band when the hardware allows it")
    {
        REQUIRE(hwinfo->uhf_maxFreq > 470);
        REQUIRE(getBandFromFrequency(475 * MHZ) == BND_UHF);
    }

    SECTION("Frequencies between the bands are out of band")
    {
        REQUIRE(getBandFromFrequency(300 * MHZ) == BND_NONE);
        REQUIRE(getBandFromFrequency(0) == BND_NONE);
    }
}

TEST_CASE("A frequency is in band when it belongs to a band", "[radio]")
{
    // A band check that is not the one used by the radio drivers was the
    // cause of #112
    for (freq_t freq = 100 * MHZ; freq <= 600 * MHZ; freq += MHZ / 2) {
        REQUIRE(freqInBand(freq) == (getBandFromFrequency(freq) != BND_NONE));
    }
}
