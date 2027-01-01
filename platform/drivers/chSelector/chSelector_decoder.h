/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef CHSELECTOR_DECODER_H
#define CHSELECTOR_DECODER_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Decoder for the quadrature signal of the channel selector knob.
 *
 * The knob has one detent for each complete transition of pin B, and the
 * detent rests between two transitions of pin B. Pin A changes near the
 * detents, where the contacts of the knob chatter, so it is used only to tell
 * the direction. Counting the transitions of pin B gives exactly one tick for
 * each click, with no dependence on where the knob was at power on, and the
 * chatter of pin A cannot generate ticks. Going back over a transition of pin B
 * gives the opposite tick, so the position never drifts.
 *
 * This was measured on the MD-UV380 knob (see tests/platform/knob_test.c): pin
 * B changed once per click with at most one bounce in 75 clicks, while pin A
 * bounced at up to 16 times per detent.
 */

#define ENCODER_CH_A 0x01    ///< Pin A bit in the pin state.
#define ENCODER_CH_B 0x02    ///< Pin B bit in the pin state.
#define ENCODER_CH_MASK 0x03 ///< Both pins.

struct chSelectorDecoder {
    uint8_t prev; ///< Previous pin state, (B << 1) | A.
    int8_t dir;   ///< Direction of the last tick: 1 clockwise, -1 otherwise.
};

/**
 * Initialise the decoder.
 *
 * @param dec: decoder instance.
 * @param pins: current state of the pins, (B << 1) | A.
 */
static inline void chSelector_decoderInit(struct chSelectorDecoder *dec,
                                          uint8_t pins)
{
    dec->prev = pins & ENCODER_CH_MASK;
    dec->dir = 0;
}

/**
 * Feed the decoder with a new pin state.
 *
 * @param dec: decoder instance.
 * @param pins: current state of the pins, (B << 1) | A.
 * @return 1 for a clockwise tick, -1 for a counter-clockwise one, 0 otherwise.
 */
static inline int8_t chSelector_decoderUpdate(struct chSelectorDecoder *dec,
                                              uint8_t pins)
{
    uint8_t cur = pins & ENCODER_CH_MASK;
    uint8_t changed = cur ^ dec->prev;
    dec->prev = cur;

    /* Pin B has not changed */
    if ((changed & ENCODER_CH_B) == 0)
        return 0;

    /*
     * Clockwise when B rises with A low or falls with A high, so when they
     * differ. If both pins changed a state has been missed and the direction
     * of the previous tick is kept.
     */
    if (changed != ENCODER_CH_MASK) {
        bool a = (cur & ENCODER_CH_A) != 0;
        bool b = (cur & ENCODER_CH_B) != 0;
        dec->dir = (a != b) ? 1 : -1;
    }

    return dec->dir;
}

#endif /* CHSELECTOR_DECODER_H */
