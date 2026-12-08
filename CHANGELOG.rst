..
  SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors

  SPDX-License-Identifier: GPL-3.0-or-later

=========
CHANGELOG
=========

v0.5.0 "Persistent" - 2026-12-08
=================================
Added
-----
- core: persistence of VFO state and settings on all devices, with periodic save
- M17: text messaging (SMS) with message inbox, detail and compose screens
- M17: soft-decision Viterbi and Golay decoding, improving reception of voice and text messages on weak signals
- MD-9600: the channel knob changes channel and scrolls the menus
- MD-9600: hand mic key B opens the macro menu, as the monitor key
- dsp: low pass decimator and fixed-point FIR filter
- nvm: driver for emulated flash memory
- nvm: functions to erase entire partitions and retrieve device info
- rtx: packet interface API for operating modes

Changed
-------
- ui: squelch is set in S-levels, matching the S-meter on the display
- core: M17 parameters and FM squelch moved from settings to VFO state
- M17: transmit a 160 ms preamble
- AGENTS.md and CONTRIBUTING.md updated with review conventions and PR hygiene
- build: faster codec2 on ARM through single precision constants
- build: incremental Zephyr builds pick up changes to board files
- build: radio_tool pinned to v0.5.1

Fixed
-----
- core: microphone gain wrapping around on loud speech
- M17: less hiss and sibilance in transmitted audio on radios that oversample the mic
- M17: receiver sometimes staying silent when joining a transmission in progress
- M17: end of received voice transmissions being cut off
- M17: missed voice frames and SMS messages after the channel has been idle
- M17: missed callsigns and SMS messages on a quiet channel or one shared with DMR
- M17: reception after a transmission fades out, and slow detection of the end of a transmission
- M17: demodulator not following the signal level during a transmission
- M17: click sound at the start of each transmission
- AK2365A: 7.5 kHz IF filter selection
- CS7000-PLUS: cleaner FM receive, full deviation on 25 kHz channels, narrow-channel RX filter
- CS7000-PLUS: CTCSS tone squelch on receive
- CS7000-PLUS: FM de-emphasis lost after a transmission
- MD-9600: power button acting before being released
- MD-UV3x0, DM-1701: factory calibration not used for TX power and deviation on 2 m channels
- MDx: rare display freeze
- RT-4D: backlight control not working
- dsp: undefined behaviour in the DC block filter on negative samples
- GDx: I2C0 used before being initialized
- linux: empty sample in the emulated GPS feed
- M17: AES and scrambler encryption types not matching the specification
- nvm: AT24Cx write across page boundary
- ttwrplus: flash partition mapping and alias
- MK22: restored virtual COM port functionality

Thanks to
---------
- d0ukan
- Jim N1ADJ
- Karel Kadlec
- Lieven AI5US
- Marco DM4RCO
- Marko13
- Morgan ON4MOD
- Rick KD0OSS
- Ryan K0RET
- Silvano IU2KWO
- Steve N4IRS
- Supermagnum
- Wojciech SP5WWP

v0.4.5 - 2026-09-25
===================
Added
-----
- RT-4D: preliminary support for the Radtel RT-4D
- mcu: support for the Artery AT32F423
- gfx: text measurement and clipping primitives for scrolling long text
- linux: audio output and beep generation through SDL

Changed
-------
- ui: clearer VFO frequency display
- ui: add scrolling on M17 meta text input
- core: have empty M17 meta text and callsign set to N0CALL as default settings
- drivers: failures are consistently reported as negative error values
- build: codec2 can be resolved with pkg-config on native builds

Fixed
-----
- ui: M17 meta text input keeping characters from the previous entry
- ui: wrong label and a stray character on the M17 meta text menu entry
- nvm: out of bounds accesses in EEEP, settings and W25Qx drivers
- core: xmodem buffer overflow on the last block
- gfx: text wrapping, glyph handling and the reported size of printed text
- linux: emulator unable to read baseband audio from a file
- devcontainer: broken miosix GCC toolchain path

Thanks to
---------
- Behnood
- Chris 2E0FRU
- Marco DM4RCO
- Morgan ON4MOD
- Phillip OE7ATX
- Ryan K0RET
- Silvano IU2KWO
- Vlastimil OK5VAS

