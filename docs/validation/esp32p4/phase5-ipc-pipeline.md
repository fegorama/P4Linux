# Phase 5 IPC pipeline regression

| Field | Value |
| --- | --- |
| Observed date | 2026-12-10 |
| Scope | Native RV32 NOMMU on CPU0, BusyBox pipeline transfer, EOF and child reaping |
| Historical failures | BOOT21 pipe stress and BOOT26 IPC lockup in the local archive |
| Candidate | Installed one-shot image from the [physical clockevent regression](phase5-native-physical-regression.md) |
| Architectural boundaries | [Native Linux integration](../../architecture/native-linux-integration.md) |
| Status | Physical FAIL reproduced on both native profiles. Root cause INCONCLUSIVE. |

## Acceptance and procedure

Use the installed one-shot Linux image and a responsive serial root
prompt on the Waveshare ESP32-P4 board. Record kernel identity, boot
arguments and console verbosity. Require zero producer and consumer
statuses, visible output for both short and kernel-log pipes, 100
successful redirected pipelines, a prompt at the end of the stress loop and readable
post-test uptime and IRQ counters. A panic, unexpected reset, nonzero
pipeline status, missing output or host timeout fails the run. The test
checks `pipefail` with a deliberately failing producer.

Run at 115200 baud with the serial port free:

```bash
python3 tests/esp32p4/ipc_pipeline.py build/phase5-ipc-run --port /dev/ttyACM0 --quiet-console
```

The harness opens the Linux console with DTR and RTS lowered. Startup
captures on the test connection reported POWERON. The host did not
send a reset command. The quiet option sets console log level 4 and
turns off ignore_loglevel for the running Linux session. If it times out, preserve the
serial transcript and event log before board recovery. Record the last
case and whether Ctrl-C recovers a prompt. Capture any remaining
evidence before an authorized reset.

## Evidence

| Workload | Observed | Result |
| --- | --- | --- |
| BOOT21 redirected stress | The capture records 13 completions and ends at the start of iteration 14 of `dmesg \| tail -n 40 >/dev/null`. | FAIL |
| BOOT26 short and kernel-log pipes | The short cases return. The kernel-log pipeline ends at the shell's `P4WAIT W03` before `schedule()`, with no subsequent completion recorded. | FAIL |
| Installed one-shot smoke test | Four concurrent sleep children exited zero and a short pipe delivered its marker. IRQ27 advanced from 566 to 654. | PASS for that workload |
| Native one-shot with debug console | Both preflight commands finished. P4WAIT lines interrupted the in-band marker, so the harness stopped before the pipeline. | INCONCLUSIVE |
| Native one-shot, quiet console with command substitution during setup | The direct dmesg and visible pipeline returned zero. The redirected loop stopped after START 2. BFLT allocations had failed during setup. | FAIL |
| Native one-shot, quiet console with shell builtins during setup | Direct dmesg and the visible pipeline returned zero. Redirected iteration 1 returned zero, and iteration 2 timed out at 15 s. No BFLT allocation warning appeared in the capture. SysRq and Ctrl-C produced no response. | FAIL |
| Native periodic, same workload and quiet setup | Direct dmesg and the visible pipeline returned zero. Five redirected iterations returned zero. Iteration 6 timed out at 15 s, with no SysRq or Ctrl-C response. | FAIL |

The QEMU virt control used QEMU 10.0.13, the retained RV32 Linux Image,
32 MiB RAM, one hart, M-mode and the exact native BFLT initramfs from
the reference manifest. With procfs mounted and the shell as init,
the direct and visible pipeline controls completed and all 100
redirected pipelines returned zero. The final prompt and procfs
telemetry were observed. This run uses the virt interrupt and timer
devices and qualifies the workload in that environment.

The final BOOT26 marker identifies the parent's state at the last
visible record. The producer, consumer, wakeup and console states
remain undetermined. The original logs are in
`backups/boot21-pipe-stress-lockup/`, `backups/boot26-ipc-lockup/`
and `backups/phase5-concurrency.VWotiW/`.

## One-shot evidence and interpretation

The loader reported kernel PSRAM CRC32 `0x35056f2d`. The two
redirected-loop failures ran on this image with a 32 MiB CPU0 NOMMU
profile. The final events and serial capture for the builtin-only
setup are in `backups/phase5-ipc-diagnose.fwaycY/`. The prior run is in
`backups/phase5-ipc-uart-quiet.BS9QiA/`.

```text
P4DIRECT 0
P4DMESG 0
P4START 1
P4END 1 0
P4START 2
```

The repeat shows that the observed BFLT allocation failure during the
earlier harness setup was unnecessary for reproducing the stall.
Serial silence after the second start provides no execution location.
The decisive evidence still missing is the CPU PC and interrupt state,
or retained progress from producer, consumer and scheduler at the
point of failure.

## Physical A/B and recovery

