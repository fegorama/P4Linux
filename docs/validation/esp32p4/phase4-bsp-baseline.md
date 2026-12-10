# Validation record — Phase 4 autonomous BSP baseline

| Field | Value |
| --- | --- |
| Run identifier and observed date | Phase 4 evidence and binary audit, 2026-12-10. Historical DEBUG27 and DEBUG28 captures. |
| Requirement and related ADRs | Confirm that the current autonomous diagnostic BSP reproduces the linked payload behind the archived SYSTIMER rearm and atomic stress results. [ADR-0004](../../decisions/ADR-0004-native-clic.md), [ADR-0005](../../decisions/ADR-0005-systimer-baseline.md). |
| Verification or validation class | Static compilation, link and binary comparison. Review of prior physical evidence. |
| Environment | Debian 13, ESP-IDF 5.5.1 and Espressif GCC 14.2.0. DEBUG28 reports ESP32-P4 silicon v1.3 and 32 MiB PSRAM. |
| Source provenance | P4Linux `759024af52ada4415d5e0a374c7ad2be46afc12b` with pre-existing local changes. Kernel outside this comparison. |
| Build provenance | Use the recorded compile and link commands and effective SDK headers from `bootloader/esp32p4/build-atomic/`. The local reference BIN and ELF match the DEBUG28 archive. |
| Evidence | `backups/phase4-bsp-audit.pgs41U/` contains the commands, object comparisons, source and artifact hashes, relinked ELF and map. |
| Status | Static PASS. Historical physical PASS for the exercised autonomous BSP tests. New board execution and QEMU NOT TESTED. |

## Objective and acceptance criteria

Verify both historical archive manifests and confirm that DEBUG28's one-shot, rearm and periodic atomic tests meet their recorded criteria. Recompile all 15 application translation units under the historical configuration. Require matching debug-stripped objects, then relink with the reference ESP-IDF libraries and require matching ELF class, machine, ABI, entry point, allocated section contents and load segment layout.

DEBUG96 enters the Flight Recorder monitor before the autonomous diagnostic sequence in `start_cpu0()`. Treat DEBUG28 as the physical baseline for that sequence.

## Procedure

From the repository root, let `run` point to the evidence directory.

```bash
run="$PWD/backups/phase4-bsp-audit.pgs41U"
(cd backups/debug27-timer-stress && sha256sum -c SHA256SUMS)
(cd backups/debug28-atomic-timer-fixed && sha256sum -c SHA256SUMS)
cmp bootloader/esp32p4/build-atomic/p4linux_loader.bin backups/debug28-atomic-timer-fixed/p4linux_loader.bin
cmp bootloader/esp32p4/build-atomic/p4linux_loader.elf backups/debug28-atomic-timer-fixed/p4linux_loader.elf
PYTHONDONTWRITEBYTECODE=1 python3 "$run/verify.py" "$run"
"$HOME/.espressif/python_env/idf5.5_py3.13_env/bin/python" -B "$run/relink.py" "$run"
```

The comparison scripts write their outputs to the evidence directory. `relink.py` uses the captured Ninja link command, replaces the application archive with the recompiled objects and retains the original library order.

## Results

| Check | Observed | Result |
| --- | --- | --- |
| Archive integrity | All entries in both manifests verified. DEBUG27 serial SHA-256 `de9ddb4c647480587fc9aa83247420f20b6c9bbe1ed037a1b6ebf71a27631bc2`. DEBUG28 serial SHA-256 `97e5d30bea423769b0a7880b5e7ec81f9f7f8e613e59ed4b78c39694374d1967`. | PASS |
| Archived one-shot delivery | DEBUG28 recorded one interrupt at each requested delay of 100, 1,000, 10,000 and 100,000 µs, with captured latencies of 15, 14, 22 and 21 counter ticks. | PASS |
| Archived periodic rearm | DEBUG27 and DEBUG28 each recorded 1,000 of 1,000 rounds, 10,000 interrupts, exactly ten per round and zero failures. | PASS |
| Archived atomic stress under timer interrupts | DEBUG28 passed ATOMIC16 and ATOMIC17 in DRAM and PSRAM at 250 Hz and 1,000 Hz respectively, with error field zero and final value 100,000 in each run. | PASS |
| Current source under DEBUG28 configuration | All 15 debug-stripped application objects matched. The relinked ELF identity, allocated sections and load layout matched the archived ELF. | PASS |

## Limitations and follow-up

The relink uses local reference ESP-IDF libraries and linker scripts. It establishes application payload equivalence under the DEBUG28 configuration. The evidence covers single-core BSP operation under the exercised workloads. Linux one-shot/rearm, independent timing accuracy and long-duration behavior remain open under [ADR-0005](../../decisions/ADR-0005-systimer-baseline.md).
