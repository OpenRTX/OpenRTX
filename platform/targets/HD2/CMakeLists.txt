# SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later
#
# OpenRTX minimal bring-up for the Ailunce HD2 (HR_C7000 / CK803S), built on
# the vendor Miosix kernel consumed as a dependency.  This build tree lives in
# the OpenRTX target dir; the miosix repo carries no OpenRTX/app code.
#
# Scope: display + backlight + keyboard + RTC + battery + GPS + the UI.  No
# radio / DMR / audio / M17 / NVM -- those are stubbed (hd2_stubs.c) so the
# core + UI link.
cmake_minimum_required(VERSION 3.21)

# Kernel dependency.  miosix-kernel is normally a sibling of OpenRTX under
# vendor/ (../../../../miosix-kernel/miosix); that relative path is the default.
# Override it when the kernel lives elsewhere:
#   cmake -DMIOSIX_KPATH=/path/to/miosix-kernel/miosix ...
set(MIOSIX_KPATH "${CMAKE_CURRENT_SOURCE_DIR}/../../../../miosix-kernel/miosix"
    CACHE PATH "Path to the miosix kernel tree")
set(CMAKE_TOOLCHAIN_FILE ${MIOSIX_KPATH}/cmake/Toolchains/gcc-csky.cmake)
set(CMAKE_BUILD_TYPE "Release")

project(OpenRtxHd2Min C CXX ASM)

set(MIOSIX_BOARD hrc7000_hd2)
set(MIOSIX_USER_CONFIG_PATH ${MIOSIX_KPATH}/config)

add_subdirectory(${MIOSIX_KPATH} miosix EXCLUDE_FROM_ALL)

# OpenRTX repo root: this dir is <root>/platform/targets/HD2, so up 3.
set(ORTX ${CMAKE_SOURCE_DIR}/../../..)

# --- Hardware-agnostic OpenRTX core (boot spine + graphics + input) ---------
# Mirrors the proven HD2 core list.  Kept intact rather than trimmed further:
# the boot threshold is a ~130 KB image (heavily-stripped images don't boot on
# this SoC), and trimming these only multiplies the stub surface below.
set(ORTX_CORE
    ${ORTX}/openrtx/src/core/state.c
    ${ORTX}/openrtx/src/core/threads.c
    ${ORTX}/openrtx/src/core/battery.c
    ${ORTX}/openrtx/src/core/graphics.c
    ${ORTX}/openrtx/src/core/input.c
    ${ORTX}/openrtx/src/core/utils.c
    ${ORTX}/openrtx/src/core/queue.c
    ${ORTX}/openrtx/src/core/chan.c
    ${ORTX}/openrtx/src/core/gps.c
    ${ORTX}/openrtx/src/core/cps.c
    ${ORTX}/openrtx/src/core/crc.c
    ${ORTX}/openrtx/src/core/datetime.c
    ${ORTX}/openrtx/src/core/openrtx.c
    ${ORTX}/openrtx/src/core/data_conversion.c
    ${ORTX}/openrtx/src/core/nvmem_access.c
    ${ORTX}/openrtx/src/core/memory_profiling.cpp
    ${ORTX}/openrtx/src/core/audio_path.cpp
    ${ORTX}/openrtx/src/core/audio_stream.c
    ${ORTX}/openrtx/src/core/voicePromptUtils.c)
# Deliberately omitted (stubbed in hd2_core_stubs.c): voicePrompts.c +
# audio_codec.c + dsp.cpp (codec2's large static state trips the boot-hang the
# HD2 build avoids).  The analog-FM radio stack (rtx.cpp + OpMode_FM.cpp + the
# HD2 baseband/audio drivers) is now built -- see ORTX_RADIO below.

# --- Default UI -------------------------------------------------------------
set(ORTX_UI
    ${ORTX}/openrtx/src/ui/default/ui.c
    ${ORTX}/openrtx/src/ui/default/ui_main.c
    ${ORTX}/openrtx/src/ui/default/ui_menu.c
    ${ORTX}/openrtx/src/ui/default/ui_strings.c)

