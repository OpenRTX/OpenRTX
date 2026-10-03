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
