#!/usr/bin/env python3
"""Run the Phase 5 mixed-process clockevent workload on an installed one-shot image."""

import argparse
import json
from pathlib import Path
import re
import termios
import time

import serial


class Console:
    def __init__(self, port, log, events):
        self.port = port
        self.log = log
        self.events = events
        self.pending = b""

    def record(self, action, **fields):
        print(json.dumps({"time": time.monotonic(), "action": action, **fields}),
              file=self.events, flush=True)

    def send(self, command):
        self.record("send", command=command)
        self.port.write(command.encode() + b"\r")

    def wait(self, pattern, seconds):
        deadline = time.monotonic() + seconds
        data, self.pending = self.pending, b""
        while time.monotonic() < deadline:
            if re.search(rb"Kernel panic|\[P4TIMER\] (?:FAIL|HALTED)", data):
                raise RuntimeError("Kernel reported a fatal condition")
            match = re.search(pattern, data, re.M)
            if match:
                self.pending = data[match.end():]
                self.record("match", text=match[0].decode(errors="replace"))
                return data[:match.end()], match
            chunk = self.port.read(self.port.in_waiting or 1)
            self.log.write(chunk)
            self.log.flush()
            data += chunk
        raise TimeoutError(pattern)

    def prompt(self, seconds=10):
        _, match = self.wait(rb"p4linux-p4 login:|~ # ", seconds)
        if b"login:" in match[0]:
            self.send("root")
            self.wait(rb"~ # ", 15)

    def command(self, command, marker, seconds=15):
        self.send(f"{command}; printf 'P4%s\\n' '{marker}'")
        data, _ = self.wait(rb"^P4" + marker.encode() + rb"\r?$", seconds)
        if re.search(rb"^rst:", data, re.M):
            raise RuntimeError(f"Unexpected reboot in {marker}")
        self.prompt()
        return data


def metric(data, pattern):
    match = re.search(pattern, data, re.M)
    if not match:
        raise RuntimeError(f"Missing telemetry: {pattern!r}")
    return match[1]


def snapshot(console, marker):
    data = console.command(
        "/bin/busybox cat /sys/devices/system/clocksource/clocksource0/current_clocksource "
        "/proc/uptime /proc/interrupts /proc/timer_list", marker
    )
    for pattern in (
        rb"^esp32p4-systimer\r?$",
        rb"^Clock Event Device: esp32p4-clockevent\r?$",
        rb"^Tick Device: mode:\s+1\r?$",
        rb"^ mode:\s+3\r?$",
        rb"\.hres_active\s+: 1\r?$",
    ):
        if not re.search(pattern, data, re.M):
            raise RuntimeError(f"Wrong native clockevent profile: {pattern!r}")

    state = {
        "uptime": float(metric(data, rb"^(\d+\.\d+) \d+\.\d+\r?$")),
        "irq27": int(metric(data, rb"^ *27: +(\d+) .*esp32p4-systimer")),
        "events": int(metric(data, rb"\.nr_events\s+: (\d+)")),
        "hangs": int(metric(data, rb"\.nr_hangs\s+: (\d+)")),
    }
    console.record("snapshot", label=marker, **state)
    return state


def cpu_ticks(console, pids, marker):
    paths = " ".join(f"/proc/{pid}/stat" for pid in pids)
    data = console.command(f"/bin/busybox cat {paths}", marker)
    ticks = {}
    for line in data.splitlines():
        match = re.match(rb"^(\d+) \(yes\) (.*)$", line)
        if match:
            # After the parenthesized comm, field 3 is at index 0.
            fields = match[2].split()
            ticks[int(match[1])] = int(fields[11]) + int(fields[12])
    if set(ticks) != set(pids):
        raise RuntimeError(f"Missing CPU worker accounting: {ticks!r}")
    console.record("cpu ticks", label=marker, ticks=ticks)
    return ticks


