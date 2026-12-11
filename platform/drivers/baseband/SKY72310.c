/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "interfaces/delays.h"
#include <math.h>
#include "drivers/baseband/SKY72310.h"
#include <errno.h>
#include <stddef.h>

/*
 * The LD output is high when the loop is locked (SKY72310-11 datasheet,
 * Skyworks 203639L, page 9). On the plain SKY72310 it is an open collector
 * that pulses low while out of lock, so a single high sample can fall between
 * two pulses: require LD_STABLE_POLLS high samples in a row, 1ms in total.
 * https://www.skyworksinc.com/-/media/SkyWorks/Documents/Products/1901-2000/SKY72310-11_203639L_discontinued.pdf
 */
#define LD_POLL_INTERVAL_US 100
#define LD_STABLE_POLLS 10

static inline void writeReg(const struct sky73210 *dev, const uint16_t value)
{
    const uint16_t tmp = __builtin_bswap16(value);

    /*
     * NOTE: for some (yet) unknown reason, there must be at least 10us between
     * chip select assertion/deassertion and the SPI transaction. For lower
     * values the PLL seems to go nuts.
     */
    spi_acquire(dev->spi);
    gpioPin_clear(&dev->cs);
    delayUs(10);

    spi_send(dev->spi, &tmp, 2);

    delayUs(10);
    gpioPin_set(&dev->cs);
    spi_release(dev->spi);
}

void SKY73210_init(const struct sky73210 *dev, const uint8_t gain)
{
    gpioPin_setMode(&dev->cs, OUTPUT);
    gpioPin_set(&dev->cs);

    if (dev->ld.port != NULL)
        gpioPin_setMode(&dev->ld, INPUT_PULL_UP);

    writeReg(dev, 0x6000 | (gain & 0x1F)); // Phase detector gain
    writeReg(dev, 0x73D0); // Power down/multiplexer control register
    writeReg(dev, 0x8000); // Modulation control register
    writeReg(dev, 0x9000); // Modulation data register
}

void SKY73210_terminate(const struct sky73210 *dev)
{
    (void)dev;
}

void SKY73210_setFrequency(const struct sky73210 *dev, const uint32_t freq,
                           uint8_t clkDiv)
{
    // Maximum allowable value for reference clock divider is 32
    if (clkDiv > 32)
        clkDiv = 32;

    float clk = ((float)dev->refClk) / ((float)clkDiv);
    float K = ((float)freq) / clk;
    float Ndiv = floorf(K) - 32.0f;
    float Ndnd = roundf(262144.0f * (K - Ndiv - 32.0f));

    /*
     * With PLL in fractional mode, dividend range is [-131017 +131071].
     * When converting from float to uint32_t we have to cast the value to a
     * signed 18-bit one and increment the divider by one if dividend is negative.
     */
    uint32_t dnd = ((uint32_t)Ndnd) & 0x03FFFF;
    if (dnd & 0x20000)
        Ndiv += 1;

    uint16_t dndMsb = dnd >> 8;
    uint16_t dndLsb = dnd & 0x00FF;

    writeReg(dev, (uint16_t)Ndiv);                  // Divider register
    writeReg(dev, 0x2000 | dndLsb);                 // Dividend LSB register
    writeReg(dev, 0x1000 | dndMsb);                 // Dividend MSB register
    writeReg(dev, 0x5000 | ((uint16_t)clkDiv - 1)); // Reference clock divider
}

int SKY73210_waitLock(const struct sky73210 *dev, uint32_t timeoutUs)
{
    uint8_t highs = 0;

    while (true) {
        if (gpioPin_read(&dev->ld))
            highs += 1;
        else
            highs = 0;

        if (highs >= LD_STABLE_POLLS)
            return 0;

        if (timeoutUs == 0)
            return -ETIMEDOUT;

        uint32_t step = timeoutUs;
        if (step > LD_POLL_INTERVAL_US)
            step = LD_POLL_INTERVAL_US;

        delayUs(step);
        timeoutUs -= step;
    }
}
