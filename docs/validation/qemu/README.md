# QEMU validation

The reference profile is RISC-V `virt`, RV32, one hart, M-mode with `-bios none`, and an 8250-class serial console. It uses virt timer and interrupt devices. Keep the [QEMU defconfig](../../../configs/p4linux_qemu_defconfig) separate from the [ESP32-P4 defconfig](../../../configs/p4linux_esp32p4_defconfig).

| Historical check | Result and provenance |
| --- | --- |
| Bare-metal UART, traps, ECALL, timer IRQ, U-mode and PMP denial | Reported PASS in the handover and anchored by `da22ebf` / `v0.1.0-baremetal`. |
| Linux 6.18 RV32 NOMMU on virt | First boot recorded at `00b04dc`. Historical handover reports 128 MiB and 32 MiB configurations booting. The 32 MiB record reports 29,460 KiB available at boot. |
| Minimal assembly PID 1 | Recorded by `f08e500` and the handover. [Source](../../../rootfs/init/init.S) |
| BusyBox and native BFLT | `2d7091d`, `95a46fe` and the [BOOT14 release regression](../../esp32p4/milestone-v0.20.0.md) document BusyBox, file operations, native app execution, allocation and timing. BOOT14 used an incremental QEMU build. |

The historical profile used the following invocation. Verify artifact locations and init selection against the intended run before using it.

```bash
qemu-system-riscv32 \
    -machine virt -cpu rv32 -bios none -nographic -smp 1 -m 32M \
    -kernel build/linux-qemu/arch/riscv/boot/Image \
    -initrd build/initramfs/initramfs.cpio \
    -append "earlycon=uart8250,mmio,0x10000000 console=ttyS0 rdinit=/init loglevel=8"
```

The [earlier reference configuration](../../../configs/linux-6.18-nommu-original.config), [full QEMU configuration](../../../configs/p4linux_qemu_full.config) and current defconfigs represent distinct inputs. Record the generated `.config` used for each run. A QEMU 32 MiB run exercises memory pressure and functional paths. PSRAM, CLIC, SYSTIMER, RWDT and board-level memory protection require physical evidence.


## Phase 5 reference regression

On 2026-12-10 QEMU 10.0.13 executed the retained RV32 virt Image and assembly initramfs at 32 MiB using the invocation above. The console confirmed PID 1, working syscalls and `[INIT] SUCCESS`. The 30-second harness timeout stopped the running guest after the acceptance output. See the [Phase 5 record](../esp32p4/phase5-linux-systimer.md) and its local evidence directory for the log and input hashes.
