# P4Linux roadmap

The **Phase 4 native ESP32-P4 BSP** gate passed for the autonomous CPU0 and DEBUG96 diagnostic profiles on 2026-12-10. DEBUG96 is the latest validated physical DEBUG milestone. Phase 5 Linux integration resumed on 2026-12-10 with owner approval. Historical Linux milestones remain recorded in Phases 5–8.

Status is based on the [QEMU evidence](docs/validation/qemu/README.md), [physical evidence](docs/validation/esp32p4/README.md), the Git history and the [handover](PROJECT_STATUS.md). The [ADR index](docs/decisions/README.md) records approval independently. For DEBUG96, retain SYSTIMER and keep the cycle counter in diagnostics.

## Phase 0: Development Environment

- **Objective** — Provide repeatable cross-build and debug tooling.
- **Status** — Established for recorded builds
- **Prerequisites** — Host with workspace and target access.
- **Technical tasks** — Pin toolchain, ESP-IDF, kernel and Buildroot revisions. Record generated configuration and artifact hashes.
- **Deliverables** — Toolchain inventory and reference build layout.
- **Acceptance criteria** — Reference RV32, kernel and loader artifacts build with the intended tools.
- **Validation requirements** — Capture versions, compiler and linker output and an independent rebuild when qualifying releases.
- **Dependencies** — Cross-GCC, ESP-IDF 5.5.1, QEMU, binutils and DT tooling.
- **Known risks** — Local artifacts, environment drift and missing full build manifests.
- **Related ADRs** — [ADR-0002](docs/decisions/ADR-0002-linux-6-18-baseline.md)

## Phase 1: RISC-V Bare-Metal Validation

- **Objective** — Establish RV32 privilege, trap and timer fundamentals.
- **Status** — Validated on QEMU
- **Prerequisites** — Phase 0 cross-toolchain and virt target.
- **Technical tasks** — Exercise UART, ECALL, timer IRQ, M/U transitions, syscall dispatch and PMP denial.
- **Deliverables** — Bare-metal test programs and tag `v0.1.0-baremetal` at `da22ebf`.
- **Acceptance criteria** — Expected trap causes and returns, timer delivery, U-mode syscall and denied access.
- **Validation requirements** — Capture console output for each bare-metal check. Physical controller behavior belongs to Phase 4.
- **Dependencies** — QEMU virt and the standalone test suite.
- **Known risks** — Virtual privilege and peripheral behavior can differ from ESP32-P4.
- **Related ADRs** — [ADR-0001](docs/decisions/ADR-0001-native-rv32-nommu.md)

## Phase 2: Linux NOMMU on QEMU

- **Objective** — Establish Linux 6.18 RV32 NOMMU boot under virt.
- **Status** — Validated on QEMU
- **Prerequisites** — Phases 0 and 1 and a virt-specific defconfig.
- **Technical tasks** — Build the M-mode kernel. Boot with 128 MiB and 32 MiB and exercise console, timer, IRQ and initramfs.
- **Deliverables** — Reference Image and separate QEMU build profile.
- **Acceptance criteria** — Kernel initializes memory, timing and interrupts and unpacks initramfs in the recorded profiles.
- **Validation requirements** — Capture effective config and serial boot. Use `00b04dc` and the later 32 MiB release regressions as anchors.
- **Dependencies** — QEMU virt, CLINT, PLIC and 8250-class UART.
- **Known risks** — Run provenance can diverge from historical config and paths.
- **Related ADRs** — [ADR-0002](docs/decisions/ADR-0002-linux-6-18-baseline.md)

## Phase 3: Minimal NOMMU Userspace on QEMU

- **Objective** — Run a minimal native PID 1 and retain a functional userspace regression.
- **Status** — Validated on QEMU
- **Prerequisites** — Phase 2, suitable initramfs and compatible executable format.
- **Technical tasks** — Build the assembly static PIE /init. Exercise the later BFLT and BusyBox baseline independently.
- **Deliverables** — Minimal rootfs, SDK and QEMU userspace references `f08e500`, `2d7091d` and `95a46fe`.
- **Acceptance criteria** — PID 1 runs and the tested BusyBox/native application profile reaches its expected output and exit.
- **Validation requirements** — Inspect ELF/BFLT, verify initramfs contents and capture virt output.
- **Dependencies** — QEMU configuration, cross-linker and packaging tools.
- **Known risks** — Virt success does not establish a production hardware userspace ABI.
- **Related ADRs** — [ADR-0002](docs/decisions/ADR-0002-linux-6-18-baseline.md), [ADR-0007](docs/decisions/ADR-0007-diagnostic-bflt-userspace.md), [ADR-0015](docs/decisions/ADR-0015-production-userspace.md)

