# Retained witness for the last native Linux read ECALL

| Field | Value |
| --- | --- |
| Requirement | [ADR-0020](../../decisions/ADR-0020-ipc-entry-checkpoint.md) and [ADR-0022](../../decisions/ADR-0022-lp-cpu-observer.md) |
| Baseline | [LP reset-boundary capture and U-mode ECALL control](ipc-lp-observer.md) |
| Status | One-byte control PASS. IPC FAIL in two of three 64 KiB trials. Final producer vector instruction INCONCLUSIVE. |

## Objective and acceptance

Attribute vector progress to the read ECALL pending at RWDT in either
BusyBox BFLT task. Apply the [vector witness patch](../../../patches/linux/esp32p4/experimental/ipc-vector-witness.patch)
after the timed CPU0 snapshot patch. Use the existing LP observer loader
and exact initramfs and DTB from the LP reset-boundary run.

The `vector` command arms the recorder and LP capture. After role
identification, the existing early entry path verifies user ECALL
cause and syscall number and compares EPC to the exact relocated BFLT
read site. It increments the role's entry counter and commits EPC
after the first vector instructions and the incoming SP store. The
user-return path records the completion counter and clears the pending
EPC before restoring userspace. Both role slots are inside the existing
Flight Recorder header's diagnostic words. The patch preserves the
architecture entry prefix and the user SP store.

Require the one-byte pipeline to complete, both roles to record
entry and matching return counts, neither role to have a pending
read, and the LP capture to recover through one RWDT as in the
established control. Only then run three 64 KiB trials. For a stalled
call, require a pending EPC that matches the role mapping, the
independently sampled CPU0 PC and the ROM saved PC. Require entry to
lead the return counter by exactly one. A missing or inconsistent
marker leaves the first vector instruction inconclusive.

This is a retained software witness for a point reached after the first
vector instructions. It relies on the static linked control flow for
that implication. The additional probe can affect timing.

## Procedure

The archive `backups/phase5-ipc-vector-witness.GL2okP/` retains the exact
kernel patch, configuration, binaries, build and static logs and
the UART harness. Build the instrumented Linux 6.18 RV32 kernel with:

```bash
make -C "$src" O="$out" ARCH=riscv CROSS_COMPILE=riscv64-linux-gnu- -j4 Image
python3 scripts/p4mkimage.py --type kernel --input "$out/arch/riscv/boot/Image" \
    --output "$run/candidate/kernel-ipc.p4img"
bash "$run/run-board.sh" "$run"
```

The runner verifies flash and board identity before writing the
temporary factory and Linux images. The UART harness runs the one-byte
gate before the three larger trials. The runner restores factory and
Linux and verifies all five original flash digests on exit.

## Physical results, 2026-12-15

The incremental Linux build and RV32 P4IMG checks passed. The linked
vector starts at `0x481825c0` with `csrrw tp, mscratch, tp`. The
disassembly confirms the original incoming-SP store precedes the
witness. The host checks accepted matching role counts and an exact
pending-PC match, rejected a wrong PID, and treated a mismatching LP
PC as inconclusive.

| Case | Outcome | Bytes read / written | Producer entries / returns | Consumer entries / returns | ROM and LP PC |
| --- | --- | --- | --- | --- | --- |
| `00-lp-1` | Completed | 1 / 1 | 1 / 1 | 2 / 2 | `0x4817d528`, idle |
| `01-lp-65536` | Stalled | 32768 / 32768 | 9 / 9 | 9 / 8 | `0x49204240`, producer read ECALL |
| `02-lp-65536` | Completed | 65536 / 65536 | 16 / 16 | 17 / 17 | `0x4817d528`, idle |
| `03-lp-65536` | Stalled | 32768 / 32768 | 9 / 9 | 9 / 8 | `0x49204240`, producer read ECALL |

Each case recovered 64 committed LP samples after one `0x09` RWDT.
All samples in each case agreed with the ROM saved PC. The two
completed cases had cleared pending words for both roles. In each
stall, the producer word was clear and the consumer word retained
`0x49504240`. The Flight Recorder shows that consumer waiting on
the empty pipe before CPU0 selected the producer. This validates
retention of an outstanding read for the other role in a stalled
run. It does not identify a vector instruction for the producer's
final call.

Both stalls retained 80 of 252 Flight Recorder records and the LP
last-exception PC was `0x4920423c` in every sample. The CPU0 timer
snapshot committed in both completions and was absent in both
stalls. The last producer call did not publish the qualified
pre-stack witness. This leaves exception delivery, the early vector
prefix and the marker's qualification or publication unresolved.

The runner restored the original factory and Linux images and
verified all five original flash digests. The restored UART shell
reported `6.18.0-p4linux-debug+`. The physical run and host
correlation are archived in `backups/phase5-ipc-vector-witness.GL2okP/`
under `physical-evidence.sha256`. QEMU was not run for this candidate.
