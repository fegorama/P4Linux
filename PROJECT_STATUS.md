# P4Linux project status and handover

**Latest validated physical DEBUG** — DEBUG96 PASS on 2026-12-09 for scoped RWDT, Flight Recorder recovery, CSR recovery and cycle rollover. [Dedicated run](docs/validation/esp32p4/README.md#debug96-dedicated-physical-run)

## Current development scope

Phase 5 native Linux integration is active by owner approval on 2026-12-10, following the [Phase 4 CPU0 qualification PASS](docs/validation/esp32p4/phase4-bsp-qualification.md#gate-disposition). The target remains Linux 6.18 RV32 NOMMU on CPU0. Use the existing [physical periodic and one-shot results](docs/validation/esp32p4/phase5-linux-systimer.md#dedicated-physical-run) as scoped baselines.

## Audit closeout

- **Autonomous BSP** — DEBUG28 is the physical reference for its standalone flash, PSRAM, traps, CLIC, timer, atomic and PMP/U-mode tests. DEBUG96 is the separate retention and diagnostic reference.
- **Host and static checks** — DEBUG27/28/95/96 manifests verified. Strict Flight Recorder ABI and all 12 core tests passed. Rebuilt DEBUG96 config and artifact hashes, retained layout and ABI comparisons verified.
- **SDK dependency finding** — The diagnostic ELFs retain FreeRTOS helper symbols through ESP-IDF linkage, although the observed autonomous BSP path does not start the scheduler. The CPU0 call-path audit qualifies the exercised bootstrap and diagnostic boundary. Production ownership remains open.
- **Historical integration evidence** — The Phase 5 periodic and one-shot Linux workloads passed on 2026-12-10. The historical run ended at the one-shot Linux shell. Its capture does not qualify the outstanding BSP tests. [Historical run](docs/validation/esp32p4/phase5-linux-systimer.md#dedicated-physical-run)
- **Audit scope** — Documentation and local evidence only. Both source worktrees retain their pre-existing changes. New QEMU and board execution were not part of this audit.

## Flight Recorder qualification

**DEBUG96 Flight Recorder v1 diagnostic profile — PASS.** The [mixed physical run](docs/validation/esp32p4/debug96-fr-consolidation.md#physical-results) initialized an invalid test ring with authorization, passed FR02–FR09, guarded CSR recovery and cycle rollover, and completed five ordinary plus five staged RWDT resets on one UART connection. Every trigger produced exactly one 0x09 and preserved the applicable fingerprints. Recovery reused sequences 255–259. At the end of that run the recorder reported generation 1, sequences 8–259, 252 valid events and FNV-1a 64 `0x56f05d1ca88bdb09`. The run used the installed factory monitor and performed no flash writes.

The [reference and repeat baselines](docs/validation/esp32p4/debug96-fr-consolidation.md) retain their scoped results. The exact origin of the invalid header before initialization remains inconclusive. The diagnostic result covers the accepted single-writer v1 profile and exercised reset domain. Production ownership, concurrent writers, migration and arbitrary power loss remain outside the qualified scope.

## Phase 4 closeout

**DEBUG96 autonomous BSP single-trigger gate — PASS with the optional recovery profile.** The uncorrected [double-reset result](docs/validation/esp32p4/debug96-double-reset-investigation.md#physical-run) remains FAIL. The [APB recovery runs](docs/validation/esp32p4/debug96-timg0-apb-recovery.md) confirmed retained Timer Group 0 APB gating and verified the temporary-gate correction on both candidates.

The [Phase 4 CPU0 qualification](docs/validation/esp32p4/phase4-bsp-qualification.md#gate-disposition) passed for the autonomous BSP and DEBUG96 diagnostic profiles. Both clean builds reproduced the executable payloads of their references. The physical run verified the resident bootloader, prepare-only handoff, a 1 MiB PSRAM window, read-only flash boundaries and repeated reads, and expected fatal halt at the exact injected PC. SYSTIMER delivered 360,000 interrupts over 60 checkpoints in 3,599.986238 host seconds with no unexpected reset. The final factory image and DEBUG96 monitor were verified. The last observed recorder header was invalid after POWERON and was left untouched.

Production watchdog, PMP and recorder policies and SMP remain outside the qualified CPU0 profile.

## Phase 5 resumption

**Session closeout, 2026-12-10.** Phase 5 remains active. The
[retained trace diagnostic](docs/decisions/ADR-0018-ipc-retained-trace.md)
adds an opt-in Linux Flight Recorder writer, an explicit one-shot RWDT
deadline and a loader export over UART after reset. It reuses the
DEBUG96 Timer Group 0 APB recovery during SDK clock calibration. Host
utilities extract serial frames and decode committed events.

| Scope | Status at closeout |
| --- | --- |
| Candidate build and static checks | PASS for the diagnostic Linux and loader build, ELF/P4IMG/DTB checks and the 8192-byte LP RAM layout. The recorder ABI and 12 core host tests passed. |
| Physical monitor and watchdog | PASS for the one-byte control, one idle RWDT expiry and the 64 KiB stall capture with the corrected loader. The earlier uncorrected run retained records but failed the one-reset criterion with `0x09` followed by `0x10`. |
| Physical IPC | FAIL. The producer completed all 16 writes and entered exit with code zero. The last scheduler switch selected PID 37, with no pipe-read entry recorded. ROM saved PC `0x49603bd4` lies in PSRAM beyond the kernel image. Its process mapping and privilege mode remain unknown. |
| QEMU | The previous virt control passed 100 pipelines with the same BFLT initramfs. The retained diagnostic profile is NOT TESTED in QEMU. |
| Board restoration | The original `factory` and `linux` images were restored and both full partitions verified by digest. |

The [validation record](docs/validation/esp32p4/phase5-ipc-retained-trace.md#corrected-on-board-capture)
links the exact images and traces, including the 53 committed stall
events. The capture leaves the cause open. Instrumentation timing,
sustained clockevent behavior and the separate initial shell
redirection stall remain open. The old DEBUG96 wrapper compiled in
both configurations and its recovery-disabled stripped object
matched the archive. A new autonomous DEBUG96 physical regression
was not run. Earlier [periodic and one-shot results](docs/validation/esp32p4/phase5-native-physical-regression.md)
remain scoped to their workloads. The [sequential kernel-log
workaround](docs/validation/esp32p4/phase5-ipc-pipeline.md#sequential-kernel-log-workaround)
completed 100 repetitions on the original one-shot image.

**Next development step.** Extend the diagnostic kernel to retain
the consumer PID and relocated BFLT text bounds in the flat loader,
and the saved EPC and privilege status immediately before its first
return to U-mode. Repeat the one-byte control and the 64 KiB
reproducer. Require a trace that correlates the last transition and
ROM saved PC with the exact BusyBox BFLT and `vmlinux`. A changed
reproduction or a PC outside the recorded executable range remains
inconclusive about the failing instruction.

**Git handover.** The primary tree is `feature/esp32p4-busybox` at
`84c7145` (`v0.21.0-rc.1`), with the diagnostic source and
documentation changes awaiting review. The separate `p4linux-dev`
tree remains at `35b257738` with its earlier local changes. The new
kernel instrumentation is carried by an experimental patch in the
primary tree. Proposed commit subject:
`diag: retain native IPC stall traces across RWDT resets`.

## DEBUG95 cycle baseline

The recorded test is `p4_cycle_read64()` in the [cycle diagnostic](bsp/esp32p4/src/p4_cycle_test.c). Three runs recorded 600,000 stress and benchmark reads, zero read errors or regressions, and three natural rollover checks passing. Flight Recorder integrity passed. The previous handover reported about 360,000,062 cycles over a nominal second and approximately 37.25 cycles per read, about 103.5 ns at the nominal 360 MHz. The observed difference from nominal, approximately 0.172 ppm, depends on the software delay reference and is not an independent accuracy measurement.

The previous handover reported strict compilation PASS and a 1688-byte object measurement. The available `build/esp32p4/p4_cycle_test.o` has a different on-disk size, and the original size measurement method is UNVERIFIED. The referenced symbols are `esp_rom_delay_us`, `esp_rom_printf` and `p4_cycle_read64`. Keep the cycle implementation within the accepted [diagnostic scope](docs/decisions/ADR-0012-cycle-counter-diagnostics.md).

## Established baselines

| Scope | Recorded milestone |
| --- | --- |
| Bare-metal RV32 and QEMU Linux 6.18 | Trap, timer, U-mode and PMP tests, Linux boot at 128 MiB and 32 MiB, and the minimal assembly /init. The subsequent virt baseline includes BusyBox and native BFLT. [QEMU evidence](docs/validation/qemu/README.md) |
| Physical native Linux | First boot at `1cf67c9` / `v0.16.0-native-linux`, followed by native early CLIC and SYSTIMER integration. [Board evidence](docs/validation/esp32p4/README.md) |
| Physical diagnostic userspace | BOOT08 reaches U-mode PID 1 and passes the scoped functional suite with BFLT/uClibc-ng and bootstrap PMP permissions. [Milestone](docs/esp32p4/milestone-v0.19.0.md) |
| Physical UART0 | BOOT14 qualifies the scoped serial and console profile in `v0.20.0-native-uart`. [Milestone](docs/esp32p4/milestone-v0.20.0.md) |

The preceding roadmap snapshot listed physical Linux boot and userspace as future work. The release notes and Git history establish those bring-up milestones. Current gaps include later IPC/concurrency lockup reproductions, production isolation and userspace, additional peripherals and stability qualification. The [roadmap](ROADMAP.md) tracks the remaining scope.

## Development and source provenance

The primary worktree is `feature/esp32p4-busybox` at `759024a` in the reviewed snapshot. The separate `kernel/` worktree is `p4linux-dev` at `35b257738`, with local changes. BSP diagnostics also include uncommitted source and configuration. Git-derived milestone references identify committed baselines. Local archives identify test artifacts and observations.

The reference environment is Debian 13 on x86-64, GCC 14.2.0 toolchains, ESP-IDF 5.5.1, GDB Multiarch 16.3, Binutils 2.44, QEMU RV32, OpenOCD, DT tooling and Python. These are historical development references. Record exact versions for each new run.

The prior QEMU handover described an early configuration with vector support. The current [full virt configuration](configs/p4linux_qemu_full.config) disables it and enables both BFLT and ELF FDPIC. The [hardware defconfig](configs/p4linux_esp32p4_defconfig) uses a separate ESP32-P4 NOMMU and BFLT profile. The exact generated configuration for a test belongs with that test's artifacts.
