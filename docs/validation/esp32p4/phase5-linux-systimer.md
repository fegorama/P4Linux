# Validation record — Phase 5 Linux SYSTIMER event modes

| Field | Value |
| --- | --- |
| Run identifier and observed date | Phase 5 clockevent qualification, 2026-12-10 |
| Requirement and related ADRs | Confirm IRQ 27 delivery in periodic and one-shot Linux clockevent modes and preserve the virt regression. [ADR-0002](../../decisions/ADR-0002-linux-6-18-baseline.md), [ADR-0004](../../decisions/ADR-0004-native-clic.md), [ADR-0005](../../decisions/ADR-0005-systimer-baseline.md). |
| Environment | Debian 13, RISC-V Linux GCC 14.2.0 (Debian 14.2.0-19), GNU ld 2.44. QEMU 10.0.13, RV32 virt, one hart, 32 MiB. |
| Source provenance | P4Linux `759024a` and kernel `35b257738` with pre-existing local changes. The tracked kernel delta matches `kernel-debug29.patch` from BOOT26. Source and artifact evidence is local. |
| Evidence | `backups/phase5-timer.XR7aVj/` contains the kernel diff, effective configurations, DTB comparison, QEMU log and input hashes. |
| Status | One-shot build and static qualification PASS. Paired physical qualification PASS for the exercised periodic and one-shot workloads. |

## Baseline and acceptance criteria

Both BOOT24 and BOOT26 use `HZ_PERIODIC=y`, `HZ=250` and disabled `HIGH_RES_TIMERS` and `NO_HZ`. The two BOOT26 directories contain byte-identical serial logs with SHA-256 `c6c9368030bd00c798e0ed2effdf88463f8a39603a50b392b379b680b8c6b52e`. Treat them as one capture. BOOT26 reports the native 16 MHz clocksource selected and the CLIC timer on IRQ 27. Five IRQ snapshots show 2,307 more interrupts between the first and last, with the preceding kernel timestamps about 9.2455 seconds apart. The resulting estimate of 249.5 IRQ/s uses the SYSTIMER-based kernel clock and adjacent printk timestamps. The capture ends during `busybox dmesg | busybox tail -n 5`, after earlier completed commands. The trace leaves the cause of the stall unresolved.

The two candidate configurations share BOOT26's runtime and debug options. The one-shot config enables `NO_HZ_IDLE` and `HIGH_RES_TIMERS`, which select `TICK_ONESHOT`. Keep kernel source, bootstrap, DTB and initramfs fixed when comparing modes.

- **Periodic.** Linux selects `esp32p4-systimer`. CPU0 uses `esp32p4-clockevent` in tick device mode 0, clockevent state 2. Compare IRQ 27 deltas over three ten-second idle windows against an independent host monotonic interval. Use a predeclared ±2% observation band around 250 IRQ/s for this integration check.
- **One-shot.** Linux selects the same clocksource and clockevent, with tick device mode 1, clockevent state 3 during the snapshot, and `.hres_active` equal to 1. Across 30 successful one-second sleeps, IRQ 27 and `.nr_events` must advance and `.nr_hangs` must stay constant. Confirm monotonic uptime and a responsive prompt at the end.
- **Both modes.** Capture from reset through return to the console. Record the P4IMG header and payload CRCs from the boot log. A timer timeout, reported clockevent programming failure, panic or failure to complete the serial workload fails the run. A capture without matched artifacts or timing markers is inconclusive.

## Procedure

Use the archived BOOT26 kernel as the periodic control. Its Image, ELF and configuration match the retained build tree. Rebuild the one-shot candidate from an isolated copy of that tree using `build-incremental.sh` in the evidence directory. The script applies the two Kconfig changes above and checks the result against the independently generated one-shot config. Both timer translation units are also built from the current kernel sources in each effective configuration. The initial paired clean builds were stopped after configuration and partial compilation once the BOOT26 build tree was verified. The one-shot image uses the completed incremental build from its isolated copy.

For both candidates use `output/esp32p4/boot24-debug/{initramfs,dtb}.p4img`. Their payload CRCs, `0x48c54c16` and `0xcc93d6d2`, match BOOT26. The DTB decompilation matches the current DTS after restoring BOOT26's `rdinit=/sbin/init` and initrd bounds. Those bounds span the 927,744-byte initramfs. The timer DT node has register base `0x500e2000`, interrupt 27 and clock frequency 16 MHz.

### Physical setup and recovery

**Prerequisites:** owner authorization for flashing, a serial-connected ESP32-P4, ROM download-mode access, and verification of the on-board partition table. Keep the existing second-stage bootloader and partition table. The BOOT26-compatible Linux loader is `bootloader/esp32p4/build-boot/p4linux_loader.bin`. It uses Linux enter and its first 4 KiB give the BOOT26 factory check value `0xc169f616`. That partial checksum does not establish a full historical flash readback.

