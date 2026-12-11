/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef GPIO_BK4819_H
#define GPIO_BK4819_H

#include "drivers/baseband/BK4819.h"
#include "peripherals/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Number of BK4819 GPIO pins, GPIO0 to GPIO6.
 */
#define BK4819_GPIO_COUNT 7

/**
 * Instantiate a BK4819 GPIO device.
 *
 * Pins are numbered 0 through BK4819_GPIO_COUNT - 1. Supported modes are
 * INPUT and OUTPUT; an output starts low, and INPUT keeps the output latch.
 * Read samples the pin through REG_0A. Other modes return -ENOTSUP, invalid
 * pins passed to setMode -EINVAL; set, clear and read require a valid pin
 * number.
 *
 * @param name: GPIO device name.
 * @param bk4819Dev: BK4819 device instance, not a pointer.
 */
#define GPIO_BK4819_DEVICE_DEFINE(name, bk4819Dev) \
    extern const struct gpioApi gpioBK4819_ops;    \
    const struct gpioDev name = {                  \
        .api = &gpioBK4819_ops,                    \
        .priv = &bk4819Dev,                        \
    };

#ifdef __cplusplus
}
#endif

#endif /* GPIO_BK4819_H */
