/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef MK22_I2S_H
#define MK22_I2S_H

#include "interfaces/audio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Driver for the MK22 I2S0 peripheral as an audio input stream device, in
 * slave receive mode: the codec drives the bit clock and the frame sync.
 * Philips standard, 16-bit data in 32-bit channels, 8 kHz. The stream carries
 * the left channel.
 *
 * Pins come from the target's pinmap: I2S_FS, I2S_CK and I2S_RX. eDMA
 * channel 0.
 */

/**
 * Initialise the I2S0 peripheral, its pins and its DMA channel.
 */
void mk22i2s_init();

/**
 * Shut down the I2S0 peripheral.
 */
void mk22i2s_terminate();

extern const struct audioDriver mk22_i2s_audio_driver;

#ifdef __cplusplus
}
#endif

#endif /* MK22_I2S_H */
