<!--
 - SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
 -
 - SPDX-License-Identifier: GPL-3.0-or-later
-->

# Retevis C62

This target is based on the ListenAI CSK6011B (CSK6 family) SoC.

## Building

For the following commands enter shell with the ListenAI environment

```bash
lisa zep exec bash
````

The C62 is a Zephyr target. It is built via `west` but wrapped through `meson` for convenience:

```bash
rm -rf build
meson setup build
meson compile -C build openrtx_c62
```

The build will automatically run `west update --group-filter +csk6` to fetch
CSK6-specific Zephyr modules (AF, FreeRTOS shims, LSF, URPC) before compiling.

Alternatively, using `west` directly:

```bash
west build -b c62 -d build .
```

## Flashing

> **Warning:** This may brick your device! Use at your own risk!

OpenRTX keeps its settings over the OEM resources and channels, at
`0x200000`-`0x3affff` and `0x3c0000`-`0x3fffff`: back up the whole 4 MiB
flash first, as going back to the OEM firmware needs it. The first boot
formats that storage and takes about 20 seconds with the screen dark.

```bash
cskburn -s /dev/ttyUSB0 -C 6 -b 115200 0x000000 build/zephyr/zephyr.hex
```