v0.4.4 - 2026-05-01
===================
Added
-----
- gfx: support for on-screen QR code generation
- M17: metadata text transmission and reception
- M17: packet transmission and reception
- NVM: driver for STM32 internal flash
- platform: API for vibration motor control
- codec2: noise reduction of mic input via oversampling
- test: use gcovr and catch2 for unit tests
- ui: increases power level granularity
- AGENTS.md with project guidelines for AI agents
- CHANGELOG.rst

Changed
-------
- core: optimized FIR filter implementation
- build: rename "build_arm" file to "build_cm4"
- NVM: reorganized API and data structures
- M17: optimized CRC calculation routine
- CS7000 Plus: use VOX input for microphone input level
- Adopt SPDX-compliant header

Fixed
-----
- audio: runtime bugs in Linux file_source module
- audio: clipping in HR_Cx000 "beep" tone generator
- gpio_stm32: fix OPEN_DRAIN_PU setup mode
- ui: missing bound checking in repeater offset input
- ui: wraparound on repeater offset entry

Thanks to
---------
- Jetse PA1JET
- Joshua VO1RFX
- Marco DM4RCO
- Morgan ON4MOD
- Ryan K0RET
- Ryan N2BP
- Roman VA1FOX
- Wojciech SP5WWP

v0.4.3 - 2025-12-15
===================
Added
-----
- Transmission of GNSS metadata in M17 voice streams

Changed
-------
- Major improvements of M17 demodulator code, fixing long-standing issues
- Updated voice prompts

Thanks to
---------
- Jim N1ADJ
- Ryan K0RET
- Rick KD0OSS
- Wojciech SP5WWP

v0.4.2 - 2025-10-05
===================
Added
-----
- GPS support on CS7000-M17 Plus
- FM settings menu

Changed
-------
- Cleanup and update of platform tests
- General refactoring of GPS drivers
- Started transitioning to new coding style
- Replaced bin2sgl binary tool with a python script
- Improved DC block filter implementation
- Made settings entry for RTC sync with GPS persistent across reboots
- Updated voice prompts data

Thanks to
---------
- Grzegorz SP6HFE
- Imostlylurk
- JKI757
- Marco DM4RCO
- Peter OE5BPA
- Ryan K0RET
- Tarandeep VA1FOX

v0.4.1 - 2025-07-12
===================
Added
-----
- 1750Hz tone to CS7000-M17 and CS7000-M17 Plus
- Dockerfile, devcontainer and vscode tasks for all targets

Changed
-------
- Improved computation of battery state of charge

Fixed
-----
- Bug in MD-UV3x0 audio volume management
- Broken 1750Hz tone in MD-3x0

Thanks to
---------
- Marco DM4RCO
- Morgan ON4MOD
- Peter OE5BPA

v0.4.0 - 2025-04-05
===================
Added
-----
- Support for Connect Systems CS7000-M17
- Support for Connect Systems CS7000-M17 Plus
- Support for Baofeng DM-1701

Changed
-------
- Refactored and reorganized MCU peripheral drivers
- Refactored and reorganized NVM drivers
- Using HR_C6000 as audio DAC on MD-UV3x0 devices

Thanks to
---------
- Alain
- Grzegorz SP6HFE
- Jim Ancona
- Lemielek
- Marco DM4RCO
- Marc HB9SSB
- Morgan ON4MOD
- Trriss
- Wojciech SP5WWP

v0.3.7 - 2024-07-14
===================
Added
-----
- M17: callsign-based squelch for incoming transmissions
- String table for spanish language
- Support for Module17 hardware revision 1.0

Changed
-------
- Made M17 destination callsign persistent across reboots
- Reorganized the nonvolatile memory interface
- Deeply restructured the M17 modulator, fixing the lock stability issues
- General code refactoring to reduce the size of the final binary images
- Removed usage of float from core sources

Fixed
-----
- Bug in AT1846S driver causing the output frequency to have an effective resolution of 1kHz instead of 62.5Hz.
- Missing transmission of the 1750Hz tone when keypad is locked

Thanks to
---------
- Derecho
- Edgetriggered
- Juan LW7EMN
- Marco DM4RCO
- Morgan ON4MOD
- Ryan Turner

