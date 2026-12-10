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

The [kernel patch series](../../patches/linux/esp32p4/README.md) captures
the diagnostic baseline, including pre-existing wait and exit logging,
nofault diagnostics and timer diagnostics. Console logging changes
workload timing and must be recorded when comparing runs.
