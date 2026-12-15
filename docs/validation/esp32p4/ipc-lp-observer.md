# LP observer in the native Linux IPC diagnostic

| Field | Value |
| --- | --- |
| Requirement | [ADR-0022](../../decisions/ADR-0022-lp-cpu-observer.md), Linux diagnostic follow-up |
| Baseline | [Standalone LP observer PASS](lp-observer.md), [timed CPU0 snapshot](trace-preflight.md#physical-timed-context-results) |
| Test class | Static, then ESP32-P4 v1.3 physical integration |
| Status | Physical PASS for corrected LP capture. Physical FAIL for IPC in all three 64 KiB trials. |

## Objective and acceptance

Boot the exact timed CPU0 snapshot kernel image on a loader with the
opt-in LP observer. Preserve the recorder allocation and keep the
kernel and Device Tree identical to the earlier timed CPU0 run. Start
the LP program from the diagnostic loader before handing off CPU0.
The LP program reads, validates and associates the sequence-one
Flight Recorder ARM event with its own samples. It captures the PC,
SP and last-exception register as 32-bit words. A second PC read in
each sample bounds the register read interval. Equality of those
two PC values is an observation of register stability across the
interval. It gives no atomicity guarantee for the other reads.
Bracket each sample with read-only checks of
`LP_CLKRST_RESET_CAUSE.HPCORE0_RESET_CAUSE`. Each trial starts from
POR. The LP program discards an in-flight sample and stops when the
reset cause changes. Require it to report the diagnostic RWDT
boundary alongside the ROM and loader evidence.

Require the one-byte pipeline to exit zero and both recorder byte
totals to equal one. Expect exactly one diagnostic RWDT, matching ARM
record generation and commit word, and 63 or 64 valid contiguous LP
samples from the last 64-slot ring. A reset during publication may
leave one slot uncommitted. Require at least one sample with two
matching PCs in the linked Linux executable text. The runner may
then execute three 64 KiB trials. A completed trial must record
both byte totals. A stalled trial must yield the retained LP samples,
the original Flight Recorder and matching ROM and loader reset PCs.
A failure to observe a stall leaves the cause inconclusive.

The LP cadence uses the SDK's cycle delay with a nominal 10 ms
interval and a 4096-sample limit. The actual elapsed time depends on
the LP clock. The retained ring timestamps are 32-bit LP cycles.

## Procedure

Use the loader SDK configuration from the earlier retained trace
run. Enable `CONFIG_BOOTLOADER_CUSTOM_RESERVE_RTC` with size
`0x2100`, `CONFIG_ULP_COPROC_ENABLED`, `CONFIG_ULP_COPROC_TYPE_LP_CORE`
and `CONFIG_ULP_COPROC_RESERVE_MEM=4096`. Disable
`CONFIG_ULP_PANIC_OUTPUT_ENABLE` so LP faults go to the retained
status record. Keep the existing CPU0-only loader, partition layout
and PSRAM configuration.

```bash
source third-party/esp-idf/export.sh
idf.py -C bootloader/esp32p4 -B "$run/build" -D "SDKCONFIG=$run/sdkconfig" \
    -D COMPONENTS=main -D P4_LINUX_BOOT=ON -D P4_LINUX_ENTER=ON \
    -D P4_IPC_RETAINED_TRACE=ON -D P4_IPC_LP_OBSERVER=ON build
python3 tests/esp32p4/lp-observer/check_linux_layout.py \
    "$run/build/p4linux_loader.elf" \
    "$run/build/esp-idf/main/ipc_lp_observer/ipc_lp_observer.elf"
```

Stage the verified `p4linux_loader.bin`, `kernel-ipc.p4img`,
`initramfs.p4img` and `dtb.p4img` in `candidate/`. Record the
runtime start and end of Linux executable text in `kernel-text.txt`
as two hexadecimal addresses derived from the exact kernel ELF and
P4IMG load address. Record digests of these inputs in
`preflight.sha256`. Stage the recovery binaries and board identity
log with their digests as in the
[standalone run](lp-observer.md#procedure).

```bash
bash tests/esp32p4/run-ipc-lp-observer.sh "$run"
```

The runner verifies the identity and all five original flash
regions used by the profile. It writes factory and Linux
temporarily, verifies both images and monitors UART at 115200 baud.
The harness drives a hardware reset through RTS before each trial
and requires a POR banner and LP readiness. It arms the existing
one-second CPU0 snapshot with `snap`, waits for the RWDT and checks the
retained records.
On exit the runner restores factory and Linux, re-verifies
all five flash regions and returns the board to normal boot.

## Initial control, 2026-12-14

The one-byte control completed and the recorder confirmed both
transfers. One RWDT occurred, the retained LP samples matched the
recorder ARM record, and the ROM saved PC was `0x4817d3b0`.
All 64 LP slots contained post-reset addresses, mostly within
`s_test_psram` in the exact factory ELF. The LP observer continued
sampling during ESP-IDF startup as the loader recovered, overwriting
the pre-reset window. The host positive criterion rejected the run
and kept the 64 KiB trials gated. The archive is
`backups/phase5-ipc-lp-linux.3Jm4qx/`.

The initial runner supplied an extra argument in its restore command.
The restore was repeated directly using the verified recovery images,
and all five digests matched. The runner was corrected before the
reset-boundary retry.

## Reset-boundary retry

The corrected RV32 images built successfully. The Flight Recorder
remains at `[0x50108080, 0x5010a080)` and the LP reservation is
`[0x5010a200, 0x5010b200)`. The observer state lies at
`[0x5010a838, 0x5010af54)`, below the LP stack top at `0x5010b1f0`.
Disassembly verifies that the two reads of the HP reset-cause field
enclose the four observation-register reads. The branch on a new
reset cause precedes any writes to the current sample slot.
Host checks accepted valid 63- and 64-slot frames across RV32 cycle
wrap and rejected both an invalid reset boundary and a corrupt
sample. The exact candidate and validated host evidence are in
`backups/phase5-ipc-lp-boundary.2RLY72/`.

The first request for the hardware retry was blocked by the automated
access review on 2026-12-14. The archived candidate ran on 2026-12-15
with matching preflight hashes.

### Physical results, 2026-12-15

| Case | Pipeline | Bytes read / written | CPU0 PC in all 64 LP samples and ROM | CPU0 SP | Last-exception PC register |
| --- | --- | --- | --- | --- | --- |
| `00-lp-1` | Completed, exit zero | 1 / 1 | `0x4817d3b0` (`cpu_do_idle`) | `0x48249ee0` | `0x49404402` |
| `01-lp-65536` | Stalled | 53248 / 65536 | `0x49504240` (consumer read ECALL, PID 37) | `0x4958dda0` | `0x4950423c` |
| `02-lp-65536` | Stalled | 40960 / 40960 | `0x49204240` (producer read ECALL, PID 36) | `0x4928ddc0` | `0x4920423c` |
| `03-lp-65536` | Stalled | 36864 / 36864 | `0x49204240` (producer read ECALL, PID 36) | `0x4928ddc0` | `0x4920423c` |

Each trial started with POR and recovered after one `0x09` RWDT.
The LP boundary was `0x09`, the ARM identity matched, and all 64
samples passed the commit and sequence checks in each trial. The two
CPU0 PC reads agreed in every sample. Each window spanned about
10.09 million LP cycles. Flight Recorder occupancy was 53, 133, 94
and 91 of 252 entries, in trial order. The one-second CPU0 timer
snapshot committed in the control and was absent in all three stalls.

For each stall, the last scheduler switch selected the same process
identified by the retained BFLT text mapping. At offset `0x4240` in
the exact BusyBox BFLT file, the four bytes encode `ecall`; the
preceding instruction at `0x423c` loads syscall 63 into `a7`.
The last-exception PC register held the preceding instruction's
address. The register samples establish a persistent observation
at the read ECALL before reset. CPU0 privilege, the exception cause
and execution of the first trap-vector instruction remain unresolved.

The runner restored the original factory and Linux images. Esptool
verified five flash digests, including the partition table, initramfs
and DTB. The restored UART shell reported `6.18.0-p4linux-debug+`.
The archive contains the per-case UART transcripts, recorder dumps,
candidate binaries and `observed-summary.log`. The
`physical-evidence.sha256` manifest covers the run and restoration.

### U-mode ECALL witness control

The standalone fixture in `backups/phase5-ipc-lp-ecall.nFUzly/fixture/`
uses the qualified LP image placement, the parked CPU0 capture and the
same factory-only recovery procedure. It uses the SDK's existing IRAM
RX permissions. Its U-mode routine has a bounded loop followed by
`li a7, 63; ecall`. The diagnostic vector starts with the same
`csrrw tp, mscratch, tp` as Linux. It publishes the resulting values of
`tp` and `mscratch`, the cause, EPC and syscall number before parking.
The LP program samples the last-exception PC in the U-mode loop and
again in the vector park.

Require the linked RV32 images to preserve the recorder allocation and
the exact ECALL and vector-entry instructions. The physical run must
show cause 8, the exact ECALL EPC, syscall 63 and both expected CSR
exchange values. The LP sample and recorder fingerprint must survive
one RWDT. The host runner checks the archived binaries and recovery
images before writing factory, then checks the original flash digests
after restoring factory. Linux, the second-stage bootloader and the
partition table stay resident during the fixture.
[ESP32-P4 revision v1.3 CPU debug interface](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=158)

From the repository root, with the run directory assigned to `run`:

```bash
source third-party/esp-idf/export.sh
idf.py -C "$run/fixture" -B "$run/build" -D "SDKCONFIG=$run/sdkconfig" \
    -D IDF_TARGET=esp32p4 build
python3 "$run/fixture/check_layout.py" "$run/build/p4linux_lp_observer.elf" \
    "$run/build/esp-idf/main/lp_observer/lp_observer.elf"
python3 "$run/fixture/check_ecall.py" "$run/build/p4linux_lp_observer.elf" \
    backups/phase5-ipc-timer-snapshot.Ua7yER/candidate/vmlinux \
    --nm "$(command -v riscv32-esp-elf-nm)"
bash "$run/fixture/run-board.sh" "$run"
```

#### Physical ECALL control, 2026-12-15

The fixture passed on ESP32-P4 v1.3. Static checks matched the first
vector word `0x34021273` to `handle_exception` in the exact timed
Linux ELF. The controlled U-mode ECALL at `0x4ff013d4` reported cause
8 and `a7=63`. The first vector instruction exchanged the test values
of `tp` and `mscratch`. The vector retained `tp=0x50545631` and
`mscratch=0x13572468`, with CPU0 parked at `0x4ff01450`.

The LP observed the U-mode loop at `0x4ff013c8` with last-exception
PC zero. After trap entry, the LP observed last-exception PC
`0x4ff013d0`, the preceding `li a7,63`. One `0x09` RWDT recovered
the sample and the Flight Recorder fingerprint stayed at
`0x41094bcc`. The restore verified the original factory, Linux
and partition table digests. The restored UART shell reported
`6.18.0-p4linux-debug+`. The test archive's
`physical-evidence.sha256` records the run and its restoration.

The three archived Linux stalls showed the same four-byte
displacement from ECALL to last-exception PC. The last instrumented
producer read had already returned in both producer stalls, and the
recorder shows intervening consumer pipe reads. In the consumer
stall, the recorder shows intervening producer read traps and exit.
These observations support the exception-boundary diagnosis. The
LP register provides a PC value without an occurrence identifier
or an instruction-retirement indication. Execution of the first
vector instruction during the final stalled call remains
INCONCLUSIVE. This iteration ran the standalone comparison
against the archived Linux captures.
