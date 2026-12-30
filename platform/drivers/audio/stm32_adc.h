/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 * 
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef STM32_ADC_H
#define STM32_ADC_H

#include <stdbool.h>
#include <stdint.h>
#include "interfaces/audio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Driver for STM32F4xx ADC peripheral used as audio input stream device.
 * Output data format is signed 16-bit, hardware outputs positive-only 12-bit
 * samples.
 *
 * This driver has three instances:
 *
 * - instance 0: ADC1
 * - instance 1: ADC2
 * - instance 2: ADC3
 *
 * The configuration parameter for each instance is the ADC input number or, on
 * STM32F4 only, a pair of them made with STM32_ADC_PAIR(). With a pair every
 * sampling period converts the two inputs in a row, and the buffer holds their
 * samples in turn, first input first: it has to be twice as long.
 */


enum Stm32AdcInstance
{
    STM32_ADC_ADC1 = 0,
    STM32_ADC_ADC2,
    STM32_ADC_ADC3,
};


// As in the ADC's SQR3 register, with a mark in one of its reserved bits
#define STM32_ADC_PAIR_FLAG (1UL << 31)
#define STM32_ADC_PAIR(first, second) \
    ((const void *) (STM32_ADC_PAIR_FLAG | ((second) << 5) | (first)))


extern const struct audioDriver stm32_adc_audio_driver;


/**
 * Initialize the driver and the peripherals.
 */
void stm32adc_init(const uint8_t instance);

/**
 * Shutdown the driver and the peripherals.
 */
void stm32adc_terminate();

#ifdef __cplusplus
}
#endif

#endif /* STM32_DAC_H */
