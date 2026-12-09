/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Driver for the HR_C7000 baseband 4FSK modulator, run in physical-layer
 * (Layer-1) mode: the modem streams CPU-staged dibit bytes from two 36-byte
 * TX-RAM banks at 4800 symbols/s, with no DMR framing, FEC or TDMA.
 *
 * Each byte holds four symbols, MSB first, in the M17 dibit format
 * (01 = +3, 00 = +1, 10 = -1, 11 = -3), so M17 frame bytes are staged as-is.
 * A bank holds 144 symbols, i.e. 30 ms of air time. The modem exposes no
 * "bank consumed" event in this mode: the caller refills the idle bank on a
 * 30 ms schedule. The modem symbol clock and the CPU timer both derive from
 * the 24 MHz crystal, so an absolute-time schedule stays aligned.
 *
 * The RF side (AT1846S keying, PA, APC) is not touched here.
 */

#ifndef FSK4_HRC7000_H
#define FSK4_HRC7000_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Bytes in one symbol bank: 144 symbols, 30 ms. */
#define FSK4_HRC7000_BANK_BYTES 36u

/** Air time of one bank, in nanoseconds. */
#define FSK4_HRC7000_BANK_NS 30000000LL

/**
 * Configure the two-point modulation backend for 4FSK transmission, saving
 * the analog-FM modem state it overrides. Call before keying the transmitter.
 *
 * @param devReduce: deviation reduction written to both MOD1/MOD2 amplitude
 * bytes of RF_MOD_BIAS; lower values give more deviation.
 */
void fsk4Hrc7000_setup(const uint8_t devReduce);

/**
 * Restore the analog-FM modem state saved by fsk4Hrc7000_setup().
 */
void fsk4Hrc7000_release();

/**
 * Write one bank of symbol bytes into modem TX RAM.
 *
 * @param bank: bank index, 0 or 1.
 * @param data: FSK4_HRC7000_BANK_BYTES bytes of dibit-packed symbols.
 */
void fsk4Hrc7000_loadBank(const uint8_t bank, const uint8_t *data);

/**
 * Start streaming the symbol banks. Load both banks first: the modem plays
 * bank 0, then bank 1, and alternates every 30 ms from then on.
 */
void fsk4Hrc7000_start();

/**
 * Stop streaming symbols and put the modem back in its analog-FM work mode.
 * May be called before or after fsk4Hrc7000_release().
 */
void fsk4Hrc7000_stop();

#ifdef __cplusplus
}
#endif

#endif // FSK4_HRC7000_H
