/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <errno.h>
#include <stdbool.h>
#include <zephyr/device.h>
#include <zephyr/drivers/spi.h>
#include "spi_zephyr.h"

int spiZephyr_init(const struct spiBus *bus)
{
    const struct spiZephyrCfg *cfg = (const struct spiZephyrCfg *)bus->priv;
    int ret = spiBus_init(bus);

    if (ret < 0)
        return ret;

    return device_is_ready(cfg->bus) ? 0 : -ENODEV;
}

void spiZephyr_terminate(const struct spiBus *bus)
{
    spiBus_terminate(bus);
}

static int transfer_impl(const struct spiBus *bus, const void *txBuf,
                         void *rxBuf, const size_t size)
{
    const struct spiZephyrCfg *cfg = (const struct spiZephyrCfg *)bus->priv;
    const bool halfDuplex = (cfg->flags & SPI_FLAG_HALF_DUPLEX) != 0;
    const struct spi_config spiCfg = {
        .frequency = cfg->frequency,
        .operation = SPI_OP_MODE_MASTER | SPI_WORD_SET(8)
                   | (halfDuplex ? SPI_HALF_DUPLEX : 0),
    };

    struct spi_buf txSpiBuf = { .buf = (void *)txBuf, .len = size };
    struct spi_buf_set txBufSet = { .buffers = &txSpiBuf, .count = 1 };

    struct spi_buf rxSpiBuf = { .buf = rxBuf, .len = size };
    struct spi_buf_set rxBufSet = { .buffers = &rxSpiBuf, .count = 1 };

    int ret = spi_transceive(cfg->bus, &spiCfg,
                             (txBuf != NULL) ? &txBufSet : NULL,
                             (rxBuf != NULL) ? &rxBufSet : NULL);

    return (ret < 0) ? ret : 0;
}

static int send_impl(const struct spiBus *bus, const void *txBuf,
                     const size_t size)
{
    return transfer_impl(bus, txBuf, NULL, size);
}

static int receive_impl(const struct spiBus *bus, void *rxBuf,
                        const size_t size)
{
    return transfer_impl(bus, NULL, rxBuf, size);
}

const struct spiOps zephyr_spi_ops = {
    .transfer = transfer_impl,
    .send = send_impl,
    .receive = receive_impl,
};
