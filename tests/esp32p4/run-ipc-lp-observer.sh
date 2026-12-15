#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
run=$(cd "$1" && pwd)
board="$run/board"
candidate="$run/candidate"
python="$HOME/.espressif/python_env/idf5.5_py3.13_env/bin/python"
esptool=("$python" -m esptool --chip esp32p4 -p /dev/ttyACM0 -b 460800)
original=(0x8000 "$board/partitions-before.bin" 0x10000 "$board/factory-before.bin"
          0x110000 "$board/linux-before.bin")
diagnostic=(0x10000 "$candidate/p4linux_loader.bin" 0x110000 "$candidate/kernel-ipc.p4img")
shared=(0x510000 "$candidate/initramfs.p4img" 0x910000 "$candidate/dtb.p4img")
keep=(--flash_mode keep --flash_freq keep --flash_size keep)

(cd "$run" && sha256sum --quiet -c preflight.sha256)
(cd "$board" && sha256sum --quiet -c recovery.sha256)
test "$(stat -c %s "${diagnostic[1]}")" -le $((0x100000))
test "$(stat -c %s "${diagnostic[3]}")" -le $((0x400000))
"${esptool[@]}" verify_flash "${original[@]}" "${shared[@]}" >"$board/verify-before.log" 2>&1
grep -q 'ESP32-P4 (revision v1.3)' "$board/verify-before.log"
observed_mac=$(grep '^MAC: ' "$board/verify-before.log")
expected_mac=$(grep '^MAC: ' "$board/recovery-origin.log")
test "$observed_mac" = "$expected_mac"

restore() {
    status=$?
    trap - EXIT INT TERM
    if (cd "$board" && sha256sum --quiet -c recovery.sha256) &&
       "${esptool[@]}" --after no_reset write_flash "${keep[@]}" "${original[@]:2}" >"$board/restore.log" 2>&1 &&
       "${esptool[@]}" --after hard_reset verify_flash "${original[@]}" "${shared[@]}" >"$board/verify-restored.log" 2>&1; then
        echo "Original flash partitions verified"
        exit "$status"
    fi
    echo "Restoration failed. Recovery images are in $board" >&2
    exit 2
}

trap restore EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
"${esptool[@]}" --after no_reset write_flash "${keep[@]}" "${diagnostic[@]}" >"$board/flash.log" 2>&1
"${esptool[@]}" --after no_reset verify_flash "${diagnostic[@]}" >"$board/verify-candidate.log" 2>&1
read -r text_start text_end < "$run/kernel-text.txt"
"$python" "$root/tests/esp32p4/ipc_lp_observer.py" "$board/capture" \
    --decoder "$root/build/p4fr-decode" --kernel-text "$text_start" "$text_end"
