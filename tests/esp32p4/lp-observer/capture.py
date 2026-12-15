"""Capture the autonomous LP observer and verify a single RWDT recovery."""

import argparse
import re
import termios
import time
from pathlib import Path

import serial

RESULT = re.compile(rb"^P4LP RESULT (\S+)\r?\n", re.M)
ARM = re.compile(rb"^P4LP ARM park=([0-9a-f]+)-([0-9a-f]+) fr=([0-9a-f]+)\r?$", re.M)
RECOVER = re.compile(
    rb"^P4LP RECOVER phase=([0-9a-f]+) request=([0-9a-f]+) pc=([0-9a-f]+) "
    rb"sp=([0-9a-f]+) last_exception=([0-9a-f]+) check=([0-9a-f]+) "
    rb"fr_before=([0-9a-f]+) fr_after=([0-9a-f]+)\r?$", re.M)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--port", default="/dev/ttyACM0")
    args = parser.parse_args()
    port = serial.Serial(baudrate=115200, timeout=0.15, exclusive=True)
    port.port, port.dtr, port.rts = args.port, False, False
    data = b""
    deadline = time.monotonic() + 55
    with port, args.log.open("xb") as log:
        attrs = termios.tcgetattr(port.fileno())
        attrs[2] &= ~termios.HUPCL
        termios.tcsetattr(port.fileno(), termios.TCSANOW, attrs)
        while time.monotonic() < deadline:
            block = port.read(port.in_waiting or 1)
            log.write(block)
            log.flush()
            data += block
            if RESULT.search(data):
                break

    outcome = RESULT.search(data)
    if not outcome or outcome[1] != b"PASS":
        raise ValueError(f"No retained LP observer PASS: {data[-900:]!r}")
    arms, samples = list(ARM.finditer(data)), list(RECOVER.finditer(data))
    if len(arms) != 1 or len(samples) != 1:
        raise ValueError("Expected one arm and one recovery")
    arm, sample = arms[0], samples[0]
    reasons = re.findall(rb"^rst:0x([0-9a-f]+)", data[arm.end():sample.start()], re.M)
    if reasons != [b"9"]:
        raise ValueError(f"Expected a single RWDT, observed {reasons!r}")
    start, end, expected_hash = (int(value, 16) for value in arm.groups())
    phase, token, pc, sp, exception_pc, check, before, after = (
        int(value, 16) for value in sample.groups())
    if (phase != 0x50344F4B or token != 0x42525034 or not start <= pc < end or not sp
            or check != (token ^ pc ^ sp ^ exception_pc ^ before ^ phase)
            or before != expected_hash or after != expected_hash):
        raise ValueError("Retained snapshot does not match the armed CPU0 range or Flight Recorder hash")
    print(sample[0].decode().strip())
    print("PASS: LP observed CPU0 in the parked RV32 loop and retained the sample over one RWDT")


if __name__ == "__main__":
    main()
