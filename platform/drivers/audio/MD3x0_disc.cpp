/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <errno.h>
#include <memory>
#include <new>
#include "MD3x0_disc.h"
#include "MD3x0_discFilter.hpp"
#include "stm32_adc.h"

static constexpr uint32_t SAMPLE_RATE = 24000; // The filter's

static std::unique_ptr<MD3x0_DiscFilter> filter;
static std::unique_ptr<stream_sample_t[]> adcBuf; // Both inputs, in turn
static struct streamCtx adcCtx;

static int disc_start(const uint8_t instance, const void *config,
                      struct streamCtx *ctx)
{
    (void)config;

    if (ctx == NULL)
        return -EINVAL;

    if ((ctx->running != 0) || (adcCtx.running != 0))
        return -EBUSY;

    if ((ctx->sampleRate != SAMPLE_RATE) || (ctx->bufMode != BUF_CIRC_DOUBLE)
        || ((ctx->bufSize % (2 * MD3x0_DiscFilter::BLOCK)) != 0))
        return -EINVAL;

    filter.reset(new (std::nothrow) MD3x0_DiscFilter());
    adcBuf.reset(new (std::nothrow) stream_sample_t[2 * ctx->bufSize]);
    if ((filter == nullptr) || (adcBuf == nullptr)) {
        filter.reset();
        adcBuf.reset();
        return -ENOMEM;
    }

    adcCtx.buffer = adcBuf.get();
    adcCtx.bufSize = 2 * ctx->bufSize;
    adcCtx.bufMode = ctx->bufMode;
    adcCtx.sampleRate = ctx->sampleRate;

    // 2T/5T on PC3, QT_DQT_IN on PA2
    int ret = stm32_adc_audio_driver.start(instance, STM32_ADC_PAIR(13, 2),
                                           &adcCtx);
    ctx->running = adcCtx.running;

    return ret;
}

static int disc_data(struct streamCtx *ctx, stream_sample_t **buf)
{
    stream_sample_t *in;
    const int len = stm32_adc_audio_driver.data(&adcCtx, &in) / 2;

    *buf = &ctx->buffer[(in - adcCtx.buffer) / 2];
    for (int i = 0; i < len; i += MD3x0_DiscFilter::BLOCK)
        filter->process(&in[2 * i], &(*buf)[i]);

    return len;
}

static int disc_sync(struct streamCtx *ctx, uint8_t dirty)
{
    if (ctx->running == 0)
        return -1;

    const int ret = stm32_adc_audio_driver.sync(&adcCtx, dirty);
    ctx->running = adcCtx.running;

    return ret;
}

static void disc_halt(struct streamCtx *ctx)
{
    if (ctx->running == 0)
        return;

    stm32_adc_audio_driver.terminate(&adcCtx);
    adcBuf.reset();
    filter.reset();
    ctx->running = 0;
}

#pragma GCC diagnostic ignored "-Wpedantic"
const struct audioDriver MD3x0_disc_audio_driver = {
    .start = disc_start,
    .data = disc_data,
    .sync = disc_sync,
    .stop = disc_halt,
    .terminate = disc_halt,
};
#pragma GCC diagnostic pop