From the project root, after approval, set `PORT` to the verified serial device and `run` to the evidence directory. Confirm the ROM chip model, decode the on-board partition table and compare its offsets and capacities with the repository partition CSV before writing.

```bash
. third-party/esp-idf/export.sh
sha256sum -c "$run/flash-prerequisites.sha256"
python -m esptool --chip esp32p4 -p "$PORT" flash_id
python -m esptool --chip esp32p4 -p "$PORT" read_flash 0x8000 0x1000 "$run/board-partitions.bin"
python third-party/esp-idf/components/partition_table/gen_esp32part.py "$run/board-partitions.bin"
python -m esptool --chip esp32p4 -p "$PORT" read_flash 0x10000 0x910000 "$run/board-before.bin"
sha256sum "$run/board-before.bin" > "$run/board-before.sha256"
```

With a verified recovery image, start with the periodic profile. Then write only the candidate kernel partition for the one-shot profile. For each run, set `mode` to the corresponding profile, open the timestamped monitor and reset the board to capture the complete boot. Sum the output intervals in the timing log between the records containing the two sample markers.

```bash
python -m esptool --chip esp32p4 -p "$PORT" write_flash \
    0x10000 bootloader/esp32p4/build-boot/p4linux_loader.bin \
    0x110000 "$run/periodic/kernel.p4img" \
    0x510000 output/esp32p4/boot24-debug/initramfs.p4img \
    0x910000 output/esp32p4/boot24-debug/dtb.p4img
# After completing the periodic run:
python -m esptool --chip esp32p4 -p "$PORT" write_flash 0x110000 "$run/oneshot/kernel.p4img"
```

```bash
export PORT
script -q -f -O "$run/$mode/serial.log" -T "$run/$mode/serial.timing" -m advanced \
    -c 'python -m serial.tools.miniterm "$PORT" 115200'
```

At the Linux shell, capture `/sys/devices/system/clocksource/clocksource0/current_clocksource`, `/proc/interrupts` and `/proc/timer_list` before and after each run. For periodic measurement, use the built-in `read` with input redirection to minimize subprocess activity around the markers. In the expected BOOT26 layout IRQ 27 is the first IRQ row. Check that the selected row begins with `27:` before interpreting its count.

```sh
sample_irq27()
{
    { read -r header; read -r irq count rest; } < /proc/interrupts
    [ "$irq" = '27:' ] || return 1
    printf '%s %s\n' "$1" "$count"
}
for window in 1 2 3; do
    sample_irq27 "START-$window" || break
    /bin/busybox sleep 10 || break
    sample_irq27 "STOP-$window" || break
done
```

Evaluate the capture with `python3 "$run/periodic-rate.py" "$run/periodic/serial.log" "$run/periodic/serial.timing"`. The rate script was exercised with a host-generated timing fixture.

For one-shot, record uptime before and after the loop and check that all 30 sleeps return:

```sh
/bin/busybox cat /proc/uptime
i=0
while [ "$i" -lt 30 ]; do
    /bin/busybox sleep 1 || break
    i=$((i + 1))
done
printf 'ONESHOT-SLEEPS %s\n' "$i"
/bin/busybox cat /proc/uptime
```

If a candidate cannot boot or completes with a failure, preserve the serial log first. Reenter ROM download mode and verify the saved digest before restoring the backed-up region with `python -m esptool --chip esp32p4 -p "$PORT" write_flash 0x10000 "$run/board-before.bin"`. Confirm the original loader prompt after recovery.

## Results to date

| Check | Observed | Result |
| --- | --- | --- |
| Archived BOOT24 and BOOT26 provenance | Both manifests verified. The BOOT26 capture is one periodic run with duplicated storage. Captured IRQ counts advance, and several commands complete before the final stall. | PASS for archived periodic delivery |
| DTB and initramfs | P4IMG headers and both CRCs verified. The rebuilt DTS decompiles to the same tree as the BOOT26 DTB after restoring its boot arguments and initrd bounds. | PASS |
| QEMU baseline | The existing RV32 virt Image and assembly initramfs booted with 32 MiB and reached `[INIT] SUCCESS`. The process was stopped by the expected 30-second harness timeout. | PASS for the archived virt artifacts |
| SYSTIMER compilation | The clocksource and clockevent objects compiled in both configurations and match after removing debug data. The final one-shot build contains the same timer objects. | PASS |
| One-shot kernel build and package | Incremental build and link completed without reported warnings. The ELF is RV32 NOMMU, with soft-float ABI and entry offset zero. The linked clockevent includes `p4_event_next`, the generic one-shot switch and the high-resolution interrupt handler. P4IMG header and payload CRCs verified. | PASS |
| New board runs | Both workloads met the predeclared criteria on ESP32-P4 v1.3. See the dedicated physical run below. | PASS |

## Candidate images

