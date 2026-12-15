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

**BFLT return-context follow-up, 2026-12-11.** The instrumented
kernel recorded the consumer's relocated text, saved EPC and MPP
in the one-byte control and in a new 64 KiB stall. The first 64 KiB
attempt completed. In the second attempt the consumer entered U-mode
and completed 11 reads before waiting on an empty pipe. The final
switch selected the producer. ROM saved PC `0x49604240` falls inside
the producer's BFLT text at the `ecall` in the `read` syscall wrapper.
The changed stall is inconclusive about the original failing
instruction and the privilege at reset. IPC remains FAIL. The
one-byte control, idle expiry, frame capture and flash restoration
passed. [Physical follow-up](docs/validation/esp32p4/phase5-ipc-retained-trace.md#bflt-context-physical-results)

**Producer ECALL follow-up, 2026-12-11.** The sparse entry and return
hooks passed build and linked-instruction checks. On the board, the
one-byte control and idle RWDT expiry passed. All three 64 KiB
attempts completed. The stalled producer's progress remains
INCONCLUSIVE and the prior IPC FAIL remains open.
[Producer validation](docs/validation/esp32p4/phase5-ipc-retained-trace.md#producer-candidate-physical-results--2026-12-11)

**Producer ECALL pairing repeat, 2026-12-11.** The updated harness
preserved the complete 64 KiB run and the first reproduced stall
under the same firmware. The completed run recorded 14 entry/return
pairs, and the stalled run recorded nine. Every saved return EPC
advanced by four. The stall ended with the consumer waiting for
data, a switch to the producer and ROM PC `0x49604240` at the
producer read ECALL. No further C trap-entry event committed.
IPC remains FAIL and the cause remains INCONCLUSIVE.
[Pairing validation](docs/validation/esp32p4/phase5-ipc-retained-trace.md#completed-and-stalled-pairing-run--2026-12-11)

**Machine-mode entry follow-up, 2026-12-11.** The new marker runs
after the entry code saves the frame and before exception-table
dispatch. The first 64 KiB attempt reproduced the stall at the
same producer ECALL address. Nine earlier calls recorded all three
markers. No further entry marker committed after the final switch
to the producer. IPC remains FAIL and the cause remains INCONCLUSIVE.
[Entry follow-up](docs/validation/esp32p4/phase5-ipc-retained-trace.md#machine-mode-entry-follow-up)

**Pre-stack entry audit, 2026-12-11.** The linked CLIC setup
targets `handle_exception`. The initial user-SP store preserves
SP before the kernel stack load and makes it available as a
scratch register in that interval.
[Static evidence](docs/validation/esp32p4/phase5-ipc-retained-trace.md#pre-stack-entry-audit)

**Differential IPC run, 2026-12-11.** The original 64 KiB pipe
stalled in two of three attempts. The constant producer pipe
stalled in all three. All three read-only controls completed.
The retained reset PCs correspond to read, write and ioctl ECALLs
in the selected tasks. IPC remains FAIL. The evidence extends the
reproducer beyond the producer's input read.
[Differential validation](docs/validation/esp32p4/phase5-ipc-retained-trace.md#differential-results--2026-12-11)

**Consumer comparison, 2026-12-11.** The archived paired run
reproduced one stall with `wc` and two with `dd`, with three
attempts per consumer. All completed pipelines transferred
65536 bytes. One stalled `dd` consumer reached the ioctl ECALL
before its first recorded pipe read. The other `dd` stall and the
`wc` stall saved PCs at the producer read ECALL. IPC remains
FAIL and the root cause remains INCONCLUSIVE.
[Consumer evidence](docs/validation/esp32p4/phase5-ipc-retained-trace.md#consumer-comparison-results--2026-12-11)

**Pre-stack marker follow-up, 2026-12-11.** The owner approved
[ADR-0019](docs/decisions/ADR-0019-pre-stack-ipc-marker.md).
The linked marker, one-byte and idle controls, and pending-word
retention passed. All three 64 KiB attempts stalled. Two saved PCs
map to the selected producer read ECALL with a zero pending word.
In one of those runs eleven earlier producer reads reached the
vector hook. The remaining stall maps to the consumer read ECALL.
Both original partitions and the partition table verified after
restoration. IPC remains FAIL and the cause remains INCONCLUSIVE.
[Pre-stack evidence](docs/validation/esp32p4/phase5-ipc-retained-trace.md#pre-stack-physical-results--2026-12-11)

**Session closeout, 2026-12-11.** The experimental kernel patch
adds the producer-only pre-stack marker and the IPC harness adds
the held-word reset control. The Linux 6.18 build, linked RV32
inspection and host capture checks passed. The QEMU virt
userspace controls passed within their recorded scope. The native
marker was not exercised in QEMU. The three board stalls reproduced
the existing IPC failure. A broader BSP and sustained clockevent
regression run was not performed. The instrumentation can change
workload timing, and a zero pending word leaves trap delivery and
progress before the store unresolved. The build, six raw rings,
decoded traces, and restoration evidence are covered by the local
manifest at `backups/phase5-ipc-prestack.TN3tsh/evidence.sha256`.

**Pre-stack completion repeat, 2026-12-12.** ADR-0019 diagnostic
validation passed. The third attempt exited zero, transferred
65536 bytes per side and recorded the paired `0x712` and `0x713`
events with a zero pending word. The first two attempts stalled
at the producer read ECALL with zero pending. The original factory
and Linux partitions were restored and verified, and the partition
table digest matched preflight. IPC remains FAIL and the cause
remains INCONCLUSIVE. [Repeat evidence](docs/validation/esp32p4/phase5-ipc-retained-trace.md#pre-stack-completion-repeat--2026-12-12)

**Linked entry audit, 2026-12-12.** The completed attempt and
the two stalls contain 14, seven and eight matching vector,
C-entry and return triplets, respectively. Neither stall records
one after the final switch to the producer. The two markers share
syscall and privilege predicates. A zero pending word still
leaves the entry prefix and the filter unresolved.
[Audit and diagnostic plan](docs/validation/esp32p4/phase5-ipc-retained-trace.md#linked-entry-audit-of-the-completion-repeat--2026-12-12)

**Entry checkpoint candidate, 2026-12-12.** The opt-in Linux
diagnostic now observes selected-task progress before the read
predicate and can retain the saved frame for an observed miss.
The incremental build, linked RV32 checks and host capture
fixtures passed. [Candidate evidence and board procedure](docs/validation/esp32p4/phase5-ipc-retained-trace.md#entry-checkpoint-candidate--2026-12-12)

**Entry checkpoint physical run, 2026-12-12.** The held control
captured the selected producer's real U-mode `write` ECALL as a
predicate miss. The one-byte and idle controls passed. All three
64 KiB attempts stalled at the producer read ECALL with both words
clear. Two occurred after producer publication, and one occurred
before it. Normal completion with this candidate is still pending.
[Physical evidence](docs/validation/esp32p4/phase5-ipc-retained-trace.md#physical-checkpoint-run--2026-12-12)

**Entry checkpoint completion repeat.** The same P4IMG passed
the normal 64 KiB control with exit zero, both byte counts, the
paired events and both retained words clear. The other attempts
stalled before producer publication and at the consumer ioctl
ECALL. ADR-0020 passes its scoped diagnostic validation. IPC
remains FAIL and the cause remains INCONCLUSIVE.
[Repeat evidence](docs/validation/esp32p4/phase5-ipc-retained-trace.md#completion-repeat-on-the-same-checkpoint-image)

**Early task identification.** The experimental kernel emits
separate BFLT role records for the existing BusyBox `head` and
`wc` invocation paths. The alias workload passed on QEMU virt
with the reference initramfs. On ESP32-P4, all three trials recorded both roles before the
respective first U-mode returns. One pipeline completed and
two again stalled in read and ioctl. Role identification passes
and IPC remains FAIL.
[Role and TRACE audit](docs/validation/esp32p4/phase5-ipc-retained-trace.md#early-bflt-role-identification-and-vector-trace-feasibility)

**TRACE preflight, 2026-12-14.** The pinned Espressif decoder
processed the public Efficient Trace 2.0 fixtures. The archived
BSP control's PSRAM payload and IRAM vector are both readable
through the verified host mapping. The opt-in autonomous CPU0 prototype built and passed static
checks. The UART extractor passed synthetic tests.
The standalone physical capture decoded the known CPU0 ECALL
through the first incoming SP store without a gap in that
window. The original factory image was restored and verified.
The first stopped RWDT run hit an unexpected second reset.
With the existing APB clock recovery, the repeat produced one
`0x09` and recovered all 4096 TRACE bytes. The hardware cursor
reset to zero. The stopped window decoded using its pre-reset
cursor. The active candidate
now derives a conservative linear decode bound from the retained
SRAM pattern. The physical CPU0 control passed after one RWDT. The raw cursor
reset to zero and the inferred 576-byte prefix decoded the known
ECALL through the SP store without a gap in that window. Linux
capture and IPC root-cause attribution remain open.
[Physical active recovery](docs/validation/esp32p4/trace-preflight.md#physical-active-trace-recovery)
[RWDT repeat](docs/validation/esp32p4/trace-preflight.md#stopped-trace-repeat-with-apb-recovery)
[Physical capture](docs/validation/esp32p4/trace-preflight.md#physical-cpu0-capture--2026-12-14)

**Physical TRACE comparator follow-up, 2026-12-14.** The standalone
CPU0 control passed and the two comparator PCs were confirmed in
hardware notification packets. Window qualification failed because
the capture included instructions on both sides of the boundaries.
Factory was restored and all three region digests matched.
[Physical comparator result](docs/validation/esp32p4/trace-preflight.md#physical-result-with-notifications-enabled)

**Physical TRACE window qualification, 2026-12-14.** Clearing both
notification bits passed the same control. The 80-byte capture
decoded exactly 10 instructions from the U-mode primary match to
the secondary match, including the cause-8 ECALL and the saved-SP
store. No gap occurred inside the window. Factory was restored
and all three region digests matched.
[Physical qualification retry](docs/validation/esp32p4/trace-preflight.md#qualification-retry-with-notifications-cleared)

**Physical filtered TRACE recovery, 2026-12-14 — FAIL.** One RWDT
reset retained a 64-byte prefix that exactly matches the start of
the stopped filtered capture. The cause-8 ECALL and vector entry
decoded, but a truncated packet prevented decoding the SP store.
The ROM saved PC confirmed that the handler reached the park
routine. Factory was restored and all three region digests matched.
[Physical filtered recovery](docs/validation/esp32p4/trace-preflight.md#physical-result-with-trace-armed)

**TRACE hart reset signal follow-up, 2026-12-14 — FAIL.** Enabling
`TRACE_RESET_ENA` recovered the same 4096 bytes and the same
64-byte decode bound. The packet preceding the saved-SP decode
was still incomplete. Factory and both other region digests
verified after restoration.
[Physical reset-signal result](docs/validation/esp32p4/trace-preflight.md#physical-result-with-the-hart-reset-signal-enabled)

**TRACE later secondary match, 2026-12-14 — PASS for the standalone
positive prefix.** One RWDT reset retained a 192-byte prefix. The
exact-ELF decode recovered the ECALL, the incoming SP store and the
C ECALL handler entry continuously. The secondary instruction and
its qualification-end packet were absent from the decode. The
original factory, Linux and partition table verified after recovery.
[Physical later-match result](docs/validation/esp32p4/trace-preflight.md#physical-result-with-the-later-secondary-match)

**Physical Linux TRACE positive controls, 2026-12-14.** Both one-byte
pipelines completed and each stopped PSRAM capture decoded its
selected U-mode ECALL and saved-SP store continuously. The pinned
decoder reported two gaps between the store and the C hook in
both cases. The raw addresses match the two linked calls. The strict
whole-window criterion remains FAIL. Factory, Linux and the
partition table verified after restoration.
[Physical positive retry](docs/validation/esp32p4/trace-preflight.md#same-image-physical-retry)

**Linux TRACE offline call replay, 2026-12-14 — PASS for the archived
controls.** The pinned decoder used an earlier branch PC in place
of each of two subsequent indirect-call targets. A bounded
independent walk and a replay with the verified branch boundaries
agreed on all 89 instruction PCs for each role, including the C
hook. The replay is limited to the exact archived captures.
[Offline call replay](docs/validation/esp32p4/trace-preflight.md#offline-replay-of-the-linux-call-boundaries)

**Physical stopped Linux TRACE recovery — PASS.** The one-byte
producer-read control completed. One idle RWDT retained all 4160
bytes unchanged and Linux returned to the shell. The exact ELF
decode recovered the ECALL and saved-SP store without a gap.
Factory, Linux and the partition table verified after restoration.
[Physical stopped Linux recovery](docs/validation/esp32p4/trace-preflight.md#physical-stopped-linux-recovery)

**Physical active Linux TRACE recovery — PASS for the producer
control.** The one-byte pipeline completed and one RWDT retained a
192-byte prefix. The exact ELF decoded the U-mode ECALL and saved-SP
store continuously. The return witness confirmed one completed call.
The original flash regions verified after restoration.
[Physical active control](docs/validation/esp32p4/trace-preflight.md#physical-active-producer-control)

**Active 64 KiB capture with 4 KiB TRACE.** Two runs stalled and
one completed. Matching BFLT role records place one stalled ROM PC
at the producer read ECALL and the other at the consumer read ECALL.
Each run exhausted the TRACE buffer. IPC remains FAIL and the stall
boundary remains INCONCLUSIVE. Both partitions and the partition table
verified after restoration.
[64 KiB differential capture](docs/validation/esp32p4/trace-preflight.md#64-kib-differential-capture)

**Physical 16 KiB TRACE follow-up.** Both one-byte role controls
passed through the incoming-SP store. Three 64 KiB runs completed
and three stalled. Each stall saved a PC in the role outside the
active TRACE filter. In one stall, the consumer's tenth read reached
the vector and the pipe wait before the switch to the producer.
The producer-selected captures exhausted the buffer. IPC remains
FAIL and the final syscall boundary remains INCONCLUSIVE. All three
original flash regions verified after restoration.
[Physical wider capture](docs/validation/esp32p4/trace-preflight.md#physical-wider-capture-results)

**Short TRACE window — FAIL for the required coverage.** The
16 KiB producer dumps shared an identical payload. Offline decode
localized the long producer window to Flight Recorder checksum
work. An earlier closing match removed that work. The producer's
one-byte prefix ended before the required incoming-SP store, and
the three completed consumer stress captures each omitted one of
17 required prefixes. The recovery loader restored both original
partitions and verified all three flash regions.
[Short-window results](docs/validation/esp32p4/trace-preflight.md#isolate-the-active-capture-from-software-entry-markers)

**Physical isolated TRACE probes.** The active mode omitted the
older software entry markers. The complete 64 KiB producer and
consumer runs retained every required read window with room left
in the buffer. Three runs stalled. In one, the ROM PC matched the
selected producer ECALL and the retained stream contained only
its two earlier successful reads. The other stalls reached the
consumer's `ioctl` ECALL. IPC remains FAIL and the cause remains
INCONCLUSIVE. All three original flash regions verified.
[Physical isolated-probe result](docs/validation/esp32p4/trace-preflight.md#physical-isolated-probe-result)

**Physical consumer ioctl follow-up.** The one-byte control and
the positive `ioctl` prefixes passed. One larger pipeline completed
and two stalled at read ECALLs outside the ioctl filter. IPC
remains FAIL. The evidence still leaves the last trap boundary open.
The original flash regions verified and the restored Linux answered
at the UART shell.
[Physical ioctl-focused repeat](docs/validation/esp32p4/trace-preflight.md#physical-ioctl-focused-repeat)

**Physical cycle-synchronized TRACE follow-up.** The one-byte
controls passed and the saved-SP store decoded from an earlier
packet. Two 64 KiB runs completed. Four stalled with a reset PC
outside the selected role. IPC remains FAIL. The flash recovery
digests verified.
[Cycle-based synchronization](docs/validation/esp32p4/trace-preflight.md#cycle-based-synchronization-over-uart)

**Physical timed CPU0 context.** The one-byte control sampled the
idle task in M-mode. The three 64 KiB pipelines stalled and none
committed the snapshot scheduled for one second after arm. All
three recorder rings retained the arm event and remained below
capacity. IPC remains FAIL and the trap boundary is INCONCLUSIVE.
The original flash regions verified, and the restored Linux
returned to the UART shell.
[Physical timed context results](docs/validation/esp32p4/trace-preflight.md#physical-timed-context-results)

**Standalone LP CPU observer — physical PASS.** The LP core read a PC inside the
interrupt-masked CPU0 loop and recovered its sample over one RWDT
reset. The retained sample and Flight Recorder fingerprint
verified. The three original flash regions verified after restore,
and the original Linux returned to the UART shell.
[ADR-0022 physical evidence](docs/validation/esp32p4/lp-observer.md#observed-results-2026-12-14)

**Native Linux LP observer — initial physical FAIL.** The one-byte transfer completed and
the recorder survived one RWDT. LP sampling continued during
ESP-IDF startup and overwrote the pre-reset samples, so this control
failed its observer criterion. The automatic restore command failed
on an extra argument. Direct restoration verified the original
partition table, factory, Linux, initramfs and DTB digests. A fresh
UART shell check after that final restoration was not recorded.
[Native Linux observer evidence](docs/validation/esp32p4/ipc-lp-observer.md)

**Session closeout, 2026-12-14.** The opt-in factory loader embeds an
RV32 LP program that samples CPU0 and associates its retained ring
with the Linux Flight Recorder ARM record. The correction brackets
each sample with read-only checks of the HP reset cause and fixes
the runner's restore command. The experiment reused the archived
Linux P4IMG, initramfs and DTB.

| Scope | Status at closeout |
| --- | --- |
| Corrected build and static checks | PASS for linked RV32 images, retained memory placement, reset-check instruction order and host parser integrity checks. |
| Corrected physical control | BLOCKED by the automatic access review usage limit. The corrected image was never flashed. |
| Physical 64 KiB IPC | FAIL in the earlier timed CPU0 baseline. NOT TESTED with either LP observer candidate. |
| Regression coverage | Original flash digests verified. No new QEMU, ordinary-loader, autonomous BSP or stability run was performed for this iteration. |

The LP registers do not expose CPU0 privilege or an atomic snapshot.
The physical reset boundary, LP sampling impact on the workload
and IPC root cause remain open. The sequential log workaround
remains available.

**Physical LP reset-boundary run, 2026-12-15.** The corrected
observer passed the one-byte positive control. All three 64 KiB
trials stalled. Each run recovered 64 committed pre-RWDT samples
that agreed with the ROM saved PC. The BFLT mapping identifies one
consumer and two producer stalls at the read ECALL. The one-second
CPU0 timer snapshot committed only in the control. Observer
validation is PASS for this diagnostic scope. IPC remains FAIL and
the trap-entry boundary remains INCONCLUSIVE. The five original
flash digests verified and the restored Linux answered over UART.
[Capture results](docs/validation/esp32p4/ipc-lp-observer.md#physical-results-2026-12-15)

**Physical ECALL witness control, 2026-12-15.** A standalone U-mode
read ECALL executed the same first CSR exchange as the Linux vector.
The LP last-exception PC moved from zero to the preceding
`li a7,63` and survived the RWDT. This passed the calibration and
matches the displacement seen in the three Linux stalls. The
archived LP rings cannot establish execution of the first vector
instruction during the final stalled invocation.
[ECALL witness evidence](docs/validation/esp32p4/ipc-lp-observer.md#physical-ecall-control-2026-12-15)

**Physical per-role vector witness, 2026-12-15.** The one-byte
control passed both entry and return counters. One of three 64 KiB
trials completed. Two stalled after 32768 bytes in each direction
with LP and ROM at the producer read ECALL. The two stalls
retained an outstanding consumer read and no outstanding producer
entry at the checkpoint. The final producer call remains
INCONCLUSIVE at the first vector instruction.
[Per-role results](docs/validation/esp32p4/ipc-vector-witness.md#physical-results-2026-12-15)

**Physical cause-filtered TRACE, 2026-12-15.** Standalone linear
capture and LP drain passed for two distinct read ECALLs. Both
native one-byte transfers completed, but their 16 KiB linear
buffers saturated before an attributable vector prefix could be
recovered. The native trace gate failed and the three stress
trials remained gated. The standalone circular control passed
after two observed cursor wraps, recovering the exact final
ECALL and its first two vector instructions after RWDT. Original
flash digests and the restored Linux UART shell verified.
[TRACE results](docs/validation/esp32p4/ipc-trace-cause.md#circular-physical-results-2026-12-15)

**Native circular TRACE control, 2026-12-15.** The one-byte
transfer and both software entry/return witnesses passed on the
same Linux P4IMG. The LP stopped TRACE before RWDT after six observed
wraps and recovered a checksum-valid 16 KiB ring. All 64 retained
LP samples agreed with the ROM saved PC. Offline packet-index review
recovered the split seam frame, but the recoverable stream contained
no trap packets. The TRACE coverage gate failed for both roles and
the circular 64 KiB trials remain NOT TESTED. All five original
flash digests and the restored Linux UART shell verified.
[Native circular regression](docs/validation/esp32p4/ipc-trace-cause.md#native-circular-regression-2026-12-15)

**EOF-triggered circular TRACE, 2026-12-15.** The same native
one-byte transfer passed. The LP stopped TRACE at consumer EOF in
context sample 7, compared with sample 200 in the prior profile.
The eight-wrap ring passed pre-RWDT checksum verification and the
56 later LP samples agreed with the ROM saved PC. Recovering the
split frame at the physical seam yielded no exception packets.
The TRACE coverage gate failed for both roles. Circular stress
remains NOT TESTED. All five original flash digests and the restored
Linux UART shell verified.
[EOF-triggered results](docs/validation/esp32p4/ipc-trace-cause.md#eof-triggered-physical-results-2026-12-15)

**Role-triggered circular TRACE, 2026-12-15.** The same Linux
one-byte workload passed with TRACE started on the producer mapping
event and stopped at consumer EOF. Both trigger identities matched
the same-run recorder. The LP observed three wraps and recovered
a checksum-valid 16 KiB ring. No verified packet anchor survived
in either physical region, leaving both read vector prefixes
unattributed and the coverage gate FAIL. Five original flash digests
and the restored Linux UART shell verified. The three 64 KiB trials
remain NOT TESTED.
[Role-triggered result](docs/validation/esp32p4/ipc-trace-cause.md#role-triggered-native-control-2026-12-15)

**Current development step.** Establish a bounded TRACE window
that retains a verified synchronization packet and both role ECALLs.
Require the one-byte hardware prefixes before any circular 64 KiB
campaign. The final stalled read boundary and IPC cause remain open.

**Periodic TRACE synchronization, 2026-12-15.** The one-byte
workload passed with a packet-count sync interval of 16. The LP
retained a checksum-valid 16 KiB ring after five observed wraps
and the decoder recovered a synchronization packet. Neither
mapped read trap survived in the decodable tail. Hardware
vector coverage remains FAIL and the three 64 KiB trials remain
NOT TESTED. The host filesystem filled while storing evidence.
The original flash and Linux UART boot were restored and
verified after moving the generated build directory to `/tmp`.
[Physical result](docs/validation/esp32p4/ipc-trace-cause.md#periodic-synchronization-control-2026-12-15)

**Producer-window TRACE control, 2026-12-15.** The same Linux
one-byte workload passed with TRACE started on the producer BFLT
user return and stopped on its pipe write return. The LP retained
a checksum-valid 16 KiB ring after one observed wrap. The decoder
recovered synchronization packets but no producer read trap
or first-vector prefix. The producer gate is FAIL. The control
cannot distinguish late arming from an overwritten trap. The
consumer prefix and 64 KiB trials remain NOT TESTED in this
profile. The original flash digests and Linux UART boot verified.
[Producer-window result](docs/validation/esp32p4/ipc-trace-cause.md#producer-window-control-2026-12-15)

**Current development step.** Establish the ordering of the
producer read ECALL relative to the available recorder trigger.
Choose an earlier, bounded start and a producer-specific stop,
then require the decoded first-vector prefix in the one-byte
control before extending coverage to the consumer.

**Producer TRACE ordering control, 2026-12-15.** The same Linux
one-byte workload passed. LP snapshots around the TRACE enable
write found producer vector counters at 0/0 on both sides; the
retained final counters were 1/1 for the expected read EPC and PID.
The host checker classified the entry as after enable in this run.
The 16 KiB ring passed its checksum after one wrap, but no
attributable read trap or first-vector prefix survived. Producer
TRACE coverage remains FAIL. Consumer coverage and the three
64 KiB trials were NOT TESTED. Five original flash digests and the
restored Linux UART boot passed. The linked LP left 376 bytes of
stack margin. [Ordering evidence](docs/validation/esp32p4/ipc-trace-cause.md#producer-trace-ordering-control-2026-12-15)

**Current development step.** Shorten the producer TRACE window
by stopping on pipe write entry, then repeat the same one-byte
hardware gate. Require a verified synchronization packet, the
producer read ECALL and its first vector instruction before
extending the capture to the consumer or running 64 KiB trials.

**Producer pipe write entry control, 2026-12-15.** The same Linux
one-byte workload passed with the LP TRACE stop on producer pipe
write entry and 20-microsecond event polling. The 16 KiB ring
wrapped once but retained a synchronized cause-8 trap at the
producer read EPC `0x49204240` and the first two vector
instructions. The producer one-byte vector coverage gate is PASS
for this diagnostic profile. The consumer prefix and three 64 KiB
trials remain NOT TESTED. Build, layout and host gate passed;
five original flash digests and the restored Linux UART shell
passed. [Physical result](docs/validation/esp32p4/ipc-trace-cause.md#producer-pipe-write-entry-control-2026-12-15)

**Current development step.** On the same Linux image, capture the
consumer's first one-byte read with TRACE started at its BFLT user
return and stopped at its first pipe read entry. Require an
attributed consumer read ECALL and first vector instruction before
the three 64 KiB IPC trials. The IPC stall cause remains open.

**Consumer read qualification, 2026-12-15.** Starting TRACE at the
consumer BFLT user return failed the one-byte coverage gate: its
vector counters were already 2/2 before enable. The one-byte
workload passed, and the original flash and Linux boot verified.
With the previously validated producer user-return start and the
consumer first-read entry stop, the same one-byte workload passed
and a checksum-valid 16 KiB ring retained two attributed consumer
read ECALLs and their first two vector instructions. The consumer
one-byte prefix gate is PASS for that diagnostic profile. The
physical stop occurred after both reads began, despite selecting
the first read record. [Consumer evidence](docs/validation/esp32p4/ipc-trace-cause.md#consumer-user-return-control-2026-12-15) · [Early-start result](docs/validation/esp32p4/ipc-trace-cause.md#early-producer-start-to-consumer-read-2026-12-15)

**Three 64 KiB trials, 2026-12-15.** The same cross-role loader and
Linux images exercised three physical trials. Functional outcomes
were FAIL, FAIL, PASS: trials 1 and 2 reached RWDT without a
completion marker, while trial 3 printed `65536`, returned zero
and passed recorder byte accounting. The early consumer TRACE gate
was BLOCKED, PASS, FAIL respectively: no consumer read stop in
trial 1, a verified early consumer prefix in trial 2, and a stop
on the second read after the first had already occurred in trial 3.
No final stalled ECALL was captured in this profile. The IPC cause
remains INCONCLUSIVE. Five original flash digests and restored Linux
UART boot passed after the three trials.
[Three-trial evidence](docs/validation/esp32p4/ipc-trace-cause.md#three-64-kib-functional-and-early-trace-trials-2026-12-15)

**Reset-triggered TRACE control, 2026-12-15.** A standalone U-mode
ECALL loop tested the LP stop after RWDT. The first run failed before
the reset boundary because the LP poll deadline expired. A retry with
a longer finite deadline observed cause 9, drained the FIFO and copied
256 checksum-valid bytes. The post-reset TRACE cursor read zero, outside
the ring, so the positive control remains **FAIL** and the final ECALL
decode is **BLOCKED**. The Linux 64 KiB workload was **NOT TESTED** in
this iteration; the IPC root cause remains **INCONCLUSIVE**. Both runs
restored five flash digests and the original Linux UART shell.
[Physical evidence](docs/validation/esp32p4/ipc-trace-cause.md#reset-triggered-lp-trace-drain-control-2026-12-15)

**Pre-reset cursor follow-up, 2026-12-15.** The standalone LP retained
an in-ring cursor at `0x4ff0df00` after 380,247 samples. The sampled
and final ECALL counters differed by two. This scoped measurement is
**PASS**; its extra LP stores have an unmeasured timing effect. The
post-reset cursor remained zero, and an exploratory decode from the
pre-reset candidate found no synchronization anchor or attributed
trap. Final-ECALL capture is **FAIL** and exact head recovery remains
**BLOCKED**. Linux 64 KiB and QEMU were **NOT TESTED**. Five original
flash digests and the restored Linux UART shell passed.
[Physical evidence](docs/validation/esp32p4/ipc-trace-cause.md#pre-reset-cursor-measurement-2026-12-15)

**Reset synchronization and pre-reset stop, 2026-12-15.** Enabling
packet-count sync at interval 16 in the active-until-RWDT 256-byte
fixture still yielded zero decodable anchors across all 64 aligned
heads; the post-reset hardware cursor remained zero. That scoped gate
is **FAIL**. A separate 1 KiB standalone fixture stopped and drained
TRACE with LP before RWDT, preserving an in-ring cursor and a
checksum-valid stream. The decoder recovered a synchronized read ECALL
and both first vector instructions. Build, layout, physical stop,
recovery and latest-*traced*-ECALL prefix are **PASS** for this fixture.
CPU0 executed 83,923 further ECALLs after the stop, so the final
ECALL at RWDT is **NOT TESTED** by that capture. The native 64 KiB IPC
cause remains **INCONCLUSIVE**. Both runs restored the five original
flash digests and the Linux UART shell.
[Physical evidence](docs/validation/esp32p4/ipc-trace-cause.md#reset-synchronization-and-pre-reset-stop-2026-12-15)

**Native LP deadline follow-up, 2026-12-15.** A corrected loader with
a fallback LP stop at sequence 1200 passed build and static checks,
including a 384-byte LP stack margin. The context ring was reduced
from 51 to 48 slots to maintain the 352-byte minimum; the initially
linked 304-byte candidate was not flashed. The unchanged Linux image
passed a one-byte consumer TRACE prefix control. Three 64 KiB runs
all stalled and stopped on early consumer events, so the normal
profile's deadline fallback remains **NOT TESTED**. A separate
deadline-only LP control stopped at sequence 1200 before RWDT,
retained a valid 16 KiB cursor and checksum, and is **PASS** for the
bounded stop mechanism. Its decoded stream held a consumer trap but
no final producer trap at the LP/ROM PC `0x49204240`: final-ECALL
attribution is **FAIL** for that capture and the IPC cause remains
**INCONCLUSIVE**. All runs restored five flash digests and the Linux
UART shell. QEMU was **NOT TESTED**.
[Physical evidence](docs/validation/esp32p4/ipc-trace-cause.md#native-lp-deadline-stop-2026-12-15)

**Native stable-PC LP follow-up, 2026-12-15.** A 44-slot candidate
passed build and static preflight with a 444-byte LP stack margin.
Its first one-byte run completed but had no decoded TRACE trap, so
the coverage gate was **FAIL**; the identical binary passed a separate
one-byte consumer TRACE prefix control. A temporary stable-only LP
profile passed build and static preflight with a 536-byte margin.
In one stalled 64 KiB run it stopped TRACE after ten producer-EPC
samples at sequence 16, before the sequence-1200 fallback and RWDT.
The 16 KiB copy and checksum were valid. The original host parser
failed on an unobserved wrap; corrected offline analysis of unchanged
records recovered a consumer prefix. The scoped stable-stop mechanism
is **PASS** for this run, while final producer TRACE attribution is
**FAIL** and the IPC cause remains **INCONCLUSIVE**. A repeat with
the same firmware completed 64 KiB, reached the fallback, and did
not exercise the stable stop. Original flash digests and Linux shell
were restored in all runs. QEMU was **NOT TESTED**.
[Physical evidence](docs/validation/esp32p4/ipc-trace-cause.md#native-stable-producer-pc-lp-stop-2026-12-15)

**Current development step.** Obtain same-profile producer TRACE
positive coverage and an unambiguous wrap witness before treating
the absent producer packet as evidence about trap delivery. Retain
the unchanged Linux image, the 44-slot LP context ring and the
separate one-byte consumer control.

**Producer TRACE control, 2026-12-15.** A temporary 44-slot LP
profile stopped at the first one-byte producer write entry. The
physical pipeline, producer and consumer vector counters, matched
Flight Recorder stop event, 16 KiB checksum and attributed producer
read ECALL plus first two vector instructions were **PASS**. One
cursor wrap was directly observed and confirmed by written bytes
after the stopped head. Static preflight passed with a 460-byte LP
stack margin. The same Linux P4IMG was reused; the five original
flash digests and Linux shell were restored. This qualifies
producer TRACE coverage for the bounded one-byte window. The
stalled 64 KiB producer prefix remains **FAIL** in its prior
capture, and the IPC cause remains **INCONCLUSIVE**. QEMU was
**NOT TESTED**.
[Physical evidence](docs/validation/esp32p4/ipc-trace-cause.md#stable-profile-producer-trace-control-2026-12-15)

**Next step identified at the preceding checkpoint.** Retain
producer and consumer vector counters at the stable LP stop in a
bounded stalled 64 KiB trial.
Compare those counters with the stopped TRACE and the post-RWDT
state to establish whether a missing entry marker precedes TRACE
closure or occurs later.

**Stable-stop vector snapshot, 2026-12-15.** A temporary 43-slot LP
candidate passed build and static preflight with a 364-byte stack
margin; an initial 44-slot candidate failed the 352-byte stack gate
at 340 bytes and was not flashed. Two physical 64 KiB attempts
completed; the third stalled and stopped TRACE at sequence 16 after
ten producer-EPC samples. Both LP counter passes and the post-RWDT
state agreed: producer entered/returned `9/9`, pending `0`;
consumer `9/8`, pending `0x49504240`. No new producer entry marker
appeared between stop and reset. The checksum-valid TRACE retained
one consumer prefix and no producer prefix. Snapshot and stable
stop are scoped **PASS**; producer TRACE attribution is **FAIL** and
the IPC cause remains **INCONCLUSIVE**. The as-run parser failed due
to a wrong recorder generation offset; corrected offline analysis
of unchanged records passed. Five flash digests and the Linux shell
were restored. QEMU was **NOT TESTED**.
[Physical evidence](docs/validation/esp32p4/ipc-trace-cause.md#vector-counters-at-stable-lp-stop-2026-12-15)
The counter-snapshot source remains in the isolated local archive;
its normal event-stop regression and integration are **NOT TESTED**.

**Session closeout, 2026-12-15.** Phase 5 remains active. The latest
scoped physical validation is the stable-stop vector snapshot in the
isolated 43-slot LP profile. The corrected build and static preflight
passed with a 364-byte LP stack margin. An earlier 44-slot candidate
failed the 352-byte stack gate at 340 bytes and was not flashed.
Two physical 64 KiB runs completed; the third stalled and retained
matching producer `9/9/0` and consumer `9/8/0x49504240` snapshots
at LP stop and after RWDT. The scoped snapshot and stop are **PASS**.
The stalled producer TRACE prefix is **FAIL** for that capture; the
IPC root cause remains **INCONCLUSIVE**. The as-run host capture
failed because it read the recorder generation from the capacity
field. A corrected offline parser passed on the unchanged records;
the initial failure remains recorded. The unchanged Linux P4IMG was
used, all five flash regions and the Linux UART shell were restored,
and the 119-file evidence manifest verified. QEMU was **NOT TESTED**.

**Limitations and risks.** The snapshot implementation remains in an
ignored local archive; the normal event-stop profile with its
43-slot layout has not had a one-byte hardware regression. The LP
stack margin is only 12 bytes above the static threshold, so any
toolchain or layout change needs a fresh audit. The added LP reads
were not separately measured for timing interference. Current reset
and LP records have PC, SP and last-PC-before-exception, but no CPU0
`mstatus` or `mcause`. The precise failure point before the producer
vector entry marker remains unresolved. The local raw captures and
firmware are excluded from Git; their archive manifests are the
reproducibility record on ARES.

**Next development step.** Build the normal event-stop profile with
the archived 43-slot counter-snapshot source and rerun its one-byte
control on the unchanged Linux image. Require the 352-byte LP stack
margin, both role vector counters, the consumer TRACE prefix and
restored flash digests. Preserve the separate producer write-entry
prefix control as its scoped baseline. Integrate the source only
after the normal profile passes. Then design a documented witness
before the current vector counter update to distinguish an untaken
producer ECALL from a stall during early trap entry.

**Git handover.** The primary branch `feature/esp32p4-busybox` is at
`dd61428`, one commit ahead of `origin/feature/esp32p4-busybox` at
the session closeout. The retained trace baseline is `0a1f894`,
following the Phase 5 release baseline `84c7145` (`v0.21.0-rc.1`).
The primary tree carries opt-in LP and CPU TRACE diagnostics,
experimental kernel patches and validation records. The separate
`p4linux-dev` tree remains at `35b257738` with local changes and
requires separate review. The unstaged deletion of the
`kernelclearclear` gitlink and untracked `.continueignore` are outside
the proposed documentation commit. Generated firmware, raw board
captures and recovery images remain in ignored local archives.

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

The [Phase 5 handover](#phase-5-resumption) records the current
worktree revisions. Git-derived milestone references identify
committed baselines. Local archives identify test artifacts and
observations.

The reference environment is Debian 13 on x86-64, GCC 14.2.0 toolchains, ESP-IDF 5.5.1, GDB Multiarch 16.3, Binutils 2.44, QEMU RV32, OpenOCD, DT tooling and Python. These are historical development references. Record exact versions for each new run.

The prior QEMU handover described an early configuration with vector support. The current [full virt configuration](configs/p4linux_qemu_full.config) disables it and enables both BFLT and ELF FDPIC. The [hardware defconfig](configs/p4linux_esp32p4_defconfig) uses a separate ESP32-P4 NOMMU and BFLT profile. The exact generated configuration for a test belongs with that test's artifacts.
