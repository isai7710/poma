#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = ["pyserial>=3.5"]
# ///
"""Set the DS3231 to this laptop's local time, through tools/set_clock/.

    uv run tools/set_clock.py [PORT]   # default: the only /dev/cu.usbmodem*
    uv run tools/set_clock.py --at "2026-12-27 03:59:00"   # testing only

Upload tools/set_clock/set_clock.ino first and close any serial monitor (only
one program can hold the port). The board prints "READY" once a second; this
script waits for that, waits for the start of the next whole second, and
sends the time, so the clock ends up within a fraction of a second. The
board then prints its checks (lost power, SQW pull-up) and what it now reads.

Local time, not UTC, and daylight saving is ignored (HARDWARE.md §6): set it
once and the poem change moves an hour with the seasons.

--at sets a chosen moment instead of now, to test the calendar (the 4 am
change, the start date, wrap-around). Run without --at afterwards to put the
real time back.
"""

import argparse
import glob
import sys
import time
from datetime import datetime, timedelta

import serial

parser = argparse.ArgumentParser(description="Set the DS3231 through tools/set_clock/.")
parser.add_argument("port", nargs="?", help="serial port (default: the only /dev/cu.usbmodem*)")
parser.add_argument("--at", type=datetime.fromisoformat, metavar='"YYYY-MM-DD HH:MM:SS"',
                    help="set this moment instead of the current time (testing)")
args = parser.parse_args()

if args.port:
    port = args.port
else:
    # The number after usbmodem changes with the USB socket and hub used.
    ports = glob.glob("/dev/cu.usbmodem*")
    if len(ports) != 1:
        sys.exit(f"Found {len(ports)} /dev/cu.usbmodem* ports; name one: {ports}")
    port = ports[0]
print(f"port:  {port}")

with serial.Serial(port, 115200, timeout=10) as ser:
    while True:
        line = ser.readline().decode(errors="replace").strip()
        if not line:
            sys.exit("No READY from the board. Is set_clock.ino uploaded?")
        if line == "READY":
            break
        print(f"board: {line}")

    # Send at a second boundary, stamped with the second that is starting.
    target = datetime.now().replace(microsecond=0) + timedelta(seconds=1)
    time.sleep(max(0.0, (target - datetime.now()).total_seconds()))
    if args.at:
        target = args.at
    ser.write(f"SET {target:%Y-%m-%d %H:%M:%S}\n".encode())
    print(f"sent:  {target:%Y-%m-%d %H:%M:%S}" + ("   (test time, not now)" if args.at else ""))

    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        line = ser.readline().decode(errors="replace").strip()
        if line and line != "READY":
            print(f"board: {line}")
        if line.startswith("Done") or line.startswith("ERROR"):
            break
