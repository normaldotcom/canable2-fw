#!/usr/bin/env python3
"""
Bench self-test for the canable2-fw "silentfix" build.

Opens the CANable's serial port, sends slcan commands and checks each reply:
  "\\r" = success, "\\a" = refused/failed.
Verifies that '?' reports MODE=SILENT (and RO=1 for the READONLY build) and
that transmit commands are refused.

Usage:  python3 slcan_selftest.py [/dev/cu.usbmodemXXXX] [--normal-build]
        (port is auto-detected by USB ID ad50:60c4 if omitted)

Requires: pip install pyserial
BENCH USE ONLY - do not run this connected to a vehicle.
"""
import sys
import time

import serial
import serial.tools.list_ports

VID, PID = 0xAD50, 0x60C4
FRAME_CHARS = b"tTrRdDbB"


def find_port():
    for p in serial.tools.list_ports.comports():
        if p.vid == VID and p.pid == PID:
            return p.device
    sys.exit("CANable not found (USB %04x:%04x). Pass the port explicitly." % (VID, PID))


def read_reply(ser, timeout=1.0):
    """Return the next reply token: b'\\a', or a line ending in b'\\r'.
    Received CAN frames (t.../T.../b... lines) are printed and skipped."""
    buf = b""
    deadline = time.time() + timeout
    while time.time() < deadline:
        c = ser.read(1)
        if not c:
            continue
        if c == b"\a" and not buf:
            return c
        buf += c
        if c == b"\r":
            if len(buf) > 4 and buf[0:1] in [bytes([x]) for x in FRAME_CHARS]:
                print("    (rx frame: %s)" % buf.decode(errors="replace").strip())
                buf = b""
                continue
            return buf
    return None  # timeout


def cmd(ser, text, expect=None):
    ser.write(text.encode() + b"\r")
    reply = read_reply(ser)
    shown = {None: "<timeout>", b"\r": "\\r (OK)", b"\a": "\\a (REFUSED)"}.get(
        reply, repr(reply.decode(errors="replace")) if reply else "")
    status = ""
    if expect is not None:
        ok = (reply == expect) if isinstance(expect, bytes) else (reply is not None and expect(reply))
        status = "PASS" if ok else "FAIL"
        results.append((text, ok))
    print("%-24s -> %-60s %s" % (text, shown, status))
    return reply


results = []


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    readonly = "--normal-build" not in sys.argv
    port = args[0] if args else find_port()
    print("Port: %s   expecting %s build\n" % (port, "READONLY" if readonly else "normal"))

    with serial.Serial(port, 115200, timeout=0.05) as ser:
        ser.reset_input_buffer()

        cmd(ser, "C", b"\r")                       # close (always OK)
        if readonly:
            cmd(ser, "M0", b"\a")                  # normal mode must be refused
        cmd(ser, "M1", b"\r")                      # silent mode
        cmd(ser, "S6", b"\r")                      # 500 kbit/s
        cmd(ser, "S", b"\a")                       # missing argument
        cmd(ser, "O", b"\r")                       # open
        cmd(ser, "O", b"\a")                       # already open
        cmd(ser, "S4", b"\a")                      # can't change bitrate while open
        cmd(ser, "?", lambda r: b"MODE=SILENT" in r and b"BUS=OPEN" in r
            and b"HW=MON" in r and (b"RO=1" in r or not readonly))
        cmd(ser, "V", lambda r: b"silentfix" in r and (b"-RO" in r or not readonly))
        cmd(ser, "t1238DEADBEEF00000001", b"\a")   # transmit must be refused
        cmd(ser, "T123456788DEADBEEF00000001", b"\a")
        cmd(ser, "r1230", b"\a")
        cmd(ser, "b1238DEADBEEF00000001", b"\a")

        print("\nListening 3 s for received frames (bench node should be transmitting)...")
        end = time.time() + 3
        while time.time() < end:
            read_reply(ser, timeout=0.2)

        cmd(ser, "C", b"\r")
        cmd(ser, "?", lambda r: b"BUS=CLOSED" in r and b"HW=INIT" in r)

    failed = [t for t, ok in results if not ok]
    print("\n%d/%d checks passed" % (len(results) - len(failed), len(results)))
    if failed:
        print("FAILED: " + ", ".join(failed))
        sys.exit(1)


if __name__ == "__main__":
    main()