# --- HD2 platform + the four minimal drivers --------------------------------
set(ORTX_HD2
    ${ORTX}/platform/targets/HD2/platform.c
    ${ORTX}/platform/targets/HD2/hwconfig.c
    ${ORTX}/platform/drivers/display/ST7735S_HD2.c
    ${ORTX}/platform/drivers/keyboard/keyboard_HD2.c
    ${ORTX}/platform/drivers/backlight/backlight_HD2.c
    ${ORTX}/platform/drivers/GPIO/gpio_hrc7000.cpp
    ${ORTX}/platform/mcu/HR_C7000/drivers/rtc_hd2.c
    ${ORTX}/platform/mcu/HR_C7000/drivers/i2c_hrc7000.c
    ${ORTX}/platform/drivers/ADC/adcHrc7000.c
    ${ORTX}/platform/mcu/HR_C7000/drivers/delays.cpp
    ${ORTX}/platform/drivers/GPS/gps_HD2.c
    ${ORTX}/platform/drivers/GPS/nmea_rbuf.c)

# --- Shared driver stubs for subsystems the minimal build leaves out --------
# Codeplug + settings NVM have generic OpenRTX stubs; use them rather than
# hand-rolled copies.  Radio / audio / stream stubs are NOT needed: the core
# never calls those wrappers in this build, so --gc-sections drops them.
set(ORTX_STUBS
    ${ORTX}/platform/drivers/stubs/cps_io_stub.c
    ${ORTX}/platform/drivers/stubs/nvmem_stub.c)

# --- Analog-FM radio stack --------------------------------------------------
# The hardware-agnostic radio task (rtx.cpp) + the FM operating mode
# (OpMode_FM.cpp) driving the HD2 baseband/audio drivers: AT1846S transceiver,
# HR_C7000 codec/modem FM gate (radio_HD2.cpp) and the board audio-routing
# matrix (audio_HD2.c).  The AT1846S rides the shared HR_C7000 I2C driver
# (i2c_hrc7000.c, already built with the MCU drivers; instance i2c1 in
# hwconfig.c).  FM only -- no DMR / M17 / broadcast-FM.  rtx.cpp #includes
# OpMode_M17.hpp unconditionally, but the M17 object is CONFIG_M17-gated, so
# OpMode_M17.cpp is not needed here.
set(ORTX_RADIO
    ${ORTX}/openrtx/src/rtx/rtx.cpp
    ${ORTX}/openrtx/src/rtx/OpMode_FM.cpp
    ${ORTX}/platform/drivers/baseband/radio_HD2.cpp
    ${ORTX}/platform/drivers/baseband/AT1846S_HD2.cpp
    ${ORTX}/platform/drivers/baseband/fsk4Hrc7000.c
    ${ORTX}/platform/drivers/audio/audio_HD2.c
    ${ORTX}/platform/drivers/audio/inputStream_HD2.cpp
    ${ORTX}/platform/drivers/audio/micTone_HD2.c)

# --- Vendored helper libs the core pulls in ---------------------------------
set(ORTX_LIBS
    ${ORTX}/lib/minmea/minmea.c
    ${ORTX}/lib/QRCode/qrcode.c)

# --- M17 --------------------------------------------------------------------
# OpenRTX M17 operating mode.  The 4FSK signal comes from the HR_C7000 hardware
# modulator (CONFIG_M17_HW_MODULATOR): Modulator_HRC7000.cpp replaces the
# baseband Modulator.cpp.  The M17 encoder reads the microphone through the
# PCM capture bridge (inputStream_HD2.cpp); -DHD2_MIC_TONE=ON feeds it a 1 kHz
# test tone instead (micTone_HD2.c).
set(ORTX_M17
    ${ORTX}/openrtx/src/core/audio_codec.c
    ${ORTX}/openrtx/src/core/dsp.cpp
    ${ORTX}/openrtx/src/rtx/OpMode_M17.cpp
    ${ORTX}/openrtx/src/protocols/M17/DSP.cpp
    ${ORTX}/openrtx/src/protocols/M17/Golay.cpp
    ${ORTX}/openrtx/src/protocols/M17/MetaText.cpp
    ${ORTX}/openrtx/src/protocols/M17/Callsign.cpp
    ${ORTX}/openrtx/src/protocols/M17/Demodulator.cpp
    ${ORTX}/openrtx/src/protocols/M17/FrameEncoder.cpp
    ${ORTX}/openrtx/src/protocols/M17/FrameDecoder.cpp
    ${ORTX}/openrtx/src/protocols/M17/LinkSetupFrame.cpp
    ${ORTX}/platform/drivers/baseband/Modulator_HRC7000.cpp
    ${ORTX}/platform/targets/HD2/codec2_hd2.c)

