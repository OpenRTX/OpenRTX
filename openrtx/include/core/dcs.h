/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef DCS_H
#define DCS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Digital-Coded Squelch (DCS, also called CDCSS, DPL or DTCS).
 *
 * DCS sends a 23 bit Golay(23,12) word, repeated without gaps at 134.4 bit/s,
 * below the audio band. The word has 12 data bits and 11 check bits. The 12
 * data bits are a 9 bit code, conventionally written as three octal digits
 * such as 023, and three fixed bits. The least significant bit is sent first,
 * so on the air the code comes first, then the fixed bits 001, then the check
 * bits.
 *
 * Bit layout of the words built here, bit 0 being the first one sent:
 *
 *   bit 22..12  11 Golay check bits
 *   bit 11..9   fixed, binary 100
 *   bit  8..0   code
 *
 * Inverted DCS sends the same word with every bit complemented, for radios
 * whose modulator or demodulator inverts the signal.
 *
 * Sources:
 *  - https://en.wikipedia.org/wiki/CDCSS, word structure and the 83 codes
 *    found in the TIA standard.
 *  - Hank Wallace, "Using the Golay Error Detection And Correction Code",
 *    http://aqdi.com/articles/using-the-golay-error-detection-and-correction-code-3/
 *    (generator polynomial 0xC75).
 */

/**
 * Number of standard DCS codes.
 */
enum {
    DCS_CODE_NUM = 83,
};

/**
 * Standard DCS codes, in ascending order. Each one is the 9 bit code: print
 * it with "%03o" to get the usual three digit number.
 */
extern const uint16_t dcs_code[DCS_CODE_NUM];

/**
 * Build the 23 bit DCS word of a code.
 *
 * Any 9 bit code is accepted, not only the standard ones, because channels
 * programmed by other software may use codes outside the standard list.
 *
 * @param code: DCS code, as listed in dcs_code.
 * @param inverted: true to complement the word, for inverted polarity.
 * @param word: where the 23 bit word is stored.
 * @return 0 on success, -EINVAL if the code does not fit in 9 bits.
 */
int dcs_encode(uint16_t code, bool inverted, uint32_t *word);

#ifdef __cplusplus
}
#endif

#endif /* DCS_H */
