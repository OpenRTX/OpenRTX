#!/usr/bin/env python3
#
# SPDX-FileCopyrightText: Copyright 2020-2026 OpenRTX Contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later
#

"""
Check a radio's USB serial port, with the radio running tests/platform/vcom_test.c.

Needs pyserial. Takes about 20 seconds; ends by asking for the checks a
program can't do.
"""

import argparse
import os
import sys
import time

import serial
from serial.tools import list_ports

STREAM_SIZE = 1024 * 256
ECHO_ROUNDS = 100
results = []


def check(name, passed, detail=""):
    results.append(passed)
    print(f"{'PASS' if passed else 'FAIL'}  {name}{': ' + detail if detail else ''}")


def quiet_input(port, seconds=0.3):
    """Discard the dots and whatever else the radio has sent so far."""
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        port.read(4096)


def answer(port, command, size, seconds=5):
    """Send a command and return its answer, skipping the dots around it."""
    port.write(command)
    data = b""
    end = time.monotonic() + seconds
    while len(data) < size and time.monotonic() < end:
        data += port.read(4096)
        if size != STREAM_SIZE:
            data = data.lstrip(b".")
    return data


def counters(port):
    port.write(b"c")
    data = b""
    end = time.monotonic() + 3
    while time.monotonic() < end:
        data += port.read(4096)
        for line in data.split(b"\n")[:-1]:
            fields = line.replace(b".", b" ").split()
            if len(fields) >= 4:
                return [int(x) for x in fields[-4:]]
    sys.exit("The radio does not answer: is it running vcom_test?")


def open_port(path, dtr=True):
    port = serial.Serial()
    port.port = path
    port.baudrate = 115200
    port.timeout = 0.05
    port.dtr = dtr
    port.open()
    return port


def check_identity(path):
    info = next((p for p in list_ports.comports() if p.device == path), None)
    if info is None:
        check("the port is a USB device", False, path)
        return
    print(f"      {info.vid:04X}:{info.pid:04X} {info.manufacturer} {info.product} {info.serial_number}")
    serial_number = info.serial_number or ""
    check("the serial number is a 96-bit unique ID",
          len(serial_number) == 24 and len(set(serial_number)) > 2, serial_number)


def check_open_time(path):
    start = time.monotonic()
    open_port(path).close()
    elapsed = time.monotonic() - start
    check("the port opens without a delay", elapsed < 1, f"{elapsed * 1000:.0f} ms")


def check_echo(port):
    quiet_input(port)
    for size in (1, 63, 64, 65, 128, 255):
        data = bytes(0x80 | (b & 0x7F) for b in os.urandom(size))
        received = answer(port, b"e" + bytes([size]) + data, size)
        check(f"echo of {size} bytes", received[:size] == data)

    good = 0
    for _ in range(ECHO_ROUNDS):
        data = bytes(0x80 | (b & 0x7F) for b in os.urandom(255))
        good += answer(port, b"e\xff" + data, 255)[:255] == data
    check("back-to-back packets arrive intact", good == ECHO_ROUNDS, f"{good} of {ECHO_ROUNDS}")


def check_stream(port):
    quiet_input(port)
    start = time.monotonic()
    data = answer(port, b"s", STREAM_SIZE, 20)
    elapsed = time.monotonic() - start
    expected = bytes(range(256)) * (STREAM_SIZE // 256)
    position = data.find(expected[:256])
    if 0 <= position < 256 and len(data) < STREAM_SIZE + position:
        data += port.read(position + 64)
    check("stream arrives complete and in order",
          position >= 0 and data[position:position + STREAM_SIZE] == expected,
          f"{len(data) / elapsed / 1024:.0f} KiB/s")


def check_not_reading(port):
    quiet_input(port)
    counters(port)
    port.write(b"z")
    port.write(b"s")
    time.sleep(3)       # Not reading: the OS buffers some, then the radio stalls
    quiet_input(port, 1)
    sent, _, stalled, longest = counters(port)
    if stalled == 0:
        print("SKIP  a host that does not read: this OS read everything ahead")
        return
    check("a host that does not read costs one timeout", 450 <= longest <= 700,
          f"longest write {longest} ms, {stalled} failed, {sent} sent")


def check_closed(path):
    port = open_port(path)
    quiet_input(port)
    port.write(b"z")
    time.sleep(0.2)
    port.close()
    time.sleep(2)
    port = open_port(path)
    first = port.read(4096)
    _, no_host, _, longest = counters(port)
    check("output is dropped while the port is closed", no_host >= 10 and longest < 50,
          f"{no_host} dropped, longest write {longest} ms")
    check("no backlog on opening the port", len(first) <= 64, f"{len(first)} bytes")
    port.close()


def check_dtr_low(path):
    port = open_port(path, dtr=False)
    time.sleep(0.3)
    port.reset_input_buffer()
    data = bytes(range(0x80, 0x90))
    received = answer(port, b"e" + bytes([len(data)]) + data, len(data))
    check("a host with DTR low is answered", received[:len(data)] == data)
    port.rts = True
    time.sleep(0.1)
    port.rts = False
    time.sleep(0.1)
    quiet_input(port)
    received = answer(port, b"e" + bytes([len(data)]) + data, len(data))
    check("and still is after it toggles RTS", received[:len(data)] == data)
    port.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="serial port, such as /dev/ttyACM0 or COM5")
    path = parser.parse_args().port

    check_identity(path)
    check_open_time(path)
    port = open_port(path)
    check_echo(port)
    check_stream(port)
    check_not_reading(port)
    port.close()
    check_closed(path)
    check_dtr_low(path)

    print(f"\n{results.count(True)} passed, {results.count(False)} failed")
    print("\nBy hand:")
    print("- pull the cable during a stream, plug it back in and run this again")
    print("- switch the radio off with the cable in: it must stay off")
    sys.exit(0 if all(results) else 1)


if __name__ == "__main__":
    main()
