<p align="center">
  <picture>
    <source srcset="assets/gbadhoc-logo-3-dark@2x.png 2x, assets/gbadhoc-logo-3-dark.png 1x" media="(prefers-color-scheme: dark)">
    <source srcset="assets/gbadhoc-logo-3-light@2x.png 2x, assets/gbadhoc-logo-3-light.png 1x" media="(prefers-color-scheme: light)">
    <img src="assets/gbadhoc-logo-3-light.png" alt="GBAdhoc" width="440">
  </picture>
</p>

<h3 align="center">Game Boy Advance, Game Boy and Game Boy Color on your PSP,<br>with link play in the same room or across the internet.</h3>

<p align="center">
  <sub><b>Version 5.1.0</b> &nbsp;·&nbsp; PSP-1000, 2000/3000 and Go &nbsp;·&nbsp; no BIOS needed &nbsp;·&nbsp; GPL-2.0</sub>
</p>

<p align="center">
  <a href="https://github.com/ShoshinFauteux/GBAdhoc/releases/latest"><b>⬇&nbsp; Download 5.1.0</b></a>
  &nbsp;&nbsp;·&nbsp;&nbsp; <a href="#whats-new-in-510">What's new</a>
  &nbsp;&nbsp;·&nbsp;&nbsp; <a href="#install">Install</a>
  &nbsp;&nbsp;·&nbsp;&nbsp; <a href="#online-play-faq">Online FAQ</a>
  &nbsp;&nbsp;·&nbsp;&nbsp; <a href="#everything-it-does">Full feature list</a>
</p>

<p align="center">
  <img src="gpsp/docs/img/hero-510-poster.jpg" alt="The GBAdhoc 5.1.0 title card from the trailer: the rainbow wordmark and calligraphic 5.1.0 over a woodblock-print moon, clouds and dark sky" width="880">
  <br>
  <sub><b>GBAdhoc 5.1.0:</b> Open rooms, matchmaking, online over USB and a new look.</sub>
</p>

