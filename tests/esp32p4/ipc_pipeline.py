#!/usr/bin/env python3
"""Exercise the historical dmesg pipeline and check producer and consumer status."""

import argparse
from pathlib import Path
import re
import termios

import serial

from oneshot_soak import Console


def checked_pipeline(console, pipeline, label, timeout=15):
    console.send(
        f"set -o pipefail; {pipeline}; rc=$?; "
        f"printf 'P4%s %s\\n' '{label}' \"$rc\""
    )
    data, status = console.wait(
        rb"^P4" + label.encode() + rb" (\d+)\r?\n", timeout
    )
    if status[1] != b"0" or re.search(rb"^rst:", data, re.M):
        raise RuntimeError(f"{label} failed, pipeline status {status[1]!r}")
    console.wait(rb"~ # ", 10)
    return data


def run(console, iterations, quiet=False):
    console.send("")
    console.prompt(30)
    if quiet:
        checked_pipeline(
            console,
            "printf 'N\\n' >/sys/module/printk/parameters/ignore_loglevel && "
            "printf '4\\n' >/proc/sys/kernel/printk",
            "QUIET",
        )
    console.command("/bin/busybox uname -a; /bin/busybox cat /proc/cmdline", "KERNEL")

    short = checked_pipeline(
        console,
        "/bin/busybox printf 'P4PIPE-DATA\\n' | /bin/busybox tail -n 1",
        "SHORT",
    )
    if not re.search(rb"^P4PIPE-DATA\r?$", short, re.M):
        raise RuntimeError("Missing short-pipe payload")

    # A deliberately failing producer verifies that the shell propagates its status.
    console.send(
        "set -o pipefail; /bin/busybox false | /bin/busybox true; "
        "printf 'P4%s %s\\n' PIPEFAIL \"$?\""
    )
    console.wait(rb"^P4PIPEFAIL 1\r?\n", 10)
    console.wait(rb"~ # ", 10)

    checked_pipeline(console, "/bin/busybox dmesg >/dev/null", "DIRECT")
    output = checked_pipeline(console, "/bin/busybox dmesg | /bin/busybox tail -n 5", "DMESG")
    if not re.search(rb"^\[\s*\d+\.\d+\]", output, re.M):
        raise RuntimeError("Missing kernel log payload")

    # Keep one guest loop so UART input does not interrupt the stress workload.
    console.send(
        "i=1; "
        f'while [ "$i" -le {iterations} ]; do '
        "printf 'P4%s %s\\n' START \"$i\"; "
        "/bin/busybox dmesg | /bin/busybox tail -n 40 >/dev/null; rc=$?; "
        "printf 'P4%s %s %s\\n' END \"$i\" \"$rc\"; "
        '[ "$rc" -eq 0 ] || break; i=$((i + 1)); done'
    )
    for index in range(1, iterations + 1):
        start, _ = console.wait(rb"^P4START " + str(index).encode() + rb"\r?\n", 15)
        result, status = console.wait(
            rb"^P4END " + str(index).encode() + rb" (\d+)\r?\n", 15
        )
        if status[1] != b"0" or re.search(rb"^rst:", start + result, re.M):
            raise RuntimeError(f"Pipeline iteration {index} failed, status {status[1]!r}")
    console.wait(rb"~ # ", 10)

    after = console.command("/bin/busybox cat /proc/uptime /proc/interrupts", "AFTER")
    if not re.search(rb"^\d+\.\d+ \d+\.\d+\r?$", after, re.M):
        raise RuntimeError("Missing post-run uptime")
    if not re.search(rb"^ *(?:CPU0|\d+:)", after, re.M):
        raise RuntimeError("Missing post-run interrupt counters")
    console.record("PASS", iterations=iterations, quiet_console=quiet)
    print(f"PASS: short pipe, dmesg pipe and {iterations} redirected pipelines")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--iterations", type=int, default=100)
    parser.add_argument("--quiet-console", action="store_true",
                        help="lower kernel console verbosity for the running Linux session")
    args = parser.parse_args()
    if args.iterations < 1:
        parser.error("--iterations must be positive")

    args.out.mkdir(parents=True, exist_ok=True)
    port = serial.Serial(baudrate=115200, timeout=0.15, exclusive=True)
    port.port, port.dtr, port.rts = args.port, False, False
    with (args.out / "serial.log").open("xb") as log, (args.out / "events.jsonl").open("x") as events:
        with port:
            attrs = termios.tcgetattr(port.fileno())
            attrs[2] &= ~termios.HUPCL
            termios.tcsetattr(port.fileno(), termios.TCSANOW, attrs)
            console = Console(port, log, events)
            try:
                run(console, args.iterations, args.quiet_console)
            except (TimeoutError, RuntimeError) as error:
                console.record("FAIL", error=str(error))
                raise


if __name__ == "__main__":
    main()
