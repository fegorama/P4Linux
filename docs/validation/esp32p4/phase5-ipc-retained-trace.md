# Native IPC capture without JTAG

UART0 stopped responding to SysRq and Ctrl-C during the observed
stalls. Use LP RAM for recording and UART only for exporting after
an independent reset. The [DEBUG96 validation](debug96-fr-consolidation.md)
observed Flight Recorder v1 record retention through ten RWDT resets.
That demonstrates the exercised diagnostic reset profile. This
Linux writer and deadline remain a [dedicated diagnostic profile](../../decisions/ADR-0018-ipc-retained-trace.md).

## Capture scope

Start with the exact one-shot source and the 64 KiB BusyBox pipe
reproducer. Arm just before the workload. Keep event volume below
the 252-slot retention budget for the relevant interval. Tag events
with sequence and run generation. Include:

| Point | Required information | Interpretation |
| --- | --- | --- |
| Arm and successful end | Run ID and workload version | Distinguishes a current run, an old capture and normal completion. |
| Producer and consumer I/O | PID, bytes and entry or return | Identifies arrival at copy, sleep, return or EOF. |
| Pipe wait and wake | Reader or writer role and a head/tail snapshot | Shows which predicate blocked progress and whether a relevant wake was reached. |
| Relevant scheduler transitions | Previous and next PID plus transition identifier | Separates blocked and runnable tasks from an observed context switch. |
| Bounded IRQ and idle samples | Trap PC, cause or progress counter with a defined event schema | Distinguishes continued CPU and timer activity from an absence of observed milestones. |

Use an initial sparse trace with no full-register or full-stack dumps
on every event. Keep the distinction between recorded call-site PC,
interrupted PC and ROM saved PC when decoding. An unmatched event
bounds the last observed progress. It does not by itself prove the
precise instruction that stalled or identify a lost wakeup.

## Bring-up and acceptance

1. Verify the diagnostic loader link map, the existing LP RAM
   reservation, ELF/P4IMG bounds and the exact recovery image. Verify
   writer ordering and interruption behavior on CPU0. Preserve
   existing records before starting a new generation.
2. Start a known successful pipe workload with a finite deadline.
   Require arm, producer and consumer progress, and normal completion
   with the deadline disarmed. Compare workload behavior with the
   uninstrumented profile to detect instrumentation effects.
3. Exercise one intentional timeout with an otherwise idle Linux.
   Require the documented ROM RWDT reset reason, exactly one reset,
   and a non-destructive export before attaching a writer, formatting
   the buffer or starting Linux again. Validate headers and event
   commits, then match the generation against the armed run. Verify
   how boot setup affects LP RAM and the saved-PC value.
4. Repeat the known hanging concurrent 64 KiB pipe with the same
   diagnostic profile. Capture from arm through automatic reset and
   export, with a working 32 KiB case and the single-process full-pipe
   probe as controls. Check that the modified workload still reproduces
   before interpreting missing events.
5. Preserve raw capture and hashes before restoring the original
   Linux image and verifying its flash digest. A missing watchdog
   reset, changed reset reason, invalid capture, boot loop or altered
   reproduction is a failed diagnostic run.

The release loader disables the inherited RWDT. The diagnostic loader
exports the exact 8192 bytes before initializing flash or Linux and
keeps RWDT disarmed at boot. Linux arms a one-shot deadline of
1,500,000 slow-clock ticks only on a privileged proc write. On
normal completion the same path disables the timer. The observed
time to expiration belongs in the run record.

## Host decoder

Build the decoder on the x86-64 development host and supply the 8192
raw bytes obtained from the future loader export:

```bash
cc -std=c11 -O2 -Wall -Wextra -Werror -Iinclude \
    scripts/p4fr-decode.c lib/p4fr/p4fr_core.c -o build/p4fr-decode
python3 scripts/p4fr-extract.py serial.log capture.bin
build/p4fr-decode capture.bin > capture.csv
```

The host verification used a fixture produced by the existing recorder
core. It wrote 254 events into 252 slots, corrupted one commit payload
and invalidated another commit. The decoder returned 250 events in
sequence order and reconstructed a nonzero timestamp high word. It
also rejected a truncated dump. This verifies decoding only.

For a runtime kernel address in a diagnostic image verified to load
at `0x48000000` and linked with entry offset zero, subtract the runtime
load base and use the exact diagnostic `vmlinux`. For example:

```bash
pc=0x48000000
riscv64-linux-gnu-addr2line -e /path/to/diagnostic/vmlinux -fip \
    "$(printf '0x%x' "$((pc - 0x48000000))")"
```

