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
| Loaded BFLT text | `0x70e` | PID | Exclusive relocated text end |
| First return after BFLT exec | `0x70f` | PID | Saved RISC-V status word |
| Producer read ECALL handler entry | `0x710` | PID | Saved RISC-V status word |
| Producer read return toward U-mode | `0x711` | PID | Saved RISC-V status word |
| Producer read in assembly trap entry | `0x712` | PID | Saved RISC-V status word |

For `0x70e` the PC field is the relocated text start following the
BFLT header. For `0x70f` and `0x710` through `0x712` it is the saved EPC.
The event PC otherwise
identifies the instrumented call site, except for arm and stop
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

## Consumer BFLT return context

| Field | Value |
| --- | --- |
| Run identifier | Phase 5 IPC BFLT context |
| Requirement and related ADRs | Identify the consumer mapping and saved return frame under [ADR-0007](../../decisions/ADR-0007-diagnostic-bflt-userspace.md) and [ADR-0018](../../decisions/ADR-0018-ipc-retained-trace.md). |
| Source provenance | P4Linux `0a1f894` plus the extended diagnostic patch, on the reconstructed Phase 5 Linux 6.18 tree. |
| Baseline | Corrected one-shot diagnostic loader, original board partition map, Phase 5 DTB and native BusyBox initramfs. |

The flat loader emits the bounds after successful exec setup and
`start_thread()`. The task carries the armed recorder generation to
`ret_from_exception`. The user-return branch consumes it with local
IRQs disabled and records the saved frame before writing the scratch
CSR. The normal restore path later uses the same EPC and status for
`mret`. The generation check prevents a pending return from being
attached to a subsequent run. Each armed BFLT exec can add two events
to the existing ring. The additional call on the user-return path
can change scheduling timing in the diagnostic image. The reset PC
and its privilege context have
separate provenance from the recorded return frame.

Build the one-shot candidate with the diagnostic kernel commands
above. Reuse the corrected loader and verified recovery spans from
`backups/phase5-ipc-retained-apb.WZm9vD/`. From the repository root,
set `out` to the absolute candidate output directory and `shared`
to the directory containing the reference DTB and initramfs P4IMG
files. Check those files against the reference manifest and run the
following after owner authorization. The wrapper checks the board
identity, partition table and original partition contents, installs
and verifies the two candidates, and restores and verifies both
original spans on exit. The recorder harness uses UART at 115200 baud.

```bash
ref="$PWD/backups/phase5-ipc-retained-apb.WZm9vD"
python="$HOME/.espressif/python_env/idf5.5_py3.13_env/bin/python"
"$python" -m esptool --chip esp32p4 -p /dev/ttyACM0 -b 460800 verify_flash \
    0x510000 "$shared/initramfs.p4img" 0x910000 "$shared/dtb.p4img"
mkdir -p "$out/board"
cp "$ref"/{factory-before.bin,linux-before.bin,partitions-before.bin,recovery.sha256} "$out/board/"
sed -e 's/verify_flash 0x10000 "\$run\/factory-before.bin"/verify_flash 0x8000 "$run\/partitions-before.bin" 0x10000 "$run\/factory-before.bin"/g' \
    -e 's@--decoder build/p4fr-decode@--decoder "${P4FR_DECODER:?}" --bflt-context@' \
    "$ref/run-ipc-board.sh" >"$out/run-ipc-board.sh"
P4FR_DECODER="$PWD/build/p4fr-decode" bash "$out/run-ipc-board.sh" "$out/board" \
    "$ref/images/p4linux_loader.bin" "$out/kernel/kernel-ipc.p4img"
```

The one-byte control must report one byte with status zero and
identify the consumer by its pipe-read PID. Require one ordered
bounds and return-frame pair for that PID before its first pipe read,
an EPC inside the half-open text range and saved `MPP=0`. The idle
expiry must still produce a single RWDT reset. The 64 KiB attempt
must reach the workload marker, stall and recover exactly one
complete generation with matching loader and core 0 ROM PCs. With
two recorded BusyBox executions, the pipe-write PID identifies the
producer and the remaining exec identifies the consumer. Missing or
ambiguous events prevent attribution. A successful pipeline or a
ROM PC outside the consumer text leaves the failing instruction
inconclusive. A trace PASS is compatible with an IPC FAIL.

Use the BusyBox from the flashed initramfs, verified against
`configs/phase5/reference.sha256`. Its v4 BFLT flags are
`0x3` (RAM and GOTPIC), with uncompressed text. A PC within the
captured text maps to file offset `64 + (PC - text_start)`.
Check that the header's big-endian `data_start` equals
`64 + text_end - text_start`. For raw text disassembly at runtime
addresses, strip the BFLT header and restrict the input to the
recorded text length:

```bash
dd if="$busybox" of="$out/busybox.text" bs=1 skip=64 \
    count="$((text_end - text_start))" status=none
riscv64-linux-gnu-objdump -D -b binary -m riscv:rv32 \
    -M no-aliases --adjust-vma="$text_start" "$out/busybox.text"
riscv64-linux-gnu-readelf -lW "$out/kernel/vmlinux"
```

For PCs in the kernel's executable load segments, use the exact
candidate ELF and its verified runtime load delta as above. Treat
the BFLT file bytes as the input to relocation. Compare against
relocations when interpreting addresses. The ROM PC identifies
an address sampled at reset and does not by itself establish the
CPU privilege or the cause of the stall.

### Build and host results — 2026-12-11

| Check | Observed | Result |
| --- | --- | --- |
| Candidate build | Debian GCC 14.2.0 and GNU Binutils 2.44 built the reconstructed v6.18 tree without compiler or linker warnings. The one-shot reference configuration differs only by `ESP32P4_IPC_TRACE=y`. | PASS |
| ELF and P4IMG | ELF32 RV32, soft-float, entry offset zero. The 3,150,488-byte payload spans `[0x48000000, 0x48301298)` at runtime. Both CRCs and placement below the initramfs passed. | PASS |
| Linked return path | Disassembly shows the flat exec hook after `start_thread` and the return hook after the MPP branch, before the scratch/status/EPC CSR writes and `mret`. | PASS |
| Recorder and host harness | Recorder ABI and all 12 core tests passed. The host decoder reproduced the prior stall CSV. Eight synthetic cases checked the consumer attribution and return-frame parser, including wrong PID, wrong mode, a missing or duplicate return, an EPC at the exclusive end and a read before return. | PASS |
| Input provenance | The reference manifest passed. The DTB and initramfs P4IMG payloads match the unpackaged reference files. BusyBox extracted from the cpio has SHA-256 `f790a201bfa12ffcd887ffb42d8fab583ebf64406c087cfbd32ea0286b3c4cd1`, BFLT entry offset `0x11a` and text length `0x68780`. | PASS |
| QEMU | The previous virt control remains the QEMU baseline for this workload. | NOT TESTED |

