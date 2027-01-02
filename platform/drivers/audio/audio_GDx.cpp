/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * 
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "interfaces/audio.h"
#include "peripherals/gpio.h"
#include "interfaces/radio.h"
#include "interfaces/delays.h"
#include "hwconfig.h"
#include "core/threads.h"
#include "core/state.h"
#include "drivers/SPI/spi_mk22.h"
#include "drivers/baseband/HR_C6000.h"
#include "Cx000_dac.h"
#include <pthread.h>

static const uint8_t pathCompatibilityMatrix[9][9] =
{
    // MIC-SPK MIC-RTX MIC-MCU RTX-SPK RTX-RTX RTX-MCU MCU-SPK MCU-RTX MCU-MCU
    {    0   ,   0   ,   0   ,   1   ,   0   ,   1   ,   1   ,   0   ,   1   },  // MIC-RTX
    {    0   ,   0   ,   0   ,   0   ,   1   ,   1   ,   0   ,   1   ,   1   },  // MIC-SPK
    {    0   ,   0   ,   0   ,   1   ,   1   ,   0   ,   1   ,   1   ,   0   },  // MIC-MCU
    {    0   ,   1   ,   1   ,   0   ,   0   ,   0   ,   0   ,   1   ,   1   },  // RTX-SPK
    {    1   ,   0   ,   1   ,   0   ,   0   ,   0   ,   1   ,   0   ,   1   },  // RTX-RTX
    {    1   ,   1   ,   0   ,   0   ,   0   ,   0   ,   1   ,   1   ,   0   },  // RTX-MCU
    {    0   ,   1   ,   1   ,   0   ,   1   ,   1   ,   0   ,   0   ,   0   },  // MCU-SPK
    {    1   ,   0   ,   1   ,   1   ,   0   ,   1   ,   0   ,   0   ,   0   },  // MCU-RTX
    {    1   ,   1   ,   0   ,   1   ,   1   ,   0   ,   0   ,   0   ,   0   }   // MCU-MCU
};

const struct audioDevice outputDevices[] =
{
    {NULL,                    NULL, 0, SINK_MCU},
    {NULL,                    NULL, 0, SINK_RTX},
    {&Cx000_dac_audio_driver, NULL, 0, SINK_SPK},
};

const struct audioDevice inputDevices[] =
{
    {NULL, NULL, 0, SOURCE_MCU},
    {NULL, NULL, 0, SOURCE_RTX},
    {NULL, NULL, 0, SOURCE_MIC},
};

static void *audio_thread(void *arg)
{
    (void) arg;

    unsigned long long now = getTick();

    while(state.devStatus != SHUTDOWN)
    {
        Cx000dac_task();

        now += 4;
        sleepUntil(now);
    }

    Cx000dac_terminate();

    return NULL;
}

void audio_init()
{
    gpio_setMode(AUDIO_AMP_EN, OUTPUT);
    gpio_setMode(RX_AUDIO_MUX, OUTPUT);
    gpio_clearPin(AUDIO_AMP_EN);
    gpio_clearPin(RX_AUDIO_MUX);    // AT1846S to HR_C6000 to speaker

    gpio_setMode(DMR_CLK,  OUTPUT | ALTERNATE_FUNC(2));
    gpio_setMode(DMR_MOSI, OUTPUT | ALTERNATE_FUNC(2));
    gpio_setMode(DMR_MISO, INPUT  | ALTERNATE_FUNC(2));
    spiMk22_init(&c6000_spi, 2, 1, SPI_FLAG_CPHA);  // 60MHz / (5 * 4) = 3MHz

    Cx000dac_init(&C6000);          // Initialises the HR_C6000

    pthread_attr_t attr;
    pthread_t      thread;
    struct sched_param param;

    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, AUDIO_THREAD_STKSIZE);

    param.sched_priority = THREAD_PRIO_RT;
    pthread_attr_setschedparam(&attr, &param);
    pthread_create(&thread, &attr, audio_thread, NULL);
}

void audio_terminate()
{
    gpio_clearPin(AUDIO_AMP_EN);
}

void audio_connect(const enum AudioSource source, const enum AudioSink sink)
{
    if(sink != SINK_SPK)
        return;

    // FM audio comes from the AT1846S, the MCU's from the HR_C6000
    // TODO: HR_C6000 output for RTX to speaker in DMR mode
    if(source == SOURCE_RTX)
    {
        gpio_setPin(RX_AUDIO_MUX);
        radio_enableAfOutput();
    }
    else
    {
        gpio_clearPin(RX_AUDIO_MUX);
    }

    gpio_setPin(AUDIO_AMP_EN);
}

void audio_disconnect(const enum AudioSource source, const enum AudioSink sink)
{
    if(sink != SINK_SPK)
        return;

    gpio_clearPin(AUDIO_AMP_EN);

    if(source == SOURCE_RTX)
    {
        radio_disableAfOutput();
        gpio_clearPin(RX_AUDIO_MUX);
    }
}

bool audio_checkPathCompatibility(const enum AudioSource p1Source,
                                  const enum AudioSink   p1Sink,
                                  const enum AudioSource p2Source,
                                  const enum AudioSink   p2Sink)

{
    uint8_t p1Index = (p1Source * 3) + p1Sink;
    uint8_t p2Index = (p2Source * 3) + p2Sink;

    return pathCompatibilityMatrix[p1Index][p2Index] == 1;
}