v0.3.6 - 2023-10-20
===================
Added
-----
- M17: transmission of the EOT frame 
- M17: show stream info on screen during reception
- M17: implemented check for CAN match in RX
- Set up a dedicated UI for Module17
- Support for Module17 hardware revision 0.1e
- Transmission of 1750Hz squelch tone to MDx and GDx
- Icons to UI
- Screen lock to radio UI
- Support for a new target: Lilygo TTWR-plus

Changed
-------
- Reorganized the audio path and audio stream subsystem

Fixed
-----
- Corrected the conversion law for volume level in MDx devices

Thanks to
---------
- Antonio Vasquez Blanco
- Edgetriggered
- Jason K5JAE
- Joshua DC7IA
- Marco DM4RCO
- Mathis DB9MAT
- Mike "tarxvf" W2FBI
- Ryan Turner
- Wojciech SP5WWP

v0.3.5 - 2022-11-11
===================
Added
-----
- voice prompts for vision impaired hams

Thanks to
---------
- Joe Stephen VK7JS

v0.3.4 - 2022-09-02
===================
Added
-----
- Support for OpenRTX CPS data format
- Linux input stream driver

Changed
-------
- Reorganized and reduced the firmware threads
- Improved squelch mechanism for M17 mode to avoid random speaker activations in absence of an RF carrier
- UI font from Free Sans to Ubuntu Regular
- Reorganized linux emulator code
- Moved to statically allocated framebuffer

Fixed
-----
- Oscillation of RF carrier at the first transmission after boot 
- RX tone squelch bug on MD-UV380
- Various memory leaks

Thanks to
---------
- Alain
- Edgetriggered
- Jacob KI5VMF

v0.3.3 - 2022-05-31
===================
Added
-----
- Experimental support for M17 digital radio protocol:

    - Functional TX and RX of audio on MD-3x0 UHF devices
    - Functional RX of audio on MD-3x0 VHF devices
    - Functional TX and RX of audio on MD-UV3x0 devices

- Support for Module 17
- Persistence of user settings at power-off on MD-3x0 and MD-UV3x0
- Build file and code adaptations to allow compilation and running of the emulator under Mac OS X
- Automatic screen power-off with user-configurable timeout
- Menu entry allowing to reset user settings to their default state

Thanks to
---------
- Alessio Caiazza IU5BON
- Wojciech Kaczmarski SP5WWP
- Mike McGinty W2FBI
- Mathis Schmieder DB9MAT

v0.3.2 - 2021-06-07
===================
Added
-----
- Support for MD-380 VHF, use md3x0 target as MD-380 UHF
- Channel knob can be used to change frequency, channels and navigate menus
- Support for cross-band TX-RX operation in radio drivers
- CTCSS tone squelch on MD-UV380, GD-77 and DM-1801

Fixed
-----
- Radio configuration not updating when switching from MEM to VFO mode
- UI being showing all zero values for a moment after boot

v0.3.1 - 2021-04-09
===================
Added
-----
- Driver for channel selector knob on MD-UV380, thanks to Caleb Jamison.

Fixed
-----
- MD-3x0: error in ADC conversion sequence preventing squelch opening
- MD-3x0: bug in macro menu causing system crash on side button press
- MD-UV3x0: 5W power setting in radio driver
- MD-UV3x0: frequency shift caused by bad VCXO polarization preventing correct demodulation when configured for 12.5kHz bandwidth
- MD-UV3x0: bug in GPS task causing periodic glitches in menu system
- Swapped UP/DOWN keys in Display Settings


v0.3 - 2021-03-24
=================
Added
-----
- MD-UV3x0 analog Rx and Tx support
- GPS support to MD-3x0 and MD-UV3x0 radios

Changed
-------
- Switched to new Miosix RTOS and toolchain
- GD77 usability improvements (after testing by W9FUR)
- Improved codeplug readout
- Minor UI Improvements
- UV380/UV390(G) and RT3S radios can be flashed with mduv3x0 target

Fixed
-----
- Fix wrong screen orientation on MD-380G (VHF)

v0.2 - 2021-02-03
=================
Added
-----
- Support for two new targets: GD-77 and DM-1801, analog FM only

Changed
-------
- Single firmware image for MD-380 and MD-390, now merged into the common target "MD-3x0"

v0.1 - 2021-01-01
=================
- Alpha release of OpenRTX, with working FM on TYT MD380 and MD390
