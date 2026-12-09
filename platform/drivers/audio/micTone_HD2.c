/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Bring-up stand-in for the HD2 microphone input stream: the microphone
 * capture path of the HR_C7000 codec is not supported yet, so this source
 * produces a 1 kHz test tone at 8 kHz, paced in real time. It lets the M17
 * transmit chain (codec2 encoder, frame encoder, modulator) run end to end;
 * a receiver decoding the transmission plays the tone back.
 *
 * Circular double-buffered input only. Each sync() waits until the next half
 * of the buffer would have been filled by a real ADC; data() then returns
 * that half filled with the tone.
 */

#include <interfaces/audio.h>
#include "core/utils.h"
#include <errno.h>
#include <stdint.h>
#include <time.h>

#define TONE_SAMPLE_RATE 8000u
#define NS_PER_S 1000000000LL

/* One period of a 1 kHz sine at 8 kHz, about -12 dBFS. */
static const int16_t toneTable[] = {
    0, 5793, 8192, 5793, 0, -5793, -8192, -5793,
};

static struct {
    int64_t startTime; ///< Stream start, CLOCK_MONOTONIC, in ns.
    int64_t halfNs;    ///< Duration of half a buffer, in ns.
    uint32_t halves;   ///< Buffer halves produced so far.
    uint8_t phase;     ///< Tone table index.
} tone;

static int64_t timeNs()
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ((int64_t)ts.tv_sec * NS_PER_S) + ts.tv_nsec;
}

static int micTone_start(const uint8_t instance, const void *config,
                         struct streamCtx *ctx)
{
    (void)instance;
    (void)config;

    if (ctx->running != 0)
        return -EBUSY;

    if ((ctx->bufMode != BUF_CIRC_DOUBLE)
        || (ctx->sampleRate != TONE_SAMPLE_RATE))
        return -EINVAL;

    tone.halfNs = ((int64_t)(ctx->bufSize / 2) * NS_PER_S) / ctx->sampleRate;
    tone.startTime = timeNs();
    tone.halves = 0;
    tone.phase = 0;
    ctx->running = 1;

    return 0;
}

static int micTone_data(struct streamCtx *ctx, stream_sample_t **buf)
{
    const size_t half = ctx->bufSize / 2;
    stream_sample_t *dst = ctx->buffer;

    // The half just "acquired": the first one after an odd number of halves
    if ((tone.halves % 2) == 0)
        dst += half;

    for (size_t i = 0; i < half; i++) {
        dst[i] = toneTable[tone.phase];
        tone.phase = (tone.phase + 1) % ARRAY_SIZE(toneTable);
    }

    *buf = dst;
    return (int)half;
}

static int micTone_sync(struct streamCtx *ctx, uint8_t dirty)
{
    (void)dirty;

    if (ctx->running == 0)
        return -1;

    const int64_t deadline = tone.startTime
                           + ((int64_t)(tone.halves + 1) * tone.halfNs);
    struct timespec ts = {
        .tv_sec = deadline / NS_PER_S,
        .tv_nsec = deadline % NS_PER_S,
    };

    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL);
    tone.halves += 1;

    return 0;
}

static void micTone_stop(struct streamCtx *ctx)
{
    ctx->running = 0;
}

const struct audioDriver hd2_mic_tone_driver = {
    .start = micTone_start,
    .data = micTone_data,
    .sync = micTone_sync,
    .stop = micTone_stop,
    .terminate = micTone_stop,
};