# Codec2 for M17 voice: the fixed-point Codec2-mod fork, built with C2_FIXED.
# Its codec2_init/encode/decode clash with the upstream codec2 API that
# audio_codec.c uses, so they are renamed; codec2_hd2.c provides the upstream
# API on top.
set(CODEC2_MOD_PATH "" CACHE PATH "Path to the Codec2-mod source tree")
if(NOT CODEC2_MOD_PATH)
    message(FATAL_ERROR "M17 needs Codec2-mod: set -DCODEC2_MOD_PATH=<path>")
endif()
add_library(codec2_mod STATIC
    ${CODEC2_MOD_PATH}/src/analysis.c
    ${CODEC2_MOD_PATH}/src/codec2_mod.c
    ${CODEC2_MOD_PATH}/src/delta_lsp_cb.c
    ${CODEC2_MOD_PATH}/src/interp.c
    ${CODEC2_MOD_PATH}/src/kiss_fft.c
    ${CODEC2_MOD_PATH}/src/kiss_fftr.c
    ${CODEC2_MOD_PATH}/src/lpc.c
    ${CODEC2_MOD_PATH}/src/nlp.c
    ${CODEC2_MOD_PATH}/src/quantise.c
    ${CODEC2_MOD_PATH}/src/synthesis.c
    ${CODEC2_MOD_PATH}/src/util.c
    ${CODEC2_MOD_PATH}/src/fft_fixed.c)
target_include_directories(codec2_mod PUBLIC ${CODEC2_MOD_PATH}/inc)
target_compile_definitions(codec2_mod PRIVATE C2_FIXED
    codec2_init=c2mod_init codec2_encode=c2mod_encode
    codec2_decode=c2mod_decode)
target_compile_options(codec2_mod PRIVATE
    -w -ffunction-sections -fdata-sections
    -fsingle-precision-constant -fno-math-errno)

add_executable(openrtx_hd2
    ${ORTX}/openrtx/src/main.c
    ${CMAKE_SOURCE_DIR}/hd2_glue.cpp
    ${CMAKE_SOURCE_DIR}/hd2_core_stubs.c
    ${ORTX_CORE} ${ORTX_UI} ${ORTX_HD2} ${ORTX_RADIO} ${ORTX_STUBS} ${ORTX_LIBS}
    ${ORTX_M17})
target_link_libraries(openrtx_hd2 PRIVATE codec2_mod)
set_source_files_properties(${ORTX}/platform/targets/HD2/codec2_hd2.c
    PROPERTIES COMPILE_DEFINITIONS C2_FIXED)

target_include_directories(openrtx_hd2 PRIVATE
    ${CMAKE_SOURCE_DIR}
    ${ORTX}/openrtx/include
    ${ORTX}/platform
    ${ORTX}/platform/targets/HD2
    ${ORTX}/platform/mcu/HR_C7000
    ${ORTX}/lib/minmea/include
    ${ORTX}/lib/QRCode/include
    ${ORTX}/lib/qdec/include)

option(HD2_MIC_TONE "Feed the M17 encoder a 1 kHz test tone, not the microphone" OFF)
if(HD2_MIC_TONE)
    target_compile_definitions(openrtx_hd2 PRIVATE CONFIG_HD2_MIC_TONE)
endif()

target_compile_definitions(openrtx_hd2 PRIVATE
    PLATFORM_HD2 _MIOSIX FONT_UBUNTU_REGULAR timegm=mktime
    "GIT_VERSION=\"openrtx-hd2-min\"")

miosix_link_target(openrtx_hd2)
