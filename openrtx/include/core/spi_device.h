/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef SPI_DEVICE_H
#define SPI_DEVICE_H

#include <stddef.h>
#include <stdint.h>
#include <peripherals/gpio.h>
#include <peripherals/spi.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * SPI device descriptor.
 */
struct spiDev {
    const struct spiBus *bus; ///< Pointer to the bus the device is connected to
    const struct gpioPin cs;  ///< Chip select pin, active low
};

/**
 * Instantiate a SPI device.
 *
 * @param name: device name.
 * @param _bus: pointer to the SPI bus descriptor the device is connected to.
 * @param _csPort: pointer to the gpioDev handling the chip select pin.
 * @param _csPin: chip select pin number.
 */
#define SPI_DEVICE_DEFINE(name, _bus, _csPort, _csPin) \
    const struct spiDev name = {                       \
        .bus = _bus,                                   \
        .cs = {                                        \
            .port = _csPort,                           \
            .pin = _csPin,                             \
        },                                             \
    }

/**
 * Initialize a SPI device. The chip select line is configured as output and
 * driven to its inactive (high) level. The bus has to be initialized
 * separately using spiBus_init().
 *
 * @param dev: pointer to device descriptor.
 * @return zero on success, a negative error code otherwise.
 */
int spiDev_init(const struct spiDev *dev);

/**
 * Acquire exclusive ownership on the bus the device is connected to. To be
 * used before calling the "Locked" functions.
 *
 * @param dev: pointer to device descriptor.
 * @return zero on success, a negative error code on failure.
 */
static inline int spiDev_lock(const struct spiDev *dev)
{
    return spiBus_lock(dev->bus);
}

/**
 * Attempt to acquire exclusive ownership on the bus the device is connected to.
 *
 * @param dev: pointer to device descriptor.
 * @return zero on success, a negative error code on failure.
 */
static inline int spiDev_tryLock(const struct spiDev *dev)
{
    return spiBus_tryLock(dev->bus);
}

/**
 * Release exclusive ownership on the bus the device is connected to.
 *
 * @param dev: pointer to device descriptor.
 * @return zero on success, a negative error code on failure.
 */
static inline int spiDev_release(const struct spiDev *dev)
{
    return spiBus_release(dev->bus);
}

/**
 * Assert the chip select line of the device.
 * NOTE: this function does not acquire the lock on the bus.
 *
 * @param dev: pointer to device descriptor.
 */
static inline void spiDev_select(const struct spiDev *dev)
{
    gpioPin_clear(&dev->cs);
}

/**
 * Release the chip select line of the device.
 * NOTE: this function does not release the lock on the bus.
 *
 * @param dev: pointer to device descriptor.
 */
static inline void spiDev_deselect(const struct spiDev *dev)
{
    gpioPin_set(&dev->cs);
}

/**
 * Transfer data to and from the device.
 * Only symmetric transfers (same TX and RX size) are allowed! The bus is locked
 * for the whole duration of the transfer.
 *
 * @param dev: pointer to device descriptor.
 * @param txBuf: pointer to TX buffer, can be NULL.
 * @param rxBuf: pointer to RX buffer, can be NULL.
 * @param size: number of bytes to transfer.
 * @return zero on success, a negative error code otherwise.
 */
int spiDev_transfer(const struct spiDev *dev, const void *txBuf, void *rxBuf,
                    const size_t size);

/**
 * Transfer data to and from the device. Only symmetric transfers (same TX and
 * RX size) are allowed! The caller must hold the lock on the bus.
 *
 * @param dev: pointer to device descriptor.
 * @param txBuf: pointer to TX buffer, can be NULL.
 * @param rxBuf: pointer to RX buffer, can be NULL.
 * @param size: number of bytes to transfer.
 * @return zero on success, a negative error code otherwise.
 */
int spiDev_transferLocked(const struct spiDev *dev, const void *txBuf,
                          void *rxBuf, const size_t size);

/**
 * Write data to the device. The bus is locked for the whole duration of the
 * transfer.
 *
 * @param dev: pointer to device descriptor.
 * @param txBuf: pointer to TX buffer.
 * @param txSize: number of bytes to send.
 * @return zero on success, a negative error code otherwise.
 */
int spiDev_write(const struct spiDev *dev, const void *txBuf,
                 const size_t txSize);

/**
 * Write data to the device. The caller must hold the lock on the bus.
 *
 * @param dev: pointer to device descriptor.
 * @param txBuf: pointer to TX buffer.
 * @param txSize: number of bytes to send.
 * @return zero on success, a negative error code otherwise.
 */
int spiDev_writeLocked(const struct spiDev *dev, const void *txBuf,
                       const size_t txSize);

/**
 * Read data from the device. The bus is locked for the whole duration of the
 * transfer.
 *
 * @param dev: pointer to device descriptor.
 * @param rxBuf: pointer to RX buffer.
 * @param rxSize: number of bytes to receive.
 * @return zero on success, a negative error code otherwise.
 */
int spiDev_read(const struct spiDev *dev, void *rxBuf, const size_t rxSize);

/**
 * Read data from the device. The caller must hold the lock on the bus.
 *
 * @param dev: pointer to device descriptor.
 * @param rxBuf: pointer to RX buffer.
 * @param rxSize: number of bytes to receive.
 * @return zero on success, a negative error code otherwise.
 */
int spiDev_readLocked(const struct spiDev *dev, void *rxBuf,
                      const size_t rxSize);

/**
 * Write data to the device and then read the response, keeping the chip select
 * asserted between the two phases (typical register or command read access).
 * The bus is locked for the whole duration of the transaction.
 *
 * @param dev: pointer to device descriptor.
 * @param txBuf: pointer to TX buffer.
 * @param txSize: number of bytes to send.
 * @param rxBuf: pointer to RX buffer.
 * @param rxSize: number of bytes to receive.
 * @return zero on success, a negative error code otherwise.
 */
int spiDev_writeThenRead(const struct spiDev *dev, const void *txBuf,
                         const size_t txSize, void *rxBuf, const size_t rxSize);

/**
 * Write data to the device and then read the response, keeping the chip select
 * asserted between the two phases. The caller must hold the lock on the bus.
 *
 * @param dev: pointer to device descriptor.
 * @param txBuf: pointer to TX buffer.
 * @param txSize: number of bytes to send.
 * @param rxBuf: pointer to RX buffer.
 * @param rxSize: number of bytes to receive.
 * @return zero on success, a negative error code otherwise.
 */
int spiDev_writeThenReadLocked(const struct spiDev *dev, const void *txBuf,
                               const size_t txSize, void *rxBuf,
                               const size_t rxSize);
#ifdef __cplusplus
}
#endif

#endif /* SPI_DEVICE_H */
