# Architecture Decision Records

P4Linux records significant architectural decisions using an embedded Linux adaptation of [MADR 4.0.0](https://github.com/adr/madr/tree/4.0.0/template). Start from [the template](TEMPLATE.md) and follow [the repository engineering rules](../../AGENTS.md#37-architecture-decision-records).

## Lifecycle

1. Allocate the next four-digit ID and create `ADR-NNNN-kebab-case-title.md`. Record one decision per file and add it to the index.
2. Start as `proposed`. Document drivers, options, constraints, consequences and acceptance criteria. For a retrospective record, identify the milestone, documentation or explicit owner decision that supports the outcome. Leave an uncertain historical decision as `proposed` and use `unknown` for an unverified decision date.
3. Record the project owner's approval or the documented basis for an existing decision when marking an ADR `accepted`. Use `rejected` for a proposal the owner declines. A rejected record keeps its ID.
4. Supersede an accepted outcome with a new approved ADR. Link both records and mark the earlier record `superseded`. Preserve its rationale and original evidence.
5. Update the index with each status change. Append evidence to the relevant ADR when validation changes.

## Experimental validation

Decision status records architectural approval. The independent validation field describes evidence for the scope of the ADR.

| Validation | Meaning |
| --- | --- |
| `not-tested` | Execution evidence for the stated scope is unavailable. |
| `partial` | Some acceptance criteria have evidence and others remain open. |
| `pass` | The evidence supports the stated validation scope. |
| `fail` | An in-scope acceptance criterion failed. Record the failure and any later rerun. |
| `blocked` | A prerequisite prevents the relevant validation. |
| `not-applicable` | Experimental validation does not apply to the decision. Record any documentary acceptance checks separately. |

Every experimental result should identify its scope and environment. Where available, record the board and silicon revision, firmware or kernel revision and build profile, DEBUG or BOOT identifier, result and evidence locator. Distinguish static checks, QEMU and physical-board results. Source links describe implementation. Commit IDs refer to the named Git tree, either P4Linux or its separate kernel checkout.

Paths under `backups/` identify local archives excluded by Git. Their availability depends on the checkout. The full `backups/debug95-cycle-ready/serial.log` includes the two RWDT sequences planned for DEBUG96. Its observed SHA-256 is `b332a7a30cfa8797e3a0590341d43e8339e17a0edb40000ef7cc991d79338d32`. The archive's separate manifest covers firmware and source artifacts. The cycle-only capture in `backups/debug96-cycle-hardware-pass/` uses a different milestone label. The index follows the DEBUG95/DEBUG96 convention in the project handover.

The [project handover](../../PROJECT_STATUS.md) records DEBUG96 as the latest validated physical milestone. The [dedicated validation record](../validation/esp32p4/README.md#debug96-dedicated-physical-run) gives the new capture and checksum. The [roadmap](../../ROADMAP.md) records the historical Linux milestones and phase gates.

## Index

| ADR | Decision | Approval | Validation |
| --- | --- | --- | --- |
| [ADR-0000](ADR-0000-adopt-architecture-decision-records.md) | Adopt Architecture Decision Records | accepted | not-applicable |
| [ADR-0001](ADR-0001-native-rv32-nommu.md) | Run Linux natively on RV32 NOMMU | accepted | pass |
| [ADR-0002](ADR-0002-linux-6-18-baseline.md) | Use Linux 6.18 with distinct hardware and QEMU configurations | accepted | pass |
| [ADR-0003](ADR-0003-p4img-psram-handoff.md) | Load P4IMG payloads into PSRAM and hand off to Linux | accepted | pass |
| [ADR-0004](ADR-0004-native-clic.md) | Use native CLIC and the ESP32-P4 interrupt matrix | accepted | pass |
| [ADR-0005](ADR-0005-systimer-baseline.md) | Use SYSTIMER for the native Linux timing baseline | accepted | partial |
| [ADR-0006](ADR-0006-bootstrap-pmp.md) | Use bootstrap PMP permissions for native U-mode bring-up | accepted | pass |
| [ADR-0007](ADR-0007-diagnostic-bflt-userspace.md) | Use BFLT and uClibc-ng for the native diagnostic initramfs | accepted | pass |
| [ADR-0008](ADR-0008-native-uart0.md) | Expose UART0 through Linux serial_core | accepted | pass |
| [ADR-0009](ADR-0009-flight-recorder-abi.md) | Retain a versioned flight recorder ring in LP RAM | accepted | pass |
| [ADR-0010](ADR-0010-rwdt-diagnostic-reset.md) | Use RWDT to exercise retained diagnostic state | accepted | pass |
| [ADR-0011](ADR-0011-protected-csr-diagnostics.md) | Probe optional RISC-V CSRs in a protected diagnostic context | accepted | pass |
| [ADR-0012](ADR-0012-cycle-counter-diagnostics.md) | Keep the RV32 64-bit cycle counter in diagnostics | accepted | pass |
| [ADR-0013](ADR-0013-definitive-clocksource.md) | Evaluate the long-term Linux clocksource | proposed | not-tested |
| [ADR-0014](ADR-0014-production-pmp.md) | Define production PMP isolation | proposed | not-tested |
| [ADR-0015](ADR-0015-production-userspace.md) | Select the production NOMMU userspace ABI and profile | proposed | not-tested |
| [ADR-0016](ADR-0016-production-watchdog.md) | Define production watchdog and reset policy | proposed | not-tested |
| [ADR-0017](ADR-0017-multicore-support.md) | Define the prerequisites for SMP | proposed | not-tested |
| [ADR-0018](ADR-0018-ipc-retained-trace.md) | Recover native IPC traces from LP RAM after RWDT | accepted | pass |
| [ADR-0019](ADR-0019-pre-stack-ipc-marker.md) | Retain a pre-stack IPC trap marker | accepted | pass |
| [ADR-0020](ADR-0020-ipc-entry-checkpoint.md) | Record selected-task progress before the IPC trap filter | accepted | pass |
| [ADR-0021](ADR-0021-ipc-vector-instruction-trace.md) | Evaluate hardware instruction trace for the IPC vector prefix | accepted | partial |
| [ADR-0022](ADR-0022-lp-cpu-observer.md) | Qualify the LP CPU as an independent diagnostic observer | accepted | pass |

## Owner review queue

- ADR-0013 through ADR-0017 require evaluation before approval. They cover the definitive clocksource, production PMP isolation, production userspace, watchdog ownership and SMP.
