/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef KNOB_RECORDINGS_HPP
#define KNOB_RECORDINGS_HPP

#include <cstdint>

/*
 * Recordings of the channel knob of a MD-UV380 (Retevis RT3S), made with the
 * knob logger of tests/platform/knob_test.c.
 *
 * Each sequence lists the states of the two encoder pins, (B << 1) | A, in
 * the order they were seen. A '|' is a press of the ENTER key, used to mark
 * the moments where the knob rested in a detent.
 */
struct KnobRecording {
    const char *description;
    uint8_t initial;      ///< Pin state at the start of the recording.
    const char *sequence; ///< Pin states and ENTER marks.
};

static constexpr KnobRecording slowCw = {
    "Slow, 75 clicks clockwise, ENTER at each seat", 1,
    "023|101|02|31|02|31|02|31010|23|1|02|31|02|31|02|31|02|31|0232|3"
    "101|023|101|0232|31|02|3101|02|31|023|1|02|31|02|31|02|31|02|31|"
    "02|310|23|101|02|31|02|3101|02|3101|023|1|02|31|02|31|02|31|02|3"
    "1|02|310|23|10101|02|31|02|31|02|310|23|1|02|31|02|31|02"
};

static constexpr KnobRecording slowCcw = {
    "Slow, 81 clicks counter-clockwise, ENTER at each seat (3 double clicks)",
    2,
    "0132|01|32|01|3|2010|132|01|3201|32|01|3|201|32|01|32|01|32|01|3"
    "2|01|32|01|3|2010|132|01|32|01|32|01|3|201|32|01|32|01|32|01|32|"
    "01|32|01|3|2010|132|01|32|01|32|01|32010|1010132|01|32|01|32|01|"
    "32|01|32|01|3|2010|132|01|32|01|32|01|3|201|32|01|32|01|32|01|"
};

static constexpr KnobRecording reversal = {
    "7 rounds of 3 clicks clockwise and 3 counter-clockwise, ENTER at each seat",
    1,
    "02|31|0102|01|32|01|02|31|02|01|32|01|02|31|02|01|32|01|02|31|02"
    "|01|32|01|02|31|02|01|32|01|02|31|02|01|32|01|02|31|02|0132|01||"
};

static constexpr KnobRecording pushes = {
    "Slight clockwise pushes at 23 detents, ENTER before and after each group, one click between groups",
    1,
    "|010102010101|02|323132323232|31|010101010101|02|31323132323232|"
    "31|01010201010101|02|3232323232|31|01010101|023|1313|1|010101|02"
    "|3232323232|31|010101010101|02|32323232323232|31|0101010101010|2"
    "|3232323232323232|310||23||131|0101010101|02|3232323232313132|31"
    "|010101010101010201|02|3232323232323132|31|010101010201|02|32323"
    "23232|31|01010101|02|"
};

static constexpr KnobRecording fastCw = {
    "Fast clockwise revolutions (20 clicks), ENTER after each revolution", 2,
    "31|0231023102310231023102310231023102310231|02310231023102310231"
    "023102310231023102310231310231023102310231023|102310231023102310"
    "2310231023102310231023102|01023102310231023102310231023102310231"
    "023102|3102310231023102310231023102310231023102|3102310231023102"
    "310231023102310231023102|310231023102310231023102310231023102310"
    "20102|3102310231023102310231023102310231023102|31023102310231023"
    "1023102310231023102313102|31023102310231023102310231023102310231"
    "02|3102310231023102310231023102310231023102|31023102310231023102"
    "31023102310231023102|"
};

#endif // KNOB_RECORDINGS_HPP