The comparison used an unchanged loader, initramfs and DTB. The
read-back partition table matched the previous board reference. Before
writing, esptool verified the loader, one-shot kernel, initramfs and DTB
by digest. The complete Linux partition at `0x110000` was read back for
recovery. Its prefix matched the archived one-shot P4IMG.

Use the ESP-IDF 5.5 esptool environment and the images from the
[reference manifest](../../../configs/phase5/reference.sha256). With
`run` set to the absolute recovery directory and `periodic` set to the
verified periodic P4IMG, the partition-level operations were:

```bash
flash=(python3 -m esptool --chip esp32p4 -p /dev/ttyACM0 -b 460800)
"${flash[@]}" read_flash 0x8000 0x1000 "$run/partitions-before.bin"
"${flash[@]}" read_flash 0x110000 0x400000 "$run/linux-before.bin"
"${flash[@]}" write_flash --flash_mode keep --flash_freq keep --flash_size keep 0x110000 "$periodic"
# Run the UART workload above after the periodic boot.
"${flash[@]}" write_flash --flash_mode keep --flash_freq keep --flash_size keep 0x110000 "$run/linux-before.bin"
"${flash[@]}" verify_flash 0x110000 "$run/linux-before.bin"
```

The periodic loader reported kernel PSRAM CRC32 `0x44777fe1`.
The original one-shot partition was restored after the failing run.
Esptool verified the complete 4 MiB read-back image by digest. The
local recovery copy and capture are in
`backups/phase5-ipc-ab.v9vo0F/`. The [evidence manifest](evidence/phase5-ipc.sha256)
records the local capture digests. Both clockevent profiles exhibit
the failure, so changing the clockevent mode alone is insufficient.

## Transfer without a kernel-log producer

After restoring one-shot, a separate test used BusyBox with
`set -o pipefail`. A 64 KiB transfer through the pipe stopped at
the first iteration, independent of the kernel-log producer.

```sh
/bin/busybox head -c 65536 /dev/zero | /bin/busybox wc -c
```

The producer alone completed 25 repetitions with the same input and
byte count, writing directly to `/dev/null`. The piped variant also
stalled at kernel console level 8. The final visible trace was the
shell's wait path before scheduling:

```text
[    3.886384][   T34] P4WAIT W01 pid=34 target=0 flags=6
[    3.886627][   T34] P4WAIT W02 pid=34 ret=-512
[    3.886688][   T34] P4WAIT W03 pid=34
```

The parent wait frame still does not identify the failing execution
context. The subsequent [retained capture](phase5-ipc-retained-trace.md#corrected-on-board-capture)
uses LP RAM and RWDT and recovered the producer and scheduler events
after the stall on the board without JTAG.

In a fresh one-shot boot, individual transfers of 1, 256, 4096,
8192, 16384 and 32768 bytes returned the expected byte count and
zero status from the pipeline. The 65536-byte transfer timed out
with no count or exit marker. The source defaults to 16 pipe
buffers, and the effective kernel page size is 4096 bytes. The
size sweep does not establish when the pipe was full during either
child's execution.

## Single-process full-pipe control

The [capacity probe](../../../tests/esp32p4/pipe_capacity.c) was compiled
with the native Buildroot RV32IMAC/ILP32 uClibc toolchain
(GCC 14.3.0, BFLT v4). It was copied to guest RAM by sequential UART
commands and its digest was verified before execution. Build it from
the repository root with:

```bash
build/buildroot-esp32p4/host/bin/riscv32-buildroot-linux-uclibc-gcc \
    -std=c11 -O2 -Wall -Wextra -Werror -march=rv32imac -mabi=ilp32 \
    -fPIC -static -Wl,-elf2flt=-r tests/esp32p4/pipe_capacity.c \
    -o build/pipe-capacity
```

The probe filled and drained a nonblocking pipe in one process. It verified
the data, `EAGAIN` on an additional byte when full, and EOF after
draining. The installed one-shot image reported:

```text
CAPACITY 65536
WRITE_BEGIN 65536
WRITE_END 65536
READ_END 65536
P4CAPACITYTEST 0
```

This combination passes on native hardware. Inter-process transfer
with independent reader and writer tasks still reproduces the stall.
The failed initial upload through `xxd | zcat` and the successful
sequential upload are retained as local evidence.

## Sequential kernel-log workaround

On the restored one-shot image, the sequential file-based workload
displayed the expected kernel-log lines and completed 100 repetitions
with zero status. The temporary file and directory were removed,
and the root prompt remained responsive. This provides a workaround
for inspecting the log while IPC qualification stays open.

```sh
dir=/tmp/p4-ipc.$$
if mkdir -m 700 "$dir"; then
    dmesg >"$dir/kmsg" && tail -n 40 "$dir/kmsg"
    status=$?
    rm -f "$dir/kmsg"
    rmdir "$dir"
fi
```

The status variable holds the result of the kernel-log read and
tail operation. The workaround needs a writable temporary filesystem.
The validation run used console log level 4.
