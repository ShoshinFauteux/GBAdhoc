# USB connection mode ("USB (via PC)")

Online play with the PSP's datagrams carried over the USB cable to a small PC
program, **GBAdhoc Link** (`tools/usblink/`), which sends and receives them
with ordinary UDP sockets.  Everything above the socket is unchanged: the
relay protocol, the lobby gateway, home relay discovery, the direct path and
its NAT punching, the link session.  It takes the PSP's radio out of the path,
so it is also the way to tell whether the radio is what makes a session slow.

## The pieces

| piece | where | runs |
|---|---|---|
| the choice | `psp/online_usb.c` (`mgnet_pick_saved`, the label; last in the tail group so nothing moves) | the Online screen's Network row: saved Wi-Fi connections, then **USB (via PC)** (`online_wifi = 11`, `MGNET_USB` = `OL_NET_USB`) |
| the EBOOT | `psp/online_psp.c`, `psp/net_cold.c` | skips Wi-Fi for USB (`online_net_up`); loads the online module's USB build instead of the Wi-Fi one (`online_prx_path`); passes the app folder (`online_link.dir`, ABI v10); one transport per process and the exit watchdog (below) |
| the USB build of the online module | `psp/usbnet/` (`gbadhoc_usbnet.prx`) | the online sources (`psp/online/`) built with `-DOL_USB` plus `usbnet.c` and `usbnet_core.c`; loaded only for USB, so `gbadhoc_online.prx` (Wi-Fi) has no USB code and the same load size as before |
| the socket seam | `psp/online/ol_net.h` | force-included into `main.c` and `mm.c` of the USB build only: every `sceNetInet*` call goes to `usbnet.c`, whose functions have sceNetInet's shapes |
| the PSP side of the link | `psp/usbnet/usbnet_core.{h,c}` | sockets as wire records, the HELLO/PING handshake; portable, the host tests run it |
| the kernel module | `psp/usb/` (`gbadhoc_usb.prx`) | registers a vendor USB device (054C:01CF, two bulk endpoints) and moves bytes between the endpoints and two rings; loaded with `kuKernelLoadModule` only for a USB session |
| the contract | `psp/usb/usblink.h` (shared block, rings), `psp/usb/usblink_wire.h` (the bytes) | |
| GBAdhoc Link | `tools/usblink/` | a library (`glh_link.h`: start, stop, status and log callbacks, its own threads, no globals) and the `gbadhoc-link` command line over it (`glh_main.c`); libusb-1.0; `build.sh` (Linux), `build-win.sh` (Windows: the static `.exe` and `libgbadhoc_link.a`) |

## Data path

User code writes one record per datagram into the shared block's tx ring and
sets the event flag's KICK bit.  The module's thread (priority 0x12, woken by
that flag and by the USB completion callbacks; no polling) packs whole records
into one bulk IN transfer of at most 2 KiB.  GBAdhoc Link turns each record
into a `sendto` on the PC socket with the same id.  The other way, it drains
every readable socket after `select()` into one batch and writes one bulk OUT
transfer; the module stores it, with its arrival time, in the rx ring; the
online PRX's next socket call reads it.

A transfer whose length is a multiple of 64 gets a PAD record, so every
transfer ends with a short packet and no zero-length packets are needed.

## Open rooms over USB

Open rooms (`docs/OPEN-ROOMS.md` 2a) works over USB with no code of its own: its socket is the
online module's room-list socket (`online_gw`, `mm.c`), and the USB build routes `mm.c`'s
sockets over the cable like the session's.

## A server setting that points at the PC

A config.ini `online_relay` naming the PC the PSP is plugged into, with nothing hosting there
(a manual test's setting left behind), sent Find a match to a port nobody reads ("No room list on
this server") and would have failed the session the same way.  So in USB mode the configured
server is checked before use (`psp/online/main.c` `resolve`, OL_USB only): the PSP sends its
address and port to the helper (`GLW_LOCALQ`), which answers (`GLW_LOCALA`):

| answer | the PC's test | the PSP |
|---|---|---|
| not this PC | the address is not loopback and a UDP bind to it (port 0) fails | keeps the setting |
| this PC, busy | Windows: a row of the UDP table (`GetExtendedUdpTable`, read only) on that port, on that address or on any (`0.0.0.0`, or `[::]`); elsewhere a bind to address:port without `SO_REUSEADDR` fails with "in use" | keeps the setting |
| this PC, free | neither | uses the default server, `ONLINE_RELAY_DEFAULT`, resolved by the PC, and the helper logs one line saying so |
| unknown | anything else, or no answer in 500 ms | keeps the setting |

The default server replaces the setting for the room list and the session together: both
come through `resolve` (the room list is the relay's port + 2, and `online_mm_port`, which
belongs to the configured server, is not used then), and the answer is kept for the link's life
(`un_server_pick`), so a room picked from the list is joined on the server that listed it.  Home
relay discovery then looks for the default server's name, as with a default setting.  Nothing is
asked when the setting is the default server already.  config.ini is never written.

Versions: the wire version (`GLW_PROTO`) is unchanged.  A helper announces the check in
HELLO_ACK's port (`GLW_CAP_LOCALQ`); one without it (GBAdhoc XMB 1.0.3 and older, and every
`gbadhoc-link` before it) sends 0 there and is never asked, so it costs no time.  Each end skips
record types it does not know (`glh_on_usb`, `on_record`), so an older PSP ignores the new
helper's flag and never sends the query.