## Phase 4: Native ESP32-P4 BSP

- **Objective** — Establish board-specific mechanisms and retain trustworthy diagnostics.
- **Status** — The autonomous CPU0 BSP and DEBUG96 diagnostic gate passed. [Qualification record](docs/validation/esp32p4/phase4-bsp-qualification.md#gate-disposition) records the tested scope and open production boundaries.
- **Prerequisites** — Target board, Phase 0 toolchain and Phase 1 architectural baseline.
- **Technical tasks** — Maintain native flash, traps, IRQs, PMP and SYSTIMER. Consolidate recorder integrity, RWDT reset attribution and retained-state recovery.
- **Deliverables** — Native BSP and archived DEBUG traces, including ordinary reset and incomplete-write recovery.
- **Acceptance criteria** — Meet the [BSP consolidation gate](docs/validation/bsp-consolidation.md#bsp-acceptance-gate-and-regression-plan) for reproducibility, boot, safe memory, traps, IRQs, protection, timing, diagnostics and the BSP handoff boundary.
- **Validation requirements** — Preserve the dedicated board capture and its build provenance. The [diagnostic rebuild](docs/validation/esp32p4/debug96-rebuild.md) verified the retained-memory layout and classified artifact differences. The [autonomous BSP audit](docs/validation/esp32p4/phase4-bsp-baseline.md) matched the current linked payload to the DEBUG28 physical baseline under the historical configuration. Rerun affected BSP regressions after relevant changes.
- **Dependencies** — ESP-IDF bootstrap, CPU0 CLIC, PSRAM, LP RAM and UART capture.
- **Known risks** — Limited reset domains, diagnostic-only writer, timing and cache assumptions.
- **Related ADRs** — [ADR-0003](docs/decisions/ADR-0003-p4img-psram-handoff.md), [ADR-0004](docs/decisions/ADR-0004-native-clic.md), [ADR-0005](docs/decisions/ADR-0005-systimer-baseline.md), [ADR-0006](docs/decisions/ADR-0006-bootstrap-pmp.md), [ADR-0009](docs/decisions/ADR-0009-flight-recorder-abi.md), [ADR-0010](docs/decisions/ADR-0010-rwdt-diagnostic-reset.md), [ADR-0011](docs/decisions/ADR-0011-protected-csr-diagnostics.md), [ADR-0012](docs/decisions/ADR-0012-cycle-counter-diagnostics.md)

## Phase 5: Linux Kernel Integration

- **Objective** — Connect ESP32-P4 boot, IRQ, time and memory support to Linux without regressing virt.
- **Status** — Active. Periodic and one-shot clockevent qualification passed for scoped hardware workloads. The IPC stall reproduced with both `wc` and `dd` consumers. The pre-stack marker passed the controlled reset and the 64 KiB completion check. The IPC cause and sustained clockevent validation remain open. [Clockevent validation](docs/validation/esp32p4/phase5-linux-systimer.md) · [IPC entry evidence](docs/validation/esp32p4/phase5-ipc-retained-trace.md#pre-stack-completion-repeat--2026-12-12)
- **Next IPC validation gate** — A 43-slot LP diagnostic captured both role vector counters twice at a stable producer-EPC stop in a stalled 64 KiB run. The producer remained at 9 entered / 9 returned with no pending EPC through RWDT; the consumer remained at 9 / 8 with its read EPC pending. TRACE retained a consumer prefix but no producer prefix. Two preceding 64 KiB attempts completed. Before integration, the isolated snapshot source needs a normal event-stop one-byte regression with both role counters, a consumer TRACE prefix, stack audit and flash restoration. The separate producer write-entry prefix control remains the scoped producer baseline. Existing reset and LP evidence lacks CPU0 `mstatus` and `mcause`; a documented earlier trap-entry witness remains a subsequent diagnostic. The IPC cause is inconclusive. [Stable-stop counters](docs/validation/esp32p4/ipc-trace-cause.md#vector-counters-at-stable-lp-stop-2026-12-15)
- **Prerequisites** — Validated bootstrap components and board-specific kernel configuration.
- **Technical tasks** — Maintain DTS, machine entry, IRQ-domain routing, SYSTIMER and early console. Qualify periodic and one-shot behavior.
- **Deliverables** — Native platform configuration and cumulative kernel changes supporting the v0.16–v0.20 milestones.
- **Acceptance criteria** — Kernel enters with the expected DTB, receives native IRQs and selects native timing. Full event-mode coverage remains open.
- **Validation requirements** — Verify binary and DTB, test Linux IRQs and event modes on hardware, and rerun QEMU.
- **Dependencies** — Phases 2 and 4, P4IMG and Linux RISC-V platform drivers.
- **Known risks** — Incremental builds, divergence between trees and unresolved Linux timer edge cases.
- **Related ADRs** — [ADR-0002](docs/decisions/ADR-0002-linux-6-18-baseline.md), [ADR-0003](docs/decisions/ADR-0003-p4img-psram-handoff.md), [ADR-0004](docs/decisions/ADR-0004-native-clic.md), [ADR-0005](docs/decisions/ADR-0005-systimer-baseline.md), [ADR-0018](docs/decisions/ADR-0018-ipc-retained-trace.md), [ADR-0022](docs/decisions/ADR-0022-lp-cpu-observer.md)

## Phase 6: First Native Linux Boot

- **Objective** — Reach native Linux initialization with observable serial output.
- **Status** — Achieved on physical ESP32-P4
- **Prerequisites** — Working P4IMG/PSRAM handoff and early console.
- **Technical tasks** — Validate kernel placement and entry state. Capture boot and early initialization.
- **Deliverables** — Project commit `1cf67c9` and tag `v0.16.0-native-linux`.
- **Acceptance criteria** — Physical serial evidence shows native kernel entry and initialization.
- **Validation requirements** — Check exact artifacts and distinguish first boot from later userspace execution.
- **Dependencies** — Phase 5 bring-up and working loader, flash and PSRAM.
- **Known risks** — Early boot diagnostics depend on inherited serial setup.
- **Related ADRs** — [ADR-0001](docs/decisions/ADR-0001-native-rv32-nommu.md), [ADR-0003](docs/decisions/ADR-0003-p4img-psram-handoff.md), [ADR-0004](docs/decisions/ADR-0004-native-clic.md)

## Phase 7: Functional Userspace

- **Objective** — Run useful native userspace under NOMMU.
- **Status** — Diagnostic userspace achieved on hardware. Production profile open.
- **Prerequisites** — Physical Linux boot, initramfs and a working U-mode entry path.
- **Technical tasks** — Maintain BFLT/uClibc-ng diagnostics. Evaluate the production executable ABI, libc and BusyBox profile.
- **Deliverables** — BOOT08 PID 1 and diagnostic initramfs. A production rootfs remains a future deliverable.
- **Acceptance criteria** — Diagnostic PID 1, syscall, process, signal, allocation, file and sleep tests pass. Production acceptance also requires interactive native userspace and a reproducible profile.
- **Validation requirements** — Execute BOOT08-style regressions and investigate later IPC and concurrency failures before a production claim.
- **Dependencies** — Phases 5 and 6, cache synchronization and bootstrap PMP.
- **Known risks** — Broad PMP permissions, provisional cache synchronization and unresolved lockup reproductions.
- **Related ADRs** — [ADR-0006](docs/decisions/ADR-0006-bootstrap-pmp.md), [ADR-0007](docs/decisions/ADR-0007-diagnostic-bflt-userspace.md), [ADR-0014](docs/decisions/ADR-0014-production-pmp.md), [ADR-0015](docs/decisions/ADR-0015-production-userspace.md)

## Phase 8: Peripheral and Driver Support

- **Objective** — Add native Linux peripheral support incrementally.
- **Status** — Partial. UART0 hardware release validated.
- **Prerequisites** — Native IRQ routing, clocks and a working userspace diagnostic harness.
- **Technical tasks** — Maintain UART0. Evaluate SD/MMC and Ethernet before adding storage and networking support.
- **Deliverables** — v0.20.0 UART0 serial_core driver and console. Storage and network support are future deliverables.
- **Acceptance criteria** — Console handoff and bidirectional serial communication on board. Each additional driver needs documented acceptance criteria.
- **Validation requirements** — Repeat UART TX/RX, lifecycle and error tests. Validate each new device against hardware and virt regressions where applicable.
- **Dependencies** — Phases 5–7, board routing and hardware references.
- **Known risks** — Clock and pin inheritance, DMA reachability and missing driver error coverage.
- **Related ADRs** — [ADR-0004](docs/decisions/ADR-0004-native-clic.md), [ADR-0008](docs/decisions/ADR-0008-native-uart0.md)

## Phase 9: Multicore and SMP Evaluation

- **Objective** — Determine whether to enable SMP and what guarantees it needs.
- **Status** — Proposed. SMP validation not established.
- **Prerequisites** — Qualified single-core baseline, memory-ordering evidence and an approved scope.
- **Technical tasks** — Investigate secondary-hart startup, IPIs, per-core IRQ/timer state, cache coherence, PSRAM atomics, PMP and recorder ownership.
- **Deliverables** — Feasibility report and an owner-reviewed decision.
- **Acceptance criteria** — Demonstrate the required multicore behavior before changing the supported execution profile.
- **Validation requirements** — Verify hardware topology and stress cross-core synchronization, boot, IRQ delivery and shared memory.
- **Dependencies** — Phases 4 and 5, plus relevant Phase 10 assurance.
- **Known risks** — Race conditions, coherency and per-core interrupt ownership.
- **Related ADRs** — [ADR-0001](docs/decisions/ADR-0001-native-rv32-nommu.md), [ADR-0017](docs/decisions/ADR-0017-multicore-support.md)

## Phase 10: Security, Performance and Stability

- **Objective** — Qualify the port for sustained operation and explicitly defined protection guarantees.
- **Status** — Open. Scoped precursor tests exist.
- **Prerequisites** — Functional board profile and measured workload, failure and protection criteria.
- **Technical tasks** — Design production PMP and watchdog policy. Reproduce Linux IPC lockups, verify reset recovery, measure timers and run soak and fault tests.
- **Deliverables** — Protection and timing reports, tracked regressions and reproducible long-duration evidence.
- **Acceptance criteria** — Meet agreed workload, denial, recovery and timing criteria with retained failure evidence.
- **Validation requirements** — Run negative access tests, independent timing measurements, stress, repeated resets and soak tests on the final profile.
- **Dependencies** — Phases 4–8 and decisions on clocksource, PMP and watchdog. Phase 9 applies if SMP is in release scope.
- **Known risks** — Bootstrap RWX, incomplete reset-domain coverage and limited measured uptime.
- **Related ADRs** — [ADR-0005](docs/decisions/ADR-0005-systimer-baseline.md), [ADR-0006](docs/decisions/ADR-0006-bootstrap-pmp.md), [ADR-0009](docs/decisions/ADR-0009-flight-recorder-abi.md), [ADR-0013](docs/decisions/ADR-0013-definitive-clocksource.md), [ADR-0014](docs/decisions/ADR-0014-production-pmp.md), [ADR-0016](docs/decisions/ADR-0016-production-watchdog.md), [ADR-0017](docs/decisions/ADR-0017-multicore-support.md)

## Phase 11: P4Linux 1.0 Release

- **Objective** — Publish a reproducible and supported 1.0 hardware and software profile.
- **Status** — Planned. No release qualification evidence.
- **Prerequisites** — Owner-approved release scope, closed blocking regressions and phase gates for selected features.
- **Technical tasks** — Pin sources and tools, rebuild independently, archive artifact provenance, record compatibility and package handover and recovery procedures.
- **Deliverables** — Versioned sources, build and test manifests, artifacts, release notes and support matrix.
- **Acceptance criteria** — Reference build reproducible, supported device and userspace tests pass, limitations documented and owner approves release.
- **Validation requirements** — Repeat clean QEMU and board runs and the required security, performance and stability suite on candidate artifacts.
- **Dependencies** — Phases 7, 8 and 10; Phase 9 only if SMP enters release scope.
- **Known risks** — Ambiguous production scope and historical evidence tied to local archives.
- **Related ADRs** — [ADR-0000](docs/decisions/ADR-0000-adopt-architecture-decision-records.md), [ADR-0001](docs/decisions/ADR-0001-native-rv32-nommu.md), [ADR-0002](docs/decisions/ADR-0002-linux-6-18-baseline.md), [ADR-0013](docs/decisions/ADR-0013-definitive-clocksource.md), [ADR-0014](docs/decisions/ADR-0014-production-pmp.md), [ADR-0015](docs/decisions/ADR-0015-production-userspace.md), [ADR-0016](docs/decisions/ADR-0016-production-watchdog.md), [ADR-0017](docs/decisions/ADR-0017-multicore-support.md)