def run(console, seconds):
    console.send("")
    console.prompt(30)
    console.command("echo N > /sys/module/printk/parameters/ignore_loglevel; "
                    "echo 4 > /proc/sys/kernel/printk", "QUIET")
    before = snapshot(console, "BEFORE")
    if before["hangs"] != 0:
        raise RuntimeError("High-resolution timer already reports a hang")

    # The guest supervisor provides a cleanup deadline if the host disconnects.
    console.send(
        "/bin/busybox yes >/dev/null & a=$!; /bin/busybox yes >/dev/null & b=$!; "
        f"(i=0; while [ \"$i\" -lt {seconds} ]; do /bin/busybox sleep 1 || exit 1; "
        "i=$((i + 1)); done) & c=$!; "
        f"(i=0; while [ \"$i\" -lt {seconds} ]; do /bin/busybox sleep 1 || exit 1; "
        "i=$((i + 1)); done) & d=$!; "
        f"(/bin/busybox sleep {seconds + 90} & timer=$!; "
        "trap 'kill -TERM \"$timer\" 2>/dev/null; wait \"$timer\" 2>/dev/null; exit 0' TERM; "
        "wait \"$timer\" && kill -TERM \"$a\" \"$b\" \"$c\" \"$d\" 2>/dev/null) & guard=$!; "
        "printf 'P4%s %s %s %s %s\\n' WORKERS \"$a\" \"$b\" \"$c\" \"$d\""
    )
    _, workers = console.wait(rb"^P4WORKERS (\d+) (\d+) (\d+) (\d+)\r?$", 12)
    start = time.monotonic()
    pids = tuple(map(int, workers.groups()))
    if len(set(pids)) != 4:
        raise RuntimeError(f"Expected four distinct worker PIDs: {pids!r}")
    console.prompt()
    first = cpu_ticks(console, pids[:2], "CPU0")

    for checkpoint in range(1, seconds // 30 + 1):
        time.sleep(max(0, start + checkpoint * 30 - time.monotonic()))
        current = cpu_ticks(console, pids[:2], f"CPU{checkpoint}")
        if any(current[pid] <= first[pid] for pid in pids[:2]):
            raise RuntimeError(f"A CPU worker stopped accruing CPU time: {current!r}")
        first = current

    console.send(
        "kill -TERM \"$a\" \"$b\"; wait \"$a\"; sa=$?; wait \"$b\"; sb=$?; "
        "wait \"$c\"; sc=$?; wait \"$d\"; sd=$?; "
        "kill -TERM \"$guard\" 2>/dev/null; wait \"$guard\" 2>/dev/null; "
        "printf 'P4%s %s %s %s %s\\n' WAIT \"$sa\" \"$sb\" \"$sc\" \"$sd\""
    )
    _, status = console.wait(rb"^P4WAIT (\d+) (\d+) (\d+) (\d+)\r?$", 65)
    elapsed = time.monotonic() - start
    if tuple(map(int, status.groups())) != (143, 143, 0, 0):
        raise RuntimeError(f"Unexpected worker exit statuses: {status.groups()!r}")
    if not seconds <= elapsed <= seconds + 65:
        raise RuntimeError(f"Unexpected workload duration: {elapsed:.3f}s")
    console.prompt()
    after = snapshot(console, "AFTER")
    if (after["uptime"] - before["uptime"] < seconds or after["irq27"] <= before["irq27"]
            or after["events"] <= before["events"] or after["hangs"] != before["hangs"]):
        raise RuntimeError(f"Clockevent regression: {before!r} -> {after!r}")
    console.record("PASS", seconds=elapsed, pids=pids, before=before, after=after)
    print(f"PASS: four workers, {elapsed:.3f}s, IRQ27 {before['irq27']} -> {after['irq27']}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--seconds", type=int, default=180)
    args = parser.parse_args()
    if args.seconds < 30 or args.seconds > 3600 or args.seconds % 30:
        parser.error("--seconds must be a multiple of 30 between 30 and 3600")

    args.out.mkdir(parents=True, exist_ok=True)
    port = serial.Serial(baudrate=115200, timeout=0.15, exclusive=True)
    port.port, port.dtr, port.rts = args.port, False, False
    with (args.out / "serial.log").open("xb") as log, (args.out / "events.jsonl").open("x") as events:
        with port:
            attrs = termios.tcgetattr(port.fileno())
            attrs[2] &= ~termios.HUPCL
            termios.tcsetattr(port.fileno(), termios.TCSANOW, attrs)
            run(Console(port, log, events), args.seconds)


if __name__ == "__main__":
    main()
