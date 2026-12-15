# Phase 4 CPU0 BSP qualification

| Field | Value |
| --- | --- |
| Scope | Autonomous ESP32-P4 BSP and DEBUG96. [Acceptance gate](../bsp-consolidation.md#bsp-acceptance-gate-and-regression-plan) |
| Provenance | P4Linux `759024a` plus local sources. ESP-IDF v5.5.1, Espressif GCC 14.2.0. Kernel checkout inspected separately. |
| Target | Waveshare ESP32-P4-Module-DEV-KIT, ESP32-P4 v1.3, CPU0, UART 115200 baud. |
| Evidence | Local `backups/phase4-bsp-qualification.ZXUAUh/`. |
| Baselines | [DEBUG28](phase4-bsp-baseline.md), [DEBUG96 rebuilt ABI](debug96-rebuild.md), [DEBUG96 recorder](debug96-fr-consolidation.md), [RWDT/APB recovery](debug96-timg0-apb-recovery.md). |

## Procedure and acceptance

Run the archived `build-profiles.sh` separately with the absolute
evidence path and the `autonomous` or `debug96` profile. The former
uses the archived DEBUG28 SDK configuration and autonomous tests. The
latter uses the archived DEBUG96 flight-recorder-cycle configuration.
Both build in new directories. Compare ELF identity, load segments,
allocated section content and effective configuration against the
matching baseline. Archive inputs, tool versions, ELF/BIN/map and
checksums. Any linked differences beyond app descriptor metadata require
classification before hardware equivalence is claimed.

The P4IMG witness runs the repository parser and validator against a
simulated flash backend in RV32 QEMU virt. The positive control validates
header and payload. The fifteen negative fixtures require rejection
before a PSRAM copy. A mapping or cache call in the negative cases stops
the test with failure. Firmware locations and payload partitions on the
physical target are left intact.

The physical harness uses the authorized factory-only path with the
prior verified recovery manifest. It requires the ESP32-P4 v1.3 board
identity, byte-identical partition table and byte-identical full 1 MiB
factory backup before writing. It writes one candidate at a time to
`0x10000`, verifies SHA-256 beforehand and captures the UART stream with
monotonic host timestamps. It restores and verifies the original full
factory contents on exit and confirms the DEBUG96 monitor with FR01-HW
PASS. Only read-only validation is sent to the restored recorder.

The additional candidates recompile and relink against the DEBUG28
reference libraries from `build-atomic`:

- `handoff/relink.py` selects `P4_LINUX_BOOT=1` with
  `P4_LINUX_ENTER=0`. Expect all three loaded PSRAM CRCs, native-image
  validation, CSR/CLIC/SYSTIMER handoff readbacks, proof that the jump is
  disabled and terminal success.
- `soak/relink.py` uses the archived diagnostic loader copy with a 1 MiB
  aligned PSRAM buffer. Its address-pattern test writes, synchronizes
  caches and reads every word under six patterns. The array is linked at
  `0x48020000–0x48120000` and excludes the adjacent user code and data
  allocations. The standard mapping and execution tests still run.
  After the DEBUG28 rearm and atomic checks, run 100 Hz periodic delivery
  for 3,600 SYSTIMER seconds. Allow one IRQ of endpoint uncertainty per
  minute checkpoint and 75 host seconds for a checkpoint. Require all
  60 checkpoints, no extra boot, total elapsed time within 3.6 seconds
  of 3,600 on the independent host monotonic clock, and full autonomous
  success. Host UART timestamps include transport delay. This measures
  gross frequency and continuity against the host within the stated
  tolerance, with no claim of laboratory clock calibration.
- `fatal/relink.py` uses another diagnostic loader copy. Check
  read-only access at flash head and tail, a misaligned 4 KiB chunk
  boundary with guards, the zero-length endpoint, rejected reads beyond
  the end and null-destination rejection. Then inject an unhandled
  illegal instruction outside the expected-trap test site. Require
  `mcause=2`, the exact link-derived PC, fatal halt and no extra boot
  during the three-second observation. Recover by controlled UART/ROM
  reset using the factory restoration procedure.

## Evidence obtained

| Check | Observation | Result |
| --- | --- | --- |
| Generic QEMU RV32 | The existing trap, PMP and timer suites reached `[TEST] SUCCESS`. Host timeout terminated their documented halt loops. This evidence covers QEMU virt only. | PASS |
| P4IMG fixture | Valid control plus 15 malformed cases, including bad magic, version, header/body CRC, flags, capacity, short read and wrong destination. All bad cases rejected without a copy. | PASS |
| Physical prepare-only handoff | Three payloads validated and loaded. CSR, CLIC and SYSTIMER readbacks passed. Loader printed `Kernel handoff not enabled` and `[TEST] SUCCESS`. | PASS |
| DTB and initramfs pairing | Size and CRC correlated both physical payloads with the archived bytes. The archived DTB specified `0x48400000–0x484e2800` for the observed 927,744-byte initramfs. | PASS for checked pair |
| PSRAM qualification window | All 8,192 pages mapped. The separately linked 1 MiB window passed all six patterns with cache synchronization. The executable transition passed and the soak started. | PASS for the exercised window |
| Scheduler audit | Baseline startup table resolves only to the BSP CPU0 entry. Scheduler start symbols are absent. SDK log locking has a reachable pre-scheduler path, and the semaphore wait is skipped when the scheduler is not started. Indirect call sites are recorded separately. | Static evidence in profile audit logs |

The handoff log observed the native image footprint ending at
`0x482ff298` and load CRCs `0xda27bc12`, `0x48c54c16`,
`0xcc93d6d2` for kernel, initramfs and DTB respectively.
This validates prepare-only readbacks for those payloads. Runtime
validation of arbitrary DTB and initramfs pairings remains outside the
present parser; the successful pairing check uses correlated archived
payloads and the UART size and CRC observations.

## Clean build comparison

Both fresh ESP-IDF profiles completed without compiler or linker
warnings in the build logs. The effective `sdkconfig.h` matched the
respective reference. Each fresh ELF matched its archived ELF identity,
load segments and allocated sections except `.flash.appdesc`. The app
descriptor records build metadata. No new executable instruction delta
was observed in this comparison. The `readelf` reports preserve the
ELF attributes, section permissions and segment ranges. The linked LP
recorder reservation remains confined to DEBUG96. Firmware and
partition artifacts, including the two rebuilt bootloader binaries,
have separate digest manifests. No newly built bootloader is flashed
by this procedure.

The fresh ELF startup audits reproduce the reference results. The
single-entry `g_startup_fn` points to the BSP override. The log timestamp
uses the early counter path when the scheduler is stopped. On CPU0 the
linked `vPortEnterCritical` masks interrupts and retains the nesting
state. It is not a request for a scheduled task. Logging can allocate a
mutex before the scheduler starts, but the SDK's pre-scheduler branch
skips both semaphore waits and releases. The BSP flash driver installs
the SDK NOOS callbacks and passes its internal DRAM buffer to
`esp_flash_read`. The NOOS callbacks suspend/resume cache and use ROM
delay. Remaining indirect ELF call sites include ROM/SDK hardware or
diagnostic callbacks and explicit PSRAM execution. The audit reports
these separately from its conservative direct-call reachability.
The claim applies to the selected CPU0 startup and diagnostics, with
ESP-IDF bootstrap and helper linkage retained.

## Observed bootstrap and handoff contract

| Resource | Owner and observed contract |
| --- | --- |
| CPU and dispatch | The resident ROM and second-stage bootloader load the application. SDK startup initializes CPU0, cache, MMU mappings and PSRAM before dispatching to the sole CPU0 BSP entry. All board profiles report hart 0. Both clean configs select a single core, nominal 360 MHz CPU and 80 MHz PSRAM. |
| Console | Bootstrap config selects UART0 at 115200 baud. The BSP uses ROM UART TX/RX and the host uses exclusive 115200 8N1 capture. The monitored soak emits one bounded checkpoint per minute at 100 Hz IRQ load. USB bridge and line-control electrical qualification remain separate. |
| Watchdog | BSP entry disables the inherited RWDT. Intentional diagnostic arms and the optional corrected RWDT startup are separately qualified. The one-hour witness runs after BSP entry with no extra arming. This is a diagnostic ownership contract. |
| Traps and PMP | The standalone profile installs native trap and CLIC vectors and verifies trap stack convention, register restoration and controlled U-mode return. The handoff profile leaves the SDK vector in place until the next runtime installs its own. It reports `mtvec=0x4ff00003`, `mscratch=0`, `mstatus=0` and the resulting PMP CSR values. |
| IRQ and timer | Prepare-only checks verify that every selected CLIC enable byte is disabled and the three SYSTIMER alarms are disabled and clear. The existing timer counter is left free-running. The autonomously tested route is the CPU0 TARGET0 route. |
| PSRAM payloads | The prepare-only run loads kernel `0x48000000`, initramfs `0x48400000` and DTB `0x48800000`. It validates each observed PSRAM CRC after cache synchronization. The 1 MiB scratch in the autonomous witness belongs to a separate profile. No cache or PSRAM ownership is inferred for deferred Linux runtime. |

## Reset-domain boundary

| Cause and profile | Evidence and scope |
| --- | --- |
| POWERON, installed monitor | Boot and FR01-HW placement observed. An invalid header was handled by an explicit owner-authorized initialization in the prior mixed run. The transition that invalidated the original header remains inconclusive. |
| HP-system RWDT 0x09, DEBUG96 | Qualified preservation and exact recovery only for the exercised recorder state. The mixed test observed five ordinary and five staged resets. |
| HP-system RWDT 0x09, autonomous cache-guard diagnostic | The earlier double-reset failure is explained by retained Timer Group 0 APB gating. The optional temporary gate correction passed two physical runs. |
| Chip RWDT 0x10 | Direct cause attribution was observed in the earlier uncorrected autonomous profile. Recorder retention across this domain is unqualified. |
| Additional reset domains | SOFTWARE, brownout, abrupt power loss and CPU1 cases are outside this run's acceptance. |

## Physical timing and extended run

**PASS.** The 60 one-minute checkpoints returned exactly 6,000
additional IRQs each, ending at 360,000. The independent host
monotonic interval was 3,599.986238 s, within the predeclared
3,600 ± 3.6 s band. The only ROM startup was the initial POWERON.
The autonomous run finished with `[TEST] SUCCESS`, including
1,000 rearm rounds with ten interrupts in each and the DRAM/PSRAM
atomic checks. The archived verifier independently checked all 60
counts and timestamps. The board harness restored the complete
factory partition, verified the flash digest and observed the
reference DEBUG96 prompt and FR01-HW PASS before the next batch.

The QEMU virt linker scripts for the existing generic suites emit
RWX-segment warnings. Their executions passed. The separate P4IMG
fixture uses RX and RW segments. The two clean ESP-IDF profiles built
without these linker warnings.

## Physical clean-image run and resident bootloader

The freshly built autonomous image and DEBUG96 both booted on board.
The autonomous run passed the 32 MiB mapping check, cache and execution
tests, traps, CLIC priority and restoration, SYSTIMER rearm, atomicity
and PMP denial for unauthorized read, RX write and RW execute. DEBUG96
passed recorder placement, protected CSR recovery and cycle tests.
Its cold-start invalid-header report remained unchanged across those
read-only checks. The separately qualified initialized-ring reset
evidence remains the diagnostic retention reference.

The subsequent read-only flash capture identified the resident
second-stage bootloader as the exact archived DEBUG59 binary, SHA-256
`767ad869056a807d8597b23fce22d82ebd0bb9d019810c677ffbf12ea811c09b`
over its 22,432-byte image. This is a different artifact from the
bootloaders generated alongside the new application profiles. A fresh
bootloader-only build using the archived `sdkconfig.retention-nowdt-nocal`
reproduced its effective configuration, ELF identity, load segments
and allocated content except the timestamp in `.dram0.bootdesc`.
Only the factory application was written in the physical tests.

The captured resident partition table matches both clean-build table
binaries. The resident DTB and initramfs payloads match the
previously correlated archive files byte-for-byte, and the DTB
`/chosen` properties match the loaded initramfs window.

The flash boundary case and all 32 repeated 128 KiB flash CRC reads
passed and agreed with the host CRC. The first fatal test emitted the
expected fatal banner and correct fault PC. The harness rejected
`mcause=0x30000002` because its original assertion compared the
full CSR with `0x00000002`. This was a harness failure. The firmware
dispatches on `P4_MCAUSE_REASON_MASK` and tests
`P4_MCAUSE_INTERRUPT` separately. The follow-up uses the same
verified BIN with that decoding and retains the original capture.

**PASS on repeat.** The same BIN reproduced fatal halt with
`mcause=0x30000002`, exception code 2 and `mepc=0x4ff01b62`.
It did not return or emit a second boot during the three-second
observation. The repeated read-only CRC was `0x734f7922`, identical
to the host CRC for the first 128 KiB of the candidate. The final
factory restore verified the complete 1 MiB and DEBUG96 returned with
FR01-HW PASS. The monitor reported an invalid header after POWERON,
which was left intact. The exact origin of invalid headers across
restoration remains inconclusive.

## Gate disposition

**PASS for the scoped autonomous Phase 4 CPU0 BSP and DEBUG96
diagnostics.** The fresh profiles, prior recorder and corrected RWDT
results, prepare-only handoff, fault and protection checks and one-hour
timing run close the stated single-core regression. The original
double-reset FAIL and first fatal harness failure remain archived.
The verified source and artifact manifests are in
`qualification.sha256`, the per-profile artifact manifests, and the
per-batch physical evidence manifests.

Runtime rejection of arbitrary mismatched DTB/initramfs pairs, other
reset domains, production PMP/watchdog or recorder policy, additional
peripherals, SMP and Linux runtime integration remain outside this
qualification. Clock accuracy was assessed against the host within
the stated tolerance and has no independent instrument calibration.

## U-mode exit regression — 2026-12-12

| Field | Value |
| --- | --- |
| Requirement | Verify the normal BSP U-mode return with the owner's local `p4_user_handle_ecall()` change. |
| Validation class | Physical ESP32-P4 autonomous BSP regression |
| Environment | ESP32-P4 revision v1.3, CPU0, UART0 at 115200 baud |
| Source and build | P4Linux `0a1f894` and the archived local `p4_user.diff`. Clean autonomous build with the qualification sdkconfig, ESP-IDF 5.5.1 and GCC 14.2.0. |
| Evidence | Local archive `backups/bsp-user-exit.wWpf8u/` with candidate hashes, ELF and image checks, linked disassembly, capture and flash logs |
| Status | PASS for normal U-mode exit |

The build linked the modified handler in an ELF32 RISC-V image.
The candidate ESP image checksum and validation hash passed. The
board identity and original partition digests were verified before
temporarily writing the candidate to the factory partition at
`0x10000`. The candidate digest matched on the board.

The autonomous UART capture recorded one power-on boot,
three ECALLs, three denied PMP accesses, one asynchronous IRQ,
integer and interrupt-level restoration, timer acknowledgement,
a controlled return to M-mode and exit status zero.
Both `[USER] SUCCESS` and `[TEST] SUCCESS` were present.
The bounded SYSTIMER rearm regression completed 1000 rounds with
10000 IRQs and zero failures.

The payload waits for the SYSTIMER IRQ before issuing its final
ECALL. See the [early-exit follow-up](#u-mode-early-exit-with-systimer-armed--2026-12-12)
for the pending-timer case. Rejection of incorrect ECALL sequences
remains NOT TESTED. This run covers the BSP exit path. Linux IPC
validation belongs to Phase 5.

The wrapper restored the full factory partition and verified its
digest alongside the original Linux partition and partition table.
See `verify-restored.log` and `evidence.sha256` in the archive.

## U-mode early exit with SYSTIMER armed — 2026-12-12

| Field | Value |
| --- | --- |
| Requirement | Verify M-mode return and timer cleanup when the U-mode payload exits immediately after arming SYSTIMER. |
| Validation class | Physical ESP32-P4 autonomous BSP regression |
| Environment | ESP32-P4 revision v1.3, CPU0, UART0 at 115200 baud |
| Source and build | P4Linux `0a1f894` and the owner's archived `p4_user-owner.diff`. An isolated payload and result check exercised the owner's unchanged handler. Clean ESP-IDF 5.5.1 build using the previous autonomous configuration. |
| Evidence | Local archive `backups/bsp-user-early-exit.y4dcu3/` with payload and probe diffs, ELF and image checks, linked instructions, UART and flash logs |
| Status | M-mode return PASS. Timer cleanup FAIL. |

The linked payload issues the existing exit ECALL with sentinel
status 73 immediately after the timer-arm ECALL. The M-mode
observer samples the raw SYSTIMER alarm, delays 15 ms with MIE
clear and then samples the raw alarm and CLIC pending state.
It cancels the timer after recording the observations.

| Check | Expected | Observed | Result |
| --- | --- | --- | --- |
| Return | Status and return value 73, three ECALLs, three PMP faults and zero delivered IRQs | All matched, including the machine context checks | PASS |
| Timer cleanup | Armed flag, raw alarm and CLIC pending all clear | Armed flag 1. Raw alarm 0 at return and 1 after the delay. CLIC pending 1 after the delay. | FAIL |

The board printed `[USER-EARLY] cleanup=FAIL` and `[TEST] FAILED`.
The capture demonstrates that the exit returned before timer
expiry and left the alarm able to expire afterward. The probe
kept machine interrupts masked during observation. Delivery of
the pending IRQ after unmasking was outside this run's scope.

The preceding autonomous SYSTIMER rearm test passed. The wrapper
restored the original factory partition and verified the factory,
Linux and partition-table digests against preflight. The wrapper
preserved the diagnostic failure exit status after restoration.

### Early-exit correction repeat — 2026-12-12

| Field | Value |
| --- | --- |
| Requirement | Repeat the armed-timer early-exit test after the owner's correction. |
| Validation class | Physical ESP32-P4 autonomous BSP regression |
| Source and build | P4Linux `0a1f894` and the corrected local handler, archived as `p4_user-owner.diff`. The previous isolated diagnostic payload, observer and build configuration were reused for an incremental rebuild. The linked handler calls `p4_systimer_cancel_event()`. |
| Evidence | Local archive `backups/bsp-user-early-exit-repeat.lbkftm/` |
| Status | M-mode return PASS. Timer cleanup PASS. |

The same ESP32-P4 revision v1.3 and UART capture procedure were
used. The controlled return again produced value and status 73,
three ECALLs, three PMP faults and zero delivered IRQs. The
software armed flag was zero. The raw alarm was zero at return
and after 15 ms, and CLIC pending was zero after the delay.
The loader printed `[USER-EARLY] cleanup=PASS` and
`[TEST] SUCCESS`. The preceding SYSTIMER rearm test passed.
Rejection of malformed ECALL sequences and Linux IPC were
outside the scope of this repeat.

The wrapper exited zero after restoring the original factory
partition and verifying the factory, Linux and partition-table
digests. The repeat archive includes `verify-restored.log` and
`evidence.sha256`.
