/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef SPI_ZEPHYR_H
#define SPI_ZEPHYR_H

#include <stdint.h>
#include "peripherals/spi.h"

#ifdef __cplusplus
extern "C" {
#endif

struct device;

/**
 * SPI driver wrapping a Zephyr-native SPI controller device, exposed to the
 * rest of OpenRTX through the generic struct spiBus interface of
 * peripherals/spi.h.
 *
 * Chip select, when toggled directly by the device driver rather than by
 * the bus controller (e.g. for 3-wire, half-duplex devices), must be left
 * unconfigured in the devicetree node ("cs-gpios" property absent): Zephyr's
 * SPI subsystem then skips any built-in CS handling, leaving full control
 * to the caller.
 */
struct spiZephyrCfg {
    const struct device *bus; ///< Zephyr SPI controller device
    const uint32_t frequency; ///< Bus clock frequency, in Hz
    const uint8_t flags;      ///< SPI configuration flags, see enum spiFlags
};

/**
 *  Instantiate a Zephyr-backed SPI bus.
 *
 * @param name: bus name.
 * @param cfg: driver configuration data.
 * @param mutx: pointer to mutex, or NULL.
 */
#define SPI_ZEPHYR_BUS_DEFINE(name, cfg, mutx) \
    extern const struct spiOps zephyr_spi_ops; \
    SPI_BUS_DEFINE(name, &zephyr_spi_ops, &cfg, mutx)

/**
 * Initialise a Zephyr-backed SPI driver, checking that the underlying bus
 * controller is ready.
 *
 * @param bus: SPI bus descriptor.
 * @return zero on success, a negative error code otherwise.
 */
int spiZephyr_init(const struct spiBus *bus);

/**
 * Shut down a Zephyr-backed SPI driver.
 *
 * @param bus: SPI bus descriptor.
 */
void spiZephyr_terminate(const struct spiBus *bus);

#ifdef __cplusplus
}
#endif

#endif /* SPI_ZEPHYR_H */