The kernel P4IMG SHA-256 is
`ceaa7fdd5b14640446d00d3d6e6e5ec5e2acd01d2ac4d38035e6c3db1e2b44bd`.
The corresponding `vmlinux` SHA-256 is
`6d9e57ed19af2b524cf78af98554f35e86fe894862dbcaf8ac95ebfdb2a103c6`.
The corrected loader is the binary identified in the earlier
[on-board capture](#corrected-on-board-capture).

### BFLT context physical results

ESP32-P4 revision v1.3, CPU0, UART0 at 115200 baud. Before writing,
the installed partition table, full factory and Linux partitions,
DTB and initramfs matched their references by digest. Both
diagnostic candidates also matched after writing.

| Check | Observed | Result |
| --- | --- | --- |
| One-byte pipe | Output `1`, exit status zero, 47 committed events in generation 1. Consumer PID 37, text `[0x49600040, 0x496687c0)`, EPC `0x4960011a`, saved `mstatus=0x80` (MPP=U). The subsequent pipe read confirms the PID. | PASS |
| Idle expiry | Single RWDT `0x09` reset and 15 committed events in generation 2. Export finished 25.37 host seconds after the arm marker. ROM and loader PC `0x4817c860` resolves to `cpu_do_idle` in the candidate ELF. | PASS |
| 64 KiB attempt 1 | Output `65536` and exit status zero. | PASS |
| 64 KiB attempt 2 | RWDT `0x09` appeared 21.44 host seconds after dispatch, with 69 committed events in generation 4. Both BFLT maps and return frames were recovered. There was no pipeline completion marker. | PASS for capture. IPC FAIL. |
| ROM PC attribution | ROM and loader saved PC `0x49604240` is inside the producer's BFLT text and outside the consumer text and candidate kernel load span. | INCONCLUSIVE about the original failing instruction |
| Restoration | Full factory and Linux recovery spans and the partition table matched by digest after restoring both partitions. | PASS |

| Task in stalled attempt | PID | Relocated text | Saved return EPC | Saved status |
| --- | --- | --- | --- | --- |
| Producer | 38 | `[0x49600040, 0x496687c0)` | `0x4960011a` | `0x80` (MPP=U) |
| Consumer | 39 | `[0x49700040, 0x497687c0)` | `0x4970011a` | `0x80` (MPP=U) |

The producer returned from 11 pipe writes and the consumer returned
from 11 pipe reads of 4096 bytes each (45056 bytes per side). The
consumer's last read blocked with equal pipe head and tail. The
final recorded switch selected PID 38. The ROM PC maps to producer
text offset `0x4200`, file offset `0x4240`. The exact BusyBox bytes
disassemble to `ecall` after loading `a7=63` (Linux RISC-V
`__NR_read`). The BFLT relocation list has no entry overlapping
those instructions. The saved return frames show MPP=U at both
exec transitions. Privilege at reset and progress through the
later syscall trap remain undetermined. This run differs from the
earlier stall where the producer exited and the consumer recorded
no pipe read.

The local archive `backups/phase5-ipc-bflt.FDRZ3g/` contains the exact
images, host logs, UART capture, raw and decoded rings, and restoration
logs. Its manifest verifies the archived files. The stalled raw ring
SHA-256 is `4830ca360bdac6d6334cf5cf509f586e0c610f159313972448ee04bbdaa81837`.

## Producer read ECALL follow-up

The diagnostic selects the first pipe writer in each armed
generation. The scope is the isolated 64 KiB BusyBox pipeline. Once
selected, only that PID's user ECALLs with `a7 == __NR_read` add
entry events. Earlier reads, including the first input read before
the first pipe write, are outside this scope. The entry event saves
EPC before the handler advances it. The corresponding return event
saves the frame in the existing IRQ-disabled U-mode return branch.
A new arm clears the selection and pending return. The recorder ABI
and loader remain those used for the BFLT context run.

Build the candidate and run the [BFLT context procedure](#consumer-bflt-return-context)
with the corrected loader and verified recovery spans. Preserve the
one-byte control, idle expiry, stall UART capture and full restore
verification. The one-byte control may finish without a producer
read after its first pipe write. Its acceptance criteria are the
existing byte count, BFLT context and stop marker checks.

For the stalled generation, first require the arm marker and both
BFLT mappings in the retained ring. Confirm the only pipe-write PID
matches the traced PID. Inspect each entry and following return in
sequence order:

```bash
awk -F, 'tolower($3) ~ /^0x0*71[01]$/' "$out/board/capture/stall.csv"
```

Require saved MPP=U and an entry EPC inside the producer's relocated
text. For the reference BusyBox, verify the `ecall` bytes at text
offset `0x4200`. An ordinary return from that instruction should
target entry EPC plus four. Preserve and report any different EPC
so restart or signal handling can be investigated. An unmatched
entry establishes progress through the recorder commit within the
trap handler. A paired return establishes progress to preparation
of the saved frame. The trace cannot certify execution of `mret` or
attribute the ROM PC to a particular loop iteration when several
reads use the same instruction. Missing events, a missing arm due
to ring overwrite, a different stall or failure to reproduce leave
the original transition inconclusive.

### Producer candidate build and host verification — 2026-12-11

The incremental Linux 6.18 build reused the separate reconstructed
Phase 5 tree under `build/phase5-ipc-producer.uesCqr/linux/`. A reverse
apply check matched the experimental patch against that tree. Debian
GCC 14.2.0 and GNU Binutils 2.44 built `Image` without reported
compiler or linker warnings. The effective configuration differs
from the one-shot reference only by `ESP32P4_IPC_TRACE=y`.

The linked ELF is RV32 soft-float with entry offset zero. The one
load segment occupies `[0x48000000, 0x48301298)` at runtime. Both
P4IMG CRCs and placement below the reference initramfs were verified.
Disassembly places the read trap hook before the EPC increment and
the user-return hook before the scratch, status and EPC CSR writes.
The Flight Recorder ABI check and 12 core tests passed on the host.
Decoding the archived BFLT control and stall reproduced both CSVs
byte for byte and confirmed the consumer return frames.

| Candidate artifact | SHA-256 |
| --- | --- |
| Kernel P4IMG | `4c2f40564182660994bc8de9d89fb6327b8c3b028acfcafcd9175c931615c708` |
| `vmlinux` | `f0eba4b2be3ca88a2bf841ec4e3ce77e58a2e523310a379bf456dffc83dbac34` |
| Corrected diagnostic loader | `c118c1079af208ce7fcd396142fa2cf2f130330fbf2256101d8030defc033c01` |

Build logs and disassembly are under
`build/phase5-ipc-producer-incremental.sgLNUN/`. QEMU is NOT TESTED
for this candidate.

### Producer candidate physical results — 2026-12-11

The same ESP32-P4 revision v1.3 board ran on CPU0 with UART0 at
115200 baud. Before the run, the resident partition table, factory
and Linux spans, DTB and initramfs matched their references. Both
flashed diagnostic images verified by digest.

| Check | Observed | Result |
| --- | --- | --- |
| One-byte pipe | Output `1`, exit status zero, 49 committed events in generation 1. Consumer PID 37, text `[0x49600040, 0x496687c0)`, EPC `0x4960011a`, saved `mstatus=0x80` (MPP=U). | PASS |
| Idle expiry | Single RWDT `0x09` reset, 15 committed events in generation 2 and export complete 25.37 host seconds after the arm marker. Both reported PCs were `0x4817c910`, which resolves to `cpu_do_idle` in the candidate ELF. | PASS |
| 64 KiB pipeline | All three attempts returned `65536` with exit status zero. | PASS for these attempts |
| Stalled read trap and return | The stall did not reproduce. The run harness retained the control and idle rings and discarded the rings of completed 64 KiB attempts when it rearmed. | INCONCLUSIVE |
| Restoration | The factory and Linux partitions were restored. Both full spans and the partition table matched their preflight digests. | PASS |

The prior physical IPC FAIL remains open. The completed workloads
could reflect scheduling variation or the timing effect of the added
hooks. The run supplies no stalled trap-entry or return pair. The
exact images, executed harness, UART logs, raw rings and restoration
logs are in `backups/phase5-ipc-producer.lZxv0d/`. Its
`evidence.sha256` manifest passed verification.

The host harness now exports `completed-N.bin` and
`completed-N.csv` in BFLT context mode before rearming, and checks
that each capture belongs to the expected generation. The stopped-ring
export was verified on the host by replaying the captured control ring
as UART hex and comparing the resulting binary and CSV. A host check
also exercised three completed attempts and rejection of an unexpected
generation. The [pairing repeat](#completed-and-stalled-pairing-run--2026-12-11)
records the subsequent physical check of the updated harness.

### Completed and stalled pairing run — 2026-12-11

The repeat reused the exact producer kernel P4IMG, diagnostic loader,
DTB and initramfs above. The only test change was the host harness
export of a stopped ring after a successful 64 KiB attempt. Preflight
verified board identity, partition table, installed recovery spans and
shared images. Both diagnostic images verified by digest after writing.

| Check | Observed | Result |
| --- | --- | --- |
| One-byte pipe | Output `1`, exit status zero, 49 committed events in generation 1 and a valid BFLT consumer return frame. | PASS |
| Idle expiry | Single RWDT `0x09` reset, 15 committed events in generation 2 and matching ROM and loader PC `0x4817c910`. | PASS |
| 64 KiB attempt 1 | Output `65536`, exit status zero and 151 contiguous events in generation 3. Producer PID 36 recorded 14 read ECALL entry and return pairs. Both pipe sides transferred 65536 bytes. | PASS |
| 64 KiB attempt 2 | RWDT `0x09` at 21.47 host seconds after dispatch, with 84 contiguous events in generation 4. No completion marker. Producer PID 39 recorded nine complete pairs. | PASS for capture. IPC FAIL. |
| Restoration | Restored the original factory and Linux partitions and verified both full spans and the partition table against the preflight digests. | PASS |

Both producers mapped text at `[0x49600040, 0x496687c0)`. All
recorded pairs had entry EPC `0x49604240`, return EPC `0x49604244`
and saved `mstatus=0x80` on both frames. The exact BusyBox BFLT has
the `read` ECALL at text offset `0x4200`, file offset `0x4240`.
Neither ring had an unmatched entry. The final producer pair in the
stalled ring was at sequences 56–57, followed by its tenth completed
4096-byte pipe write at sequence 59. Consumer PID 40 completed ten
4096-byte reads, waited on an empty pipe, and switched to the producer
at sequence 84. The ROM and loader PCs both identify `0x49604240`.

The successful run validates the pairing and stopped-ring export.
The stalled ring repeats the producer ECALL address observed in the
BFLT context run. It contains no committed C trap-entry event after
the final producer selection. ROM reports the address without a
privilege frame or a syscall iteration identifier. Progress through
the assembly trap entry, privilege at reset and the cause of the
stall remain INCONCLUSIVE. QEMU is NOT TESTED for this diagnostic.

The local archive `backups/phase5-ipc-producer-pairing.56aOMv/`
contains the UART logs, raw rings, decoded CSVs, pairing checks and
candidate digests. The candidate binaries are in the preceding
`backups/phase5-ipc-producer.lZxv0d/images/` archive. The evidence
manifest passed verification and all four raw rings decoded
byte for byte to their archived CSVs.

### Machine-mode entry follow-up

The diagnostic branch in `handle_exception` checks the normalized
user ECALL cause and saved syscall number before exception-table
dispatch. It calls the producer-filtered recorder after the complete
frame, kernel stack, GP, TP and shadow stack setup, with local IRQs
off and scratch cleared. It uses caller-saved registers and leaves
the saved frame intact. The optional marker uses the existing ring
and records the saved EPC and status. Reaching it includes the
earlier assembly entry and context save.

Build and verify the same one-shot profile. Reuse the pairing run's
loader, recovery spans, reference shared images and bounded board
procedure. For a completed 64 KiB attempt, require each recorded
`0x712` immediately before its matching `0x710`, with the same PID,
EPC and status. Retain the existing `0x711` return checks. On a
reproduced stall, compare all three markers and the ROM PC after the
last switch to the producer. A committed `0x712` alone bounds
progress before the C handler marker. An absent marker leaves
progress anywhere before that recorder commit undetermined,
including the assembly context-save path.

The Linux 6.18 `Image` build completed using GCC 14.2.0 and GNU
Binutils 2.44 without reported compiler or linker warnings. The
configuration differs from the one-shot reference only by
`ESP32P4_IPC_TRACE=y`. RV32 soft-float ELF, entry offset zero,
both P4IMG CRCs and the load range `[0x48000000, 0x48301298)`
were verified. In the linked image the call follows
`csrw mscratch,zero` and precedes the exception-table lookup.
The host recorder ABI and twelve core tests passed. Synthetic
fixtures verified complete triplets, an unmatched entry marker
and rejection of a missing marker ahead of a C trap entry.

| Candidate artifact | SHA-256 |
| --- | --- |
| Kernel P4IMG | `9727eb7a46e0ffc0cd4f01b838589a78c2ee3d13fd446ced40a48f19bc004bd0` |
| `vmlinux` | `aefd9bb9e53d8cd839c1d0c056b5a7a35f337e9617ffa49403ebb19a3601576e` |

#### Physical run — 2026-12-11

The same ESP32-P4 revision v1.3, loader, DTB and initramfs were
used on CPU0 with UART0 at 115200 baud. Board identity, resident
partitions, shared images and both diagnostic writes were verified.

| Check | Observed | Result |
| --- | --- | --- |
| One-byte pipe | Output `1`, exit status zero, 43 committed events and a valid consumer BFLT return frame. | PASS |
| Idle expiry | Single RWDT `0x09` reset and 15 committed events. ROM and loader PC `0x4817c950` resolves to `cpu_do_idle`. | PASS |
| 64 KiB attempt 1 | No completion marker. Single RWDT `0x09` at 21.46 host seconds after dispatch and 93 contiguous committed events in generation 3. | PASS for capture. IPC FAIL. |
| Entry marker under 64 KiB completion | The harness stopped at the first reproduced stall. | NOT TESTED |
| Restoration | Restored the original factory and Linux partitions. Both full spans and the partition table matched their preflight digests. | PASS |

Producer PID 36 recorded nine ordered `0x712`, `0x710`, `0x711`
triplets. Each entry pair saved EPC `0x49604240` and each return
saved EPC `0x49604244`. All 27 status words were `0x80`. The last
triplet occupies sequences 64–66, followed by the tenth completed
producer write at sequence 68. Consumer PID 37 completed ten
4096-byte reads, waited with equal pipe indices at sequence 92
and switched to PID 36 at sequence 93. ROM and loader both
reported `0x49604240`, the producer's BFLT read ECALL.

The marker is qualified on the observed earlier syscalls. The
final transition committed neither an entry marker nor a C
trap-entry marker after the switch. Delivery of the final ECALL
and progress through the earliest instructions of `handle_exception`
remain INCONCLUSIVE. The ROM PC alone supplies no privilege frame.
QEMU is NOT TESTED for this diagnostic.

The local archive `backups/phase5-ipc-vector.rQgJQK/` contains
the exact candidate, disassembly, UART logs, raw rings, decoded
CSVs, triplet check and restore logs. The evidence manifest passed
verification. All three raw rings decoded byte for byte to the
archived CSVs.

#### Pre-stack entry audit

Static inspection used the exact archived vector candidate.
Its linked offsets for `handle_exception` and
`esp32p4_clic_vectors` are `0x181a00` and `0x2e8080`.
With the verified load base `0x48000000`, the startup code
computes `mtvec=0x48181a03` and `mtvt=0x482e8080`, filling
48 vector entries with `0x48181a00` before publishing the table.
These are values derived from the image. No CSR readback was
collected during the stalled transition.

The linked U-mode return stores kernel TP in `mscratch`. At
`handle_exception` the first `csrrw` restores kernel TP and
saves user TP in `mscratch`. With a nonzero kernel TP, the next
path stores user SP at `12(tp)` and then loads kernel SP from
`8(tp)` before allocating the 160-byte frame. The first store
creates a window in which SP can be reused as scratch while the
other interrupted registers stay live. The current `0x712` hook
sits after the full frame and therefore cannot distinguish a
failure before that first store from a failure constructing the
frame. [ADR-0019](../../decisions/ADR-0019-pre-stack-ipc-marker.md)
records the proposed retention protocol for the earlier window.

### Differential IPC workload

The repeat uses the same kernel and loader as the
[pairing run](#completed-and-stalled-pairing-run--2026-12-11), with
the same DTB and initramfs. Run the existing board wrapper with
`--differential` in place of `--bflt-context`. After the one-byte
control and idle RWDT expiry, it runs this order three times:

1. `/bin/busybox head -c 65536 /dev/zero | /bin/busybox wc -c`
2. BusyBox `printf '%4096s'` with 16 empty arguments, piped to
   the same `wc -c`.
3. `/bin/busybox head -c 65536 /dev/zero >/dev/null`.

The constant producer formats sixteen padding fields and performs
no payload reads from `/dev/zero`. Its stdio implementation can
change the number and size of pipe writes. The pipe return events
provide the observed sizes. The read-only control retains the
original producer's input and byte limit and sends its output to
`/dev/null`.

Require exit status zero and a byte count of 65536 for either
completed pipeline. The read-only completion criterion is exit
status zero from the same byte-limited `head`. Preserve the raw
and decoded ring before the next arm, including after a
completion, and check its generation. For an expiry require a
workload start marker, one RWDT reset, a complete framed ring
and matching ROM and loader PCs. Preserve all outcomes with the
run order. Three trials per case offer a bounded comparison for
this intermittent defect. The host mock exercised reset recovery,
dispatch order and rejection of an unexpected generation.

The first board invocation aborted in the host harness before the
one-byte control. The differential branch used the recovered
generation before the idle expiry had run. The wrapper restored
and verified both original partitions. The corrected branch runs
after the controls and was exercised through the main run entry
point with a host mock before retrying. The aborted invocation is
archived under `backups/phase5-ipc-differential.GIzqtU/`.

#### Differential results — 2026-12-11

The corrected host harness completed all nine cases in the fixed
round order. The one-byte and intentional idle expiry controls
passed. The kernel, loader and shared artifacts match the pairing
run references. No new target build or QEMU execution was required.

| Round | Original pipe | Constant pipe | Read-only |
| --- | --- | --- | --- |
| 1 | RWDT at `0x49304240`, producer read ECALL | RWDT at `0x49703bd4`, consumer ioctl ECALL | Completed |
| 2 | Completed, 65536 bytes | RWDT at `0x49604968`, producer write ECALL | Completed |
| 3 | RWDT at `0x49604240`, producer read ECALL | RWDT at `0x49604968`, producer write ECALL | Completed |

The successful original pipe recorded sixteen 4096-byte writes
and sixteen matching consumer reads. The constant producer
recorded 4096-byte and one-byte writes. In its first stall, it
returned from eight writes of each size, waited on a full pipe,
then switched to the consumer, which had not recorded a pipe read.
The later constant stalls occurred with an empty pipe and a final
switch from consumer to producer. The producer's `write` and the
consumer's `ioctl` PC attribution uses the retained BFLT bounds
and exact BusyBox bytes. The values loaded into `a7` are 64 and
29 respectively. The relocation list has no entry overlapping
either instruction pair.

The concurrent pipe can stall without the `head` producer's
`/dev/zero` reads. The three synchronous read-only controls passed
within this run. They leave the full scope of the read path open.
The reset PCs cover multiple syscall wrappers, and the ring does
not identify the exact mechanism or privilege at reset. IPC is
FAIL and the root cause remains INCONCLUSIVE. The two pipe
producers use different write sizes, and the fixed order and
reboots after expiry may affect run state. The counts apply to
this bounded run.

The local archive `backups/phase5-ipc-differential.qaurCv/`
contains the executed harness, logs, raw rings and decoded
CSVs. Every raw ring reproduced its archived CSV, and the
evidence manifest passed verification. After the run, the
restored factory and Linux partitions and the partition table
matched the preflight digests.

### Consumer comparison

Reuse the pairing-run images and recovery spans. Run the board
wrapper with `--consumer-comparison`. After the one-byte and idle
RWDT controls, repeat the following pair three times in order:

```sh
/bin/busybox head -c 65536 /dev/zero | /bin/busybox wc -c
/bin/busybox head -c 65536 /dev/zero | /bin/busybox dd bs=4096 of=/dev/null status=none
```

The reference BusyBox enables `FEATURE_USE_SENDFILE`, which affects
the plain `cat` copy path. The selected `dd` path uses
`safe_read` and `full_write` and bypasses the stdio input path
used by `wc`. The two consumers also differ in setup and output.
For each completion require exit status zero and exactly 65536 bytes
of successful pipe reads and writes in the retained ring. For
`wc` also require the printed byte count. Preserve every generation
and apply the same start marker, single-reset and matching-PC
checks to stalls. The host mock exercised the main run entry point,
the alternating order, an intervening reset and both completion
paths. A prior full ring passed the byte check and a partial ring
was rejected.

#### Consumer comparison results — 2026-12-11

The archived run used the pairing-run images, reference DTB and
initramfs on CPU0 of the ESP32-P4 revision v1.3. The one-byte
control passed in generation 1 and the intentional idle expiry
produced one RWDT reset in generation 2.

| Round | `wc` | `dd` |
| --- | --- | --- |
| 1 | RWDT at producer read ECALL, before any recorded pipe transfer | RWDT at consumer ioctl ECALL, after sixteen 4096-byte writes and before the first recorded pipe read |
| 2 | Completed, 65536 bytes transferred | RWDT at producer read ECALL after ten 4096-byte transfers on each side |
| 3 | Completed, 65536 bytes transferred | Completed, 65536 bytes transferred |

Each stall produced one RWDT reset and the ROM and loader PCs
matched. The two producer PCs were `0x49604240`. The consumer
PC was `0x49603bd4`. BFLT bounds, unchanged instruction bytes
and the last scheduler switch identify the selected tasks and
syscalls. The ioctl request and caller cannot be determined
from the retained data. BusyBox `dd` bypasses the `wc` stdio
input path, yet the selected consumer reached the shared ioctl
wrapper before its first recorded pipe read. The `wc` applet's
stdio input path is therefore unnecessary for reproduction.
The three trials per consumer do not establish failure rates.
IPC remains FAIL and the cause remains INCONCLUSIVE.

The local archive `backups/phase5-ipc-consumer.F0aBVD/` contains
the executed harness, eight raw rings and decoded CSVs, ROM and
loader logs, image manifests and partition verification.
All eight raw rings reproduced their CSVs. The candidate and
recovery hashes matched. The initial and final board verification
logs report matching digests for the full factory and Linux
partitions and the partition table. This review used archived
evidence. The diagnostic firmware was not rebuilt or run again.

#### QEMU workload control — 2026-12-11

QEMU 10.0.13 ran the retained Linux 6.18 RV32 NOMMU Image on
`virt` in M-mode with one hart, 32 MiB RAM and the exact native
BFLT initramfs. All three alternating pairs returned zero,
each `wc` printed 65536, and the shell prompt returned. This
is a PASS for the workload under virt. The retained recorder
and native interrupt path were not exercised. The `dd` byte
totals were checked in the physical captures above.

The replay script, exact command, input hashes and UART output
are in `backups/phase5-ipc-consumer-virt.RcPmpI/`. The initial
harness expected a different prompt and timed out after boot
(`phase5-ipc-consumer-virt.vmiLv8`). The second attempt reached
the shell but omitted the devtmpfs mount needed for `/dev/zero`
(`phase5-ipc-consumer-virt.Lfw5Q1`). The final run corrected
both setup conditions without changing the boot artifacts.

#### Next entry diagnostic

For the next diagnostic, use the repeatable producer read ECALL
as the first scope for the pre-stack marker in
[ADR-0019](../../decisions/ADR-0019-pre-stack-ipc-marker.md).
The existing producer selection starts at the first pipe write.
A stall before selection, as in the first `wc` attempt here, or
in a different task or syscall provides no negative evidence
about pre-stack progress. Require a completed control showing
publication and clearance, a controlled pending-word reset,
and a stall after producer selection with the exact BFLT PC.
The owner approved diagnostic use of the header word on
2026-12-11.

The candidate uses `reserved[0]` at byte offset 32. In normal
mode, the assembly path stores `__NR_read` and the C hook clears
it after the vector event commits. A first observation per
generation adds event `0x713` immediately after its vector event
`0x712`. The two events share a PID and EPC. Stopping revokes
the task's destination. Formatting the next generation clears
the word.

Build the kernel using the diagnostic profile above. Reuse the
verified pairing-run loader, reference DTB and initramfs, and the
full partition recovery images. With owner authorization for
flashing, stage the recovery images and use the consumer-run
wrapper with `--prestack` in place of `--consumer-comparison`.
The wrapper uses the existing factory and Linux partition
offsets and verifies restoration on exit. The harness requires
the one-byte and idle controls to leave a zero word.

The explicit `hold` command arms the same one-shot RWDT and
leaves the assembly-written word intact after the vector event
commits. The 8192-byte pipe uses `dd` with two 4096-byte blocks
so the second input read follows the first pipe write that
selects the producer. The pipe must finish before expiry.
Require a single RWDT reset, a matching ROM and loader PC, a
valid generation with the event pair and a retained word of 63.
This tests the reset domain and reader without injecting an
exception or spinning in the entry path. Then try the original
64 KiB pipe three times in normal mode. A completed attempt
must record the same event pair, a cleared word and 65536 bytes
transferred in each direction. For a stall, preserve the word
and compare the ROM PC, producer identity and sequence of
committed events. A run without a completed control or without
an attributable stall leaves the corresponding check open.

#### Pre-stack build and static verification — 2026-12-11

The Linux 6.18 `Image` built with GNU GCC 14.2.0 and GNU
Binutils 2.44. The final build reported no compiler or linker
warnings. The effective one-shot config adds only
`ESP32P4_IPC_TRACE=y`. The P4IMG verified both CRCs and the
RV32 soft-float ELF at entry offset zero. The load range is
`[0x48000000, 0x48301298)`, below the initramfs.

Linked code saves user SP at `12(tp)` and obtains the selected
task's destination from `24(tp)`. It checks A7, the CLIC
interrupt flag and exception code, and saved MPP using only SP
as scratch. The instruction sequence stores A7 and executes
`fence iorw, iorw` before loading the kernel SP from `8(tp)`.
The publisher resolves the destination to `0x501080a0`, 32 bytes
into the retained header. The fork path clears the field and the
normal control revokes it before releasing the task reference.
The commit check precedes the zero store in the linked C hook.

The existing host ABI and twelve core cases passed. LeakSanitizer
could not attach in the sandbox, so the core cases ran with leak
detection disabled. Capture fixtures exercised both word values
and rejected missing or inconsistent vector evidence. The
mocked run exercised hold, completion, intervening reset and
recovery. The 8192-byte userspace workload returned zero and
printed 8192 on QEMU virt with the reference BFLT initramfs.
The native marker was not exercised in QEMU.

| Candidate artifact | SHA-256 |
| --- | --- |
| Kernel P4IMG | `af1df42f6b807b1c8307a25d49e0217aacdb30c6c53ea8fda004bebf6273bd8e` |
| `vmlinux` | `c3bb036078170b3f60a98afc3e6396f4745e8bca1c3ffa82c414cc57cd359db2` |

Build logs, script, linked disassemblies, manifests and QEMU
inputs are under `build/phase5-ipc-prestack.TN3tsh/`.

#### Pre-stack physical results — 2026-12-11

The board was the ESP32-P4 revision v1.3, CPU0, UART0 at
115200 baud. The executed wrapper and harness, verified image
digests, UART logs and rings are in the build directory's
`board/` subdirectory. The original bootloader, DTB, initramfs
and partition table were retained. The candidate loader and
kernel verified after the temporary writes.

| Generation | Check | Observed | Result |
| --- | --- | --- | --- |
| 1 | One-byte control | Output 1, exit zero and pending 0 | PASS |
| 2 | Idle expiry | Single RWDT, pending 0, ROM and loader PC `0x4817ca78` at `cpu_do_idle` | PASS |
| 3 | Held marker | Output 8192, exit zero, one subsequent idle RWDT and pending 63. Sequences 25–28 record vector, pre-stack observation, C entry and return for producer PID 36. | PASS |
| 4 | 64 KiB attempt 1 | 16 writes and 11 reads of 4096 bytes. Producer exited zero. ROM PC `0x49704240` is the consumer's read ECALL. Pending 0. | IPC FAIL |
| 5 | 64 KiB attempt 2 | One 4096-byte transfer on each side. Final switch selected producer PID 36, which owned the first pipe write. ROM PC `0x49304240` is its read ECALL. Pending 0. | IPC FAIL |
| 6 | 64 KiB attempt 3 | Twelve 4096-byte transfers on each side. Final switch selected producer PID 36. ROM PC `0x49604240` is its read ECALL. Pending 0. | IPC FAIL |

Each expiry produced a single reset and the ROM and loader PCs
matched. All six raw rings reproduced the archived CSVs. The
exact BusyBox file and the retained BFLT bounds place the three
stall PCs at text offset `0x4200`, at an ECALL preceded by
`li a7,63`. None of the relocation entries overlap those
instructions.

In generation 6, the producer previously recorded eleven vector,
C-entry and return triplets, including one pre-stack observation.
After the final switch the capture has neither a pending word
nor a later vector event. Generation 5 has neither marker after
the first pipe write. Generation 4 ended in the consumer, outside
the producer-only filter. On the observed producer stalls the
capture does not distinguish failure to take the trap from
progress before the store or failure to satisfy its predicate.
The ROM PC carries no privilege frame. The root cause remains
INCONCLUSIVE.

The held-word reset check passed. The normal path showed a zero
word after earlier marker observations in generations 4 and 6.
All three 64 KiB attempts stalled, leaving the completed 64 KiB
acceptance check open. ADR-0019 has partial validation.

The restoration script exited zero. The final flash verification
matched the preflight digests for the full factory partition
(1 MiB), full Linux partition (4 MiB), and partition table
(4096 bytes). The local archive
`backups/phase5-ipc-prestack.TN3tsh/` preserves the exact
candidate images, kernel ELF and configuration, linked
disassemblies, executed harness, serial logs, raw rings,
decoded CSVs and flash verification logs. The archive's
`evidence.sha256` records their hashes. The restoration
evidence is in `board/verify-restored.log` within the archive.

No broader BSP or clockevent stability regression test was run
with this diagnostic image. The stall was already present in prior
native images. The bounded attempts and instrumentation changes
leave comparative failure rates and timing effects unverified.

#### Pre-stack completion repeat — 2026-12-12

| Field | Value |
| --- | --- |
| Requirement | [ADR-0019](../../decisions/ADR-0019-pre-stack-ipc-marker.md) normal-mode completion and reset attribution |
| Validation class | Physical ESP32-P4 integration |
| Environment | ESP32-P4 revision v1.3, CPU0, UART0 at 115200 baud, esptool 4.14.0 at 460800 baud |
| Source and build provenance | P4Linux branch at `0a1f894` and kernel baseline `35b257738`. Reused the archived pre-stack loader and Linux 6.18 P4IMG from the previous run. The current host harness moves pipefail setup out of the redundant preparation command and sets it explicitly for the one-byte control. |
| Evidence | Local archive `backups/phase5-ipc-prestack-repeat.D4xg2Y/`, with image and recovery hashes, the exercised wrapper and harness, raw UART, six rings, and flash verification logs |
| Status | Pre-stack diagnostic PASS. IPC FAIL and root cause INCONCLUSIVE. |

With owner authorization, the archived wrapper verified the target
identity and original factory, Linux and partition-table digests.
It wrote and verified the same candidate loader and P4IMG, then ran
`ipc_retained_trace.py --prestack` using the active worktree harness.
The wrapper used the previous run's full recovery images. The normal
workload was `/bin/busybox head -c 65536 /dev/zero | /bin/busybox wc -c`.
A valid completion required exit zero, printed count 65536, 65536
recorded bytes on each pipe side, adjacent `0x712` and `0x713` for the
same PID and EPC, and a zero pending word.

| Generation | Check | Observed | Result |
| --- | --- | --- | --- |
| 1 | One-byte control | Output 1, exit zero, pending 0 | PASS |
| 2 | Idle expiry | Single RWDT, matching ROM and loader PC `0x4817ca78`, pending 0 | PASS |
| 3 | Held marker | Output 8192, exit zero, single RWDT with matching PC `0x4817ca78`, paired events and pending 63 | PASS |
| 4 | 64 KiB attempt 1 | 32768 bytes per side, single RWDT with matching PC `0x49604240`, pending 0 | IPC FAIL |
| 5 | 64 KiB attempt 2 | 36864 bytes per side, single RWDT with matching PC `0x49604240`, pending 0 | IPC FAIL |
| 6 | 64 KiB attempt 3 | Output 65536, exit zero, 65536 bytes per side, paired events at sequences 22 and 23 for PID 36 and EPC `0x49604240`, pending 0 | PASS |

All six raw rings reproduced their CSVs. Both stalls ended with a
switch to producer PID 36. The retained BFLT range places the
saved PC at text offset `0x4200`, previously verified as the
producer read ECALL for the same BFLT image. The stalls recorded
seven and eight earlier vector events, respectively. Neither
capture has a vector event after the final switch. The completed
attempt recorded fourteen vector events. The remaining zero word on
the stalled path cannot distinguish trap delivery from progress
before the marker store or a predicate miss. This run closes the
completed-control check for ADR-0019. The next IPC diagnostic needs
an observation that can distinguish those cases. The native
firmware was reused, with no new build, QEMU, or sustained
clockevent run.

The wrapper exited zero after restoring the full factory and
Linux partitions and verifying them and the partition table
against their preflight digests. See `verify-restored.log` and
`evidence.sha256` in the repeat archive.

#### Linked entry audit of the completion repeat — 2026-12-12

The two archive manifests and the repeat's candidate digests
verified. In all three generations, PID 36 had BFLT text
`[0x49600040, 0x496687c0)`. The known producer read ECALL is
at offset `0x4200`, runtime PC `0x49604240`. Every observed
`0x712` vector event had a corresponding C-entry and user-return
event with the same PID and an EPC advance of four on return.

| Generation | Result | Vector / C-entry / return triplets | Last triplet sequences | Last switch | Pending word |
| --- | --- | --- | --- | --- | --- |
| 4 | RWDT at `0x49604240` | 7 | 53 / 54 / 55 | Sequence 78, PID 37 to 36 | 0 |
| 5 | RWDT at `0x49604240` | 8 | 60 / 61 / 62 | Sequence 87, PID 37 to 36 | 0 |
| 6 | Completed | 14 | 146 / 147 / 148 | Sequence 177, PID 8 to 34 | 0 |

At ELF address `0x181b00`, `handle_exception` exchanges TP with
`mscratch`. The user path branches on nonzero TP to the store
of the incoming SP at `0x181b10`. The marker loads the task's
destination at `0x181b14`, then tests destination presence,
A7 equal to 63, non-interrupt MCAUSE with low bits equal to 8,
and MSTATUS.MPP equal to zero. The store is at `0x181b4c`,
followed by a fence. The kernel SP load begins at `0x181b52`.
These are ELF addresses. The captured userspace PCs are runtime
addresses. The later `0x712` hook requires a constructed frame,
exception code 8 and A7 equal to 63, and its C check requires the
selected producer and a saved user context. Both checkpoints
therefore share predicates. A missing pair cannot independently
establish where execution stopped. The ROM PC provides no saved
MCAUSE or MSTATUS for either stall.

A candidate diagnostic would add one retained progress word for
the selected task immediately after the existing destination
check, before the A7, MCAUSE and MPP tests. SP can hold the
published destination and an aligned, nonzero TP can serve as
the progress value without consuming another live register.
The current qualified marker would remain the later checkpoint.
At the first point where the full frame and kernel context are
ready, a diagnostic hook would inspect the progress word
without the current syscall or origin filters. For a relevant
predicate miss it would commit the saved EPC, raw MCAUSE
from the existing `pt_regs.clic_mcause`, MSTATUS and A7 to the
ring before clearing the progress word.
The diagnostic must bound such records, clear completed entries
before dispatch can permit another trap, and verify that an IRQ
or an earlier entry cannot be mistaken for the failing ECALL.
Use the retained generation, selected task and saved frame to
attribute a miss. A progress word alone only establishes that
an entry for the selected task reached the checkpoint.

The proposed checkpoint still depends on the scratch exchange,
the SP store through TP and the destination load. A zero word
cannot separate failure to take the trap from failure inside
that prefix. A positive progress word with a zero qualified
word and no committed frame places the last observation before
the qualified checkpoint, with the exact predicate outcome
unresolved. A recorded frame with the producer's BFLT EPC can
identify a failed predicate directly. Any attempt to observe
before the first SP store needs an independent observation
mechanism or a separately qualified way to save live registers.

Before implementing, review the additional retained header word
and its lifecycle under ADR-0019. Require linked verification
of register preservation, a completed normal control, known
predicate-miss and pending-reset controls, and a reproduced
stall with an attributable capture. This audit used existing
artifacts. No firmware was rebuilt, flashed or run.

#### Entry checkpoint candidate — 2026-12-12

| Field | Value |
| --- | --- |
| Requirement | [ADR-0020](../../decisions/ADR-0020-ipc-entry-checkpoint.md) progress before filtering and raw saved-frame attribution |
| Validation class | RV32 build and linked inspection, host capture checks |
| Source and build | Existing experimental Linux 6.18 source profile and effective CPU0 NOMMU configuration. Rebuilt affected objects and linked using GNU GCC 14.2.0 and GNU Binutils 2.44. |
| Evidence | Local build directory `build/phase5-ipc-entry-checkpoint.2uhzD6/` |
| Status | Build and linked checks PASS. Board and QEMU NOT TESTED. |

The linked vector stores TP at offset four from the published
destination and fences before testing A7, MCAUSE and MPP.
The captured register frame is complete before the new hook.
The hook clears the added word with a fence before dispatch.
Normal mode bounds predicate-miss evidence to a pair at the
last observed producer read EPC. Held mode instead seeks a real
non-read U-mode ECALL from the same producer after a recorded
read. The parser accepts only consecutive paired events with a
matching EPC. It rejects a live checkpoint on a completed control.
Archived held and completed captures and synthetic predicate-pair
fixtures passed the host checks.

The effective kernel config matches the previous candidate. The
RV32 ELF and P4IMG verified, including both CRCs and the load
range `[0x48000000, 0x483012d8)`. The P4IMG SHA-256 is
`da6f56fcc3c464f1cc69032f27c2cd37a359a79acc144257fd9d4837654e758a`.

Run the board procedure from the repository root with
`bash build/phase5-ipc-entry-checkpoint.2uhzD6/run-board.sh`
after owner authorization. It verifies the board identity, recovery
images and original partition digests before flashing the verified
diagnostic loader and candidate kernel to the existing factory and
Linux offsets. The UART harness runs with `--entry-checkpoint`.
Require the one-byte and idle controls, the held 8192-byte control
with its genuine non-read frame, and the original 64 KiB workload
with a completed control and an attributable stall. Preserve all
captures. The wrapper restores factory and Linux and verifies both
full partitions and the partition table on exit.

##### Physical checkpoint run — 2026-12-12

The owner authorized the temporary flash and restoration. The
run used the reference ESP32-P4 revision v1.3, loader, DTB and
BFLT initramfs. The local archive
`backups/phase5-ipc-entry-checkpoint.mATAzP/` contains the exact
candidate, exercised harness, six rings, UART and flash logs.

| Generation | Check | Observed | Result |
| --- | --- | --- | --- |
| 1 | One-byte control | Output one, exit zero, one byte each way, both words clear | PASS |
| 2 | Idle expiry | Single RWDT, matching ROM and loader PC `0x4817cb18`, both words clear | PASS |
| 3 | Held control and predicate miss | Output 8192, exit zero, one subsequent idle RWDT, qualified word 63 and progress word zero | PASS |
| 4 | 64 KiB attempt 1 | 40960 bytes each way, producer selected, nine earlier matched vector/C-entry/return triplets | IPC FAIL |
| 5 | 64 KiB attempt 2 | No transfer or first pipe write before the final switch | IPC FAIL |
| 6 | 64 KiB attempt 3 | 36864 bytes each way, producer selected, eight earlier matched triplets | IPC FAIL |

The held control recorded `0x714` and `0x715` at sequences 28 and
29 for PID 36. The frame had EPC `0x49304968`, raw MCAUSE
`0x08000008`, MSTATUS `0x00000080` and A7 64 (`write`).
It was a U-mode ECALL outside the read predicate. The successful
read checkpoint in the same generation precedes it.

Each normal attempt produced one RWDT reset and a matching ROM
and loader PC of `0x49304240`. That is offset `0x4200` of PID 36's
BFLT text, which matches the reference read ECALL. Both words
were zero and no predicate-miss pair was committed in any stall.
Generations 4 and 6 have no triplet after the final switch to
PID 36. Generation 5 ended before the first pipe write publishes
the marker destination. The stall evidence leaves the trap
delivery and earliest entry prefix unresolved. The bounded run
has no completed 64 KiB control. ADR-0020 remains partial and the
IPC cause remains INCONCLUSIVE. All six raw rings reproduced
their decoded CSVs. The Flight Recorder ABI and 12 host core cases
also passed.

The wrapper restored the original factory and Linux images and
verified both full partition digests and the partition table
against preflight. See `board/verify-restored.log` and
`evidence.sha256` in the archive.

An independent clean kernel build completed with the same effective
configuration. Its allocated executable sections match the tested
incremental build byte for byte. The raw Images differ in 43 bytes
outside those sections. The tested incremental P4IMG remains the
physical reference. See `clean-build.log` and
`clean-comparison.log` in the archive.

##### Completion repeat on the same checkpoint image

The owner requested the pending ADR-0020 control. The wrapper
used the exact archived loader and P4IMG from the preceding
physical run. It verified the original partitions and flashed
candidate digests. The evidence is in the local archive
`backups/phase5-ipc-entry-repeat.ZgZ2HM/`.

| Generation | Check | Observed | Result |
| --- | --- | --- | --- |
| 1 | One-byte control | Output one, exit zero, one byte each way, both words clear | PASS |
| 2 | Idle expiry | Single RWDT, matching ROM and loader PC, both words clear | PASS |
| 3 | Held control | 8192 bytes and exit zero, one subsequent idle RWDT, qualified word 63 and progress word zero. PID 36 repeated its `write` predicate-miss pair. | PASS |
| 4 | 64 KiB attempt 1 | Output 65536, exit zero, 65536 bytes each way, events `0x712` and `0x713` at sequences 19 and 20, both words clear | PASS |
| 5 | 64 KiB attempt 2 | RWDT at `0x49604240` in the selected task's BFLT read ECALL, before the first pipe write | IPC FAIL |
| 6 | 64 KiB attempt 3 | Producer wrote 65536 bytes and exited zero. RWDT at `0x49603bd4` in the selected consumer's BFLT ioctl ECALL, before the first recorded pipe read. | IPC FAIL |

Both stalls retained zero in both words and had matching ROM and
loader PCs. Their placement is outside the producer checkpoint:
generation 5 precedes publication of the task destination, and
generation 6 ends in the consumer. Use the earlier selected-producer
stalls to assess the producer checkpoint's limits. The same-image
normal completion closes the remaining ADR-0020 diagnostic control.
IPC remains FAIL and the cause remains INCONCLUSIVE. No new build
or QEMU run was needed for this hardware repeat.

All six raw rings reproduced their CSVs. The wrapper exited zero
after restoring the original factory and Linux images and verifying
both full partition digests and the partition table against
preflight. The repeat archive contains `summary.txt`,
`verify-restored.log` and `evidence.sha256`.

#### Early BFLT role identification and vector trace feasibility

The ADR-0020 completion repeat exposed stalls before the first
producer write and in the consumer. The new opt-in workload
invokes `/usr/bin/head` and `/usr/bin/wc`. Both paths are existing
symlinks to the same `/bin/busybox` in the archived initramfs.
Using explicit external paths gives the BFLT loader distinct
`bprm->filename` values before returning to userspace. The
experimental patch records producer and consumer role events
(`0x716` and `0x717`) with PID and relocated text bounds. Each
role event follows the existing BFLT text event for the same
task. The existing pre-stack marker still uses first pipe write
publication. Role identification provides the task evidence
needed to design separate producer and consumer checkpoints.

With the verified reference RV32 Image and initramfs on QEMU
virt, all three `/usr/bin/head | /usr/bin/wc` trials printed
65536 and exited zero. The same replay also completed three
head-to-dd controls. This validates the applet paths and payload
in the reference userspace. The new BFLT events belong to the
native diagnostic profile. A host capture fixture passed when
both role events preceded their respective U-mode returns,
and rejected a role placed after return. Local evidence and
replay are in `backups/phase5-ipc-applet-paths.SX6Nzl/`.

For a board qualification, use `--entry-checkpoint --applet-paths`
with the same one-byte, idle and held controls followed by the
64 KiB alias workload. Require one role per PID, matching BFLT
bounds, and a subsequent first U-mode return for each PID on a
completed pipeline. On a stall, use role records and the
generation to attribute the saved PC, preserving any missing
roles as evidence. Compare reproduction with the original
invocation before depending on the alias workload.

For the next checkpoint design, bind each role to the task
during this BFLT hook, publish its destination before the first
U-mode return, and keep the roles in separate retained state
until disarm or generation change. A shared pending word would
allow one role to overwrite the other's evidence. The producer
control should cover its first read; the consumer control should
cover a known ioctl in its first-call path. Preserve the existing
reference workload and first-write mode for comparison. This
requires a review of the ownership and retained layout before
implementing the additional writers.

The linked exception prefix exchanges TP with MSCRATCH. At that
point TP is the context pointer and MSCRATCH holds the incoming
TP. SP and the other GPRs are live. Adding a software marker
that changes a live register would require an independently
qualified save location. The ESP32-P4 revision v1.3 TRM
documents a CPU instruction trace interface and a Trace
Encoder that reports branch and exception information.
This provides a candidate independent observation before the
first SP store.
[ESP32-P4 v1.3 TRM, CPU trace](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=148)
[ESP32-P4 v1.3 TRM, Trace Encoder](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=181)

First qualify TRACE in isolation on a deterministic U-mode
ECALL and decode the known vector and first store. Verify CPU0
routing, buffer placement and bounded capture behavior. A
second control must prove that the selected buffer and its
write position can be recovered after the existing diagnostic
RWDT reset, before using reset captures to infer trap delivery.
These TRACE properties remain unverified. The current patch
does not configure TRACE or change the trap entry.

##### Physical qualification of the BFLT role records

The incremental Linux 6.18 RV32 build used the previous
effective configuration. The linked BFLT loader and role
writer were present in the ELF. The P4IMG verified its header
and payload CRCs and the runtime interval
`[0x48000000, 0x483012d8)`. The executed P4IMG SHA-256 is
`0c337ea64b7fba4461c8037b4cde04e3d716c88509dfc820314aa6c20f9df96f`.

On the ESP32-P4 revision v1.3 CPU0 reference board, the owner
authorized the temporary diagnostic loader and Linux flash.
Both candidate spans verified. The one-byte control, idle
watchdog and held-mode non-read ECALL control passed. All
three alias workloads recorded distinct producer and consumer
PIDs, matching relocated BFLT bounds, and a first U-mode return
after each role record.

| Generation | Result | Role and checkpoint observations |
| --- | --- | --- |
| 4 | 65536 bytes in both directions, exit zero | Producer PID 36 role/return sequences 22/28, consumer PID 37 sequences 19/24. Qualified and progress words both clear. |
| 5 | RWDT at `0x49703bd4` after 65536 bytes written and before the first recorded read | Consumer PID 40 role/return sequences 38/39. Last switch selected PID 40, and its BFLT bounds attribute the PC to the existing ioctl wrapper. |
| 6 | RWDT at `0x49604240` after 49152 bytes in both directions | Producer PID 36 role/return sequences 18/23. Last switch selected PID 36, and its BFLT bounds attribute the PC to the read ECALL. |

Both stalls retained zero qualified and progress words. The new
events establish both task identities before U-mode on the
completed and stalled paths. They do not add a checkpoint to the
consumer or move the producer checkpoint. BFLT role
identification passes. IPC remains FAIL and the cause remains
INCONCLUSIVE. All six raw rings reproduced their decoded CSVs.

The wrapper restored factory and Linux and verified their full
digests and the partition table against preflight. The archive
preserves the executed incremental build log, candidate
fingerprints and board evidence in `evidence.sha256`.
