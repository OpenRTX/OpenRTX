/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include "core/graphics.h"
#include "core/utils.h"
#include "hwconfig.h"
#include "interfaces/delays.h"
#include "interfaces/display.h"
#include "interfaces/platform.h"
#include "interfaces/vcom.h"

/*
 * Exercise the virtual serial port from the host with vcom_test.py. The
 * radio answers one-letter commands:
 *
 *   e<n><data>  send back the n bytes that follow, n a single byte
 *   s           stream STREAM_BLOCKS blocks counting 0 to 255
 *   c           report the counters of the writes made so far
 *   z           clear the counters
 *
 * With nothing to do it writes a dot every 100 ms, so that a host that is
 * absent or not reading shows in the counters and on the display.
 */

#define STREAM_BLOCKS 1024
#define DOT_PERIOD_MS 100

static struct {
    uint32_t sent;    ///< Writes that succeeded.
    uint32_t noHost;  ///< Writes that failed for want of a host.
    uint32_t stalled; ///< Writes the host did not read.
    uint32_t longest; ///< Duration of the longest write, in milliseconds.
} counters;

static void send(const void *data, size_t len)
{
    const long long start = getTick();
    const ssize_t ret = vcom_writeBlock(data, len);
    const uint32_t elapsed = (uint32_t)(getTick() - start);

    if (elapsed > counters.longest)
        counters.longest = elapsed;

    if (ret == -ENOTCONN)
        counters.noHost++;
    else if (ret == -ETIMEDOUT)
        counters.stalled++;
    else
        counters.sent++;
}

/**
 * Wait up to a second for data from the host.
 *
 * @return true when all of it arrived.
 */
static bool readAll(uint8_t *data, size_t len)
{
    for (int i = 0; (i < 1000) && (len > 0); i++) {
        const ssize_t count = vcom_readBlock(data, len);
        data += count;
        len -= count;
        if (count == 0)
            sleepFor(0, 1);
    }

    return len == 0;
}

static void echo(void)
{
    uint8_t data[UINT8_MAX];
    uint8_t len;

    if (readAll(&len, 1) && readAll(data, len))
        send(data, len);
}

static void stream(void)
{
    uint8_t block[256];

    for (size_t i = 0; i < ARRAY_SIZE(block); i++)
        block[i] = i;

    for (size_t i = 0; i < STREAM_BLOCKS; i++)
        send(block, sizeof(block));
}

static void report(void)
{
    char line[80];

    const int len = snprintf(line, sizeof(line), "%lu %lu %lu %lu\n",
                             (unsigned long)counters.sent,
                             (unsigned long)counters.noHost,
                             (unsigned long)counters.stalled,
                             (unsigned long)counters.longest);
    send(line, len);
}

static void clear(void)
{
    counters.sent = 0;
    counters.noHost = 0;
    counters.stalled = 0;
    counters.longest = 0;
}

static void draw(void)
{
    const color_t white = { 255, 255, 255, 255 };
    point_t line = { 5, 15 };

    gfx_clearScreen();
    gfx_print(line, FONT_SIZE_6PT, TEXT_ALIGN_LEFT, white, "sent: %lu",
              (unsigned long)counters.sent);
    line.y = 27;
    gfx_print(line, FONT_SIZE_6PT, TEXT_ALIGN_LEFT, white, "no host: %lu",
              (unsigned long)counters.noHost);
    line.y = 39;
    gfx_print(line, FONT_SIZE_6PT, TEXT_ALIGN_LEFT, white, "stalled: %lu",
              (unsigned long)counters.stalled);
    line.y = 51;
    gfx_print(line, FONT_SIZE_6PT, TEXT_ALIGN_LEFT, white, "longest: %lu ms",
              (unsigned long)counters.longest);
    gfx_render();
}

int main(void)
{
    long long nextDot = 0;

    // The MD-9600 is always powered: wait for its power button
#ifdef PLATFORM_MD9600
    do {
        sleepFor(1, 0);
    } while (!platform_pwrButtonStatus());
#endif

    platform_init();
    gfx_init();
    display_setBacklightLevel(100);

    while (platform_pwrButtonStatus()) {
        uint8_t command = 0;

        vcom_readBlock(&command, 1);
        switch (command) {
            case 'e':
                echo();
                break;
            case 's':
                stream();
                break;
            case 'c':
                report();
                break;
            case 'z':
                clear();
                break;
            default:
                sleepFor(0, 1);
                break;
        }

        if (getTick() >= nextDot) {
            send(".", 1);
            draw();
            nextDot = getTick() + DOT_PERIOD_MS;
        }
    }

    gfx_terminate();
    platform_terminate();

    return 0;
}
