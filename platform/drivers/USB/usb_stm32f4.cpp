/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * 
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <cerrno>
#include "peripherals/gpio.h"
#include "stm32f4xx.h"
#include "pinmap.h"
#include "tusb.h"
#include "usb.h"

/*
 * STM32F405 OTG FS controller (on PA11 and PA12) for TinyUSB's DWC2 driver.
 * Register references are to RM0090, "STM32F405/415, STM32F407/417,
 * STM32F427/437 and STM32F429/439 advanced Arm-based 32-bit MCUs":
 * https://www.st.com/resource/en/reference_manual/rm0090-stm32f405415-stm32f407417-stm32f427437-and-stm32f429439-advanced-armbased-32bit-mcus-stmicroelectronics.pdf
 */

/**
 * Alternate function of PA11 and PA12 for OTG_FS, from the alternate
 * function table of DS8626, the STM32F405 datasheet.
 */
#define OTG_FS_AF 10

/**
 * Interrupt priority: Miosix runs without interrupt nesting, and 14 is near
 * the lowest, as for the other peripherals.
 */
#define OTG_FS_IRQ_PRIORITY 14

int usb_init()
{
    gpio_setMode(USB_DN, ALTERNATE | ALTERNATE_FUNC(OTG_FS_AF));
    gpio_setMode(USB_DP, ALTERNATE | ALTERNATE_FUNC(OTG_FS_AF));
    gpio_setOutputSpeed(USB_DN, HIGH);
    gpio_setOutputSpeed(USB_DP, HIGH);

    // Clock the controller, already fed with 48 MHz by the main PLL, and
    // reset it, clearing what the bootloader left
    RCC->AHB2ENR |= RCC_AHB2ENR_OTGFSEN;
    __DSB();
    RCC->AHB2RSTR |= RCC_AHB2RSTR_OTGFSRST;
    __DSB();
    RCC->AHB2RSTR &= ~RCC_AHB2RSTR_OTGFSRST;
    __DSB();

    // No VBUS sensing (OTG_FS_GCCFG NOVBUSSENS), so the PHY treats VBUS as
    // present: the radios use PA9, the sense pin, for other functions.
    // TinyUSB enables the interrupt itself once its state is set up.
    USB_OTG_FS->GCCFG |= USB_OTG_GCCFG_NOVBUSSENS;
    NVIC_SetPriority(OTG_FS_IRQn, OTG_FS_IRQ_PRIORITY);

    return tusb_init() ? 0 : -EIO;
}

void usb_getUniqueId(uint32_t id[USB_UNIQUE_ID_WORDS])
{
    // RM0090, "Unique device ID register (96 bits)"
    const uint32_t *uid = reinterpret_cast<const uint32_t *>(UID_BASE);

    id[0] = uid[2];
    id[1] = uid[1];
    id[2] = uid[0];
}
