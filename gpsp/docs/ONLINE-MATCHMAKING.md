# Online matchmaking: the room list and quick match

Wireless > Online lets a player browse the rooms that are open now (made on PSPs or on the
website) and join one, or press Quick match and be paired with the next player whose game links
with theirs. Every room a PSP creates from the Online screen is announced, so other PSPs and the
website see it.

Matchmaking only ever produces a four-letter room code. The session itself is today's: a picked
room or a match runs the same Create / Join with a code as a code typed by hand. The relay, its
protocol (`RL_VER`), the link session (`ND_LINK_VER`, `ND_FEAT_MUST_MATCH`) and the build stamp
are not touched by any of it.

## 1. Where it lives

| piece | where | why there |
|---|---|---|
| wire codec (header-only) | `psp/online/mm_wire.h` | the PRX builds datagrams with it; `tools/test_mm_wire.c` tests the same code |
| protocol, list, quick match, announcement, **and the screens** | `psp/online/mm.c` (in `gbadhoc_online.prx`) | loaded only while the player is online; the EBOOT's bytes are boot heap |
| the Online screen's rows, `SCR_MM`, the Connecting step | `psp/ui_psp.c` | the menu itself |
| Wi-Fi + module for the screens, the cartridge's identity, the host's announce config | `psp/online_psp.c` | the EBOOT half of the module |

The module draws through the EBOOT's own overlay calls (`online_ui` in `online_link.h`:
`vid_rect`, `vid_text`, `vid_text_hd`, the widths, `vid_disc`, `vid_band_y` and, in harness
builds, `vid_seen_band` so a `ui_script` can read and pick rows). The EBOOT draws the page,
the header and the footer; the module draws the body and returns the action, the header's
title and the footer's keys.

`online_link.h` is version 7. The v6 tables (`online_host`, `online_cfg`, `online_api`) keep
their size; v7 adds `online_link.ui` and `online_link.mm` (`online_mm_api`), and the EBOOT's
matchmaking state (`online_mm_cfg`, the tables) is `.bss`. Reason: the frontend's `.data` ends 48 B
before instance B's `.data`, which the layout holds; a bigger `.data` object moved B's whole data
onto other D-cache sets. For the same reason the screen's new texts are `.data` arrays or literals
other objects already carry (merged), never new `.rodata`: `.rodata` growth before A's tables moves
`netpacket_iface` (layout.lock). `main_psp.o` and the fragments are unchanged, so `pace_frame` and
the frame loop do not move.

## 2. The player's path

* **Online screen.** Find a match / Create room (with a random code) / Join with code / Link type
  / Network. Nothing touches the network until a row is chosen.
* **Find a match.** The row says Connecting...; Wi-Fi and the module come up (blocking, O
  cancels, the power switch held as for the online bring-up), the cartridge's identity is hashed
  once, and the room list opens. Wi-Fi and the module then stay up while the player is in the
  Online screens: the Online screen shows "N rooms open" and a side panel (players around, hosting,
  in quick match). Leaving Online (O to Wireless), changing Network or Link type, or closing the
  menu takes them down again, unless a Create / Join was just asked for: that one reuses them.
* **Room list.** Rows of up to 6 per page (L/R pages): the game, host, purpose, region, link
  type, the room's waiting time and its code. X joins. A room of another GBAdhoc version says
  "Other version" and X explains instead of joining; a room whose game does not link says
  "Different game". Below a short last page, other games' rooms, greyed. △ quick match, □ refresh,
  O back. The list asks again every 15 s while it is on screen.
* **No rooms**: "No rooms open right now" with Quick match / Create a room.
* **Quick match**: "Looking for a partner", a timer, O cancels (CANCEL), △ back to the list. On
  a match, "Partner found" for ~¾ s, then Create (the first queued) or Join (the other).
* **A Create / Join from the list that fails** keeps Wi-Fi and the module, opens the menu on the
  list again, and a card says why: "Your partner left" when the relay had no such room any more,
  "The PSPs did not link" with the reason otherwise. A cancel returns to the list quietly.
* **No gateway** (an older server): after three tries 500 ms apart, "No room list on this server.
  Join with code still works"; □ tries again.

## 3. The wire (summary)

UDP to the relay's host, port relay + 2 (27422; `config.ini online_mm_port` overrides). Header 12 B:
`"GBMM"`, version 1, type, flags 0, a nonce every reply echoes. Integers little-endian, strings
fixed-size and NUL-padded. Every request is padded to 512 B; the gateway never answers with more.

| type | direction | body |
|---|---|---|
| 1 LIST | to gateway | ident (48 B), page, scope (0 links with my game, 1 all) |
| 2 ROOMS | from | page, pages, total, looking, n, then n rows of 48 B (code, game, host, region, mode, kind, wait, source, compat, seats) |
| 3 ANNOUNCE | to | ident, code, ticket (0, or the quick match's) |
| 4 WITHDRAW | to | code |
| 5 QUEUE | to | ident, ticket |
| 6 QSTATE | from | ticket, state (0 wait, 1 host, 2 join + code, 3 unknown), looking, code |
| 7 CANCEL | to | ticket |
| 8 ACK | from | status |

The ident: build stamp (16), game code (4), `rom_id` (4), link mode, kind (0), region `"--"`,
nickname (20, cut on a UTF-8 boundary; the PSP's system nickname, else `config.ini nick`).

`rom_id` is the first four bytes of the cartridge's SHA-1 as the GBA cable session compares it
(`fe_gblink.c`): for a cartridge over 256 KiB its size and 64 slices of 4 KiB spread over the file,
otherwise the whole file. The gateway lists a Cable room only to the identical `game` + `rom_id`.

`compat`: 1 links, 2 another GBAdhoc version, 3 same version but the game does not link, 0
unknown (website rooms). The client treats a reply it does not expect (an ACK to a LIST, rate
limiting) as no reply.

Client timers: a LIST is sent again after 500 ms, three times; QUEUE every 2 s while searching
(its first answer, like LIST's, within three tries); ANNOUNCE as soon as the host's room exists and
every 10 s while it waits, WITHDRAW when a partner is in the room or the room goes down. The
announcement rides on the session's once-a-second display tick inside the module (`ol_recv`):
nothing new runs in the EBOOT per frame, and nothing at all in single-player. The ANNOUNCE's
ident carries the room's link type as the relay made it (`mm_wire.h mm_room_mode`), the type every
joiner is put into, not the ident's: a host Open rooms booted chose its link type on the sheet,
and the ident's is the Online page's.

## 4. Tests

* `tools/test_mm_wire.c` (host suite `online_mm_wire`): every offset, the padding, the decoder's
  refusals (short, too many rows, a row that is no code, a join state without a code, another
  version), the nickname cut.
* PPSSPP, two instances, each in a network namespace of its own (two PSPs have two addresses;
  sharing one stack, both bind UDP 27500 and take each other's replies), a local `gbadhoc-relay`
  and the lobby's gateway following its log: list then join, and quick match, each ending in
  `gblink_start` on both. The screens through a harness `ui_script` (`see`, `pick`, `dump`).

## 5. Known limits

* No box art for other players' games: a tile in the game's colour with its initial.
* "Partner found" names the room, not the partner: QSTATE carries no nickname.
* "Another GBAdhoc version" cannot say which: rows carry no version.
* A link session that fails after the relay join (the partner leaves during the link's own
  setup) is reported by the session's existing messages, not the list's card.
* Find a match is offered for GB / GBC games too (game code = the title's first four
  characters); the website's catalogue maps GBA codes only.
