# SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

#
# CMake configuration file for the Retevis C62 OpenRTX target
#
cmake_minimum_required(VERSION 3.20.0)

zephyr_compile_definitions(PSRAM_CHIP_SIZE=4) # 4 MiB PSRAM

target_sources(app
  PRIVATE
    ${OPENRTX_ROOT}/platform/mcu/CSK6011B/drivers/delays.c

    ${OPENRTX_ROOT}/platform/targets/c62/platform.c
    ${OPENRTX_ROOT}/platform/targets/c62/hwconfig.c

    ${OPENRTX_ROOT}/platform/drivers/GPIO/gpio_zephyr.c
    ${OPENRTX_ROOT}/platform/drivers/GPIO/gpio_bk4819.c
    ${OPENRTX_ROOT}/platform/drivers/SPI/spi_zephyr.c
    ${OPENRTX_ROOT}/platform/drivers/SPI/spi_zephyr_bus.c

    ${OPENRTX_ROOT}/platform/drivers/baseband/BK4819.c

    ${OPENRTX_ROOT}/platform/drivers/NVM/flash_zephyr.c
    ${OPENRTX_ROOT}/platform/drivers/NVM/eeep.c
    ${OPENRTX_ROOT}/platform/drivers/NVM/nvmem_C62.c
    ${OPENRTX_ROOT}/platform/targets/c62/calib_C62.c
    ${OPENRTX_ROOT}/platform/drivers/stubs/cps_io_stub.c
    ${OPENRTX_ROOT}/platform/drivers/display/display_c62.c
    ${OPENRTX_ROOT}/platform/drivers/baseband/radio_C62.cpp
    ${OPENRTX_ROOT}/platform/drivers/keyboard/keyboard_c62.c

    ${OPENRTX_ROOT}/platform/drivers/stubs/audio_stub.c
)

target_include_directories(app
  PRIVATE
    ${OPENRTX_ROOT}/platform/targets/c62
)

#
# The CSK6 HAL defines a global platform_init(), its SPI flash setup, which
# its flash driver calls at boot:
# https://github.com/OpenRTX/listenai-modules-csk6_cm33/blob/9444f3dc2abec4d49e5daa6112a798ee43999222/src/platform-castor.c#L140
# OpenRTX's own platform_init() would clash with it at link time. Rename the
# OpenRTX one in the OpenRTX sources only, which never include the HAL's
# spiflash.h: the vendored HAL stays as it is.
#
target_compile_definitions(app PRIVATE platform_init=openrtx_platform_init)

target_compile_definitions(app PRIVATE PLATFORM_C62)
