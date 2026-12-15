# Native Linux integration

ESP-IDF initializes the board before the loader places the P4IMG kernel,
DTB and diagnostic initramfs in PSRAM. After handoff, Linux runs
natively on CPU0 in RISC-V M-mode with NOMMU. The ESP32-P4 interrupt
matrix routes sources to CLIC. SYSTIMER UNIT0 provides the clocksource,
and TARGET0 delivers clock events through IRQ27. UART0 uses IRQ28 and
the Linux serial core. Bootstrap PMP permissions allow diagnostic BFLT
userspace to execute in U-mode. See the [boot architecture](boot-architecture.md)
and [memory architecture](memory-architecture.md).

The Phase 5 profiles share the handoff, clocksource and userspace ABI.
The periodic control uses 250 Hz events. The one-shot profile enables
idle tick suppression and high-resolution timers. Linux owns
scheduling, pipe operations and device interrupts after handoff.

In the historical BusyBox pipeline, the producer reads the kernel log,
then writes through a pipe. The consumer reads until EOF and prints the
last lines through the console. EOF requires all writer descriptors to
close. The shell waits for the pipeline before printing a prompt. A
missing prompt leaves open which component stopped making progress.
The [IPC validation record](../validation/esp32p4/phase5-ipc-pipeline.md)
tracks the controls and the failing workload.

The opt-in IPC diagnostic profile uses the CPU0 Flight Recorder
writer and RWDT reset export. Its pre-stack marker covers selected
producer read ECALLs after the user stack pointer is saved through
kernel TP and before the kernel stack is loaded. On-board retention
passed in the held-word control and the normal-mode 64 KiB
completion check. The intermittent IPC stall remains open.
[Diagnostic validation](../validation/esp32p4/phase5-ipc-retained-trace.md#pre-stack-completion-repeat--2026-12-12)

The optional LP observer uses a separate retained SRAM allocation
and reads CPU0 observation registers after the recorder ARM event.
ESP-IDF starts it before handoff. Its LP program and UART recovery
are diagnostic features. The standalone observer and the corrected
native Linux reset-boundary capture passed their physical controls.
The observer captured the CPU0 PC at a read ECALL in three physical
IPC stalls. The capture leaves exception delivery unresolved.
[LP observer scope and results](../validation/esp32p4/ipc-lp-observer.md)

The [kernel patch series](../../patches/linux/esp32p4/README.md) captures
the diagnostic baseline, including pre-existing wait and exit logging,
nofault diagnostics and timer diagnostics. Console logging changes
workload timing and must be recorded when comparing runs.
