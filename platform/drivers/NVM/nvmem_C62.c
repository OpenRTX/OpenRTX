/*
 * SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/printk.h>
#include "interfaces/nvmem.h"
#include "calibration/calib_C62.h"
#include "core/nvmem_access.h"
#include "core/settings.h"
#include "core/utils.h"
#include "core/vfo.h"
#include "drivers/NVM/eeep.h"
#include "flash_zephyr.h"

/*
 * Nonvolatile memory devices, in the order of nvmTab.
 */
enum {
    NVM_DEV_FLASH = 0, ///< Internal flash.
    NVM_DEV_EEEP1,     ///< Emulated EEPROM 1.
    NVM_DEV_EEEP2,     ///< Emulated EEPROM 2.
};

/*
 * Partitions of the flash memory, numbered from 1: partition 0 is the whole
 * device. Each emulated EEPROM takes a whole OpenRTX storage partition of
 * platform/targets/c62/c62.dts.
 */
enum {
    FLASH_PART_EEEP1 = 1, ///< Emulated EEPROM 1.
    FLASH_PART_EEEP2,     ///< Emulated EEPROM 2.
    FLASH_PART_CALIB,     ///< Stock firmware's settings journal, never written.
};

/*
 * Partitions of the emulated EEPROM 1, numbered from 1.
 */
enum {
    EEEP1_PART_VFO = 1,  ///< VFO.
    EEEP1_PART_SETTINGS, ///< Settings, copy A. Copy B is the whole EEEP 2.
};

ZEPHYR_FLASH_DEVICE_DEFINE(eflash, flash_controller);
EEEP_DEVICE_DEFINE(eeepDev1)
EEEP_DEVICE_DEFINE(eeepDev2)

static const struct nvmPartition flashPartitions[] = {
    NVM_PART_DEFINE(FIXED_PARTITION_OFFSET(storage_partition),
                    FIXED_PARTITION_SIZE(storage_partition)),
    NVM_PART_DEFINE(FIXED_PARTITION_OFFSET(storage_b_partition),
                    FIXED_PARTITION_SIZE(storage_b_partition)),
    NVM_PART_DEFINE(FIXED_PARTITION_OFFSET(factory_cal),
                    FIXED_PARTITION_SIZE(factory_cal)),
};

static const struct nvmPartition eeep1Partitions[] = {
    NVM_PART_DEFINE(0x0000, 0x1000),
    NVM_PART_DEFINE(0x1000, 0x1000),
};

static const struct nvmDescriptor nvMemory[] = {
    [NVM_DEV_FLASH] = {
        .name = "Flash",
        .dev = &eflash,
        .baseAddr = 0x00000000,
        .size = DT_REG_SIZE(DT_ALIAS(flash)),
        .nbPart = ARRAY_SIZE(flashPartitions),
        .partitions = flashPartitions,
    },
    [NVM_DEV_EEEP1] = {
        .name = "Emulated EEPROM 1",
        .dev = &eeepDev1,
        .baseAddr = 0x0000,
        .size = 0xFFFF,
        .nbPart = ARRAY_SIZE(eeep1Partitions),
        .partitions = eeep1Partitions,
    },
    [NVM_DEV_EEEP2] = {
        .name = "Emulated EEPROM 2",
        .dev = &eeepDev2,
        .baseAddr = 0x0000,
        .size = 0xFFFF,
        .nbPart = 0,
        .partitions = NULL,
    },
};

const struct nvmTable nvmTab = {
    .areas = nvMemory,
    .nbAreas = ARRAY_SIZE(nvMemory),
};

/**
 * Read from the stock firmware's settings journal partition.
 *
 * @param ctx: unused.
 * @param off: offset in the partition.
 * @param buf: destination buffer.
 * @param len: number of bytes to read.
 * @return zero on success, a negative error code otherwise.
 */
static int journalRead(void *ctx, uint32_t off, void *buf, size_t len)
{
    (void)ctx;

    return nvm_read(NVM_DEV_FLASH, FLASH_PART_CALIB, off, buf, len);
}

void nvm_init()
{
    zephirFlash_init(&eflash);

    if (eeep_init(&eeepDev1, NVM_DEV_FLASH, FLASH_PART_EEEP1) < 0)
        printk("NVM: emulated EEPROM 1 init failed\n");

    if (eeep_init(&eeepDev2, NVM_DEV_FLASH, FLASH_PART_EEEP2) < 0)
        printk("NVM: emulated EEPROM 2 init failed\n");

    settings_init(NVM_DEV_EEEP1, EEEP1_PART_SETTINGS, NVM_DEV_EEEP2,
                  NVM_PART_WHOLE_DEVICE);
    vfo_init(NVM_DEV_EEEP1, EEEP1_PART_VFO);
}

void nvm_terminate()
{
}

void nvm_readCalibData(void *buf)
{
    struct C62Calib *cal = (struct C62Calib *)buf;
    int ret = calibC62_read(journalRead, NULL,
                            FIXED_PARTITION_SIZE(factory_cal), cal);

    if (ret < 0) {
        calibC62_defaults(cal);
        printk("TX calibration: stock defaults, no valid factory data\n");
    } else {
        printk("TX calibration: factory data, %u VHF and %u UHF points\n",
               cal->vhf.count, cal->uhf.count);
    }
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

    return -1;
}
