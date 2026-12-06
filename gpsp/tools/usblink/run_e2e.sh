#!/usr/bin/env bash
# tools/usblink/run_e2e.sh BUILD_DIR -- a real netdrv session through a LOCAL
# relay where one side's sockets go over the fake USB cable to GBAdhoc Link's
# core (build.sh builds BUILD_DIR).  Never the players' relay: a private
# gbadhoc-relay on 127.0.0.1 and a free port, stopped by its own PID.
#   arm 1: direct path allowed;  arm 2: --relay-only;  arm 3: 1 batch in 9
#   lost on the cable each way (netdrv retransmits).
#
# A NETWORK NAMESPACE OF ITS OWN (unshare -rn, when the kernel allows it): the
# host side binds UDP 27500 as a PSP does (relay_client's default; the helper
# opens that port on the PC), and on a shared machine another program can
# hold it -- a PPSSPP running GBAdhoc online, e.g. a Lab job.  The client then
# stops at bind, the joiner finds no room ("no_room"), and the test fails for
# a reason outside the code.  (The online module itself falls back to any
# port when 27500 is taken, online/main.c; this test client does not.)  In
# its own namespace the run sees only its own sockets.
set -uo pipefail
if [ "${USBL_NS:-}" != 1 ] && command -v unshare >/dev/null && command -v ip >/dev/null &&
   unshare -rn true 2>/dev/null; then
  exec unshare -rn env USBL_NS=1 bash "$0" "$@"
fi
if [ "${USBL_NS:-}" = 1 ]; then
  ip link set lo up || { echo "FAIL e2e: no loopback in the private namespace"; exit 1; }
else
  echo "  note: no private network namespace here; ports are shared with this machine"
fi
B="${1:-/tmp/usbl}"
PORT=$(( 30000 + RANDOM % 20000 ))
LOG="$B/e2e"
mkdir -p "$LOG"
"$B/gbadhoc-relay" --port "$PORT" --quiet --pidfile "$LOG/relay.pid" > "$LOG/relay.log" 2>&1 &
RPID=$!
trap 'kill "$RPID" 2>/dev/null' EXIT
sleep 0.5
fail=0
arm() {
  local name="$1" extra="$2" envs="$3" code="$4"
  env $envs "$B/relay_client_usb" --server 127.0.0.1:$PORT --host --code "$code" --payloads 300 \
      --secs 30 $extra > "$LOG/$name.usb.log" 2>&1 &
  local up=$!
  sleep 1.0
  "$B/relay_client" --server 127.0.0.1:$PORT --join --code "$code" --bind 0.0.0.0:0 \
      --payloads 300 --secs 30 $extra > "$LOG/$name.udp.log" 2>&1
  local rj=$?
  wait "$up"; local ru=$?
  local a b
  a=$(grep RESULT "$LOG/$name.usb.log"); b=$(grep RESULT "$LOG/$name.udp.log")
  echo "  usb : $a"; echo "  udp : $b"
  if [ $ru -eq 0 ] && [ $rj -eq 0 ]; then echo "PASS e2e $name"; else echo "FAIL e2e $name"; fail=1; fi
}
arm direct "" "" USBA
arm relay "--relay-only" "" USBB
arm lossy "--relay-only" "USBFAKE_DROP=9" USBC
exit $fail
