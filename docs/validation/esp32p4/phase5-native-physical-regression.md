# Phase 5 clean-image physical regression

| Field | Value |
| --- | --- |
| Scope | Native Linux 6.18 RV32 NOMMU on CPU0: periodic 250 Hz and high-resolution one-shot. |
| Target | Waveshare ESP32-P4-Module-DEV-KIT, ESP32-P4 v1.3, bench UART at 115200 baud. |
| Inputs | [Clean-built P4IMG candidates](phase5-native-clean-build.md#results), archived Linux-entry loader, retained DTB and initramfs. |
| Baseline | [Earlier periodic and one-shot qualification](phase5-linux-systimer.md#dedicated-physical-run). |
| Evidence | Local `backups/phase5-native-regression.lDwnSV/`. |

## Procedure and acceptance

The owner authorized writing the application loader at `0x10000` and
the two kernels in sequence at `0x110000`, and leaving one-shot
installed after a PASS. Before writing, verify the connected chip
identity and partition table against the Phase 4 reference. Verify
resident DTB and initramfs in flash against the shared artifacts.
Read back and hash the full contiguous 5 MiB span of the factory
and kernel partitions. Check that the factory portion matches the
verified DEBUG96 recovery image. Preserve the bootloader, partition
table, DTB and initramfs in place.

For each named profile, the harness captures from a single POWERON
through a responsive root shell. Require the exact three P4IMG
header CRCs and the three loaded PSRAM CRCs, Linux 6.18 and the
`/sbin/init` marker. Check that Linux selected `esp32p4-systimer`
and `esp32p4-clockevent` on IRQ27 with the expected tick and event
modes. Abort on any recognized timer failure, panic or extra reset.

- Periodic mode uses three 30-second independent host intervals.
  Require each IRQ27 rate to fall within 245–255 interrupts per
  second, using shell built-ins for the sampling markers.
- One-shot mode requires high-resolution operation, completion
  of 120 one-second sleeps, advancing uptime, IRQ27 and event
  counts, and unchanged hang count.

On failure, restore and verify the full saved span. The bench harness
does not write the second-stage bootloader or partition table. After
both workloads pass, retain the verified one-shot loadout and exit
the monitor. No kernel changes are assumed by this procedure. The
historical IPC pipeline stall is a separate workload.

From the project root, after authorization, run the archived board
script with the evidence directory as its only argument. The Python
harness opens the serial port exclusively and uses one handle per
candidate. The host timestamps the received markers and allows for
transport and UART latency in the periodic observation band.

## Initial run and corrected measurement procedure

The initial periodic image booted and passed all image CRC and
native timing selection checks. The host timed out waiting for the
first sampling marker after sending a shell group that redirected
`/proc/interrupts` to built-in `read` commands. No marker or
subsequent prompt appeared within the 12-second bound. This attempt
is **FAIL** for workload completion. It does not isolate a timer,
shell or process-management cause. The full original factory and
kernel span were restored and verified. The failed trace remains
in the initial evidence directory.

The retry retains the same binaries and acceptance criteria and uses
the earlier physically validated `busybox cat /proc/interrupts`
command for periodic sampling. The host timestamps and parses IRQ27
from the received report. It re-verifies the previous full recovery
image against the connected board before writing and keeps separate
evidence in `backups/phase5-native-regression-retry.EN41zA/`.

## Periodic retry

**PASS.** Linux 6.18 selected the native SYSTIMER and IRQ27 clockevent
in periodic mode and reached a responsive root prompt. These are
independent host timer windows measured between serial markers:

| Window | IRQ27 delta | Host seconds | IRQ/s |
| --- | ---: | ---: | ---: |
| 1 | 7,516 | 30.060 | 250.033 |
| 2 | 7,515 | 30.059 | 250.009 |
| 3 | 7,515 | 30.060 | 250.003 |

Uptime advanced from 2.48 to 93.10 s. IRQ27 advanced from 593 to
23,247 between the full snapshots, including command overhead and
time outside the three measurement windows. The loader reported
periodic kernel PSRAM CRC32 `0x44777fe1`.

## One-shot and final board state

**PASS.** The freshly built one-shot kernel reported PSRAM CRC32
`0x35056f2d` and selected the native SYSTIMER, IRQ27 and the
high-resolution event handler. All 120 one-second sleeps returned.
Uptime advanced from 2.51 to 127.64 s, IRQ27 from 568 to 2,131 and
`.nr_events` from 540 to 2,103. The `.nr_hangs` counter stayed at
zero. Both corrected runs reached a responsive root prompt and
captured exactly one POWERON apiece.

The Linux-entry loader and one-shot kernel remain installed.
The installer verified both against flash by digest and verified
that the initramfs and DTB already in flash matched the shared
images. The final captured state is the responsive root shell.
The host serial port is free. To observe a new boot, open the
port and press the board RESET button:

```bash
picocom --baud 115200 --databits 8 --parity n --stopbits 1 --flow n \
    --noreset --lower-dtr --lower-rts /dev/ttyACM0
```

The previous 5 MiB recovery span remains in both run directories
with SHA-256 `1718c9bc37c71aa5711efa67284ec17b2486543cd460a1ff913bc37de4777190`.
Both capture manifests verified. The retry changed the host
sampling method, with no kernel source changes. The initial shell
stall is unresolved. The historical pipeline stall and longer
Linux soak remain outside the observed PASS.

## Concurrent processes smoke test

**PASS** on the installed one-shot image in a subsequent serial
session. Four BusyBox `sleep 3` children were started in the
background before any wait. Four distinct PIDs were captured and
each per-PID `wait` returned zero. The host measured 3.193 s from
sending the start sequence through receiving the wait statuses.
The bounded `busybox printf | busybox tail -n 1` pipe delivered the
expected line and returned zero. IRQ27 advanced from 566 to 654
and the shell accepted a final uptime and IRQ readback.

Evidence is in `backups/phase5-concurrency.VWotiW/`. The scope
covers concurrent process creation, blocking, wakeup, reaping and
short pipe delivery on CPU0. It does not qualify CPU-bound fairness,
sustained concurrent loads or the historical `dmesg | tail` stall.
