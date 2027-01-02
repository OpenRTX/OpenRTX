#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Capture a session from the channel knob logger.

The logger is the test firmware tests/platform/knob_test.c, built with
'meson setup --cross-file cross_cm4.txt build_knob -Dtest=knob_test' and
'meson compile -C build_knob openrtx_mduv3x0_wrap'. Flash it to the radio and
connect the USB cable, the radio shows up as a serial port.

This tool sends 'S' to the radio to start the log, decodes the frames it sends
back and writes one line per record to a CSV file:

    t_us,type,a,b,x

with the time in microseconds from the start of the log. The 32 bit cycle
counter of the radio is unwrapped and converted to time using the heartbeat
records, so the time base follows the real clock of the CPU. The types are:

    H  start of the log, a = pin state, b = decoder position
    E  change of the pins, a = new state (B << 1 | A)
    T  tick of the channel selector decoder, a = +1 clockwise or -1
    K  ENTER key, a = 1 pressed or 0 released
    Y  heartbeat
    O  overflow, x = number of records dropped

The session ends when the time given with --max-seconds has elapsed, when ENTER
is pressed three times within 1.5 seconds, or when a file named OUTFILE.stop
is created. Use scripts/knob_analyze.py on the result.

Requires pyserial (pip install pyserial).
"""

import argparse
import json
import os
import struct
import sys
import time

import serial

REC = struct.Struct("<IBbBBI")  # cycles, type, a, b, c, x
MAGIC = b"\xa5\x5a"
DEFAULT_HZ = 168_000_000


def parse_frames(buf):
    """Return the records found in buf and the bytes not consumed yet."""
    records = []
    while True:
        i = buf.find(MAGIC)
        if i < 0:
            return records, buf[-1:] if buf else buf
        if len(buf) < i + 4:
            return records, buf[i:]
        count = buf[i + 2] | (buf[i + 3] << 8)
        end = i + 4 + count * REC.size
        if count == 0 or count > 1000:  # not a frame, skip the magic
            buf = buf[i + 2 :]
            continue
        if len(buf) < end:
            return records, buf[i:]
        for k in range(count):
            records.append(REC.unpack_from(buf, i + 4 + k * REC.size))
        buf = buf[end:]


def unwrap(records):
    """Turn the 32 bit cycle counter into a monotonic value."""
    out, wraps, prev = [], 0, None
    for r in records:
        if prev is not None and r[0] < prev:
            wraps += 1
        prev = r[0]
        out.append(r[0] + wraps * (1 << 32))
    return out


def estimate_hz(records, cycles):
    """CPU clock from the heartbeats, and the time they span in ms."""
    hb = [(c, r[5]) for r, c in zip(records, cycles) if r[1] in (ord("Y"), ord("H"))]
    if len(hb) < 2:
        return DEFAULT_HZ, 0
    (c0, m0), (c1, m1) = hb[0], hb[-1]
    if m1 <= m0:
        return DEFAULT_HZ, 0
    return (c1 - c0) * 1000.0 / (m1 - m0), m1 - m0


def main():
    ap = argparse.ArgumentParser(description="Capture a channel knob log")
    ap.add_argument("port", help="serial port of the radio, for example COM10")
    ap.add_argument("outfile", help="CSV file to write")
    ap.add_argument("--label", default="", help="name of the session")
    ap.add_argument(
        "--max-seconds", type=float, default=180.0, help="longest session (default 180)"
    )
    args = ap.parse_args()

    ser = serial.Serial(args.port, 115200, timeout=0.05)
    ser.reset_input_buffer()

    records, cycles = [], []
    state = {
        "buf": b"",
        "wraps": 0,
        "prev": None,
        "hz": DEFAULT_HZ,
        "enters": [],
        "ended_by": "timeout",
        "started": False,
    }

    def ingest(recs):
        for r in recs:
            if state["prev"] is not None and r[0] < state["prev"]:
                state["wraps"] += 1
            state["prev"] = r[0]
            c = r[0] + state["wraps"] * (1 << 32)
            records.append(r)
            cycles.append(c)
            if r[1] == ord("H"):
                state["started"] = True
            if r[1] == ord("K") and r[2] == 1:
                state["enters"].append(c)
                state["hz"], _ = estimate_hz(records, cycles)
                e = state["enters"]
                if len(e) >= 3 and (e[-1] - e[-3]) / state["hz"] < 1.5:
                    state["ended_by"] = "enter x3"

    def pump():
        state["buf"] += ser.read(4096)
        recs, state["buf"] = parse_frames(state["buf"])
        ingest(recs)

    # The port may have just been opened or the radio may be drawing: retry
    t0 = time.time()
    while not state["started"] and time.time() - t0 < 10:
        ser.write(b"S")
        t1 = time.time()
        while time.time() - t1 < 1.0 and not state["started"]:
            pump()
    if not state["started"]:
        print("No answer from the radio: is the knob logger firmware running?")
        sys.exit(2)

    print(f"Logging '{args.label}' on {args.port}, ENTER x3 ends the session", flush=True)
    stop_file = args.outfile + ".stop"
    t_start = time.time()
    while time.time() - t_start < args.max_seconds and state["ended_by"] == "timeout":
        pump()
        if os.path.exists(stop_file):
            state["ended_by"] = "stop file"
            os.remove(stop_file)

    ser.write(b"X")
    t_end = time.time() + 1.5
    while time.time() < t_end:
        pump()
    ser.close()

    hz, span_ms = estimate_hz(records, cycles)
    base = cycles[0] if cycles else 0
    with open(args.outfile, "w", encoding="utf-8") as f:
        for r, c in zip(records, cycles):
            t_us = (c - base) * 1e6 / hz
            f.write(f"{t_us:.1f},{chr(r[1])},{r[2]},{r[3]},{r[5]}\n")

    kinds = {}
    for r in records:
        kinds[chr(r[1])] = kinds.get(chr(r[1]), 0) + 1
    meta = {
        "label": args.label,
        "port": args.port,
        "records": len(records),
        "record_types": kinds,
        "clock_hz_estimate": hz,
        "heartbeat_span_ms": span_ms,
        "ended_by": state["ended_by"],
        "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    }
    with open(args.outfile + ".json", "w", encoding="utf-8") as f:
        json.dump(meta, f)
    print(json.dumps(meta))


if __name__ == "__main__":
    main()
