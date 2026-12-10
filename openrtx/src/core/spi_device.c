/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <core/spi_device.h>

int spiDev_init(const struct spiDev *dev)
{
    /*
     * Set the output level before enabling the output driver, to avoid
     * glitching the chip select low while changing the pin mode.
     */
    gpioPin_set(&dev->cs);
    return gpioPin_setMode(&dev->cs, OUTPUT);
}

int spiDev_transfer(const struct spiDev *dev, const void *txBuf, void *rxBuf,
                    const size_t size)
{
    int ret = spiDev_lock(dev);
    if (ret != 0)
        return ret;

    ret = spiDev_transferLocked(dev, txBuf, rxBuf, size);
    int rel = spiDev_release(dev);

    return (ret != 0) ? ret : rel;
}

int spiDev_transferLocked(const struct spiDev *dev, const void *txBuf,
                          void *rxBuf, const size_t size)
{
    spiDev_select(dev);
    int ret = spiBus_transfer(dev->bus, txBuf, rxBuf, size);
    spiDev_deselect(dev);

    return ret;
}

int spiDev_write(const struct spiDev *dev, const void *txBuf,
                 const size_t txSize)
{
    int ret = spiDev_lock(dev);
    if (ret != 0)
        return ret;

    ret = spiDev_writeLocked(dev, txBuf, txSize);
    int rel = spiDev_release(dev);

    return (ret != 0) ? ret : rel;
}

int spiDev_writeLocked(const struct spiDev *dev, const void *txBuf,
                       const size_t txSize)
{
    spiDev_select(dev);
    int ret = spiBus_send(dev->bus, txBuf, txSize);
    spiDev_deselect(dev);

    return ret;
}

int spiDev_read(const struct spiDev *dev, void *rxBuf, const size_t rxSize)
{
    int ret = spiDev_lock(dev);
    if (ret != 0)
        return ret;

    ret = spiDev_readLocked(dev, rxBuf, rxSize);
    int rel = spiDev_release(dev);

    return (ret != 0) ? ret : rel;
}

int spiDev_readLocked(const struct spiDev *dev, void *rxBuf,
                      const size_t rxSize)
{
    spiDev_select(dev);
    int ret = spiBus_receive(dev->bus, rxBuf, rxSize);
    spiDev_deselect(dev);

    return ret;
}

int spiDev_writeThenRead(const struct spiDev *dev, const void *txBuf,
                         const size_t txSize, void *rxBuf, const size_t rxSize)
{
    int ret = spiDev_lock(dev);
    if (ret != 0)
        return ret;

    ret = spiDev_writeThenReadLocked(dev, txBuf, txSize, rxBuf, rxSize);
    int rel = spiDev_release(dev);

    return (ret != 0) ? ret : rel;
}

int spiDev_writeThenReadLocked(const struct spiDev *dev, const void *txBuf,
                               const size_t txSize, void *rxBuf,
                               const size_t rxSize)
{
    spiDev_select(dev);

    int ret = spiBus_send(dev->bus, txBuf, txSize);
    if (ret == 0)
        ret = spiBus_receive(dev->bus, rxBuf, rxSize);

    spiDev_deselect(dev);

    return ret;
}