> [!IMPORTANT]
> - **Extract the release zip to the root of your Memory Stick** (not inside `PSP/`). Copying by hand? Copy all of these together: `EBOOT.PBP`, `gbadhoc_me.prx`, `gbadhoc_home.prx`, `gbadhoc_online.prx`, `gbadhoc_rooms.prx`, `gbadhoc_usb.prx`, `gbadhoc_usbnet.prx`, and the `ui/` and `woodblock/` folders.
> - **5.1.0 is recommended on both PSPs, and it still links with a friend on 5.0.0** (see [Playing together](#playing-together-local-ad-hoc)).
> - **The online features are an Online Beta.** Start with no extra `gba_bios.bin` in `PSP/GAME/GBAdhoc/` (the bundled BIOS is all you need, and a BIOS mismatch stops links from forming). Read the [Online play FAQ](#online-play-faq) before opening an issue.
> - **Folder layout:** ROMs in `roms/`, battery saves in `saves/`, save states in `states/`, optional art loose in `boxart/` and `hero/` (see [Install](#install)).

**GBAdhoc 5.1.0 helps you find someone to play with.** Press **R** on the game list to browse **Open rooms** and boot straight into a live match, or use **Find a match** and **Quick match** from inside any game. This release also adds **USB (via PC)** for online play over a USB cable and redraws every menu in a calm **woodblock-print style**.

<table>
<tr>
<td width="33%" valign="top">
<img src="gpsp/docs/img/open-rooms-510.png" alt="Open rooms server browser on PSP: On this PSP rooms listed at the top with Mika hosting Pokémon FireRed over Wireless Adapter and room code RYQC" width="100%">
<b>Open rooms</b> <kbd>NEW</kbd><br>
<sub>Press R on the game list. Pick a room and it boots and links by itself.</sub>
</td>
<td width="33%" valign="top">
<img src="gpsp/docs/img/find-a-match-510.png" alt="Find a match screen inside Pokémon Emerald showing five open rooms that link with Emerald and the Triangle Quick match shortcut" width="100%">
<b>Find a match &amp; Quick match</b> <kbd>NEW</kbd><br>
<sub>Browse rooms for your current game, or pair with the next compatible player.</sub>
</td>
<td width="33%" valign="top">
<img src="gpsp/docs/img/usb-network-510.png" alt="Settings Wireless menu with the Network row set to USB (via PC)" width="100%">
<b>USB (via PC)</b> <kbd>NEW</kbd><br>
<sub>Send online traffic over USB through the GBAdhoc XMB app on a Windows PC.</sub>
</td>
</tr>
</table>

---

## What's new in 5.1.0

### <kbd>NEW</kbd> Open rooms

<p align="center">
  <img src="gpsp/docs/img/open-rooms-510.gif" alt="Pressing R on the game list opens Open rooms, opens the Join Mika's room sheet with room code RYQC, shows the woodblock loading screen and links straight into Pokémon LeafGreen with a green Linked chip" width="640">
</p>

Press **R** on the game list to open a server browser listing every open room, with the ones your PSP can join sorted to the top (*On this PSP*, then *Other rooms*).

- **Pick, boot, link:** press ✕ to confirm your game, save and partner, then **Join**. The game boots and links automatically, with toasts telling you where to go next (*"Next: go upstairs in any Pokemon Center"*).
- **Host a game:** press △ to pick a game and link type and announce a room straight from the list.
- **Offline by default:** the game list stays offline until you press **R** (*Going online*); ○ goes back offline. The list refreshes every 15 seconds and shows Link Cable and Wireless Adapter rooms.

### <kbd>NEW</kbd> Find a match and Quick match

<p align="center">
  <img src="gpsp/docs/img/find-a-match-510.gif" alt="In-game menu opening Wireless then Online then Find a match listing five compatible Emerald rooms, starting Quick match, finding a partner and returning to Pokémon Emerald linked with a green chip" width="640">
</p>

Already in a game? Open ***Wireless → Online*** in the in-game menu.

- **Find a match** lists the rooms open for your game, with the host, the link type and how long they have waited; ✕ joins.
- **Quick match** (△) pairs you with the next player whose game links with yours.
- Every room created from the Online screen is listed, so others can find yours. *Create room* and *Join with code* work as before.

### <kbd>NEW</kbd> USB (via PC)

<table>
<tr>
<td width="48%"><img src="gpsp/docs/img/usb-network-510.png" alt="PSP Settings Wireless page with Network set to USB (via PC)" width="100%"></td>
<td width="52%"><img src="gpsp/docs/img/usb-xmb-app-510.png" alt="GBAdhoc XMB desktop app Online tab showing PSP connected via USB with the WinUSB driver installed" width="100%"></td>
</tr>
<tr>
<td><sub><b>1.</b> Pick <i>USB (via PC)</i> under <i>Settings → Wireless → Network</i>.</sub></td>
<td><sub><b>2.</b> Plug the PSP into a Windows PC running <b>GBAdhoc XMB</b>.</sub></td>
</tr>
</table>

Pick ***USB (via PC)*** under ***Settings → Wireless → Network*** (or the *Online* screen's *Network* row). The PSP's online traffic goes over its USB cable to [**GBAdhoc XMB 1.0.4**](https://github.com/ShoshinFauteux/GBAdhoc-XMB/releases) for Windows, which passes it on through the PC's connection.

- **PC side:** install GBAdhoc XMB with its installer, which also sets up the USB driver Windows needs.
- **No CFW plugin:** uses GBAdhoc's own modules (`gbadhoc_usb.prx`, `gbadhoc_usbnet.prx`), loaded only for a USB session.
- **Same online play:** Online play, Open rooms, Find a match and Quick match all work over USB, without the PSP's Wi-Fi.
- **Tested** on a PSP-1000, a PSP-3000 and a PSP Go. On our PSP-3000 it was also quicker than its own Wi-Fi: online in about 1 second instead of about 12, a ping to the server about 19 ms lower, and far fewer resent packets.

### <kbd>NEW</kbd> A new look

<p align="center">
  <img src="gpsp/docs/img/new-look-grid-510.png" alt="Four 5.1.0 woodblock UI screens: woodblock loading screen for Pokémon LeafGreen, Join Mika's room sheet with letter-tile code RYQC, Returning to game list paper slip, and Marquee browser with Golden Sun hero art" width="720">
</p>

Every menu is redrawn in a calm **woodblock-print style**: woodblock loading and Shelf backgrounds, serif titles, paper status slips, letter-tile room codes (`RYQC`), the time in the menus' header (12- or 24-hour as your PSP's System Settings say), and a session chip that says what is happening in plain words: *Joining*, *Waiting*, *Linked*, *Hosting*.

### <kbd>NEW</kbd> Also in 5.1.0

- **PSP-1000 code-cache fix now in a stable release** ([#42](https://github.com/ShoshinFauteux/GBAdhoc/issues/42)): games that fill the code cache no longer crawl (Pokémon MonoMyth Route 12 double battle on PSP-1000: intro 50 s → 5 s, battle 29 → 57 fps).
- **HOME always exits** to the XMB, within about 15 seconds, even if the PSP's network stops answering after an online session.
- **Wi-Fi or USB:** Open rooms switches between them for you (*Use Wi-Fi instead* / *Use USB instead*), and with no Wi-Fi saved it says *No Wi-Fi* and offers USB.
- **Fixed:** holding a shortcut such as SELECT+START no longer passes its buttons to the game (FireRed used to open its own START menu behind GBAdhoc's), with no added delay.

<details>
<summary><b>Rewind, cheats, save sharing and turbo</b>: how they work</summary>

- **Rewind (GBA, off during link):** turn on under *Settings → Features → Rewind*, then hold **△** to run the game backwards with sound. Permanent in-game saves are never undone; survives sleep; Short (1 MB), Medium (2 MB, ~40 s of Pokémon Emerald) or Long (4 MB, best on 64 MB PSPs).
- **Cheats:** one `.cht` file per game in `GBAdhoc/cheats/` (RetroArch format supported; CodeBreaker, raw `ADDRESS:VALUE`, and RAM-only GameShark/AR for GBA; GameShark for GB/GBC). Toggle from *Cheats* in game or RIGHT on the game list. [Ready-made 48-game cheat pack](https://github.com/ShoshinFauteux/GBAdhoc/releases/download/v4.1.0/GBAdhoc-4.1.0-cheats.zip). Paused during link play.
- **Share game data:** send battery saves or save states between two PSPs over ad hoc (*Settings → Wireless → Share game data* / *Join: scan for rooms*). Verified end to end, backs up replaced saves as `.sav.bak`, never sends ROMs.
- **Turbo buttons:** *Settings → Controls → Turbo buttons* — four independent slots (two for A, two for B), 10/15/30 Hz, Hold or Toggle. Off during link play.

</details>

<details>
<summary><b>Release history</b>: 5.0.0 and earlier</summary>

### 5.0.0
Online play over the internet (experimental: Link Cable, Wireless Adapter and Game Boy link via room codes); 3-frame (50 ms) ad hoc Link Cable and frame-by-frame Wireless Adapter; six-group Settings menu; two PSP buttons per game button, Quick load slot picker, "As displayed" screenshots, 1.5x/2x fast-forward, GBA LCD colour and live edge glow, GBC palettes for GB games, `saves/` and `states/` folders, XMB game launchers; up to 8 fps faster in heavy GBA games, +1.4 MB free memory on PSP-1000, and six game compatibility fixes (including Fire Emblem: The Morrow's Golden Country).

### 4.5.0
Pokémon MonoMyth compatibility (live timers, ARM7 prefetch, no hacks); far cheaper self-modifying GBA code (+26.7 % geomean over 4.1.0; Doom II ~18 → ~59 fps); input latency cut from ~67 ms to 18–39 ms; Wireless Adapter fixes; faster GB core; LCD/dot/scanline filters; XMB Photo screenshots; *Reset game*.

### 4.1.0
Safer battery saves, GB timer accuracy, RTC restored on rewind, malformed state rejection, ME/standby/USB fixes, wireless protocol version check, RAM-only GBA GameShark/AR cheats.

### 4.0.0
Rewind, per-game cheats, save/state sharing between two PSPs, turbo buttons, cheaper second GBA in link play, *Fast link*, audio fixes (Golden Sun: TLA, Castlevania: HoD, Iridion II), thumbstick as second d-pad.

### 3.5.0
GBA Link Cable and GB/GBC link cable (with cartridge sharing for GB), paused in-game menu, save-state thumbnails, ~1 s Quit to game list, full remapping with optional HOME menu, per-console display settings, dynarec optimisations.

### 3.0.0 / 2.x
GB/GBC on TGB Dual, Marquee and Shelf browsers with box/hero art, Mystery Gift from Android, Media Engine renderer with sleep/wake, translation gates for CFRU hacks, wall-clock RTC. Full notes on the [releases page](https://github.com/ShoshinFauteux/GBAdhoc/releases).

</details>

---

## Playing together (local ad hoc)

Two PSPs link directly over ad-hoc Wi-Fi with no router, internet or cable: **Link Cable** (GBA and GB/GBC; each PSP runs both games and only button presses cross the air; for GB/GBC only the host needs the cartridge) and **Wireless Adapter** (full AGB-015 emulation for Pokémon Emerald, FireRed and LeafGreen Union Room, Trade Center and link battles).

1. Turn the **WLAN switch ON** and put both PSPs on the **same fixed ad-hoc channel** (1, 6 or 11—never *Automatic*; set in *Wireless → Ad hoc channel*).
2. Open the game on both PSPs (same GBA ROM on both; host only for GB/GBC).
3. In-game menu → *Wireless*: **Host** on one PSP, **Join: scan for rooms** on the other.

**It links with 5.0.0.** 5.1.0 is recommended on both PSPs, but a friend still on 5.0.0 can link and trade with you: Link Cable ad hoc and online, Game Boy link ad hoc, and Wireless Adapter ad hoc and online were tested on real PSPs with each version hosting. Joining by room code works between the two versions. 4.5.0 and older don't link with 5.1.0.

<details>
<summary><b>How Link Cable works, demo video, and local link troubleshooting</b></summary>

<p align="center">
  <img src="gpsp/docs/img/link-diagram.png" alt="Your PSP runs your game on screen and an invisible copy of your friend's, joined by a perfect cable in memory; only the buttons cross the air." width="760">
</p>

<p align="center">
  <picture>
    <source srcset="gpsp/docs/img/link-demo.webp" type="image/webp">
    <img src="gpsp/docs/img/link-demo-poster.jpg" alt="Two PSPs trading Pokémon over the emulated Wireless Adapter, then fighting a link double battle" width="520">
  </picture>
  <br>
  <sub>Real PSP-1000 + PSP-3000 trading and battling over the emulated Wireless Adapter. <a href="gpsp/docs/video/link-demo.mp4">MP4</a></sub>
</p>

| The PSP says | What to do |
|---|---|
| *A game file did not check out: damaged or different.* | For GBA, both PSPs need the exact same ROM. For Game Boy, try again. |
| *The other PSP runs a different GBAdhoc version.* | Update both PSPs to 5.1.0 (5.0.0 also links with 5.1.0; 4.5.0 and older don't). |
| *Room N is full / not found* | Wait for a seat, or have the host open the room again and rescan. |
| *Room N is a Wireless Adapter room. This game links by cable.* | Switch link mode (*Settings → Wireless → Default host link*). |

</details>

---

## Online play

**Online Beta.** Link two PSPs across the internet over Link Cable, Wireless Adapter or Game Boy link. The corner chip shows ***Direct*** with the ping when both PSPs talk directly, or ***Via relay*** when the server passes traffic between them.

- **From the game list (Open rooms):** save a 2.4 GHz Wi-Fi connection in the XMB (or pick *USB (via PC)* under *Settings → Wireless → Network*), press **R**, and pick a room to boot and link—or press △ to host.
- **From inside a game:** turn on *Settings → Wireless → Online play*, open *Wireless → Online*, and use *Find a match*, *Quick match*, or *Create room* / *Join with code*.
- **Over USB (via PC):** start [GBAdhoc XMB](https://github.com/ShoshinFauteux/GBAdhoc-XMB/releases) on a Windows PC, plug in the USB cable, pick *USB (via PC)* under *Network*, and use Open rooms or Online as usual.

### Online play: FAQ

<details>
<summary><b>What do both players need?</b></summary>

- **GBAdhoc 5.1.0 on both PSPs** is recommended; a PSP on 5.0.0 still links (Open rooms, Find a match and Quick match are new in 5.1.0, so with 5.0.0 use *Create room* / *Join with code*).
- **Matching games:** exact same ROM for GBA Link Cable; any of Emerald/FireRed/LeafGreen for Wireless Adapter; host only for GB/GBC.
- **Clean BIOS setup:** remove any extra `gba_bios.bin` from `PSP/GAME/GBAdhoc/` so both PSPs use the bundled BIOS (or ensure both have the exact same file).
- **2.4 GHz Wi-Fi saved in the XMB** (tested with *Test Connection*), or ***USB (via PC)*** with GBAdhoc XMB on a Windows PC.

</details>

<details>
<summary><b>Why is a room greyed out, or in "Other rooms"?</b></summary>

- **In *Other rooms* (Open rooms):** no matching ROM in `roms/`, or for a Link Cable room, a different dump fingerprint than the host's.
- **Greyed out (*Other version*):** the room's host is on a GBAdhoc version the list can't join.
- **Greyed out (*Different game* in Find a match):** that room's game doesn't link with the game you have open.

</details>

<details>
<summary><b>Why does Open rooms ask to go online?</b></summary>

The game list stays offline by design and never starts Wi-Fi or USB on its own. Pressing **R** brings the network up once (*Going online*), and pressing ○ takes it back offline.

</details>

<details>
<summary><b>What do I need for USB (via PC)?</b></summary>

A Windows PC with [GBAdhoc XMB 1.0.4](https://github.com/ShoshinFauteux/GBAdhoc-XMB/releases), installed with its installer (which sets up the USB driver), and a USB cable. The PC passes the PSP's online traffic on through its own internet connection; the PSP's Wi-Fi stays off.

</details>

<details>
<summary><b>My PSP can't see or join my Wi-Fi / Can I use a phone hotspot?</b></summary>

- **2.4 GHz only:** turn on 2.4 GHz on your router or phone hotspot (*Maximize compatibility*).
- **WPA2-Personal only:** needs ARK-4's WPA2 plugin; WPA3 does not work. Check the connection in XMB *Test Connection* first.
- **Phone hotspots:** turn the phone's own Wi-Fi off so it shares mobile data, and expect *Via relay*. If a hotspot goes silent for 8 seconds during play, the session ends.

</details>

<details>
<summary><b>How much input delay is there, and which games work best?</b></summary>

- **Link Cable & GB link:** 6 frames (about 100 ms) online vs 3 frames (50 ms) over ad hoc (`gblink_delay` in `config.ini` can raise it on lossy links).
- **Wireless Adapter:** your own buttons are not delayed; the other PSP's data has 7 frames (~117 ms) to arrive.
- **Best games:** Pokémon (Emerald/FireRed/LeafGreen Trade Center, Union Room, battles; GB/GBC trades—~52 fps Cable and ~55–57 fps Adapter even on a hotspot) and turn-based games like Advance Wars. Racing and fighting games work too, though you will feel the delay.

</details>

<details>
<summary><b>Direct vs Via relay, same house, errors, privacy, and self-hosting</b></summary>

- **Getting *Direct*:** have the player on home Wi-Fi host and forward **UDP port 27500** to a fixed IP for the PSP.
- **Same house?** Use local ad hoc instead—no internet, half the delay.
- **Common messages:** *no such room* (wrong code or host left), *no room/answer* (check XMB *Test Connection* or server status), *One PSP lacks gba_bios.bin* (delete leftover `gba_bios.bin`).
- **Privacy:** the server stores nothing and requires no accounts, but PSP link traffic is unencrypted.
- **Self-hosting / PC hosting:** set `online_relay = host:port` in `config.ini` (server source in [`gpsp/tools/relay`](gpsp/tools/relay)), or host on Windows with [GBAdhoc XMB](https://github.com/ShoshinFauteux/GBAdhoc-XMB).
- **Bug reports:** include both PSP models, GBAdhoc version (under *SETTINGS*), connection type + chip readout, game/link mode, and the exact error message.

</details>

---

## Mystery Gift

Receive real Gen-3 Wonder Cards from an Android phone using [**Mystery Gift Station**](https://github.com/ShoshinFauteux/MysteryGiftStation): pick a gift on the phone, press **SELECT + DOWN** in game on the PSP, and open Mystery Gift on the game's title screen. Press **SELECT + DOWN** again to stop.

---

## Screenshots

<table>
<tr>
<td width="50%"><img src="gpsp/docs/img/shot-menu-overlay.png" alt="The 5.1.0 in-game menu over paused Pokémon Emerald"><br><sub><b>In-game menu</b>, over the paused game.</sub></td>
<td width="50%"><img src="gpsp/docs/img/shot-settings.png" alt="5.1.0 Settings: six groups on one page in the woodblock style, each with a summary of what's set"><br><sub><b>Settings</b>: six groups on one page, L/R to slide.</sub></td>
</tr>
<tr>
<td><img src="gpsp/docs/img/shot-linked-chip.png" alt="Pokémon Emerald overworld with the 5.1.0 green session chip reading Linked YDZX Direct 32 ms"><br><sub><b>Linked</b>: live session chip in game.</sub></td>
<td><img src="gpsp/docs/img/shot-marquee-art.png" alt="The 5.1.0 Marquee browser with Golden Sun hero art and woodblock header"><br><sub><b>Marquee</b>, with the game's hero art.</sub></td>
</tr>
</table>

---

## Install

1. Download `GBAdhoc-5.1.0.zip` from the [latest release](https://github.com/ShoshinFauteux/GBAdhoc/releases/latest).
2. **Extract to the root of your Memory Stick** (or PSP Go internal storage), where the `PSP` folder is—**not inside `PSP/`**. It lands in `PSP/GAME/GBAdhoc` and updates existing installs in place without touching your `roms/`, `saves/`, `states/`, `config.ini`, cheats or art.
3. Put `.gba`, `.gb` and `.gbc` files in `PSP/GAME/GBAdhoc/roms/` (up to two subfolder levels).
4. Launch from the XMB. **No BIOS needed.** Requires custom firmware (developed on **ARK-4**; tested on PSP-1000, 2000/3000 and Go).

**Copying by hand?** This version has more files than 5.0.0. Copy all of these together:

- `EBOOT.PBP`
- `gbadhoc_me.prx`, `gbadhoc_home.prx`, `gbadhoc_online.prx`
- `gbadhoc_rooms.prx` (new: Open rooms)
- `gbadhoc_usb.prx`, `gbadhoc_usbnet.prx` (new: USB (via PC))
- the `ui/` folder (new: the menus' pictures and fonts, with the fonts' SIL Open Font License)
- the `woodblock/` folder (new: the background pictures)

**Using *USB (via PC)*?** Install [GBAdhoc XMB 1.0.4](https://github.com/ShoshinFauteux/GBAdhoc-XMB/releases) on your Windows PC with its installer; it sets up the USB driver.

### Artwork

Optional **box art** (`boxart/`) and 480×272 **hero art** (`hero/`) go loose in their folders, matched **strictly by exact filename** (e.g. `roms/GBA/Game.gba` → `hero/Game.png`). Ready-made packs and matching tools live in [**GBAdhoc-heroart**](https://github.com/ShoshinFauteux/GBAdhoc-heroart).

---

## Everything it does

<details>
<summary><b>Full feature list, controls, Settings reference, and file locations</b></summary>

- **Consoles:** GBA (gpSP MIPS dynarec + translation gates for CFRU hacks + MonoMyth timer/prefetch accuracy), GB and GBC (TGB Dual, SGB/GBC palettes, RTC), bundled open-source GBA BIOS.
- **Multiplayer:** Local ad hoc + online Link Cable, GB/GBC link (single-cartridge), AGB-015 Wireless Adapter; **Open rooms** server browser (R on game list); **Find a match** & **Quick match**; **USB (via PC)** through GBAdhoc XMB on Windows; Mystery Gift (Android); save/state sharing; save auto-backup.
- **Performance:** Media Engine dual-CPU renderer, 1.5x/2x/3x/Unlimited/Unlimited Smooth fast-forward, low input latency, PSP-1000 code-cache fix (#42).
- **UI & Playing:** Woodblock UI in Marquee/Shelf (dark/light), six-group Settings, Rewind (GBA), per-game cheats, four turbo buttons, thumbstick remapping, up to two PSP buttons per game button, optional HOME menu, pixel-aligned filters (LCD grid, dot grid, scanlines, vintage LCD, GBA LCD colour, Ambient bars), 5 save-state slots with thumbnails, PNG/BMP screenshots, 222/333 MHz CPU clock, sleep/wake, direct XMB game launchers via [GBAdhoc XMB](https://github.com/ShoshinFauteux/GBAdhoc-XMB), HOME 15 s online exit guarantee.

**Default controls** (all remappable under *Settings → Controls → Button mapping*): **○** A · **×** B · **L/R** GBA L/R · **□** Fast-forward · **△** Rewind · **Select+L** Quick save · **Select+R** Quick load (slot picker) · **Select+Down** Mystery Gift · **L+R+Select** Screenshot · **Start+Select** (hold ¼ s) In-game menu / (1.5 s) Quit.

**Where files live (`PSP/GAME/GBAdhoc/`):** ROMs in `roms/`, saves in `saves/` (mirroring `roms/`, `.sav.bak` kept), states in `states/`, cheats in `cheats/`, screenshots in `PICTURE/GBAdhoc/` (or `Screenshots/`), settings in `config.ini`, optional `gba_bios.bin`, optional art loose in `boxart/` and `hero/`.

</details>

---

## Performance & known limitations

A real GBA runs at about 59.7 fps. 5.1.0 brings the #42 PSP-1000 code-cache fix to a stable release.

<details>
<summary><b>Benchmarks by game (GBA, GB/GBC, Link Cable)</b></summary>

Average frame rate in one saved scene per game on real hardware (4.5.0 → 5.0.0):

| GBA Game | 4.5.0 (1000) | 5.0.0 (1000) | 4.5.0 (3000) | 5.0.0 (3000) |
|---|--:|--:|--:|--:|
| Hot Wheels: Stunt Track Challenge | 49.4 | **58.1** | 49.4 | **57.6** |
| LEGO Drome Racers | 56.8 | **59.7** | 56.7 | **59.8** |
| Duke Nukem Advance | 57.6 | **59.7** | 57.9 | **59.7** |
| Ice Nine | 58.2 | **59.6** | 58.3 | **59.6** |
| Doom II | 59.0 | **59.6** | 59.5 | **59.7** |
| Pokémon MonoMyth: trainer battle | 58.6 | 58.9 | 59.2 | 59.2 |
| Pokémon Unbound: rival battle (high music) | 58.7 | **59.2** | 59.2 | 59.3 |
| Pokémon Emerald / FireRed / Fire Emblem / Advance Wars 2 / NFS / Mario Tennis | 59.6–59.9 | 59.6–59.9 | 59.6–59.9 | 59.6–59.9 |
| Top Gear Rally | 56.4 | 55.2 | 56.4 | 55.1 |

- **GB/GBC** (Kirby 1 & 2, Pokémon Red/Yellow/Crystal, Shantae, Super Mario Land, Zelda LA DX / Oracle of Ages): **59.8–59.9 fps** on both PSP-1000 and PSP-3000.
- **Link Cable (ad hoc, Mario Kart: Super Circuit):** PSP-1000 **59.3 fps**, PSP-3000 **59.2 fps** (3-frame / 50 ms delay).
- **Tips:** Pokémon Unbound on **medium music**, Heart & Soul on **mono**.

</details>

<details>
<summary><b>Known issues and rough edges in 5.1.0</b></summary>

- **Online play is an Online Beta** (~100 ms input delay on Link Cable; hotspots that go silent for 8 s end the session).
- **Quick match** has not yet been tested between two real PSPs.
- **Switching between Wi-Fi and *USB (via PC)*:** one network transport per run. *Open rooms* restarts cleanly when you switch; from inside a game, *Quit Game* first.
- **Mario Golf: Advance Tour** adapter lobby can stick if both players press at the exact same moment (leave and rejoin).
- **Below 58 fps:** Hot Wheels on PSP-3000, Top Gear Rally, Payback, and FIFA 07's 3-D replays.
- **Link Cable:** two players, same GBA cartridge (FireRed/LeafGreen cross-trade over Wireless Adapter).
- **Rewind:** GBA only, off during link play; use Short/Medium on PSP-1000.
- **Cheats:** RAM-only (cartridge-patching and encrypted CodeBreaker codes cannot be enabled).
- **Sleep:** waits a moment while booting/linking/returning; HOME-as-menu needs `gbadhoc_home.prx`.

</details>

---

## Architecture, building & docs

GBAdhoc offloads the entire GBA renderer to the PSP's **Media Engine** (second CPU), letting the main CPU emulate frame N+1 while the Media Engine renders frame N from dirty VRAM pages (~8 KB/frame typical).

<details>
<summary><b>Building from source &amp; technical documentation</b></summary>

Docker supplies the reproducible toolchain:

```bash
gpsp/tools/build.sh release      # player build -> gpsp/psp/EBOOT.PBP
gpsp/tools/build.sh diagnostic   # release plus instruments
```

- [`docs/OPEN-ROOMS.md`](gpsp/docs/OPEN-ROOMS.md) · [`docs/ONLINE-MATCHMAKING.md`](gpsp/docs/ONLINE-MATCHMAKING.md) · [`docs/USB-LINK.md`](gpsp/docs/USB-LINK.md) · [`docs/ONLINE-TUNNEL.md`](gpsp/docs/ONLINE-TUNNEL.md)
- [`docs/ARCHITECTURE.md`](gpsp/docs/ARCHITECTURE.md) · [`docs/GBA-LINK-MIRROR.md`](gpsp/docs/GBA-LINK-MIRROR.md) · [`docs/GB-LINK.md`](gpsp/docs/GB-LINK.md) · [`docs/XMB-LAUNCH.md`](gpsp/docs/XMB-LAUNCH.md)
- [`docs/UI-OVERLAY.md`](gpsp/docs/UI-OVERLAY.md) · [`docs/CONTROL-REMAP.md`](gpsp/docs/CONTROL-REMAP.md) · [`docs/DISPLAY-FEATURES.md`](gpsp/docs/DISPLAY-FEATURES.md) · [`docs/LOW-LATENCY.md`](gpsp/docs/LOW-LATENCY.md)
- [`docs/DECISIONS.md`](gpsp/docs/DECISIONS.md) · [`docs/TESTING.md`](gpsp/docs/TESTING.md) · [`docs/BUILD-PROFILES.md`](gpsp/docs/BUILD-PROFILES.md) · [`docs/RELEASE.md`](gpsp/docs/RELEASE.md) · [`AGENTS.md`](AGENTS.md)

</details>

---

## Credits

**Everything that makes wireless multiplayer possible was built by other people. We wrote a PSP shell and a radio transport around it.**

- **David Guillen Fandos (davidgfnet)** — modern gpSP core & AGB-015 GBA Wireless Adapter reverse-engineering/emulation ([write-up](https://www.davidgf.net/2024/01/13/gba-wireless-adapter/), [repo](https://github.com/davidgfnet/gpsp)).
- **Hii** (**TGB Dual**) and **Brunni** (**MasterBoy** PSP port, with LCK, ruka, RIN; SGB from GEST/VBA) — GB/GBC core.
- **mcidclan (m-c/d)** — Media Engine sleep/wake libraries ([custom-core](https://github.com/mcidclan/psp-media-engine-custom-core), [safe-task](https://github.com/mcidclan/psp-media-engine-safe-task), MIT).
- **ShoshinFauteux** — project lead, hardware testing across all three PSP models, sleep/wake direction.
- **Contributors & testers:** **Chandler Hardy** (Morrow's Golden Country, confirm quick load, sleep fixes), **KarnFu** (save states, PSP-1000 retesting, six game fixes, dual-button mapping), **MXPHunter**, **lipowskm**, **dragofintio**, **nunobfreire**, **Ledoeye**, **ingo3643**, **u/Far_Froyo_6317** (grid filters).
- **Upstream & community:** **libretro/gpsp** (Exophase, notaz), **libretro** (`retro_netpacket_callback`), **Rodrigo Alfonso (afska)** & **Corwin (kuiper.dev)** (Wireless Adapter protocol docs), **pret** (`pokeemerald`/`pokefirered`), **PSPSDK / pspdev**, **Inter** by Rasmus Andersson (SIL OFL).
- **Trailer & media:** [*Sony PSP*](https://sketchfab.com/3d-models/sony-psp-dca89d10ec304d0cab76837750df7761) by [Ilya Ostrovsky](https://sketchfab.com/strov) ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), re-lit with GBAdhoc footage); 5.1.0 music *"Feather"* by Nujabes (feat. Cise Starr & Akin from CYNE); 5.0.0 music *"San Francisco Knights"* by People Under The Stairs; 4.0.0 music *Voxel Revolution* by Kevin MacLeod (CC BY 4.0).

## License

GPL-2.0. See [`LICENSE`](LICENSE).
