/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <errno.h>
#include <stdbool.h>
#include "interfaces/delays.h"
#include "peripherals/gpio.h"
#include "hwconfig.h"
#include "mk22_i2s.h"

/*
 * The receiver drops the right channel, so that the DMA writes the left one
 * straight into the stream's buffer. Its major loop is the whole buffer: the
 * iterations left tell which half it is filling.
 */

#define DMA_CHANNEL 0
#define DMA_MAX_ITER DMA_BITER_ELINKNO_BITER_MASK
#define DMA_SIZE_16BIT 1
#define SYNC_TIMEOUT_MS 100

static size_t lastIdle; // Idle half of the buffer at the last sync point

/**
 * Get the half of a circular buffer that the DMA is not filling.
 *
 * @param ctx: audio stream context.
 * @return 0 for the first half, 1 for the second one.
 */
static size_t idleHalf(const struct streamCtx *ctx)
{
    const size_t left = DMA0->TCD[DMA_CHANNEL].CITER_ELINKNO;

    return (left > (ctx->bufSize / 2)) ? 1 : 0;
}

/**
 * Stop the DMA channel and the receiver. The latter stops at the end of a
 * frame, which never comes once the codec has stopped its clocks: reset it.
 *
 * @param ctx: audio stream context.
 */
static void stopReceiver(struct streamCtx *ctx)
{
    DMA0->CERQ = DMA_CERQ_CERQ(DMA_CHANNEL);
    I2S0->RCSR = I2S_RCSR_SR_MASK | I2S_RCSR_FR_MASK;
    I2S0->RCSR = 0;

    ctx->running = 0;
}

void mk22i2s_init()
{
    SIM->SCGC6 |= SIM_SCGC6_I2S_MASK | SIM_SCGC6_DMAMUX_MASK;
    SIM->SCGC7 |= SIM_SCGC7_DMA_MASK;
    __DSB();

    gpio_setMode(I2S_FS, INPUT | ALTERNATE_FUNC(6));
    gpio_setMode(I2S_CK, INPUT | ALTERNATE_FUNC(6));
    gpio_setMode(I2S_RX, INPUT | ALTERNATE_FUNC(6));

    I2S0->RCSR = I2S_RCSR_SR_MASK | I2S_RCSR_FR_MASK;
    I2S0->RCSR = 0;

    // A DMA request for each word. Bit clock and frame sync from outside,
    // sampled on the rising edge. The frame sync is high for the right
    // channel, which comes first and is masked, and early by one bit
    I2S0->RCR1 = I2S_RCR1_RFW(0);
    I2S0->RCR2 = I2S_RCR2_BCP(1);
    I2S0->RCR3 = I2S_RCR3_RCE(1);
    I2S0->RCR4 = I2S_RCR4_FRSZ(1) | I2S_RCR4_SYWD(31) | I2S_RCR4_MF(1)
               | I2S_RCR4_FSE(1);
    I2S0->RCR5 = I2S_RCR5_WNW(31) | I2S_RCR5_W0W(31) | I2S_RCR5_FBT(15);
    I2S0->RMR = I2S_RMR_RWM(1);

    DMAMUX->CHCFG[DMA_CHANNEL] = 0;
    DMAMUX->CHCFG[DMA_CHANNEL] = DMAMUX_CHCFG_ENBL(1)
                               | DMAMUX_CHCFG_SOURCE(kDmaRequestMux0I2S0Rx);
}

void mk22i2s_terminate()
{
    DMA0->CERQ = DMA_CERQ_CERQ(DMA_CHANNEL);
    DMAMUX->CHCFG[DMA_CHANNEL] = 0;
    I2S0->RCSR = 0;

    SIM->SCGC6 &= ~(SIM_SCGC6_I2S_MASK | SIM_SCGC6_DMAMUX_MASK);
    SIM->SCGC7 &= ~SIM_SCGC7_DMA_MASK;
    __DSB();
}

