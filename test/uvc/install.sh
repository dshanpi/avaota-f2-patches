#!/bin/bash
set -eu
src=$(cd "$(dirname "$0")" && pwd)
out=out/v861/avaota_f2/openwrt
grep -aq 'aw,suspend_not_disconnect' "$out/boot.img" || {
    echo 'Rebuild the kernel with the Avaota F2 UVC board.dts first.' >&2
    exit 1
}
bash "$src/build-app.sh"
base=openwrt/target/v861/v861-avaota_f2/busybox-init-base-files
init="$src/../../source/$base/etc/init.d/S51uvc"
overlay=openwrt/openwrt/files/usr/bin/f2-uvc
if [ -e "$overlay" ] || [ -L "$overlay" ]; then echo "Refusing to overwrite $overlay" >&2; exit 1; fi
install -Dm755 "$src/f2-uvc" "$overlay"
trap 'rm -f "$overlay"' EXIT
install -Dm755 "$init" "$base/etc/init.d/S51uvc"
./build.sh openwrt_rootfs package/subpackage/allwinner/system/busybox-init-base-files/clean
./build.sh openwrt_rootfs
root=$out/build_dir/target/root-v861-avaota_f2
cmp "$src/f2-uvc" "$root/usr/bin/f2-uvc"
cmp "$init" "$root/etc/init.d/S51uvc"
test "$(stat -c%s "$out/rootfs.img")" -le 5767168 || { echo 'rootfs exceeds partition'; exit 1; }
./build.sh pack