## One transport per process, and a bounded teardown

A USB attempt marks the process as having used the network (`gbadhoc_net_touched = 2`, set where
the USB build is chosen, `psp/net_cold.c`), as a Wi-Fi bring-up does (1). So Quit Game relaunches
the EBOOT instead of returning in-process (`docs/INPROC-RETURN.md`), and the next process starts on
a kernel the LoadExec put back. Within one process the other transport is refused: Open rooms
relaunches itself into Open rooms first (`rooms_relaunch`, the Network choice saved); in a game the
Online screen says "USB was used, Quit Game first" (or "Wi-Fi was used ..").

Why (rc.next1, PSP Go): a USB attempt that timed out with the PC attached (WinUSB bound, no
helper) left a bulk receive queued in the USB stack when `gbadhoc_usb.prx` was unloaded; the Wi-Fi
bring-up that followed in the same process stalled inside a firmware call, and HOME could not leave.

The teardown is bounded and never frees what another party may still use:

* `gbadhoc_usb.prx` tracks the receive and send it has queued; `teardown()` cancels both
  endpoints (`sceUsbbdReqCancelAll`, also in the driver's `stop_func`) before it deactivates, waits at
  most 500 ms for their completions, and if one is still held it keeps the driver registered and
  `module_stop` returns -1: the module stays loaded (its buffers valid) until the relaunch, and the
  shared block's `leak` says so.
* `gbadhoc_usbnet.prx` (`u_down`) checks the stop: if it failed, the block, the event flag and the
  module are left in place (a leak, never a free under a live thread); a later USB attempt in that
  process is refused ("USB: restart GBAdhoc").
* The exit watchdog (`net_cold.c`), armed by the first online bring-up of a process: HOME's exit is
  the main thread's, and a main thread stuck in a firmware call left the XMB on "Please wait"; 15 s
  after HOME it calls `sceKernelExitGame` itself (that case loses the SRAM flush, as a power-off
  would). It reads `exit_cb`'s flag through `g_exit_req_at`, a constant in the cold text, so
  `exit_cb` and every data symbol are unchanged.

## Memory

No heap.  A Wi-Fi session's online module is unchanged (load size 50,892 B).
A USB session loads the USB build instead (60,664 B) plus a 48 KiB block from
the user partition (Wi-Fi takes ~605 KiB of the same partition).  The kernel
module is ~7.5 KiB on disk with 4 KiB of DMA bounce buffers and a 4 KiB
thread stack in the kernel partition; it records the kernel partition's free
size before and after it starts (`kfree0`, `kfree1`, `kmax1` in the
`online_usb` event).

`module_start` and the thread run with `$k1` = 0: the module is started on
behalf of a user module, and the USB stack checks pointers against `$k1`
(otherwise `sceUsbStart` answers 0x80243002, SCE_ERROR_USB_INVALID_ARGUMENT).
A failed start shows both codes: "USB: bus X drv Y".

## Driver (Windows)

The PSP shows up as a vendor-class device, 054C:01CF "GBAdhoc Link".  Windows
needs the WinUSB driver bound to it once (Zadig: Options > List All Devices,
pick "GBAdhoc Link", WinUSB, Install Driver).  Linux and macOS need nothing
(Linux: a udev rule for non-root use).  01CF is not one of the PSP's own ids
(01C8 mass storage, 01C9 PSPLink, 02D2).

## Tests

`python tools/run_host_tests.py --only usblink`: wire round trips and fuzz,
the ring against a model, the module's batching, two sockets through the fake
cable and the real helper core to local echo sockets, a helper restart, and a
netdrv session through a private 127.0.0.1 relay with one side's sockets on
the fake cable (direct, relay-only, and with 1 transfer in 9 lost), and the
server check: each answer, the room list and the relay moving together to a
local stand-in for the default server, a helper without the check never
asked, unknown record types skipped both ways.  And a link nobody called for longer than
the lost limit (3 s: Open rooms's list, then the game's boot) still binds, resolves and
checks: those calls ping first (`un_state_now`, usbnet_core.c) instead of failing on a stale "lost".
PPSSPP cannot do USB; choosing USB there fails cleanly ("USB: load ...").

## Embedding GBAdhoc Link (the desktop app)

`tools/usblink/glh_link.h` is the whole API:

```c
glh_link_cfg cfg = { 0 };          /* vid/pid 0 = 054C:01CF */
cfg.log = my_log;                  /* (user, "line"), from the link's threads */
cfg.status = my_status;            /* (user, &glh_link_status) every status_ms */
cfg.status_ms = 1000; cfg.user = me;
glh_link *l = glh_link_start(&cfg);   /* returns at once; NULL = libusb/threads */
glh_link_status st; glh_link_status_get(l, &st);   /* any thread */
glh_link_stop(l);                  /* joins its threads, closes sockets and device */
```

`glh_link_status`: state (waiting / no driver / cable / linked), USB speed,
the PSP's cable round trip, the PC's address, open sockets, bytes and
datagrams each way, failures, the PSP's build stamp, and the player's text
when the driver is missing.  The callbacks must not block; a UI marshals them
to its own thread.  Link `libgbadhoc_link.a` and `-lws2_32` (Windows).

The wire reserves `GLW_CTRL` (usblink_wire.h) for control traffic beside the
datagrams (a later PC could ask the PSP to join a room); nothing sends it yet
and both ends ignore it.
