# ESP32-P4 Linux 6.18 diagnostic baseline

The base is upstream Linux v6.18 at
`7d0a66e4bb9081d75c82ec4957c50034cb0ea449`. The first patch recreates
the committed port at kernel revision
`35b257738072fac4c8f5d94da7a41ebd73a9a747`. The second captures the local
delta of the [Phase 5 clockevent baseline](../../../docs/validation/esp32p4/phase5-native-physical-regression.md),
including three RISC-V files that were untracked in the kernel tree.

From the P4Linux repository root, set `linux` to a clean v6.18 checkout
and `out` to an absolute output directory. With Debian RISC-V GCC
14.2.0 and GNU Binutils 2.44, run:

```bash
test "$(git -C "$linux" rev-parse HEAD)" = 7d0a66e4bb9081d75c82ec4957c50034cb0ea449 || exit
for patch in "$PWD"/patches/linux/esp32p4/series/*.patch; do
    git -C "$linux" apply --check "$patch" || exit
    git -C "$linux" apply "$patch" || exit
done
for profile in periodic oneshot; do
    mkdir -p "$out/$profile"
    cp "configs/phase5/$profile.config" "$out/$profile/.config"
    make -C "$linux" O="$out/$profile" ARCH=riscv CROSS_COMPILE=riscv64-linux-gnu- olddefconfig || exit
    cmp "configs/phase5/$profile.config" "$out/$profile/.config" || exit
    make -C "$linux" O="$out/$profile" ARCH=riscv CROSS_COMPILE=riscv64-linux-gnu- Image || exit
    python3 scripts/p4mkimage.py --type kernel \
        --input "$out/$profile/arch/riscv/boot/Image" \
        --output "$out/$profile/kernel.p4img" || exit
done
```

The [manifest](../../../configs/phase5/reference.sha256) identifies
historical payloads. Build metadata and timestamps can change their
hashes. The [root filesystem defconfig](../../../configs/p4linux_esp32p4_buildroot_defconfig),
overlay and BusyBox fragment preserve the build inputs. The effective
[BusyBox profile](../../../configs/phase5/busybox.config) captures the
NOMMU shell and applet settings of the local BFLT build. The historical
initramfs matches the local Buildroot output. The local Buildroot
checkout is 2026.02.3 at `679b9ead7620bbf193620d1ebf56f53c1764d37a`.
Binary reproduction of that initramfs from these inputs is unverified.

To reproduce the reference DTB with DTC 1.7.2, use the reference
native initramfs (927744 bytes):

```bash
dtc -I dts -O dtb -o "$out/p4linux-esp32p4.dtb" device-tree/esp32p4/p4linux-esp32p4.dts
args=$(fdtget "$out/p4linux-esp32p4.dtb" /chosen bootargs)
fdtput -t s "$out/p4linux-esp32p4.dtb" /chosen bootargs "$args rdinit=/sbin/init"
fdtput -t x "$out/p4linux-esp32p4.dtb" /chosen linux,initrd-start 48400000
fdtput -t x "$out/p4linux-esp32p4.dtb" /chosen linux,initrd-end 484e2800
```

For another initramfs, recalculate the exclusive end from the actual
size. See the [handover](../../../PROJECT_STATUS.md) for diagnostic
profile limitations and open validation.
