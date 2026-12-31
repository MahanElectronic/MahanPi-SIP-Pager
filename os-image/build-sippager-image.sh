#!/usr/bin/env bash
# Builds the SIP Pager's SD card image: Ubuntu 24.04 armhf, the 6.12 kernel
# (os-image/kernel/), and the pager program with its web panel and fonts.
#
# Run on the cross-compiling PC (Ubuntu 24.04) that has the static Qt 5.15
# and the armhf sysroot of IoTCPlusPlus os-image/build-mahanpi.sh:
#   ./os-image/build-sippager-image.sh --iot DIR --boot DIR --modules DIR [--out FILE] [-- options]
#
#   --iot DIR       an IoTCPlusPlus checkout: its os-image/build-image.sh makes
#                   the image
#   --boot DIR      boot.scr, zImage, sun8i-v3s-licheepi-zero.dtb (built from
#                   kernel/board-SIPPager-6.12.dts) and u-boot-sunxi-with-spl.bin
#   --modules DIR   the modules of that zImage (the folder 6.12.121-MahanPi)
#   --out FILE      the image (default build/sippager-<date>.img)
#   after "--"      passed to build-image.sh as they are (--ssh-key FILE, --test)
#
# The program is built first (make CROSS=1); build-image.sh is run with sudo.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
IOT= BOOT= MODULES= OUT="$here/build/sippager-$(date +%Y%m%d).img"
die() { echo "build-sippager-image: $*" >&2; exit 1; }
while [ $# -gt 0 ]; do
    case $1 in
        --iot) IOT=${2:?}; shift 2 ;;
        --boot) BOOT=${2:?}; shift 2 ;;
        --modules) MODULES=${2:?}; shift 2 ;;
        --out) OUT=${2:?}; shift 2 ;;
        --) shift; break ;;
        *) die "unknown option $1" ;;
    esac
done
[ -x "$IOT/os-image/build-image.sh" ] || die "--iot: no os-image/build-image.sh in '$IOT'"
[ -d "$BOOT" ] || die "--boot: no such folder '$BOOT'"
[ -d "$MODULES" ] || die "--modules: no such folder '$MODULES'"

make -C "$here" CROSS=1 -j"$(nproc)"
file "$here/build/arm/sippager" | grep -q 'ARM, EABI5' || die "build/arm/sippager is not an armhf program"

# Everything the pager adds to the root file system.
stage="$here/build/overlay"
rm -rf "$stage"
mkdir -p "$stage/opt/sippager/web" "$stage/opt/sippager/fonts" "$stage/etc/systemd/system/multi-user.target.wants"
install -m 0755 "$here/build/arm/sippager" "$stage/opt/sippager/sippager"
install -m 0644 "$here"/web/index.html "$here"/web/app.js "$here"/web/style.css "$stage/opt/sippager/web/"
install -m 0644 "$here"/assets/fonts/Vazir-Regular.ttf "$here"/assets/fonts/Vazir-Bold.ttf "$here"/assets/fonts/OFL.txt "$stage/opt/sippager/fonts/"
install -m 0644 "$here/os-image/sippager.service" "$stage/etc/systemd/system/sippager.service"
ln -s ../sippager.service "$stage/etc/systemd/system/multi-user.target.wants/sippager.service"
# The web panel's fonts are the screen's.
mkdir -p "$stage/opt/sippager/web/fonts"
ln -s ../../fonts/Vazir-Regular.ttf "$stage/opt/sippager/web/fonts/Vazir-Regular.ttf"
ln -s ../../fonts/Vazir-Bold.ttf "$stage/opt/sippager/web/fonts/Vazir-Bold.ttf"
if [ -d "$here/os-image/overlay" ]; then cp -a "$here/os-image/overlay/." "$stage/"; fi

# The libraries the program loads (Qt is inside it), amixer for the codec's
# mixer, and gpiod to test the IO board's outputs (P1-P4, the RGB) by hand. linphone-common holds the SIP
# address grammars (/usr/share/belr/grammars): without it linphone aborts at
# the first call ("Unable to load Identity Address grammar", test bench
# 2026-12-31); liblinphone11t64 does not pull it in. libpaho-mqtt1.3: the
# patient from the nurse call server (as in the network audio panel).
packages="alsa-utils liblinphone11t64 linphone-common libpaho-mqtt1.3 libevent-2.1-7t64 libssl3t64 libts0t64 libdrm2 libfontconfig1 libfreetype6 gpiod"

mkdir -p "$(dirname "$OUT")"
sudo "$IOT/os-image/build-image.sh" --boot "$BOOT" --modules "$MODULES" --overlay "$stage" \
    --packages "$packages" --out "$OUT" "$@"
echo "image: $OUT"
