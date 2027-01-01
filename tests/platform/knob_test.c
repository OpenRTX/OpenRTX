/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stm32f4xx.h"
#include "hwconfig.h"
#include "peripherals/gpio.h"
#include "core/graphics.h"
#include "drivers/usb_vcom.h"
#include "interfaces/platform.h"
#include "interfaces/display.h"
#include "interfaces/keyboard.h"
#include "interfaces/delays.h"

/*
 * Channel knob logger.
 *
 * The UI is not running. The two encoder pins are sampled in a tight loop and
 * every change is logged with the value of the CPU cycle counter, together
 * with the ticks of the channel selector decoder and the ENTER key, which is
 * used to mark the moments where the knob rests in a detent. Records are kept
 * in RAM and sent over the USB virtual serial port when the knob is still, so
 * nothing is sent (and nothing blocks) while the knob is being moved.
 *
 * Protocol on the serial port. The host sends a single character:
 *   'S' start logging (clears the log), 'X' stop logging.
 * The radio answers with frames: 0xA5 0x5A, the number of records as a 16 bit
 * little endian integer, then the records. Each record is 12 bytes:
 *   uint32 cycles, uint8 type, int8 a, uint8 b, uint8 c, uint32 x
 * Record types:
 *   'H' start of log: a = pin state, b = decoder position, x = tick in ms
 *   'E' pin change:   a = new pin state (B << 1 | A)
 *   'T' decoder tick: a = +1 clockwise or -1, b = decoder position
 *   'K' ENTER key:    a = 1 pressed, 0 released
 *   'Y' heartbeat:    x = tick in ms, to calibrate the cycle counter
 *   'O' overflow:     x = number of records dropped
 * A padding byte of zero may follow a frame.
 */

#define LOG_RECORDS 3072
#define FRAME_RECORDS 40
#define IDLE_FLUSH_MS 200
#define KEY_SCAN_MS 5
#define HEARTBEAT_MS 1000

struct logRecord {
    uint32_t cycles;
    uint8_t type;
    int8_t a;
    uint8_t b;
    uint8_t c;
    uint32_t x;
} __attribute__((packed));

static struct logRecord *logBuf;
static size_t logCount;
static uint32_t dropped;
static bool streaming;

static void logAdd(uint8_t type, int8_t a, uint8_t b, uint32_t x)
{
    if (!streaming)
        return;

    if (logCount >= LOG_RECORDS) {
        dropped++;
        return;
    }

    struct logRecord *rec = &logBuf[logCount++];
    rec->cycles = DWT->CYCCNT;
    rec->type = type;
    rec->a = a;
    rec->b = b;
    rec->c = 0;
    rec->x = x;
}

static void flushLog(void)
{
    static uint8_t frame[4 + (FRAME_RECORDS * sizeof(struct logRecord)) + 1];

    if (dropped > 0) {
        if (logCount >= LOG_RECORDS)
            logCount = LOG_RECORDS - 1;

        struct logRecord *rec = &logBuf[logCount++];
        rec->cycles = DWT->CYCCNT;
        rec->type = 'O';
        rec->a = 0;
        rec->b = 0;
        rec->c = 0;
        rec->x = dropped;
        dropped = 0;
    }

    size_t sent = 0;
    while (sent < logCount) {
        size_t cnt = logCount - sent;
        if (cnt > FRAME_RECORDS)
            cnt = FRAME_RECORDS;

        size_t len = 4 + (cnt * sizeof(struct logRecord));
        frame[0] = 0xA5;
        frame[1] = 0x5A;
        frame[2] = cnt & 0xFF;
        frame[3] = cnt >> 8;
        memcpy(&frame[4], &logBuf[sent], cnt * sizeof(struct logRecord));

        /* A transfer that is a multiple of the packet size needs a padding */
        if ((len % 64) == 0)
            frame[len++] = 0;

        if (vcom_writeBlock(frame, len) < 0) {
            streaming = false;
            break;
        }

        sent += cnt;
    }

    logCount = 0;
}

