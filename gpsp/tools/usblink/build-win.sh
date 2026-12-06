#!/usr/bin/env bash
# tools/usblink/build-win.sh LIBUSB_SRC OUT_DIR -- gbadhoc-link.exe for Windows:
# MinGW-w64 in docker (image gbadhoc-xmb-mingw, the XMB app's), libusb-1.0
# compiled from its source tree (git tag v1.0.27) and linked statically, so
# the .exe needs nothing beside it.  The PSP needs the WinUSB driver once
# (INSTALL-DRIVER.md).  Also libgbadhoc_link.a + glh_link.h, the library a host app
# embeds (start, stop, status and log callbacks; docs/USB-LINK.md).
#   LIBUSB_SRC  a checkout of https://github.com/libusb/libusb at v1.0.27
set -euo pipefail
LIBUSB="$(cd "${1:?libusb source}" && pwd)"
OUT="${2:?out dir}"
HERE="$(cd "$(dirname "$0")" && pwd)"
GPSP="$(cd "$HERE/../.." && pwd)"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
IMG="${MINGW_IMAGE:-gbadhoc-xmb-mingw:latest}"
win() { if command -v cygpath >/dev/null; then cygpath -m "$1"; else echo "$1"; fi; }
MSYS_NO_PATHCONV=1 docker run --rm \
  -v "$(win "$LIBUSB"):/libusb:ro" -v "$(win "$GPSP"):/gpsp:ro" -v "$(win "$OUT"):/out" \
  "$IMG" sh -c '
set -e
CC=x86_64-w64-mingw32-gcc
mkdir -p /tmp/lu && cp /gpsp/tools/usblink/libusb_config_mingw.h /tmp/lu/config.h
L=/libusb/libusb
for f in core descriptor hotplug io strerror sync os/events_windows os/threads_windows \
         os/windows_common os/windows_usbdk os/windows_winusb; do
  $CC -O2 -w -I/tmp/lu -I$L -c $L/$f.c -o /tmp/lu/$(basename $f).o
done
x86_64-w64-mingw32-ar rcs /tmp/lu/libusb-1.0.a /tmp/lu/*.o
$CC -std=gnu11 -O2 -Wall -Wextra -I$L -o /out/gbadhoc-link.exe \
    /gpsp/tools/usblink/glh_main.c /gpsp/tools/usblink/glh_link.c /gpsp/tools/usblink/glh_usb.c /gpsp/tools/usblink/glh_core.c \
    /tmp/lu/libusb-1.0.a -lws2_32 -static
x86_64-w64-mingw32-strip /out/gbadhoc-link.exe
# the library for embedding (the GBAdhoc-XMB app): glh_link.h + this archive + -lws2_32
for f in glh_link glh_usb glh_core; do
  $CC -std=gnu11 -O2 -Wall -Wextra -I$L -c /gpsp/tools/usblink/$f.c -o /tmp/lu/$f.lo
done
x86_64-w64-mingw32-ar rcs /out/libgbadhoc_link.a /tmp/lu/glh_*.lo /tmp/lu/*.o
cp /gpsp/tools/usblink/glh_link.h /out/
ls -l /out/gbadhoc-link.exe /out/libgbadhoc_link.a
'
