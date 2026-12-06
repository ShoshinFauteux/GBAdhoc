#!/usr/bin/env bash
# tools/usblink/build.sh OUT_DIR -- desktop (Linux/WSL) builds for USB
# connection mode (docs/USB-LINK.md): the host tests, the relay client over
# the fake cable, and GBAdhoc Link itself when libusb-1.0 is installed.
# Windows: build-win.sh.
set -euo pipefail
OUT="${1:-/tmp/usblink}"
HERE="$(cd "$(dirname "$0")" && pwd)"
ND="$HERE/../../netdrv"
ON="$HERE/../../psp/online"
RL="$HERE/../relay"
mkdir -p "$OUT"
CF=(-std=gnu11 -O1 -g -Wall -Wextra -I"$ND")
SAN=(-fsanitize=address,undefined)
CORE=("$HERE/glh_core.c" "$HERE/usbfake.c" "$HERE/../../psp/usbnet/usbnet_core.c")
gcc "${CF[@]}" "${SAN[@]}" -o "$OUT/test_usblink" "$HERE/test_usblink.c" "${CORE[@]}" -lpthread
# the unmodified relay client, its sockets on the fake cable (usbfake_rename.h)
gcc "${CF[@]}" "${SAN[@]}" -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -c -o "$OUT/relay_client_usb.o" \
    -include "$HERE/usbfake_rename.h" "$RL/relay_client.c"
gcc "${CF[@]}" "${SAN[@]}" -o "$OUT/relay_client_usb" "$OUT/relay_client_usb.o" "${CORE[@]}" \
    "$ND/transport_relay.c" "$ND/netdrv.c" -lpthread
gcc "${CF[@]}" -o "$OUT/relay_client" "$RL/relay_client.c" "$ND/transport_relay.c" "$ND/netdrv.c"
gcc "${CF[@]}" -O2 -o "$OUT/gbadhoc-relay" "$RL/relay_server.c" "$ND/relay_core.c" "$ND/relay_dirclient.c"
if pkg-config --exists libusb-1.0 2>/dev/null; then
  gcc -std=gnu11 -O2 -Wall -Wextra $(pkg-config --cflags libusb-1.0) -o "$OUT/gbadhoc-link" \
      "$HERE/glh_main.c" "$HERE/glh_link.c" "$HERE/glh_usb.c" "$HERE/glh_core.c" $(pkg-config --libs libusb-1.0) -lpthread
  echo "built $OUT/gbadhoc-link"
fi
echo "built $OUT/{test_usblink,relay_client_usb,relay_client,gbadhoc-relay}"
