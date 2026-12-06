/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <interfaces/nvmem.h>
#include <interfaces/delays.h>
#include "core/nvmem_device.h"
#include "core/nvmem_access.h"
#include "core/settings.h"
#include "core/vfo.h"
#include <peripherals/gpio.h>
#include <hwconfig.h>
#include "drivers/SPI/spi_bitbang.h"
#include <string.h>
#include <wchar.h>
#include "core/utils.h"
#include "core/crc.h"
#include "drivers/NVM/W25Qx.h"
#include "drivers/NVM/eeep.h"

static const struct W25QxCfg cfg = {
    .spi = (struct spiDevice *)&flash_spi,
    .cs = { EFLASH_CS },
};

W25Qx_DEVICE_DEFINE(eflash, cfg);
EEEP_DEVICE_DEFINE(eeepDev1)
EEEP_DEVICE_DEFINE(eeepDev2)

static const struct nvmPartition eFlashPartitions[] = {
    NVM_PART_DEFINE(0x000000, 0x002000), // 1: Calibration data, 8 KiB
    NVM_PART_DEFINE(0x004000, 0x018000), // 2: Channels, 96 KiB
    NVM_PART_DEFINE(0x01C000, 0x040000), // 3: Zones, 256 KiB
    NVM_PART_DEFINE(0x05C000, 0xF9F000), // 4: Remaining space, TODO
    NVM_PART_DEFINE(0xFFB000, 12288),    // 5: EEEP device 1
    NVM_PART_DEFINE(0xFFE000, 8192),     // 6: EEEP device 2
};

static const struct nvmPartition eeepDev1Partitions[] = {
    NVM_PART_DEFINE(0x0000, 4096), // 1: VFO
    NVM_PART_DEFINE(0x1000, 4096), // 2: Settings part A
};

static const struct nvmDescriptor extMem[] = {
    {
        .name = "External flash",
        .dev = &eflash,
        .baseAddr = 0x00000000,
        .size = 0x1000000, // 16 MB, 128 Mbit
        .nbPart = ARRAY_SIZE(eFlashPartitions),
        .partitions = eFlashPartitions,
    },
    {
        .name = "Emulated EEPROM 1",
        .dev = &eeepDev1,
        .baseAddr = 0x0000,
        .size = 0xFFFF,
        .nbPart = ARRAY_SIZE(eeepDev1Partitions),
        .partitions = eeepDev1Partitions,
    },
    {
        .name = "Emulated EEPROM 2",
        .dev = &eeepDev2,
        .baseAddr = 0x0000,
        .size = 0xFFFF,
        .nbPart = 0,
        .partitions = NULL,
    },
};

const struct nvmTable nvmTab = {
    .areas = extMem,
    .nbAreas = ARRAY_SIZE(extMem),
};

void nvm_init()
{
    spiBitbang_init(&flash_spi);
    W25Qx_init(&eflash);
    eeep_init(&eeepDev1, 0, 5); // Device 0, partition 5
    eeep_init(&eeepDev2, 0, 6); // Device 0, partition 6

    /*
     * Settings: device 1, partition 2 and device 2
     * VFO: device 1, partition 1
     */
    settings_init(1, 2, 2, NVM_PART_WHOLE_DEVICE);
    vfo_init(1, 1);
}

void nvm_terminate()
{
    W25Qx_terminate(&eflash);
    spiBitbang_terminate(&flash_spi);
}

void nvm_readCalibData(void *buf)
{
    (void)buf;
}

void nvm_readHwInfo(hwInfo_t *info)
{
    (void)info;
}

int nvm_readVfoChannelData(channel_t *channel)
{
    (void)channel;

    return -1;
}

int nvm_readSettings(settings_t *settings)
{
    (void)settings;

    return -1;
}

int nvm_writeSettings(const settings_t *settings)
{
    (void)settings;

    return -1;
}

int nvm_writeSettingsAndVfo(const settings_t *settings, const channel_t *vfo)
{
    (void)settings;
    (void)vfo;

    return 0;
}
