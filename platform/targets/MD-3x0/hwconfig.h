/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * 
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef HWCONFIG_H
#define HWCONFIG_H

#include "stm32f4xx.h"
#include "pinmap.h"

#ifdef __cplusplus

// Export the HR_C5000 driver only for C++ sources
#include "drivers/baseband/HR_C5000.h"

extern HR_C5000 C5000;

extern "C" {
#endif

enum adcChannel {
    ADC_VOL_CH = 0,
    ADC_VBAT_CH = 1,
    ADC_VOX_CH = 3,
    ADC_RSSI_CH = 8
};

extern const struct gpsDevice gps;
extern const struct spiBus nvm_spi;
extern const struct spiBusCustom pll_spi;
extern const struct spiBusCustom c5000_spi;
extern const struct sky73210 pll;
extern const struct Adc adc1;

/* Device has a working real time clock */
#define CONFIG_RTC

/* Device supports an optional GPS chip */
#define CONFIG_GPS
#define CONFIG_GPS_STM32_USART3
#define CONFIG_NMEA_RBUF_SIZE 128

/* Device has a channel selection knob */
#define CONFIG_KNOB_ABSOLUTE

/* Screen dimensions */
#define CONFIG_SCREEN_WIDTH 160
#define CONFIG_SCREEN_HEIGHT 128

/* Screen pixel format */
#define CONFIG_PIX_FMT_RGB565

/* Screen has adjustable brightness */
#define CONFIG_SCREEN_BRIGHTNESS

/* Battery type */
#define CONFIG_BAT_LIION
#define CONFIG_BAT_NCELLS 2

/* Device supports M17 mode */
#define CONFIG_M17

/* The HR_C5000 modulates the M17 symbols */
#define CONFIG_M17_CHIP_MODEM

/*
 * For a radio with the RF to MCU hardware mod uncomment this directive.
 *
 * WARNING: without it a radio with that mod does not receive M17, and with it
 * a radio without the mod does not.
 */
//#define CONFIG_M17_RX_MOD

/* M17 decoded voice gain, as M17 audio is quite low on this radio */
#define CONFIG_M17_DECODE_GAIN 2

#ifdef __cplusplus
}
#endif

/* Message inbox and M17 SMS. */
#define CONFIG_MESSAGES
#define CONFIG_M17_SMS

#endif /* HWCONFIG_H */
