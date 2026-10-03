/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * SPDX-FileCopyrightText: Copyright 2024 Jamiexu (Jamie793)
 * SPDX-FileCopyrightText: Copyright 2024 Andrej (Tunas1337)
 *
 * SPDX-License-Identifier: GPL-3.0-or-later AND MIT
 *
 * Based on Jamie793's MIT-licensed BK4819 driver for the Talkpod A36Plus,
 * https://github.com/Jamie793/A36Plus_Radio, as extended by Andrej in
 * https://github.com/OpenRTX/OpenRTX/pull/278.
 */

#include "drivers/baseband/BK4819_priv.h"
#include "interfaces/delays.h"

/**
 * Read a register. The caller holds the SPI bus.
 *
 * @param dev: BK4819 device.
 * @param reg: register address.
 * @return register value.
 */
static uint16_t readReg(const struct BK4819 *dev, uint8_t reg)
{
    const uint8_t cmd = reg | BK4819_REG_READ;
    uint8_t rx[2];

    gpioPin_clear(&dev->scn);
    delayUs(1);

    spiBus_send(dev->spi, &cmd, 1);
    spiBus_receive(dev->spi, rx, sizeof(rx));

    delayUs(1);
    gpioPin_set(&dev->scn);

    return ((uint16_t)rx[0] << 8) | rx[1];
}

/**
 * Write a register. The caller holds the SPI bus.
 *
 * @param dev: BK4819 device.
 * @param reg: register address.
 * @param data: register value.
 */
static void writeReg(const struct BK4819 *dev, uint8_t reg, uint16_t data)
{
    const uint8_t cmd = reg | BK4819_REG_WRITE;
    const uint8_t tx[2] = {
        (data >> 8) & 0xFF,
        data & 0xFF,
    };

    gpioPin_clear(&dev->scn);
    delayUs(1);

    spiBus_send(dev->spi, &cmd, 1);
    spiBus_send(dev->spi, tx, sizeof(tx));

    delayUs(1);
    gpioPin_set(&dev->scn);
}

uint16_t bk4819_readReg(const struct BK4819 *dev, uint8_t reg)
{
    spiBus_lock(dev->spi);
    uint16_t value = readReg(dev, reg);
    spiBus_release(dev->spi);

    return value;
}

void bk4819_writeReg(const struct BK4819 *dev, uint8_t reg, uint16_t data)
{
    spiBus_lock(dev->spi);
    writeReg(dev, reg, data);
    spiBus_release(dev->spi);
}

void bk4819_maskSetRegister(const struct BK4819 *dev, uint8_t reg,
                            uint16_t mask, uint16_t value)
{
    // The bus is held across the read and the write, so that another thread
    // can't change the register in between
    spiBus_lock(dev->spi);
    uint16_t current = readReg(dev, reg);
    writeReg(dev, reg, (current & ~mask) | (value & mask));
    spiBus_release(dev->spi);
}
