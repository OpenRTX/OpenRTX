<!--
 - SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 -
 - SPDX-License-Identifier: GPL-3.0-or-later
-->

# Retevis C62

This target is based on the ListenAI CSK6011B (CSK6 family) SoC.

## Building

The C62 is a Zephyr target, built on ListenAI's Zephyr 3.4 fork. The Zephyr
devcontainer has the toolchain, and sets up the west workspace the first time
it starts.

### In the devcontainer

In VS Code, run "Dev Containers: Reopen in Container", choose
"OpenRTX (zephyr)", and in its terminal:

```bash
meson setup build
meson compile -C build openrtx_c62
```

The same from a host shell, with the
[devcontainer CLI](https://github.com/devcontainers/cli):

```bash
config=.devcontainer/zephyr/devcontainer.json
devcontainer up --workspace-folder . --config $config
devcontainer exec --workspace-folder . --config $config meson setup build
devcontainer exec --workspace-folder . --config $config \
    meson compile -C build openrtx_c62
```

The images are `build/zephyr/zephyr.bin` and `build/zephyr/dsp_firmware.bin`.

west replaces meson's files in `build`, so `meson compile` works only once
there. To build again, either start over with `rm -rf build`, or use west
directly:

```bash
west build -b c62 -d build .
```

### West workspace

west keeps the Zephyr tree and the ListenAI modules next to this repository,
not inside it. In the devcontainer, that is the `openrtx-workspace` volume,
mounted at `/workspaces/openrtx`. It is shared by every checkout, so after
`west.yml` changes, run `.devcontainer/zephyr/post-create.sh` again.

Without the devcontainer, install the Zephyr SDK 0.16 and west, clone this
repository into an empty directory, and run in the clone:

```bash
west init -l .
west config manifest.group-filter -- +csk6
west config zephyr.base zephyr-listenai
west update --narrow --fetch-opt=--depth=1
pip install -r ../zephyr-listenai/scripts/requirements-base.txt
```

Without the two options, `west update` downloads the full history of each module,
which is several hundred megabytes for Zephyr alone.

### DSP firmware

OpenRTX does not boot without the ListenAI DSP firmware, flashed at
`0x100000`, and the image must match the audio code. The build pins it by
hash and places it in `build/zephyr/dsp_firmware.bin`, next to `zephyr.bin`:

| | |
|---|---|
| Source | [`OpenRTX/lsf-zephyr-sdk`](https://github.com/OpenRTX/lsf-zephyr-sdk) `2ac60552` (branch `feature/6012_nano_recorder_48k`), `resources/dsp_firmware.bin` |
| Size | 466,832 bytes (48 kHz audio) |
| sha256 | `9579b617f048c646465118f6d0b9e1b765b4d7d811ff9c8649c5754fe45a8903` |

By default it is downloaded while configuring. For offline builds, point the
`C62_DSP_FIRMWARE` environment variable (or CMake variable) at a local copy,
relative to the repository root or absolute; the build fails if its hash
differs.

### Debugging over SWD

The speaker enable line shares pin A1 with SWDIO. To attach a debug probe,
build with `CONFIG_C62_SWD=y`, which leaves that pin alone and so keeps the
speaker off:

```bash
west build -b c62 -d build . -- -DCONFIG_C62_SWD=y
```

## Flashing

> **Warning:** This may brick your device! Use at your own risk!

Flash with [cskburn](https://github.com/LISTENAI/cskburn), on the host rather
than in the devcontainer, which has no access to the serial port. The port is
`/dev/ttyUSB0` below; on macOS, look for it with `ls /dev/cu.*`.

cskburn talks to the boot ROM in burn mode: radio off, hold the lower side
key, power on, release; the screen stays dark. cskburn resets the radio after
each command, so enter burn mode again before every one, and don't press the
main PTT while it runs: it shares the boot ROM's UART RX line.

Back up the whole 4 MiB flash first, and only ever restore a radio from its
own backup: the OEM firmware is bound to the chip, and the data at `0x3b0000`
is unique to each radio. OpenRTX keeps its settings over the OEM resources
and channels, at `0x200000`-`0x3affff` and `0x3c0000`-`0x3fffff`: going back
to the OEM firmware needs the whole backup. The first boot formats that
storage and takes about 20 seconds with the screen dark.

```bash
cskburn -s /dev/ttyUSB0 -C 6 -b 115200 -v --read 0x0:0x400000:backup.bin
```

Then write both images in one session:

```bash
cskburn -s /dev/ttyUSB0 -C 6 -b 115200 -v --verify-all \
    0x100000 build/zephyr/dsp_firmware.bin \
    0x000000 build/zephyr/zephyr.bin
```