static uint8_t rawState()
{
    return (gpio_readPin(CH_SELECTOR_1) << 1) | gpio_readPin(CH_SELECTOR_0);
}

static void showStatus(const char *line1, const char *line2)
{
    color_t white = { 255, 255, 255, 255 };
    color_t green = { 0, 255, 0, 255 };
    point_t origin = { 4, 12 };

    gfx_clearScreen();
    gfx_print(origin, FONT_SIZE_6PT, TEXT_ALIGN_LEFT, green, "Knob logger");

    origin.y += 18;
    gfx_print(origin, FONT_SIZE_6PT, TEXT_ALIGN_LEFT, white, "%s", line1);

    origin.y += 14;
    gfx_print(origin, FONT_SIZE_6PT, TEXT_ALIGN_LEFT, white, "%s", line2);

    origin.y += 24;
    gfx_print(origin, FONT_SIZE_6PT, TEXT_ALIGN_LEFT, green,
              "ENTER = knob is in a");
    origin.y += 12;
    gfx_print(origin, FONT_SIZE_6PT, TEXT_ALIGN_LEFT, green, "detent (seat)");
    origin.y += 12;
    gfx_print(origin, FONT_SIZE_6PT, TEXT_ALIGN_LEFT, green,
              "ENTER x3 fast = end");
    gfx_render();
}

int main(void)
{
    platform_init();
    gfx_init();
    kbd_init();

    /* Free running CPU cycle counter, 168 MHz */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    display_setBacklightLevel(255);

    logBuf = malloc(LOG_RECORDS * sizeof(struct logRecord));
    if (logBuf == NULL) {
        showStatus("Out of memory", "");
        while (1)
            ;
    }

    showStatus("Waiting for the host", "(send S on the USB port)");

    uint8_t lastState = rawState();
    int8_t lastPos = platform_getChSelector();
    bool enterWasDown = false;
    long long lastEvent = 0;
    long long lastKeyScan = 0;
    long long lastHeartbeat = 0;
    long long lastCmdScan = 0;

    while (1) {
        uint8_t state = rawState();
        if (state != lastState) {
            logAdd('E', state, 0, 0);
            lastState = state;
            lastEvent = getTick();
        }

        int8_t pos = platform_getChSelector();
        if (pos != lastPos) {
            int8_t diff = pos - lastPos;
            logAdd('T', (diff > 0) ? 1 : -1, (uint8_t)pos, 0);
            lastPos = pos;
            lastEvent = getTick();
        }

        long long now = getTick();

        if ((now - lastKeyScan) >= KEY_SCAN_MS) {
            lastKeyScan = now;
            bool enterDown = (kbd_getKeys() & KEY_ENTER) != 0;
            if (enterDown != enterWasDown) {
                logAdd('K', enterDown ? 1 : 0, 0, 0);
                enterWasDown = enterDown;
                lastEvent = now;
            }
        }

        if ((now - lastCmdScan) >= 10) {
            lastCmdScan = now;
            uint8_t cmd;
            while (vcom_readBlock(&cmd, 1) == 1) {
                if (cmd == 'S') {
                    streaming = false;
                    logCount = 0;
                    dropped = 0;
                    streaming = true;
                    logAdd('H', rawState(), (uint8_t)platform_getChSelector(),
                           (uint32_t)now);
                    lastHeartbeat = now;
                    lastEvent = now;
                    showStatus("LOGGING", "move the knob");
                } else if ((cmd == 'X') && streaming) {
                    flushLog();
                    streaming = false;
                    showStatus("Stopped", "(send S to restart)");
                }
            }
        }

        if (streaming && ((now - lastHeartbeat) >= HEARTBEAT_MS)) {
            lastHeartbeat = now;
            logAdd('Y', 0, 0, (uint32_t)now);
        }

        if (streaming && (logCount > 0)
            && (((now - lastEvent) >= IDLE_FLUSH_MS)
                || (logCount >= (LOG_RECORDS * 9 / 10)))) {
            flushLog();
            lastEvent = now;
        }
    }

    return 0;
}