Check the ELF load segments and the PC's containing region first.
ROM, loader and userspace PCs require their own symbols and mapping.

## Build the diagnostic profile

Reconstruct the native Phase 5 baseline in a separate source tree
with the [release patch series](../../../patches/linux/esp32p4/README.md).
From the P4Linux root, with `linux` and `out` absolute paths:

```bash
git -C "$linux" apply "$PWD/patches/linux/esp32p4/experimental/ipc-retained-trace.patch"
mkdir -p "$linux/include/p4linux" "$out/kernel" "$out/loader"
cp include/p4linux/p4fr_{abi,core}.h "$linux/include/p4linux/"
cp lib/p4fr/p4fr_core.c "$linux/arch/riscv/kernel/p4_ipc_recorder.c"
cp configs/phase5/oneshot.config "$out/kernel/.config"
"$linux/scripts/config" --file "$out/kernel/.config" --enable ESP32P4_IPC_TRACE
make -C "$linux" O="$out/kernel" ARCH=riscv CROSS_COMPILE=riscv64-linux-gnu- olddefconfig Image
python3 scripts/p4mkimage.py --type kernel --input "$out/kernel/arch/riscv/boot/Image" \
    --output "$out/kernel/kernel-ipc.p4img"
cp bootloader/esp32p4/sdkconfig "$out/loader/sdkconfig"
idf.py -C bootloader/esp32p4 -B "$out/loader" -D "SDKCONFIG=$out/loader/sdkconfig" \
    -D COMPONENTS=main -D P4_LINUX_BOOT=ON -D P4_LINUX_ENTER=ON -D P4_IPC_RETAINED_TRACE=ON build
```

The proc endpoint is root-only. Write `arm` to initialize a new
generation and enable the independent deadline. Write `stop` to
disarm and mark completion. While stopped, reading
`/proc/p4_ipc_trace` exports the same binary ABI for the control
capture. Always preserve the previous capture before another arm.

| Event | ID | Argument 0 | Argument 1 |
| --- | --- | --- | --- |
| Arm | `0x700` | PID | RWDT ticks |
| Stop | `0x701` | PID | 0 |
| Pipe read or write entry | `0x702`, `0x704` | PID | Requested bytes |
| Pipe read or write return | `0x703`, `0x705` | PID | Signed return value in a 32-bit word |
| Pipe read or write wait | `0x706`, `0x707` | Pipe head | Pipe tail |
| Pipe reader or writer wake attempt | `0x708`, `0x709` | Pipe head | Pipe tail |
| Scheduler switch | `0x70a` | Previous PID | Next PID |
| Every 64th timer callback | `0x70b` | IRQ | Interrupted PC |
| Wait for child | `0x70c` | PID | Wait flags |
| Task exit | `0x70d` | PID | Exit code |

The event PC is the instrumented call site, except for arm and stop
which identify the control handler. Event time is the RV32 machine
cycle counter, independent of SYSTIMER reads. Pipe queue indices
sampled after dropping the mutex are observations. They may change
before the recorded wake attempt executes.

Run the on-board sequence with a single serial connection after
installing both validated images and preparing the original partition
backups. Keep the same connection through the automatic reset:

```bash
python3 tests/esp32p4/ipc_retained_trace.py "$out/capture" --decoder build/p4fr-decode
```

The harness checks a one-byte success, an intentional timeout without
work and a separate 64 KiB attempt. Restore and verify factory and
Linux after the run. The partition table, second-stage bootloader,
DTB and initramfs are used for identification or verification.

## Candidate static verification

Built the kernel on the reconstructed v6.18 tree with GCC 14.2.0
and Binutils 2.44. The diagnostic option is the only effective
configuration delta. The kernel is ELF32 RV32, soft-float, with
entry offset zero. The P4IMG payload is 3,142,296 bytes with CRC32
`0x1da8bae8` and fits below the unchanged initramfs. The independent
ELF/P4IMG/DTB validation passed.

The loader was built with ESP-IDF 5.5 checkout `fcae32885b0` using
its declared main-component dependencies. The ELF reserves exactly
8192 bytes at `0x50108080` in a 128-byte-aligned `.rtc_noinit`
NOBITS section. Esptool confirmed the image checksum, validation
hash and factory size. The installed partition map and the complete
factory and Linux recovery spans were verified before writing.

