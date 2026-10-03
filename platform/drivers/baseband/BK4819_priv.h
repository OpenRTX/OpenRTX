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

#ifndef BK4819_PRIV_H
#define BK4819_PRIV_H

#include "drivers/baseband/BK4819.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Register access and fields, for the BK4819 driver: radio code uses the
 * named setters of BK4819.h.
 *
 * Register fields used by the BK4819 driver. From the BK4819 (V3) register
 * list and application note:
 * https://github.com/amnemonic/Quansheng_UV-K5_Firmware/tree/main/hardware
 * and the UV-K5 firmware's register header:
 * https://github.com/DualTachyon/uv-k5-firmware/blob/6f8afac8864e0349ecf8b10f91ce8f69273013db/driver/bk4819-regs.h
 */

#ifndef BIT
#define BIT(n) (1U << (n))
#endif

/* Serial bus command */
enum {
    BK4819_REG_READ = BIT(7),
    BK4819_REG_WRITE = 0,
};

/* REG_40: TX deviation */
enum {
    BK4819_REG40_TX_DEVIATION_ENABLE = BIT(12),
    BK4819_REG40_TX_DEVIATION_MASK = 0x0fff,
};

#define BK4819_REG40_TX_DEVIATION(x) ((x) & BK4819_REG40_TX_DEVIATION_MASK)

/* REG_43: RF and AF TX filters, bandwidth mode */
enum {
    BK4819_REG43_RF_BW_MASK = 0x7000,
    BK4819_REG43_RF_BW_WEAK_MASK = 0x0e00,
    BK4819_REG43_AF_TX_LPF2_BW_MASK = 0x01c0,
    BK4819_REG43_BW_MODE_MASK = 0x0030,
    BK4819_REG43_UNDOC3 = BIT(3),
};

#define BK4819_REG43_RF_BW(x) (((x) << 12) & BK4819_REG43_RF_BW_MASK)
#define BK4819_REG43_RF_BW_WEAK(x) (((x) << 9) & BK4819_REG43_RF_BW_WEAK_MASK)
#define BK4819_REG43_AF_TX_LPF2_BW(x) \
    (((x) << 6) & BK4819_REG43_AF_TX_LPF2_BW_MASK)
#define BK4819_REG43_BW_MODE(x) (((x) << 4) & BK4819_REG43_BW_MODE_MASK)

/* REG_48: AF RX gains */
enum {
    BK4819_REG48_AF_RX_GAIN1_MASK = 0x0c00,
    BK4819_REG48_AF_RX_GAIN2_MASK = 0x03f0,
    /*
     * AF DAC gain, as named by the UV-K5 custom firmware:
     * https://github.com/egzumer/uv-k5-firmware-custom/blob/7607f0a4bd6203d1f06b70556fc1ce0d7399d6b3/driver/bk4819-regs.h#L32
     */
    BK4819_REG48_AF_DAC_GAIN_MASK = 0x000f,
    /*
     * Bits 15 to 12, one undocumented field at 11, as the A36Plus init
     * sequence and the UV-K5 custom firmware set it:
     * https://github.com/egzumer/uv-k5-firmware-custom/blob/7607f0a4bd6203d1f06b70556fc1ce0d7399d6b3/driver/bk4819.c#L70-L92
     */
    BK4819_REG48_UNDOC = 0xb000,
};

#define BK4819_REG48_AF_RX_GAIN1(x) \
    (((x) << 10) & BK4819_REG48_AF_RX_GAIN1_MASK)
#define BK4819_REG48_AF_RX_GAIN2(x) (((x) << 4) & BK4819_REG48_AF_RX_GAIN2_MASK)
#define BK4819_REG48_AF_DAC_GAIN(x) ((x) & BK4819_REG48_AF_DAC_GAIN_MASK)

/* REG_7D: microphone sensitivity */
enum {
    BK4819_REG7D_MIC_GAIN_MASK = 0x001f,
    /*
     * Bits 15 to 13, 11, 8 and 6, undocumented: the value the A36Plus init
     * sequence and the UV-K5 custom firmware write with the mic gain at 0:
     * https://github.com/egzumer/uv-k5-firmware-custom/blob/7607f0a4bd6203d1f06b70556fc1ce0d7399d6b3/driver/bk4819.c#L68
     */
    BK4819_REG7D_UNDOC = 0xe940,
};

#define BK4819_REG7D_MIC_GAIN(x) ((x) & BK4819_REG7D_MIC_GAIN_MASK)

/**
 * Read a register.
 *
 * @param dev: pointer to device data.
 * @param reg: register address.
 * @return register value.
 */
uint16_t bk4819_readReg(const struct BK4819 *dev, uint8_t reg);

/**
 * Write a register.
 *
 * @param dev: pointer to device data.
 * @param reg: register address.
 * @param data: register value.
 */
void bk4819_writeReg(const struct BK4819 *dev, uint8_t reg, uint16_t data);

/**
 * Write the bits of a register selected by a mask, holding the bus across
 * the read and the write.
 *
 * @param dev: pointer to device data.
 * @param reg: register address.
 * @param mask: bits to write.
 * @param value: new value of those bits.
 */
void bk4819_maskSetRegister(const struct BK4819 *dev, uint8_t reg,
                            uint16_t mask, uint16_t value);

#ifdef __cplusplus
}
#endif

#endif /* BK4819_PRIV_H */
