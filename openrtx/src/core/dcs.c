/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "core/dcs.h"
#include <errno.h>

enum {
    /* x^11 + x^10 + x^6 + x^5 + x^4 + x^2 + 1, generator of Golay(23,12). */
    GOLAY_POLY = 0xC75,
    GOLAY_DATA_BITS = 12,
    DCS_CODE_MASK = 0x1FF,
    DCS_FIXED_BITS = 0x800, /* Data bits 11..9 are 100. */
    DCS_WORD_MASK = 0x7FFFFF,
};

/*
 * The 83 standard codes, see https://en.wikipedia.org/wiki/CDCSS. The octal
 * notation is the one used by radios and by the standard.
 */
const uint16_t dcs_code[DCS_CODE_NUM] = {
    0023, 0025, 0026, 0031, 0032, 0043, 0047, 0051, 0054, 0065, 0071, 0072,
    0073, 0074, 0114, 0115, 0116, 0125, 0131, 0132, 0134, 0143, 0152, 0155,
    0156, 0162, 0165, 0172, 0174, 0205, 0223, 0226, 0243, 0244, 0245, 0251,
    0261, 0263, 0265, 0271, 0306, 0311, 0315, 0331, 0343, 0346, 0351, 0364,
    0365, 0371, 0411, 0412, 0413, 0423, 0431, 0432, 0445, 0464, 0465, 0466,
    0503, 0506, 0516, 0532, 0546, 0565, 0606, 0612, 0624, 0627, 0631, 0632,
    0654, 0662, 0664, 0703, 0712, 0723, 0731, 0732, 0734, 0743, 0754,
};

/*
 * Golay(23,12) word of 12 data bits, as [check bits (11), data (12)]. The
 * shift register form of Hank Wallace's golay(), see dcs.h: after the twelve
 * steps what is left in the register is the remainder of the division by the
 * generator, the check bits.
 */
static uint32_t golay23_encode(uint16_t data)
{
    uint32_t check = data;

    for (int i = 0; i < GOLAY_DATA_BITS; i++) {
        if (check & 1)
            check ^= GOLAY_POLY;

        check >>= 1;
    }

    return (check << GOLAY_DATA_BITS) | data;
}

int dcs_encode(uint16_t code, bool inverted, uint32_t *word)
{
    if (code > DCS_CODE_MASK)
        return -EINVAL;

    *word = golay23_encode(DCS_FIXED_BITS | code);
    if (inverted)
        *word ^= DCS_WORD_MASK;

    return 0;
}
