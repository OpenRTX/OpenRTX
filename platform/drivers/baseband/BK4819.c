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

/*
 * REG_43 filters by enum bk4819_bandwidth. 12.5 and 25 kHz are the 0x4048
 * and 0x3028 of the stock C62 firmware and of the UV-K5 firmware:
 * https://github.com/DualTachyon/uv-k5-firmware/blob/6f8afac8864e0349ecf8b10f91ce8f69273013db/driver/bk4819.c#L292-L299
 * 6.25 kHz is the UV-K5 custom firmware's:
 * https://github.com/egzumer/uv-k5-firmware-custom/blob/7607f0a4bd6203d1f06b70556fc1ce0d7399d6b3/driver/bk4819.c#L647-L660
 */
struct bandwidthFilter {
    uint8_t rfBw;     ///< RX RF filter bandwidth.
    uint8_t rfBwWeak; ///< RX RF filter bandwidth on weak signals.
    uint8_t txLpf2Bw; ///< TX audio LPF2 bandwidth.
};

static const struct bandwidthFilter bandwidthFilters[] = {
    [BK4819_BW_12K5] = { .rfBw = 4, .rfBwWeak = 0, .txLpf2Bw = 1, },
    [BK4819_BW_6K25] = { .rfBw = 3, .rfBwWeak = 3, .txLpf2Bw = 1, },
    [BK4819_BW_25K] = { .rfBw = 3, .rfBwWeak = 0, .txLpf2Bw = 0, },
};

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

void bk4819_setTxDeviation(const struct BK4819 *dev, bool enable,
                           uint16_t tuning)
{
    const uint16_t mask = BK4819_REG40_TX_DEVIATION_ENABLE
                        | BK4819_REG40_TX_DEVIATION_MASK;
    uint16_t value = BK4819_REG40_TX_DEVIATION(tuning);

    if (enable)
        value |= BK4819_REG40_TX_DEVIATION_ENABLE;

    bk4819_maskSetRegister(dev, 0x40, mask, value);
}

void bk4819_setRfFilter(const struct BK4819 *dev, uint8_t bw, uint8_t weakBw)
{
    const uint16_t mask = BK4819_REG43_RF_BW_MASK
                        | BK4819_REG43_RF_BW_WEAK_MASK;
    const uint16_t value = BK4819_REG43_RF_BW(bw)
                         | BK4819_REG43_RF_BW_WEAK(weakBw);

    bk4819_maskSetRegister(dev, 0x43, mask, value);
}

void bk4819_setTxAudioFilter(const struct BK4819 *dev, uint8_t bw)
{
    bk4819_maskSetRegister(dev, 0x43, BK4819_REG43_AF_TX_LPF2_BW_MASK,
                           BK4819_REG43_AF_TX_LPF2_BW(bw));
}

void bk4819_setBandwidth(const struct BK4819 *dev, enum bk4819_bandwidth bw)
{
    const struct bandwidthFilter *filters = &bandwidthFilters[bw];
    const uint16_t mask = BK4819_REG43_RF_BW_MASK | BK4819_REG43_RF_BW_WEAK_MASK
                        | BK4819_REG43_AF_TX_LPF2_BW_MASK
                        | BK4819_REG43_BW_MODE_MASK | BK4819_REG43_UNDOC3;
    const uint16_t value = BK4819_REG43_RF_BW(filters->rfBw)
                         | BK4819_REG43_RF_BW_WEAK(filters->rfBwWeak)
                         | BK4819_REG43_AF_TX_LPF2_BW(filters->txLpf2Bw)
                         | BK4819_REG43_BW_MODE(bw) | BK4819_REG43_UNDOC3;

    bk4819_maskSetRegister(dev, 0x43, mask, value);
}

void bk4819_setRxAudioGain(const struct BK4819 *dev, uint8_t gain1,
                           uint8_t gain2)
{
    const uint16_t mask = BK4819_REG48_AF_RX_GAIN1_MASK
                        | BK4819_REG48_AF_RX_GAIN2_MASK;
    const uint16_t value = BK4819_REG48_AF_RX_GAIN1(gain1)
                         | BK4819_REG48_AF_RX_GAIN2(gain2);

    bk4819_maskSetRegister(dev, 0x48, mask, value);
}

void bk4819_setMicGain(const struct BK4819 *dev, uint8_t gain)
{
    bk4819_maskSetRegister(dev, 0x7D, BK4819_REG7D_MIC_GAIN_MASK,
                           BK4819_REG7D_MIC_GAIN(gain));
}
