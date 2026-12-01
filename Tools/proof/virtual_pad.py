#!/usr/bin/env python3
# A virtual Xbox 360 controller through Linux uinput, for automated controller checks (First
# Direction section 22: "Automated controller flows use a virtual Xbox pad through uinput").
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   python3 -I Tools/proof/virtual_pad.py [--press-at S] [--every S] [--unplug-at S] [--log FILE]
#
# Plugs in a pad that SDL recognises as an Xbox 360 controller (045e:028e). It taps A at
# --press-at seconds and again every --every seconds, so the game sees the controller as the device
# in use. At --unplug-at seconds it unplugs the pad by destroying the device, which is what a pulled
# cable or a pad that switches off looks like to the game. Needs write access to /dev/uinput.
# Standard library only.
import argparse
import fcntl
import os
import struct
import sys
import time

UI_SET_EVBIT = 0x40045564
UI_SET_KEYBIT = 0x40045565
UI_SET_ABSBIT = 0x40045567
UI_DEV_CREATE = 0x5501
UI_DEV_DESTROY = 0x5502
EV_SYN, EV_KEY, EV_ABS = 0x00, 0x01, 0x03
BUTTONS = [0x130, 0x131, 0x133, 0x134, 0x136, 0x137, 0x13A, 0x13B, 0x13C, 0x13D, 0x13E]  # A B X Y LB RB Back Start Guide LS RS
BTN_SOUTH = 0x130
STICKS = [0x00, 0x01, 0x03, 0x04]  # left X/Y, right X/Y
TRIGGERS = [0x02, 0x05]            # left and right trigger
HATS = [0x10, 0x11]


def emit(fd, kind, code, value):
    now = time.time()
    os.write(fd, struct.pack("llHHi", int(now), int((now % 1) * 1e6), kind, code, value))


def sync(fd):
    emit(fd, EV_SYN, 0, 0)


def create():
    fd = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
    fcntl.ioctl(fd, UI_SET_EVBIT, EV_KEY)
    fcntl.ioctl(fd, UI_SET_EVBIT, EV_ABS)
    for code in BUTTONS:
        fcntl.ioctl(fd, UI_SET_KEYBIT, code)
    for code in STICKS + TRIGGERS + HATS:
        fcntl.ioctl(fd, UI_SET_ABSBIT, code)
    absmax, absmin, absfuzz, absflat = [0] * 64, [0] * 64, [0] * 64, [0] * 64
    for code in STICKS:
        absmin[code], absmax[code], absfuzz[code], absflat[code] = -32768, 32767, 16, 128
    for code in TRIGGERS:
        absmax[code] = 255
    for code in HATS:
        absmin[code], absmax[code] = -1, 1
    name = b"Microsoft X-Box 360 pad".ljust(80, b"\0")
    device = name + struct.pack("HHHHI", 0x03, 0x045E, 0x028E, 0x0110, 0)
    device += struct.pack("64i", *absmax) + struct.pack("64i", *absmin) + struct.pack("64i", *absfuzz) + struct.pack("64i", *absflat)
    os.write(fd, device)
    fcntl.ioctl(fd, UI_DEV_CREATE)
    return fd


def main(argv):
    parser = argparse.ArgumentParser(description="virtual Xbox 360 pad")
    parser.add_argument("--press-at", type=float, default=3.0)
    parser.add_argument("--every", type=float, default=2.0)
    parser.add_argument("--unplug-at", type=float, default=10.0)
    parser.add_argument("--log", default="")
    args = parser.parse_args(argv)
    log = open(args.log, "a", encoding="utf-8") if args.log else sys.stdout

    def note(text):
        log.write(f"{time.strftime('%H:%M:%S')} pad: {text}\n")
        log.flush()

    fd = create()
    start = time.monotonic()
    note("plugged in (045e:028e, Microsoft X-Box 360 pad)")
    next_press = args.press_at
    try:
        while True:
            elapsed = time.monotonic() - start
            if elapsed >= args.unplug_at:
                break
            if elapsed >= next_press:
                emit(fd, EV_KEY, BTN_SOUTH, 1)
                sync(fd)
                time.sleep(0.08)
                emit(fd, EV_KEY, BTN_SOUTH, 0)
                sync(fd)
                note(f"A tapped at {elapsed:.1f} s")
                next_press += args.every
            time.sleep(0.02)
    finally:
        fcntl.ioctl(fd, UI_DEV_DESTROY)
        os.close(fd)
        note(f"unplugged at {time.monotonic() - start:.1f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