| Candidate | SHA-256 |
| --- | --- |
| Diagnostic factory image | `1d846d41fdfaaae8a2dc3d7308df272c6ab805db87f0a608d9d4dd07c55e359a` |
| Diagnostic Linux P4IMG | `0fd6b28b522332c8223533ae4ef04fa6ad410380fc289e0714b0418fa28b9f4c` |

## Initial board runs

The first diagnostic boot reached Linux and its root-only proc
endpoint. The host stopped after 15 seconds without the 32 KiB
control marker. That interval was insufficient to observe the
complete RWDT reset and export sequence. Both original partitions
were restored and verified. Evidence is in
`backups/phase5-ipc-retained.vf62F1/`.

The second run used the same images and kept one UART session open.
LP RAM reads passed. The one-byte pipe returned the expected byte
count and zero status. The stopped recorder yielded 42 committed
events in generation 1, including arm, pipe read and write, and stop.

The idle expiry produced ROM reset reasons `0x09` followed by
`0x10`. The loader exported 8192 bytes about 30.16 host seconds
after the ARMED marker. Generation 2 contained 15 committed events.
The first ROM saved PC was `0x4817c7c0`, resolved to
`cpu_do_idle` in the candidate ELF. The second startup reported
saved PC zero. Capture integrity passed and the one-reset
acceptance failed. The 64 KiB attempt was deferred by the harness
before another arm. Evidence is in
`backups/phase5-ipc-retained-retry.2AI6FH/`.

The second reset occurred after PSRAM testing and before the loader
entry, consistent with the earlier
[DEBUG96 recovery case](debug96-timg0-apb-recovery.md). The revised
diagnostic loader shares that case's Timer Group 0 APB gate
operation around SDK clock calibration. The revision is qualified
separately because the native Linux configuration differs from
the autonomous BSP configuration.

## Corrected on-board capture

The revised factory image SHA-256 is
`c118c1079af208ce7fcd396142fa2cf2f130330fbf2256101d8030defc033c01`.
Linux remained byte-identical to the initial diagnostic candidate.
The revised factory ELF retained the 8192-byte NOBITS allocation
at `0x50108080`. The previous DEBUG96 wrapper compiled with recovery
both enabled and disabled. Its recovery-disabled object matched the
archived object after stripping debug information.

| Check | Observed | Result |
| --- | --- | --- |
| Read and stop control | LP RAM read completed. The one-byte pipe returned one byte and zero status. Generation 1 contained 42 committed events, including arm and stop. | PASS |
| Idle expiry | Exactly one `0x09` reset, 8192 bytes exported, and Linux accepted the next test. Generation 2 contained 15 committed events. The export completed 25.36 host seconds after the ARMED marker. ROM saved PC `0x4817c7c0` resolved to `cpu_do_idle`. | PASS |
| 64 KiB pipeline | The pipeline began and produced no completion marker. One `0x09` reset was detected 21.43 host seconds after sending the command. Generation 3 contained 53 valid events. ROM and the loader both reported saved PC `0x49603bd4`. | PASS for stall capture. IPC FAIL. |

The producer, PID 36, returned 4096 bytes from each of 16 pipe
writes. Event 49 is its entry to `do_exit` with code zero. The
shell, PID 34, reached the wait path. The final switch selects
PID 37 after PID 8. The captured interval contains no pipe-read
entry and no pipe-writer wait. The producer transferred all 65536
bytes into the pipe. The evidence narrows the failure to the
consumer's progress before its first recorded pipe read.

The saved PC is in PSRAM, above the kernel's exclusive image end
`0x482ff298`. The trace records no per-process BFLT text base or
saved privilege status for the reset PC. It therefore cannot
assign that address to a specific consumer instruction or
distinguish an exec transition fault from a later userspace stall.
The next discriminating capture should record PID, BFLT text
bounds and the return-to-U-mode PC and status.

The exact images, ELF symbols, raw and decoded captures and their
manifest are in `backups/phase5-ipc-retained-apb.WZm9vD/`. Both
original partitions were restored and verified by digest. QEMU
execution of the diagnostic profile was NOT TESTED.

### Closeout integrity checks

The archive's `capture.sha256` and `recovery.sha256` manifests
verified at session close. The following identifiers refer to
files in that archive:

| Artifact | SHA-256 |
| --- | --- |
| `capture/stall.bin` | `1fc690caeacf9a1d20f4468fd5a9763fc144723a9df2def69b86573302165932` |
| `capture/stall.csv` | `e113cb1c78fc096b88acee09accac00a94317f939f18935895b8ad634a2b4baf` |
| `verify-restored.log` | `d43a79b90ae0a7dfd43da64884d9794a6012f6ecadeed418713ee1718927489d` |
