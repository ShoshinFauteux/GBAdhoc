# Open rooms: the multiplayer game list

R in the game list opens **Open rooms**, a second game list just for playing with someone. Every open
room the lobby lists is shown; the ones this PSP can join come first. Pick one and the game boots and
links by itself. Going online is the player's choice: Wi-Fi comes up once, when the list opens, and
the game list itself stays offline. Circle in Open rooms goes offline again ("Offline", said once).

The design is the shared design folder's `screens/browser` specs (14 frames: going online, the list,
a room you cannot join, the sheet, the boot, in game joining and linked, room closed while booting,
a different version, no Wi-Fi, server unreachable, a game you do not have, nobody hosting, back in
the game list).

## 1. The path

1. **R** (`ui_psp.c` ui_browser_run, then `rooms_psp.c` rooms_run). A saved connection is the
   Online page's (Settings > Wireless), else the first saved one; none: the module's "No Wi-Fi"
   screen.
2. **Going online** (drawn by `rooms_psp.c` while Wi-Fi associates, from the bring-up's cancel poll;
   Circle stops it). Then the online module and the room list's socket come up exactly as the
   in-game Find a match brings them up (`online_psp_mm_open`).
3. **The list** is `gbadhoc_rooms.prx` (`psp/rooms/`), loaded over the online module. It asks the
   gateway for every game's rooms (`LIST scope 1`, every page), walks `roms/` a few entries a frame
   for each ROM's header code (cached in `roms/.rooms-cache`: size, code, console, path), and sorts
   the rooms into "On this PSP" (a ROM with the room's code; for an Adapter room, or one whose link
   type the lobby does not know, of Emerald, FireRed or LeafGreen, any of that link group) and
   "Other rooms". It refreshes every 15 s.
4. **Cross** on a room opens the sheet (your game, "1 of N" when several can join it, your save, the
   partner). For a Cable room the module first asks the gateway again with that ROM's fingerprint
   (`LIST scope 0`, the SHA-1 of its size and 64 slices, as the cable session compares): the room is
   listed for it only if it is the same dump; no answer, and the session's own check decides.
5. **Join** unloads the rooms module (the boot finds the partition as a menu Join does) and boots
   the game with the game list's own hand-over. The online module keeps the room, draws the loading
   screen's chip ("Joining MEWS · Mika") and the two covers, and at the end of the load
   (`rooms_arm`) the menu opens on the matchmaking screen, whose first frame answers `OL_MM_JOIN`:
   **today's Join, unchanged** (`ui_net_action`), so the LINKING screens, the session and every
   failure message are the in-game ones.