static int mk22i2s_start(const uint8_t instance, const void *config,
                         struct streamCtx *ctx)
{
    (void)instance;
    (void)config;

    if (ctx == NULL)
        return -EINVAL;

    // The receiver's enable bit cannot tell: it may outlive the codec's clocks
    if ((ctx->running != 0) || ((DMA0->ERQ & (1 << DMA_CHANNEL)) != 0))
        return -EBUSY;

    if ((ctx->sampleRate != 8000) || (ctx->bufSize > DMA_MAX_ITER))
        return -EINVAL;

    // A linear transfer ends by turning the channel's requests off
    const bool circular = (ctx->bufMode == BUF_CIRC_DOUBLE);
    const int32_t bytes = ctx->bufSize * sizeof(stream_sample_t);

    DMA0->CDNE = DMA_CDNE_CDNE(DMA_CHANNEL);
    DMA0->TCD[DMA_CHANNEL].SADDR = (uint32_t)&I2S0->RDR[0];
    DMA0->TCD[DMA_CHANNEL].SOFF = 0;
    DMA0->TCD[DMA_CHANNEL].SLAST = 0;
    DMA0->TCD[DMA_CHANNEL].DADDR = (uint32_t)ctx->buffer;
    DMA0->TCD[DMA_CHANNEL].DOFF = sizeof(stream_sample_t);
    DMA0->TCD[DMA_CHANNEL].DLAST_SGA = -bytes;
    DMA0->TCD[DMA_CHANNEL].ATTR = DMA_ATTR_SSIZE(DMA_SIZE_16BIT)
                                | DMA_ATTR_DSIZE(DMA_SIZE_16BIT);
    DMA0->TCD[DMA_CHANNEL].NBYTES_MLNO = sizeof(stream_sample_t);
    DMA0->TCD[DMA_CHANNEL].CITER_ELINKNO = ctx->bufSize;
    DMA0->TCD[DMA_CHANNEL].BITER_ELINKNO = ctx->bufSize;
    DMA0->TCD[DMA_CHANNEL].CSR = circular ? 0 : DMA_CSR_DREQ_MASK;
    DMA0->SERQ = DMA_SERQ_SERQ(DMA_CHANNEL);

    lastIdle = idleHalf(ctx);
    ctx->running = 1;

    I2S0->RCSR = I2S_RCSR_RE_MASK | I2S_RCSR_FRDE_MASK | I2S_RCSR_FEF_MASK;

    return 0;
}

static int mk22i2s_data(struct streamCtx *ctx, stream_sample_t **buf)
{
    if (ctx->bufMode != BUF_CIRC_DOUBLE) {
        *buf = ctx->buffer;
        return ctx->bufSize;
    }

    const size_t half = ctx->bufSize / 2;
    *buf = &ctx->buffer[idleHalf(ctx) * half];

    return half;
}

static int mk22i2s_sync(struct streamCtx *ctx, uint8_t dirty)
{
    (void)dirty;

    if (ctx->running == 0)
        return -1;

    // The codec clocks the transfer and may stop: give up after a while
    // instead of waiting for an interrupt that may never come
    for (uint32_t i = 0; i < SYNC_TIMEOUT_MS; i++) {
        if (ctx->bufMode == BUF_CIRC_DOUBLE) {
            const size_t idle = idleHalf(ctx);
            if (idle != lastIdle) {
                lastIdle = idle;
                return 0;
            }
        } else if ((DMA0->TCD[DMA_CHANNEL].CSR & DMA_CSR_DONE_MASK) != 0) {
            stopReceiver(ctx);
            return 0;
        }

        sleepFor(0, 1);
    }

    return -1;
}

static void mk22i2s_halt(struct streamCtx *ctx)
{
    if (ctx->running == 0)
        return;

    stopReceiver(ctx);
}

const struct audioDriver mk22_i2s_audio_driver = {
    .start = mk22i2s_start,
    .data = mk22i2s_data,
    .sync = mk22i2s_sync,
    .stop = mk22i2s_halt,
    .terminate = mk22i2s_halt,
};
