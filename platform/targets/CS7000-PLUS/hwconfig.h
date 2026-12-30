/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * 
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef HWCONFIG_H
#define HWCONFIG_H

#include "stm32h7xx.h"
#include "pinmap.h"

#ifdef __cplusplus

// Export the HR_C6000 driver only for C++ sources
#include "drivers/baseband/HR_C6000.h"

extern HR_C6000 C6000;

extern "C" {
#endif

enum AdcChannels {
    ADC_VOL_CH = 8,    /* PC5  */
    ADC_VBAT_CH = 3,   /* PA6  */
    ADC_RSSI_CH = 9,   /* PB0  */
    ADC_MIC_CH = 7,    /* PA7  */
    ADC_CTCSS_CH = 14, /* PA2  */
    ADC_VOX_CH = 4,    /* PC4  */
};

extern const struct Adc adc1;
extern const struct spiBusCustom spiSr;
extern const struct spiBusCustom det_spi;
extern const struct spiBusCustom pll_spi;
extern const struct spiBus flash_spi;
extern const struct spiBus c6000_spi;
extern const struct gpioDev extGpio;
extern const struct ak2365a detector;
extern const struct sky73210 pll;
extern const struct gpsDevice gps;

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

/* The HR_C6000 modulates the M17 symbols */
#define CONFIG_M17_CHIP_MODEM

/* Device has a GPS chip */
#define CONFIG_GPS
#define CONFIG_GPS_STM32_USART6
#define CONFIG_NMEA_RBUF_SIZE 128

/* Use extended addressing for external flash memory */
#define CONFIG_W25Qx_EXT_ADDR

/* Device has a vibration motor */
#define CONFIG_VIBRATION

/* Microphone audio input */
#define CONFIG_MIC_GAIN 45
#define CONFIG_MIC_OVERSAMPLE 6

/* M17 decoded voice gain, so M17 plays as loud as FM */
#define CONFIG_M17_DECODE_GAIN 2

#ifdef __cplusplus
}
#endif

/* Message inbox and M17 SMS. */
#define CONFIG_MESSAGES
#define CONFIG_MESSAGES_MAX_ENTRIES 64
#define CONFIG_MESSAGES_POOL_BYTES 6400
#define CONFIG_M17_SMS

#endif /* HWCONFIG_H */