6. **In game** the chip says "Joining ABCD · host", then "Linked · host · 38 ms", and two toasts say
   what to do next ("Next: go upstairs in any Pokemon Center", "Next: talk to the Direct Corner
   attendant"; for other games "Next: open the game's link mode").
7. **If the join fails** (the room closed while the game booted, someone joined first, any other
   failure) a card over the game says so; Find a match opens the in-game room list for this game,
   Host it yourself makes a room, Circle keeps playing.
8. **Quit Game** relaunches the EBOOT (the process used the network: `docs/INPROC-RETURN.md`,
   refusal `wireless`); a marker written at the pick (`.rooms-return`) makes the relaunched game
   list open Open rooms again (Wi-Fi connects again: "Going online").

## 2. Where the code is

| part | where | when it is loaded |
|---|---|---|
| the list, its screens and cards, the ROM cache, the matcher, the Cable dump check, the no-Wi-Fi screens | `psp/rooms/` (`gbadhoc_rooms.prx`, 33 KB loaded) | only while the list is on screen |
| the picked room for the boot, the loading chip and covers, the card over the game, the chip's words, the "Next" toasts, the gateway functions the list uses | `psp/online/mm.c`, `main.c` (`gbadhoc_online.prx`, +4.2 KB, 55,504 B loaded) | from the list into the game, as the in-game Online screens |
| R, Going online, the module loader | `psp/rooms_psp.c` | EBOOT |
| the game list's hooks, the plates for the modules, the arm at the load's end, the way back | `psp/ui_psp.c` | EBOOT |
| a cover cache in RAM (12 covers up to 64 px) | `psp/ui_bake.inc.c` `ui_cover_ram` | EBOOT; its memory is the rooms module's (heap, freed at its close) |

**Why a second module.** The online module stays loaded from the list into the game, and the ME
and HOME modules start after it into the 1 MiB of partition the heap leaves. On a PSP-3000 with
Wi-Fi up its largest free block is 81,920 B (measured, `builds/sb-memgate-out`). The list's code
would make the online module half as big again; as a module of its own it is gone before the boot.

**ABI v10** (`psp/online/online_link.h`, `OL_VERSION 10`; Open rooms took 9 on its own branch, USB mode took 9 on its, and the two together are 10): `online_rooms_link` and `online_br_api` (the
rooms module), `online_mm_ext` (the online module's part for it, answered by `mm.panel(NULL)` so
the EBOOT's table keeps its v8 size), `online_gw` (the room list's socket and the pick),
`online_ui2.logo / cover_ram / toast_drop`, pictures 3 and 4 (the game list's and the loading
plate), `OL_MM_RESUME`, `crumb ""` (a card with no header). The EBOOT, the online module and the
rooms module ship together; a mismatch is refused.

**The wire is unchanged** (`PROTOCOL.md` v1 + A1-A5): `scope 1` lists all games with the asker's
build compared (`compat 2` = another version), `scope 0` with a fingerprint confirms a Cable room.

## 2a. Open rooms over USB (via PC)

When the Online page's Network is **USB (via PC)** (`online_wifi = 11`, `docs/USB-LINK.md`), R
opens the same list over the cable. Nothing in the rooms module talks to the network itself:
the list's socket is `online_gw` (`mm.c` `mm_gw_*`), and `mm.c` is built twice, into
`gbadhoc_online.prx` (Wi-Fi) and into `gbadhoc_usbnet.prx` with `ol_net.h` force-included, where
every `sceNetInet*` call is the USB build's table (`usbnet.c`). So the path is the same as a USB
session's: `rooms_run` asks `online_psp_mm_open(11, 0)`, which leaves the radio off
(`online_net_up`), loads the USB build (`online_prx_path`), whose `mm.open` brings the cable link
up (`usb_up`: `gbadhoc_usb.prx`, GBAdhoc Link's HELLO) and holds it while the list is open
(`g_mm_live`); `gbadhoc_rooms.prx` is then loaded over it and gets that module's `online_gw`.
The pick, the boot and the join keep the same module, so the game links over USB too.

* `online_br_in.usb` (v10) tells the rooms module, only for its words: the sheet says "USB link
  stays connected", a failed bring-up is "No USB link / The USB link did not connect" with the
  USB build's reason and "Plug in the cable and start GBAdhoc Link on the PC."
* USB is never chosen unasked: with no Network chosen, R takes the first saved Wi-Fi connection
  (`mgnet_pick`), and with none saved it shows "No Wi-Fi" as before. (The Online page's picker,
  `mgnet_pick_saved`, offers USB after the saved ones.)
* PPSSPP has no USB: choosing USB there fails at the bring-up, which is the screen above. The
  USB socket layer under it is the usblink host suite's (sockets over the fake cable and the real
  helper core); the room list over a real cable is a hardware check.

## 2b. Choosing the network, and switching

* **Settings > Wireless > Network** (also from the game list): the Online page's choice, the saved
  Wi-Fi connections then USB (via PC) (`SET_NETWORK`; its value is `net_cold.c ui_network_value`).
  Open rooms takes it.
* The no-network screens offer three choices: **Try again**, **Use Wi-Fi instead** (after a USB
  failure; the first saved connection) or **Use USB instead** (after a Wi-Fi failure, or with none
  saved), and **Back to games** (`OL_BR_SWITCH`, ABI v10).
* One transport per process (`docs/USB-LINK.md`): switching after the other one was tried
  relaunches the EBOOT straight back into Open rooms (`rooms_relaunch`: the Network choice saved,
  the `.rooms-return` marker, argv "gamelist").

## 2c. One bring-up per process, and the bring-up guard

* The PSP's net stack is brought up once per process (`docs/INPROC-RETURN.md`, "wireless"). Leaving
  Open rooms after it used the network (Back, Host, a failure card's Back) relaunches into the game
  list (`net_cold.c rooms_leave`); R in a process that has used the network relaunches straight back
  into Open rooms (`rooms_relaunch`). A second bring-up in one process hung on "Connecting"
  (rc.next2, PSP Go).
* "Going online" moves and O cancels between every rung of the Wi-Fi bring-up (`mgift_net.c
  STEP_POLL`), not only while the association is awaited; each poll is the heartbeat of the
  **bring-up guard** (the exit watchdog's thread, `net_cold.c`): 20 s with no heartbeat (a firmware
  call that never returns), or 2 s with none and O held, relaunches into Open rooms, whose card then
  says "Wi-Fi did not answer, GBAdhoc restarted". A slow association keeps polling, so it never
  fires (its own 30 s limit applies). Verified in PPSSPP with a test-only stall at each rung
  (`ROOMS_STALL_TEST`, never in a shipped build).

## 2d. Hosting from Open rooms (ABI v11)

Triangle (or the empty list's "Host a game") lists this PSP's games that link: a GB / GBC game by
Link Cable, a GBA game the link table knows (`link_games.h`: Link Cable, Wireless Adapter or
either). X opens the sheet: the game, its link type (LEFT / RIGHT when it has both; Link Cable
first), your save. Host boots the game exactly as a join does; the online module keeps the pick
with no room code (`online_gw.pick`), and the first menu frame after the boot is today's Host
(`OL_MM_HOST`, its link type in `code`: "C" / "A"), so the room is created and announced as
from the game's own Online screen, and other PSPs see it in Open rooms. The loading chip says
"Hosting a room"; in the game the chip is the plain online one ("Online ABCD  waiting"). The
EBOOT's part is one condition in `mm_act` (the link type), 40 B in the frontend tail's cold
section. The room is listed with the sheet's link type: the module announces the relay room's
mode (`mm_host_up`, `mm_wire.h mm_room_mode`), not the ident's, which is the Online page's
(rc.next4 listed an Adapter room picked on the sheet as Cable when the Online page said Cable,
and the other way round, so the joiner was sent to the other link type's room in the game).
PPSSPP: host from Open rooms on one instance, join that room from Open rooms on the other, the
link starts on both: Cable and Adapter from the sheet, each with the Online page's default the
same and the other.

## 3. Memory and layout

* **Boot heap unchanged**: PSP-1000 release 11,146,652 B, lab 10,499,484 B. No new boot reservation.
  The rooms module's catalogue (1,024 ROMs, 48 KiB of paths) and cover cache (98 KiB) are heap taken
  while the game list is up (no game is loaded) and freed when the list closes.
* **Outside the heap**: with Wi-Fi, the online module and the list's socket up before the boot, a
  PSP-3000 has 91,136 B free (60,416 B largest block) through the join and the whole session; the
  join itself needs nothing more (Lab probe `claude/sb-joinmem`, jobs jd28b6c, j09aa79, j4a7e37).
  The v9 online module loads into 86,528 B free on the 3000 (job jfb52c9).
* **No per-frame byte moves** (`docs/LAYOUT-PINNING.md`, "Cold code that moves nothing"): every
  function, syscall stub and cold-tail function the parent had is at its address in release and
  lab, except 21 game-list and loading functions inside `ui_psp.o`; frame parity holds.

## 4. Tests

* PPSSPP, two instances in network namespaces, a local relay and the lobby's gateway
  (`builds/server-browser-out/e2e`, `run_rooms.sh`): Adapter and Cable rooms made in game and joined
  from Open rooms (pick, boot, auto-join, link, the toasts, Quit Game); the mockup's rooms simulated
  by the dev lobby (`/dev/psp`: the list, the sheet, other, a game you do not have, another version,
  the room closed while booting); nobody hosting; no gateway.
* Lab: the in-game online join with the v9 module (cable and adapter far-ppsspp), single-player
  sanity on both consoles.

## 5. Limits

* "N in quick match" is not shown: the gateway counts quick-match tickets per link group, and the
  list asks with no game.
* PPSSPP cannot relaunch an EBOOT, so the way back to Open rooms after Quit Game is a hardware check.
* A Cable session keeps the link's own chip ("Linked · Online: ABCD · P2"); the host's name is in
  the toasts.
* The PRX's version text ("This PSP has 5.1.0") is read from `VERSION.txt` beside the EBOOT; without
  it the card says only that both PSPs need the same GBAdhoc.
