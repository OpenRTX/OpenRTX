/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <catch2/catch_test_macros.hpp>

#include <cerrno>
#include <cstdint>

#include "core/audio_path.h"
#include "interfaces/delays.h"
#include "interfaces/platform.h"
#include "interfaces/radio.h"
#include "rtx/OpMode_FM.hpp"
#include "rtx/rtx.h"

/*
 * OpMode_FM is built against fakes of the radio, platform and audio path
 * interfaces, so that the test controls the PTT and whether the radio accepts
 * to key, and observes the TX LED and the number of key-up attempts.
 */
static bool ptt;
static int enableTxResult;
static int enableTxCalls;
static int enableRxCalls;
static bool redLed;
static int openPaths;

bool platform_getPttStatus()
{
    return ptt;
}

void platform_ledOn(led_t led)
{
    if (led == RED)
        redLed = true;
}

void platform_ledOff(led_t led)
{
    if (led == RED)
        redLed = false;
}

int radio_enableTx()
{
    enableTxCalls += 1;
    return enableTxResult;
}

void radio_enableRx()
{
    enableRxCalls += 1;
}

void radio_disableRtx()
{
}

bool radio_checkRxDigitalSquelch()
{
    return false;
}

rssi_t rtx_getRssi()
{
    return -127;
}

pathId audioPath_request(enum AudioSource source, enum AudioSink sink,
                         enum AudioPriority prio)
{
    (void)source;
    (void)sink;
    (void)prio;
    openPaths += 1;
    return 1;
}

void audioPath_release(const pathId id)
{
    if (id > 0)
        openPaths -= 1;
}

void sleepFor(unsigned int seconds, unsigned int mseconds)
{
    (void)seconds;
    (void)mseconds;
}

static void reset(int txResult)
{
    ptt = false;
    enableTxResult = txResult;
    enableTxCalls = 0;
    enableRxCalls = 0;
    redLed = false;
    openPaths = 0;
}

/*
 * Bring a freshly enabled FM mode up to RX, as the rtx thread does on its
 * first update after a mode change.
 */
static void startRx(OpMode_FM &mode, rtxStatus_t &status)
{
    status = {};
    status.opStatus = OFF;
    mode.enable();
    mode.update(&status, false);
    REQUIRE(status.opStatus == RX);
}

TEST_CASE("FM key-up accepted by the radio goes to TX", "[rtx][fm]")
{
    OpMode_FM mode;
    rtxStatus_t status;

    reset(0);
    startRx(mode, status);

    ptt = true;
    mode.update(&status, false);
    REQUIRE(enableTxCalls == 1);
    REQUIRE(status.opStatus == TX);
    REQUIRE(redLed);
}

TEST_CASE("FM key-up refused by the radio is not reported as TX", "[rtx][fm]")
{
    OpMode_FM mode;
    rtxStatus_t status;

    reset(-ETIMEDOUT);
    startRx(mode, status);
    int rxCalls = enableRxCalls;

    SECTION("TX state and LED stay off, and the mic path is released")
    {
        ptt = true;
        mode.update(&status, false);
        REQUIRE(enableTxCalls == 1);
        REQUIRE(status.opStatus != TX);
        REQUIRE_FALSE(redLed);
        REQUIRE(openPaths <= 0);
    }

    SECTION("Holding the PTT does not retry the key-up, the radio is in RX")
    {
        ptt = true;
        for (int i = 0; i < 10; i++) {
            mode.update(&status, false);
            REQUIRE_FALSE(redLed);
        }

        REQUIRE(enableTxCalls == 1);
        REQUIRE(status.opStatus == RX);
        REQUIRE(enableRxCalls == rxCalls + 1);
    }

    SECTION("A new key-up after the PTT release tries again")
    {
        ptt = true;
        mode.update(&status, false);
        ptt = false;
        mode.update(&status, false);
        REQUIRE(status.opStatus == RX);

        enableTxResult = 0;
        ptt = true;
        mode.update(&status, false);
        REQUIRE(enableTxCalls == 2);
        REQUIRE(status.opStatus == TX);
        REQUIRE(redLed);
    }
}
