/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef MD3X0_DISC_H
#define MD3X0_DISC_H

#include "interfaces/audio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Input stream driver for the FM discriminator of an MD-3x0: the receive
 * baseband, at 24 kHz, from the two inputs the unmodified radio has it on. It
 * samples them through the STM32 ADC driver.
 *
 * The instance is the one of the ADC, to be initialised beforehand. There is no
 * configuration parameter.
 */
extern const struct audioDriver MD3x0_disc_audio_driver;

#ifdef __cplusplus
}
#endif

#endif /* MD3X0_DISC_H */
