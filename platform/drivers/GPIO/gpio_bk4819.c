/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "drivers/GPIO/gpio_bk4819.h"
#include "drivers/baseband/BK4819_priv.h"
#include <assert.h>
#include <errno.h>

/**
 * Set the mode of a BK4819 GPIO pin.
 *
 * @param dev: GPIO device.
 * @param pin: pin number, 0 to BK4819_GPIO_COUNT - 1.
 * @param mode: pin mode.
 * @return 0 on success, -EINVAL for an invalid pin, -ENOTSUP for an
 * unsupported mode.
 */
static int gpio_bk4819_mode(const struct gpioDev *dev, const uint8_t pin,
                            const uint16_t mode)
{
    if (pin >= BK4819_GPIO_COUNT)
        return -EINVAL;

    const struct BK4819 *bk4819 = dev->priv;
    const uint16_t direction = BK4819_REG33_DIRECTION_PIN0 >> pin;
    const uint16_t output = BK4819_REG33_OUTPUT_PIN0 >> pin;

    switch (mode) {
        case INPUT:
            // Keep the output latch
            bk4819_maskSetRegister(bk4819, 0x33, direction, direction);
            return 0;

        case OUTPUT:
            bk4819_maskSetRegister(bk4819, 0x33, direction | output, 0);
            return 0;

        default:
            return -ENOTSUP;
    }
}

/**
 * Drive a BK4819 GPIO pin high.
 *
 * @param dev: GPIO device.
 * @param pin: pin number, 0 to BK4819_GPIO_COUNT - 1.
 */
static void gpio_bk4819_set(const struct gpioDev *dev, const uint8_t pin)
{
    assert(pin < BK4819_GPIO_COUNT);
    const uint16_t output = BK4819_REG33_OUTPUT_PIN0 >> pin;

    bk4819_maskSetRegister(dev->priv, 0x33, output, output);
}

/**
 * Drive a BK4819 GPIO pin low.
 *
 * @param dev: GPIO device.
 * @param pin: pin number, 0 to BK4819_GPIO_COUNT - 1.
 */
static void gpio_bk4819_clear(const struct gpioDev *dev, const uint8_t pin)
{
    assert(pin < BK4819_GPIO_COUNT);
    const uint16_t output = BK4819_REG33_OUTPUT_PIN0 >> pin;

    bk4819_maskSetRegister(dev->priv, 0x33, output, 0);
}

/**
 * Read a BK4819 GPIO pin.
 *
 * @param dev: GPIO device.
 * @param pin: pin number, 0 to BK4819_GPIO_COUNT - 1.
 * @return true when the pin is high.
 */
static bool gpio_bk4819_read(const struct gpioDev *dev, const uint8_t pin)
{
    assert(pin < BK4819_GPIO_COUNT);
    const uint16_t input = BK4819_REG0A_INPUT_PIN0 >> pin;

    return (bk4819_readReg(dev->priv, 0x0A) & input) != 0;
}

const struct gpioApi gpioBK4819_ops = {
    .mode = &gpio_bk4819_mode,
    .set = &gpio_bk4819_set,
    .clear = &gpio_bk4819_clear,
    .read = &gpio_bk4819_read,
};
