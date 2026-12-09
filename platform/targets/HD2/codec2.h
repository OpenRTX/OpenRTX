/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The subset of the upstream codec2 API used by core/audio_codec.c, backed on
 * the HD2 by the fixed-point Codec2-mod fork (3200 bit/s mode only). Float
 * codec2 does not keep up on the CK803S; Codec2-mod built with C2_FIXED
 * encodes a 20 ms frame in about 15 ms. Decoding is not real time.
 */

#ifndef CODEC2_H
#define CODEC2_H

#ifdef __cplusplus
extern "C" {
#endif

#define CODEC2_MODE_3200 0

struct CODEC2;

/**
 * Allocate and initialise a codec instance.
 *
 * @param mode: codec mode, only CODEC2_MODE_3200 is supported.
 * @return the codec instance, NULL on failure.
 */
struct CODEC2 *codec2_create(int mode);

/**
 * Free a codec instance.
 *
 * @param codec2_state: codec instance.
 */
void codec2_destroy(struct CODEC2 *codec2_state);

/**
 * Encode 160 samples (20 ms at 8 kHz) of speech into 8 bytes.
 *
 * @param codec2_state: codec instance.
 * @param bytes: output, 8 bytes.
 * @param speech_in: input, 160 samples.
 */
void codec2_encode(struct CODEC2 *codec2_state, unsigned char *bytes,
                   short speech_in[]);

/**
 * Decode 8 bytes into 160 samples (20 ms at 8 kHz) of speech.
 *
 * @param codec2_state: codec instance.
 * @param speech_out: output, 160 samples.
 * @param bytes: input, 8 bytes.
 */
void codec2_decode(struct CODEC2 *codec2_state, short speech_out[],
                   const unsigned char *bytes);

#ifdef __cplusplus
}
#endif

#endif // CODEC2_H
