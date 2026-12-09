/*
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * OpenRTX audio input-stream driver for the Ailunce HD2: microphone ->
 * HR_C7000 codec ADC -> CPU, through the SAHB PCM mailbox.
 *
 * It is the capture side of outputStream_HD2.cpp. Once the PCM bridge is
 * armed (AUDIO_BUFFER_CLR = 3, AUDIO_CONTROL bit0 + capture bit) the codec
 * delivers one PCM_FRAME_SAMPLES frame of microphone samples every 10 ms in
 * the capture window at SAHB_PCM_CAP and raises the PIC source
 * HD2_IRQ_PCM_CAP. The ISR copies the frame into the stream buffer and
 * acknowledges it (INT_STATUS bit 4). Mono s16, 8 kHz only.
 *
 * The codec ADC and the microphone input are set up at boot (the vendor
 * state: CR_MIC1 = 0, AICR_ADC = 0xC0, GCR_ADCL = 0x8B, see
 * radio_HD2.cpp), so this driver only arms the bridge. The samples have a
 * DC offset of about 2250 counts: the consumer has to block it (audio_codec.c
 * does).
 *
 * Only the double buffer mode is supported: one half is filled by the ISR
 * while the consumer reads the other half. A half is a whole number of
 * frames. Single stream instance (one codec ADC).
 */

#include <interfaces/audio.h>
#include <interfaces/interrupts.h>
#include <miosix.h>
#include <errno.h>
#include <string.h>
#include "registers.h"

using namespace miosix;

namespace
{

struct CaptureState {
    struct streamCtx *ctx;     // active stream context (NULL when idle)
    size_t writePos;           // next sample index the ISR will fill
    Thread *volatile waiting;  // thread blocked in sync(), if any
    volatile uint8_t syncFlag; // a half was completed
    volatile uint8_t stopReq;  // graceful stop: end at the next half
    uint32_t vpSave;           // AUDIO_CONTROL value to restore at stop
};

CaptureState st = { nullptr, 0, nullptr, 0, 0, 0 };

// Disarm the capture side and end the stream. IRQ or locked context.
void streamHalt()
{
    SOCSYS->AUDIO_CONTROL = st.vpSave; // disarming stops the frame IRQs
    if (st.ctx != nullptr)
        st.ctx->running = 0;

    st.ctx = nullptr;
    Thread *w = st.waiting;
    st.waiting = nullptr;
    if (w != nullptr)
        w->IRQwakeup();
}

// 100 Hz capture frame IRQ: take the frame, then acknowledge it.
void pcmCaptureIsr(void *)
{
    struct streamCtx *ctx = st.ctx;
    if ((ctx == nullptr) || (ctx->running == 0)) {
        SOCSYS->INT_STATUS |= INT_STATUS_PCM_CAP_ACK;
        return;
    }

    const volatile uint16_t *src = SAHB_PCM_CAP;
    stream_sample_t *dst = ctx->buffer + st.writePos;

    for (size_t i = 0; i < PCM_FRAME_SAMPLES; ++i)
        dst[i] = static_cast<stream_sample_t>(src[i]);

    SOCSYS->INT_STATUS |= INT_STATUS_PCM_CAP_ACK;

    const size_t half = ctx->bufSize / 2;
    const size_t oldPos = st.writePos;
    size_t pos = oldPos + PCM_FRAME_SAMPLES;

    bool boundary = false;
    if (pos >= ctx->bufSize) {
        boundary = true;
        pos = 0;
    } else if ((oldPos < half) && (pos >= half)) {
        boundary = true;
    }

    st.writePos = pos;

    if (boundary) {
        st.syncFlag = 1;

        if (st.stopReq != 0) {
            streamHalt();
            return;
        }

        Thread *w = st.waiting;
        st.waiting = nullptr;
        if (w != nullptr)
            w->IRQwakeup();
    }
}

} // namespace

static int hd2mic_start(const uint8_t instance, const void *config,
                        struct streamCtx *ctx)
{
    (void)instance;
    (void)config;

    if ((ctx == NULL) || (ctx->running != 0) || (ctx->buffer == NULL))
        return -EINVAL;
    if (ctx->bufMode != BUF_CIRC_DOUBLE)
        return -EINVAL;
    if (ctx->sampleRate != 8000)
        return -EINVAL; // the PCM bridge is fixed at 8 kHz
    if ((ctx->bufSize % (2 * PCM_FRAME_SAMPLES)) != 0)
        return -EINVAL; // a half has to be a whole number of frames

    GlobalIrqLock lock;

    if (st.ctx != nullptr)
        return -EBUSY; // single codec ADC, single stream

    ctx->priv = &st;
    st.ctx = ctx;
    st.writePos = 0;
    st.waiting = nullptr;
    st.syncFlag = 0;
    st.stopReq = 0;

    // Arm the capture side of the PCM bridge on top of the codec ADC the
    // boot code already switched on.
    st.vpSave = SOCSYS->AUDIO_CONTROL;
    SOCSYS->SYS_SOFT_RSTN |= SOFT_RSTN_PCM_BITS;
    SOCSYS->AUDIO_BUFFER_CLR = 3u;
    SOCSYS->AUDIO_CONTROL |= (AUDIO_CONTROL_PCM_EN | AUDIO_CONTROL_CAP);

    IRQregisterIrq(lock, HD2_IRQ_PCM_CAP, &pcmCaptureIsr, nullptr);

    ctx->running = 1;
    return 0;
}

// The half the ISR finished last: the one it is not filling now
static int hd2mic_data(struct streamCtx *ctx, stream_sample_t **buf)
{
    const size_t half = ctx->bufSize / 2;

    FastGlobalIrqLock lock;
    if (st.writePos == 0)
        *buf = ctx->buffer + half; // the ISR wrapped: the second half is done
    else
        *buf = ctx->buffer;        // the ISR is in the second half

    return (int)half;
}

static int hd2mic_sync(struct streamCtx *ctx, uint8_t dirty)
{
    (void)dirty;

    FastGlobalIrqLock lock;

    if (ctx->running == 0)
        return -1;
    if (st.waiting != nullptr)
        return -1; // another thread already at the syncpoint

    while ((st.syncFlag == 0) && (ctx->running != 0)) {
        st.waiting = Thread::getCurrentThread();
        Thread::IRQglobalIrqUnlockAndWait(lock);
    }

    if (ctx->running == 0)
        return -1;

    st.syncFlag = 0;
    st.waiting = nullptr;
    return 0;
}

static void hd2mic_stop(struct streamCtx *ctx)
{
    FastGlobalIrqLock lock;
    if ((ctx->running == 0) || (st.ctx != ctx))
        return;

    st.stopReq = 1; // the ISR halts at the next half
}

static void hd2mic_halt(struct streamCtx *ctx)
{
    FastGlobalIrqLock lock;
    if ((ctx->running == 0) || (st.ctx != ctx))
        return;

    streamHalt();
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
extern "C" const struct audioDriver hd2_mic_audio_driver = {
    .start = hd2mic_start,
    .data = hd2mic_data,
    .sync = hd2mic_sync,
    .stop = hd2mic_stop,
    .terminate = hd2mic_halt
};
#pragma GCC diagnostic pop
