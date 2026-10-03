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

#ifndef BK4819_H
#define BK4819_H

#include <stdint.h>
#include <stdbool.h>
#include "peripherals/gpio.h"
#include "peripherals/spi.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Channel bandwidths, see bk4819_setBandwidth(), as values of the REG_43
 * bandwidth mode field. From the REG_43 notes of the UV-K5 custom firmware:
 * https://github.com/egzumer/uv-k5-firmware-custom/blob/7607f0a4bd6203d1f06b70556fc1ce0d7399d6b3/driver/bk4819.c#L598-L601
 */
enum bk4819_bandwidth {
    BK4819_BW_12K5 = 0, ///< 12.5 kHz.
    BK4819_BW_6K25 = 1, ///< 6.25 kHz.
    BK4819_BW_25K = 2,  ///< 25 and 20 kHz.
};

/**
 * BK4819 device data.
 *
 * Register access happens over the chip's 3-wire, SPI-like serial bus
 * (clock and bidirectional data), accessed through the generic struct
 * spiDevice interface of peripherals/spi.h. This makes the driver hardware
 * agnostic: any target can provide its own SPI implementation (e.g. a
 * bitbang driver) as long as it conforms to the spiDevice interface.
 *
 * Chip select is toggled directly by this driver, since the generic SPI
 * transfer function does not manage it.
 */
struct BK4819 {
    const struct spiDevice *spi; ///< SPI bus device
    struct gpioPin scn;          ///< Chip select, active low
};

/**
 * Set the RF TX deviation (REG_40).
 *
 * @param dev: pointer to device data.
 * @param enable: true to enable the deviation tuning.
 * @param tuning: raw tuning value, 0 to 4095 (not Hz).
 */
void bk4819_setTxDeviation(const struct BK4819 *dev, bool enable,
                           uint16_t tuning);

/**
 * Set the RX RF filter bandwidths (REG_43). Doubled in 25 kHz channel mode,
 * see bk4819_setBandwidth().
 *
 * @param dev: pointer to device data.
 * @param bw: bandwidth, 0 to 7 (1.7 to 4.5 kHz).
 * @param weakBw: bandwidth when the signal is weak, 0 to 7.
 */
void bk4819_setRfFilter(const struct BK4819 *dev, uint8_t bw, uint8_t weakBw);

/**
 * Set the TX audio low-pass filter bandwidth (REG_43 AF TX LPF2).
 *
 * @param dev: pointer to device data.
 * @param bw: bandwidth, 0 to 7 (0 = 3 kHz, 1 = 2.5 kHz, see the register
 * list).
 */
void bk4819_setTxAudioFilter(const struct BK4819 *dev, uint8_t bw);

/**
 * Set the bandwidth mode and the RX RF and TX audio filters for a channel
 * bandwidth (REG_43), to the values of the BK4819 vendor firmwares.
 *
 * @param dev: pointer to device data.
 * @param bw: channel bandwidth.
 */
void bk4819_setBandwidth(const struct BK4819 *dev, enum bk4819_bandwidth bw);

/**
 * Set the RX audio gains (REG_48).
 *
 * @param dev: pointer to device data.
 * @param gain1: gain 1, 0 to 3.
 * @param gain2: gain 2, 0 to 63.
 */
void bk4819_setRxAudioGain(const struct BK4819 *dev, uint8_t gain1,
                           uint8_t gain2);

/**
 * Set the microphone sensitivity (REG_7D).
 *
 * @param dev: pointer to device data.
 * @param gain: 0 to 31.
 */
void bk4819_setMicGain(const struct BK4819 *dev, uint8_t gain);

#ifdef __cplusplus
}
#endif

#endif /* BK4819_H */