| Mode | P4IMG SHA-256 | Payload CRC32 | PSRAM end (exclusive) |
| --- | --- | --- | --- |
| Periodic control | `c9654fd60fd4625ac7cd0af4d6ee80ee32cdf82d4a2c16302475696ed03d5e6a` | `0xa0c262cc` | `0x482f9240` |
| One-shot candidate | `d8b58393fd2e10cc6bae83eafeb7b53ac586581b3c589d9125ec6d75e17f587b` | `0xda27bc12` | `0x482ff298` |

Both images load at `0x48000000` and fit below the initramfs at `0x48400000`. The evidence manifest records the effective configurations, P4IMG files, one-shot Image and ELF. QEMU used the retained virt artifacts. The dedicated physical run below verifies execution of this one-shot image.

## Dedicated physical run

**Result** — PASS, 2026-12-10, ESP32-P4 silicon v1.3 with 16 MiB flash and 32 MiB PSRAM. The ESP32-P4 was connected at 115200 baud for the UART captures. Esptool verified the flashed data. The boot logs validate kernel payload CRC32 `0xa0c262cc` for periodic and `0xda27bc12` for one-shot, with shared initramfs `0x48c54c16` and DTB `0xcc93d6d2`.

The board partition table matched the expected layout. A verified 9,502,720-byte backup covers `0x10000–0x920000` (exclusive end), with SHA-256 `4a8a5a2f8d097608c32d79bd76765b81bac4976f0194a3234ab0019f62480bb1`. The periodic flash wrote the factory loader, kernel, initramfs and DTB. The one-shot flash wrote only the Linux partition. The board remains at the one-shot Linux shell.

### Periodic control

The board selected `esp32p4-systimer` and `esp32p4-clockevent`, tick mode 0 and clockevent state 2. The UART harness measured elapsed time with the host monotonic clock between completed reads of `/proc/interrupts`. The first attempt's ready marker was split by kernel console output. A second attempt reached the command for the shell-builtin counter reader and produced no sample marker. The successful run disabled the boot's forced console verbosity at runtime and read the complete proc file in separate UART commands. The first two attempts provide boot and mode evidence, with inconclusive rate measurements.

| Window | Host time (s) | IRQ 27 delta | IRQ/s |
| --- | ---: | ---: | ---: |
| 1 | 10.059174 | 2,515 | 250.021 |
| 2 | 10.059286 | 2,515 | 250.018 |
| 3 | 10.058427 | 2,515 | 250.039 |

Every window falls within the predeclared 245–255 IRQ/s band. Overall IRQ 27 count increased from 590 to 8,241, uptime advanced from 2.48 to 33.08 seconds, and the shell successfully returned the final snapshots.

### One-shot candidate

The same clocksource and clockevent were active with tick mode 1, clockevent state 3 and `hrtimer_interrupt` as the event handler. All 30 one-second sleeps returned successfully and the console returned to the prompt.

| Check | Before | After |
| --- | ---: | ---: |
| Uptime (s) | 2.49 | 34.02 |
| IRQ 27 count | 565 | 970 |
| `.hres_active` | 1 | 1 |
| `.nr_events` | 537 | 941 |
| `.nr_hangs` | 0 | 0 |

The capture establishes repeated one-shot delivery and rearm for this workload. Independent clocksource calibration, long-duration behavior and the historical IPC pipeline stall remain open.

### Evidence

Local directory `backups/phase5-timer.XR7aVj/board.UuAmVv/` contains the partition table, backup manifest, flash logs, UART harness, raw captures and host-monotonic event log. `run.sha256` verifies the result artifacts. The periodic capture SHA-256 is `29dffed6036333b5446630222d8594897f808ab4c82717e196a5969b90b10379`. The one-shot capture SHA-256 is `49aab0c4729604511448e43e4992a942a827a0737e05446ab57b93960710efec`.

## Phase 5 resumption preflight

On 2026-12-10 the owner approved resuming Phase 5 after the
[Phase 4 CPU0 qualification](phase4-bsp-qualification.md#gate-disposition).
The starting kernel checkout is Linux 6.18, `p4linux-dev` at
`35b257738`. Its tracked diff and the three untracked source hashes
match the archived input records. The physical run manifest and native
candidate manifest verified. Both fresh `olddefconfig` outputs matched
the archived configurations byte-for-byte, with NOMMU and CPU0.

The retained RV32 virt Image and assembly initramfs matched their
manifest and booted with one hart and 32 MiB to `[INIT] SUCCESS`.
The harness stopped the emulator after 30 seconds. This is a new
execution of the archived control artifacts. No new native kernel
binary or physical boot is part of this transition. The verified
DEBUG96 factory monitor remains the board recovery reference.

The first integration increment will build both native profiles in
fresh output trees, verify their ELF and P4IMG boundaries and pair
the DTB and initramfs. After artifact verification, extend the
scoped periodic and one-shot board runs to sustained operation. The
historical IPC pipeline stall remains open as a separate workload.
Preflight evidence is under `backups/phase5-resumption.HsaxaS/`.

The [clean-build increment](phase5-native-clean-build.md#results) now records verified native artifacts for both profiles. The earlier on-board captures remain references for the physical regression of those new artifacts.
