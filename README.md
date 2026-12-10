<p align="center">
  <picture>
    <source srcset="assets/gbadhoc-logo-3-dark@2x.png 2x, assets/gbadhoc-logo-3-dark.png 1x" media="(prefers-color-scheme: dark)">
    <source srcset="assets/gbadhoc-logo-3-light@2x.png 2x, assets/gbadhoc-logo-3-light.png 1x" media="(prefers-color-scheme: light)">
    <img src="assets/gbadhoc-logo-3-light.png" alt="GBAdhoc" width="440">
  </picture>
</p>

<h3 align="center">Game Boy Advance, Game Boy and Game Boy Color on your PSP,<br>and two PSPs that play together like two consoles and a link cable, now across the internet too.</h3>

<p align="center">
  <sub><b>Version 5.0.2 beta 1</b> (stable: 5.0.0) &nbsp;·&nbsp; PSP-1000, 2000/3000 and Go &nbsp;·&nbsp; no BIOS needed &nbsp;·&nbsp; GPL-2.0</sub>
</p>

<p align="center">
  <a href="https://github.com/ShoshinFauteux/GBAdhoc/releases/latest"><b>⬇&nbsp; Download 5.0.0</b></a>
  &nbsp;&nbsp;·&nbsp;&nbsp; <a href="gpsp/docs/video/trailer-5.0.0.mp4"><b>▶&nbsp; Watch the trailer</b></a>
  &nbsp;&nbsp;·&nbsp;&nbsp; <a href="#whats-new-in-500">What's new</a>
  &nbsp;&nbsp;·&nbsp;&nbsp; <a href="#install">Install</a>
  &nbsp;&nbsp;·&nbsp;&nbsp; <a href="#online-play-faq">Online FAQ</a>
  &nbsp;&nbsp;·&nbsp;&nbsp; <a href="#everything-it-does">Full feature list</a>
</p>

<p align="center">
  <a href="gpsp/docs/video/trailer-5.0.0.mp4">
    <img src="gpsp/docs/img/hero-500-poster.jpg" alt="The GBAdhoc 5.0.0 title card from the trailer: the rainbow wordmark over a woodblock-print moon, clouds and violet hills" width="880">
  </a>
  <br>
  <sub><b>GBAdhoc 5.0.0:</b> online play, a new menu and a long list of fixes. Click for the full trailer.</sub>
</p>

> [!NOTE]
> **5.0.2 beta 1** brings a multiplayer game list: **R** on the game list opens
> [**Open rooms**](#open-rooms-find-a-match-and-usb-502-beta-1), every online room open right
> now; pick one and the game boots and joins it. In game, *Wireless → Online → Find a match*
> lists the rooms for your game, and *Quick match* pairs you with the next player. The PSP can
> also go online **over USB through a PC** (*Settings → Wireless → Network: USB (via PC)*, with
> GBAdhoc XMB for Windows). Plus woodblock-print backgrounds, a clock in the menus, and
> SELECT+START no longer reaching the game. All of the online part is experimental.
> It includes 5.0.1 beta 1's fix for games that fill the PSP-1000's code cache (GitHub #42).
> > **It links with 5.0.0:** Link Cable trades ad hoc and online, and Wireless Adapter trades ad hoc,
> were tested on real PSPs with each version hosting.

> [!IMPORTANT]
> **Online play is experimental.** Two PSPs can link over the internet, and Pokémon trades
> and battles work well, but it depends on both players' connections and some games feel the
> extra delay. **Please read the [Online play FAQ](#online-play-faq) before opening an issue
> about it.** It answers most questions: Wi-Fi bands, WPA2, phone hotspots, input delay and
> which games suit it best.
>
> **For a smooth start, put each file in its folder.** Everything lives in `PSP/GAME/GBAdhoc/`:
>
> | What | Where | Example |
> |---|---|---|
> | Your games | `roms/` (subfolders are fine) | `roms/Pokemon Emerald.gba`, `roms/GB/Tetris.gb` |
> | Battery saves | `saves/`, in the same sub-folder as the ROM | `saves/Pokemon Emerald.sav`, `saves/GB/Tetris.gb.sav` |
> | Save states (with their `.thumb` and `.shot`) | `states/`, in the same sub-folder as the ROM | `states/Pokemon Emerald.st0` … `.st4` |
> | A real GBA BIOS (optional) | the app folder itself, named `gba_bios.bin` | `PSP/GAME/GBAdhoc/gba_bios.bin` |
> | Box art and hero art (optional) | `boxart/` and `hero/`, loose, named exactly like the ROM | `hero/Pokemon Emerald.png` |
>
> - **Coming from 4.5.0 or older?** Saves and states used to sit next to the ROMs. GBAdhoc 5.0.0
>   moves them into `saves/` and `states/` for you the first time you open each game, checks each
>   copy, and never moves or deletes a ROM. **The next release will stop moving them,** so please
>   move any you haven't opened yet.
> - **A save seems to be missing?** Its game starts as if it had none, and nothing has been
>   deleted. Look for the `.sav` next to the ROM in `roms/` or in the wrong sub-folder of
>   `saves/`, and move it to the place in the table. The game finds it the next time you open it.
> - **Updating:** extract the zip to the **root** of your Memory Stick, where the `PSP` folder is,
>   **not inside** the `PSP` folder. It updates `PSP/GAME/GBAdhoc` in place, and your ROMs, saves,
>   states and settings stay. **Both PSPs need 5.0.0 to play together;** it also links with 5.0.0
>   beta 7 (update it for the best experience), but not with 4.5.0 or older.
> - **For online play, start clean: a fresh 5.0.0 install with no extra BIOS files.** GBAdhoc
>   bundles its own BIOS, so you don't need `gba_bios.bin`. Two PSPs only link when both have the
>   same setup, and a leftover `gba_bios.bin` on one PSP is the most common reason a link won't
>   form. If you updated over an older install, check `PSP/GAME/GBAdhoc/` and remove any
>   `gba_bios.bin` (or make sure both players have it). Game Boy and Game Boy Color games need no BIOS.
> - **Box art and hero art are matched by file name and nothing else.** A ROM in a sub-folder of
>   `roms/` still has its pictures loose in `boxart/` and `hero/`. The empty folders in the
>   download each carry a note on naming ([Artwork](#artwork)).

**GBAdhoc 5.0.0 takes link play online.** Two PSPs in different homes can now trade, battle
and race over the internet: one creates a room, the other types its four-letter code, and the
same Link Cable, Wireless Adapter and Game Boy link sessions that work over ad hoc start up
between them: trade Pokémon, race in Mario Kart: Super Circuit, fight it out in Advance Wars,
and more. It is experimental, and it depends on both players' connections.

There is a new **Settings** menu in six groups, and a long list of **quality-of-life** work:
two PSP buttons for one game button, a quick load that picks any slot, screenshots of the
screen as you see it, 1.5x and 2x fast-forward, new screen filters with GBA LCD colour and a
live edge glow, Game Boy Color colours for Game Boy games, and saves and states in their own
folders.

And it is **faster and more compatible**: the heaviest GBA games gain up to 8 fps, games
that wouldn't start or ran silent now play, and link play over ad hoc answers a frame sooner.

<br>

<table>
<tr>
<td width="33%" valign="top">
<img src="gpsp/docs/img/online-3-linking.png" alt="Linking online: the chip reads Online KART Direct 44 ms while both games share where they are" width="100%">
<b>Online play</b> <kbd>experimental</kbd><br>
<sub>A four-letter room code, then the same link sessions as ad hoc. Direct between the two PSPs when the routers allow it.</sub>
</td>
<td width="33%" valign="top">
<img src="gpsp/docs/img/two-buttons.gif" alt="Button mapping: SELECT adds a second PSP button to a game button, so L and Square both press GBA L" width="100%">
<b>Two PSP buttons, one game button</b><br>
<sub>Press SELECT on a row in <i>Button mapping</i>, then the second button.</sub>
</td>
<td width="33%" valign="top">
<img src="gpsp/docs/img/gba-lcd-colour.png" alt="Fire Emblem: The Sacred Stones with Colour set to Native, then to GBA LCD" width="100%">
<b>GBA LCD colour</b><br>
<sub>The softer colours of a real GBA screen, one setting away.</sub>
</td>
</tr>
</table>

---

## What's new in 5.0.0

Everything below is new since 4.5.0, the last stable release. Each item carries a
<kbd>NEW</kbd> mark so you can tell it from the features that were already there.

### <kbd>NEW</kbd> Online play (experimental)

<table>
<tr><td width="34%"><img src="gpsp/docs/img/online-1-setting.png" alt="Settings, Wireless: Online play On"></td><td width="33%"><img src="gpsp/docs/img/online-2-screen.png" alt="The Online screen: Network, Link type, Create room, Code KART, Join with code"></td><td width="33%"><img src="gpsp/docs/img/online-3-linking.png" alt="LINKING online, with the chip Online KART Direct 44 ms"></td></tr>
<tr><td><sub><b>1.</b> Turn on <i>Online play</i>.</sub></td><td><sub><b>2.</b> Create a room, or join with its code.</sub></td><td><sub><b>3.</b> Link, and play.</sub></td></tr>
</table>

Two PSPs can now link over the internet instead of ad hoc Wi-Fi. Turn on ***Settings →
Wireless → Online play***, then in game open ***Wireless → Online***. One player picks
*Create room* and gets a four-letter code (type one you agree on, or leave it on *random*); the
other enters it and picks *Join with code*. The LINKING screen runs on both PSPs and you are in.

- **The same link play as ad hoc:** Link Cable games, the Wireless Adapter (Pokémon Emerald,
  FireRed and LeafGreen's Union Room, Trade Center and link battles) and Game Boy and Game Boy
  Color link.
- **Direct whenever it can be.** The two PSPs meet through the GBAdhoc server, which tries to
  connect them to each other. When the routers in between won't allow that, it passes the link
  traffic along instead and keeps none of it. A chip shows which: *Direct* with the ping, or
  *Via relay*.
- **Built for real connections.** Online, the other player's buttons are used 6 frames after
  they are pressed (100 ms), and every packet carries the six before it, so a lost packet rarely
  stops the game. Wireless Adapter games give the other PSP's data 7 frames (117 ms) and carry
  spare copies too; your own buttons are never delayed. In Pokémon Emerald's Trade Center, a PSP
  on a phone hotspot linked with a PSP at home runs at about 52 fps by Link Cable and up to
  55-57 over the Wireless Adapter.
- **A short drop doesn't end the session.** While a link starts, the other PSP may go quiet for
  up to 30 seconds. During play, the game waits for it with *Waiting for the other player...*
  on screen, and the session ends only if it is gone for 8 seconds.
- **Game Boy link online needs the cartridge on one PSP only,** as over ad hoc. It is sent to
  the other PSP for the session, kept in memory, checked, and never written to its Memory
  Stick; it passes through the server without being stored.
- **Join a game hosted on a PC:** *Join with code* also takes the 8- or 11-character invite
  code from [GBAdhoc XMB](https://github.com/ShoshinFauteux/GBAdhoc-XMB) for Windows.
- **It costs nothing until you use it.** The online code is a separate module,
  `gbadhoc_online.prx`, loaded only when an online session starts.

Before you open an issue about online play, please read the [Online play FAQ](#online-play-faq).

### <kbd>NEW</kbd> Smoother link play over ad hoc

- **Link Cable answers a frame sooner.** The other player's buttons are used 3 frames after
  they are pressed instead of 4 (50 ms instead of 67), each packet also carries the two before
  it, and a button that arrives just in time is picked up the moment the game needs it. Mario
  Kart: Super Circuit, Advance Wars 2, Kirby: Nightmare in Dream Land and Pokémon Emerald's link
  battles pause less often, and frame rates are the same or a little higher.
- **The Wireless Adapter runs frame by frame.** Lag no longer builds up in long sessions, the
  57 fps cap on adapter sessions is gone, and Mario Tennis: Power Tour resends under 5 % of its
  packets where it used to resend 40-60 %. A player joining a group is no longer dropped when
  the leader takes a few seconds to accept.
- **Mario Tennis: Power Tour and Mario Golf: Advance Tour stay in step** over the Link Cable.
  They could fall out of step a minute or so into a session; all ten games we test over the
  cable now stay in step, whichever PSP hosts.
- **"Waiting for the other player..."** appears when a link session holds your game for the
  other PSP, instead of a silent frozen picture.
- ***Wireless → Ad hoc channel*** sets the PSP's own ad hoc channel (Automatic, 1, 6 or 11)
  without a trip to the XMB, and an empty room list names the channel you are on.
- **Fixed:** some Game Boy and Game Boy Color games, and small GBA games, could be refused for
  link even with the same file on both PSPs, and a Game Boy link could send the whole cartridge
  across when both PSPs already had it.
- **Both PSPs need 5.0.0.** It also links with 5.0.0 beta 7, but players on it should update to 5.0.0 for the
  best experience. It does not link with 4.5.0 or older. A PSP on a version it can't
  link with is turned away before any session starts, and both are told why.

### <kbd>NEW</kbd> A new Settings menu

<p align="center">
  <img src="gpsp/docs/img/shot-settings.png" alt="Settings: six groups on one page, each with a summary of what's set, over the selected game's art" width="480">
</p>

Settings opens on one page of six groups, **Display, System, Features, Captures, Controls and
Wireless**, each with a summary of what's set. ✕ opens a group, ○ goes back, and **L / R slide**
to the next group. Nothing scrolls. A greyed-out option can still be highlighted, and the line
above the button hints says why it can't be changed. *Wireless* holds
your Room, *Share game data*, *Join: scan for rooms*, the ad hoc channel and Fast link. Your
settings carry over; a few rows have new names (see [Settings](#everything-it-does)).

### <kbd>NEW</kbd> Quality of life

- **Two PSP buttons for one game button** ([#39](https://github.com/ShoshinFauteux/GBAdhoc/issues/39)).
  In *Button mapping*, press SELECT on a game button's row, then the second button: L and □ can
  both press GBA L. A PSP button still does one job, so a shortcut that used it gives it up,
  and the page tells you.
- **Quick load picks any slot.** Select + R asks first (PR [#32](https://github.com/ShoshinFauteux/GBAdhoc/pull/32)
  by Chandler Hardy), and while it asks, the d-pad moves the question to your other saved slots,
  each with its picture and time. The quick save can ask before it overwrites slot 1, too.
- **Screenshots "As displayed":** the whole screen as you see it, with your scale, filters,
  colours and ambient bars, without the menu or messages. *Game only* keeps the game's own picture.
- **1.5x and 2x fast-forward** ([#37](https://github.com/ShoshinFauteux/GBAdhoc/issues/37))
  for games where 3x is too fast, with a new picture on every screen refresh. 3x, Smooth and
  Unlimited show their pictures evenly too.
- **Screen filters in three rows,** *Smoothing*, *Screen effect* and *Colour*, that combine
  freely and line up with the game's own pixels at every scale. *Colour* adds **GBA LCD colour**,
  the softer colours of a real GBA screen (asked for by Ledoeye,
  [#40](https://github.com/ShoshinFauteux/GBAdhoc/issues/40)), and black & white.
- **Ambient bars: Game,** a live edge glow that takes its colours from the edges of the picture
  and follows the game smoothly.
- **Game Boy Color colours for Game Boy games** ([#34](https://github.com/ShoshinFauteux/GBAdhoc/issues/34)):
  *GBC (auto)* gives each Game Boy game the palette a Game Boy Color picks for it, and the 12
  button-combination palettes are there too.
- **Saves and states in their own folders,** `saves/` and `states/`, mirroring `roms/`
  ([#31](https://github.com/ShoshinFauteux/GBAdhoc/issues/31)). See the table at the top.
- **More of MXPHunter's requests** (#31): a Volume setting, the build you are running under
  *SETTINGS*, d-pad arrows in the hints, state and cheat marks and a position bar on the game
  list, a `Screenshots` folder, and a video preset that can really be set to none. On the
  *Save States* page ✕ saves, □ loads and △ deletes.
- **Launch a game straight from the XMB** ([#29](https://github.com/ShoshinFauteux/GBAdhoc/issues/29)):
  a game can have its own XMB entry that opens straight into it (see
  [below](#new-launch-a-game-straight-from-the-xmb-29)).
- ***Settings → System → CPU clock:*** 333 MHz, 222 MHz or your CFW's own, and **222 MHz plays
  smoothly** at normal speed.
- **Sleep:** sleeping after *Quit to game list* no longer powers the PSP off
  ([#28](https://github.com/ShoshinFauteux/GBAdhoc/issues/28)), the PSP Go's slider sleeps
  again during play, and sleeping while a game loads or a link connects waits for that step to
  finish.
- **The download has empty `boxart/` and `hero/` folders,** each with a note on how to name your
  pictures.

### <kbd>NEW</kbd> Faster, and more games work

The heaviest GBA scenes run faster, on the PSP-1000 and PSP-3000 alike. The code translator
looks up its translations through a faster cache, the second processor copies each picture
faster and is told exactly what changed mid-frame, and a game that sits waiting for its next
interrupt costs almost nothing. Average frame rate in one saved scene per game:

| Game | 4.5.0, PSP-3000 | 5.0.0, PSP-3000 | 4.5.0, PSP-1000 | 5.0.0, PSP-1000 |
|---|--:|--:|--:|--:|
| Hot Wheels: Stunt Track Challenge | 49.4 fps | **57.6** | 49.4 | **58.1** |
| LEGO Drome Racers | 56.7 | **59.8** | 56.8 | **59.7** |
| Duke Nukem Advance | 57.9 | **59.7** | 57.6 | **59.7** |
| Ice Nine | 58.3 | **59.6** | 58.2 | **59.6** |

<sub>A real GBA runs at about 59.7 fps. Every game we measure is in
[Performance by game](#performance-by-game).</sub>

**Games that work now.** Thanks to **KarnFu**'s reports and save states
([#9](https://github.com/ShoshinFauteux/GBAdhoc/issues/9)):

- **Polarium Advance** starts on the PSP-3000 and with the bundled BIOS. GBAdhoc now starts
  every game at the same point in the frame as a GBA does.
- **Rock 'N Roll Racing** shows its title screen and plays.
- **Top Gun: Combat Zones** opens its menus again.
- **Activision Anthology** no longer asks you to turn off another Game Boy Advance.
- With the bundled BIOS, **X-Men: Reign of Apocalypse** has sound and **Mortal Kombat: Deadly
  Alliance** no longer freezes on its logo.

And **Fire Emblem: The Morrow's Golden Country** boots and plays, without its stutter or its
combat freeze ([#10](https://github.com/ShoshinFauteux/GBAdhoc/issues/10); fixes by Chandler
Hardy, PRs [#26](https://github.com/ShoshinFauteux/GBAdhoc/pull/26),
[#27](https://github.com/ShoshinFauteux/GBAdhoc/pull/27) and
[#30](https://github.com/ShoshinFauteux/GBAdhoc/pull/30)).

**About 1.4 MB more free memory on the PSP-1000** than 4.5.0 (1,440 KB), from leaner sound
buffers and tables and a smaller second game for link play. It goes to keeping more of a large
cartridge in memory.

### <kbd>NEW</kbd> Fixes and smaller things

- **Settings are kept** however you leave a page: by HOME, by holding Start + Select, or by
  quitting from the wake screen.
- **HOME during *Quit to game list*** exits to the XMB instead of waiting on "Please wait".
- **If the second processor stops during sleep,** GBAdhoc says so on waking, writes your save
  and returns to the game list.
- **Network errors say what went wrong:** a failed wireless start no longer reports "WLAN switch
  is OFF" when the switch is on, and the PSP Go no longer misreads its WLAN switch for a moment
  after the network comes up.
- **Mystery Gift** (Select + Down) in a game that doesn't support it says so at once, and its
  messages stay on screen long enough to read. Its *Network* row lists every connection saved
  in the XMB by name.
- **The save backup made before every wireless session** can no longer replace a good
  `.sav.bak` with a short one when the Memory Stick is full.
- **A long binding no longer runs over its name** in *Button mapping*.

<details>
<summary><b>Rewind, cheats, sharing and turbo</b>: how they work</summary>

### Rewind

<p align="center">
  <picture>
    <source srcset="gpsp/docs/img/rewind.webp" type="image/webp">
    <img src="gpsp/docs/img/rewind-poster.jpg" alt="Three games each run backwards for a moment under a REWIND badge: a Mario Kart crash undone, a Street Fighter hit taken back, a Castlevania fall reversed" width="720">
  </picture>
  <br>
  <sub>Real gameplay from the 4.0.0 trailer. On the PSP, a ring and a timer take the place of the trailer's REWIND badge.</sub>
</p>

Hold a button and the game runs backwards, sound and all. Let go and you carry on from
that moment.

- **Hold △ to rewind, let go to play.** A ring on screen turns as you go back: the dot
  leaves the bottom and travels counter-clockwise, and when it is back where it started
  you have reached the oldest moment you can return to. Beside it, how far back you are
  and how much is left (`-0:06  0:04 left`).
- **Your saves are permanent.** Rewinding past an in-game save never undoes it. The save
  on your Memory Stick is the one the game last wrote, whatever you rewind over, and the
  rewind will not set you down in the middle of a save.
- **It survives the POWER switch.** Sleep in the middle of a rewind and the PSP wakes to
  the picture you were looking at.
- **It works with fast-forward,** so you can skim forward and step back.
- **Turn it on in *Settings → Features → Rewind*.** It is off by default and takes effect from the
  next game you start. *Rewind length* chooses how much history is kept: **Short**
  (1 MB), **Medium** (2 MB, the default) or **Long** (4 MB). How many seconds that is
  depends on the game: about 40 seconds of Pokémon Emerald at Medium, a few seconds of
  a busy 3D racer. Long is meant for the PSP-2000, 3000 and Go, which have the memory to
  spare.
- GBA games only for now. Rewind is off during link play. △ no longer cycles the video
  preset by default; bind that wherever you like in *Controls*.

### Cheats

<img src="gpsp/docs/img/cheats.gif" alt="The cheat list for Pokémon FireRed scrolling: usable codes with on/off chips, unsupported codes greyed out, two codes switched on" width="480" align="right">

Per-game cheat lists you switch on and off from the menu.

- **One text file per game** in `GBAdhoc/cheats/`, named like the ROM with `.cht`:
  a name on one line, its codes underneath. RetroArch `.cht` files are read as they are.
  `cheats/README.txt` in the download is a worked example.
- **Switch codes on and off** from *Cheats* in the in-game menu, or with RIGHT on a game
  in the list. Every cheat starts off, and your choices are remembered per game.
- **Game Boy Advance:** CodeBreaker codes, plain `ADDRESS:VALUE` writes, and a RAM-only
  subset of GameShark and Action Replay codes (see
  [supported cheat commands](gpsp/docs/CHEATS.md)).
  **Game Boy / Game Boy Color:** GameShark codes.
- **Kept small on purpose.** A cheat can only write to the game's working memory, so a
  bad code cannot damage a ROM or a save file. Codes that patch the cartridge are listed
  but cannot be switched on.
- **[A ready-made cheat pack](https://github.com/ShoshinFauteux/GBAdhoc/releases/download/v4.1.0/GBAdhoc-4.1.0-cheats.zip)**
  has 48 game lists and 1,618 entries. Extract it into `PSP/GAME/GBAdhoc/cheats` and
  match the filenames to your ROMs.
- Cheats are paused during link play and come back afterwards.

<br clear="right">

### Share game data between two PSPs

<p align="center">
  <img src="gpsp/docs/img/share.gif" alt="Two PSPs side by side: the red one sends a save state, the blue one receives it and opens Pokémon Emerald at the same spot" width="720">
</p>

Send a save file or a save state to a friend's PSP, or pull theirs onto yours.

- In ***Settings → Wireless***, ***Share game data*** on one PSP opens a room;
  the other joins it from *Join: scan for rooms* on the same screen. You see the games you both have, and for each one the other PSP's save
  states, with their pictures and times, and its save file.
- **Careful with your saves.** Every transfer is checked end to end. Replacing a save
  file asks first and keeps your old one beside it as `.sav.bak`. A file that is not
  what it claims to be is refused before anything is written.
- Save states need the same GBAdhoc version on both PSPs; save files do not.
- **Saves and states only.** ROMs are never sent.

### Turbo buttons

<img src="gpsp/docs/img/turbo.png" alt="The Turbo buttons page: Turbo A on Triangle at 30 a second in Toggle mode, Turbo B on Square" width="480" align="right">

***Settings → Controls → Turbo buttons.*** Four turbo actions, two for A and two for B.
Each has its own button, its own speed (10, 15 or 30 presses a second) and its own mode:
**Hold** fires while you hold it, **Toggle** starts on one press and stops on the next.
Nothing is bound until you bind it, and your normal A and B are untouched. Turbo is off
during link play.

<br clear="right">

</details>

<details>
<summary><b>Release history</b>: 4.5.0 and earlier</summary>

### 4.5.0

Pokémon MonoMyth compatible through general accuracy work (live timer counters, the ARM7
prefetch window), with no game-specific hacks; self-modifying GBA code made far cheaper, so
the average frame rate across 46 test scenes rose 26.7 % over 4.1.0 and Doom II went from
about 18 fps to about 59; input latency cut from about 67 ms to 18-39 ms in the GBA games measured;
Wireless Adapter fixes; a faster Game Boy core and faster Game Boy trades; LCD grid, dot grid
and scanline filters; screenshots as PNGs in the XMB's Photo column; and *Reset game*. See
[`docs/LOW-LATENCY.md`](gpsp/docs/LOW-LATENCY.md) for the latency work.

### 4.1.0

A reliability release: safer battery saves (a failed write keeps the previous save, and a
failed read refuses to boot), Game Boy timer accuracy, cartridge clocks restored by rewind,
malformed save states rejected, Media Engine, standby and USB fixes, a new wireless
protocol version that safely refuses older PSPs, and a RAM-only subset of GameShark and
Action Replay codes for GBA. See the
[4.1.0 release notes and validation scope](gpsp/docs/RELEASE-4.1.0.md).

### 4.0.0

Rewind, per-game cheats, save and save-state sharing between two PSPs, turbo buttons, a
much cheaper second game in GBA link sessions, *Fast link*, music fixes in Golden Sun: The
Lost Age, Castlevania: Harmony of Dissonance and Iridion II, steadier saving, Driver 2
Advance running smoothly, Need for Speed Underground 2 without flicker, and the thumbstick as
a second d-pad.

### 3.5.0

GBA link cable between two PSPs (each PSP runs both games; only the buttons cross the
air), the Game Boy and Game Boy Color link cable with cartridge sharing for the session,
the in-game menu over the paused game, save states with pictures and times, Quit to game
list in about a second, every button and shortcut remappable with HOME as an optional
menu button, per-console picture settings with integer 2x, sharp bilinear and Ambient
bars, reworked fast-forward presets, dynarec optimisations with a pinned instruction-cache
layout, and the fix for rare crashes on the PSP-2000, 3000 and Go.

### 3.0.0

Game Boy and Game Boy Color on the TGB Dual core, smooth and with sound on every
model, with the same browser, save states and shoulder chords as GBA. The console switch
(△ cycles GBA → GB → GBC), per-console skins, favourites, five save-state slots with the
state shelf, dynarec and Media Engine fixes, PSP-1000 ROM loading, link shedding and
link hold for the Wireless Adapter, startup-sized JIT caches and full ROM residency on
the 64 MB consoles.

### 2.1.0

The Pokémon sound mixer stopped costing a third of the frame (Heart & Soul's heaviest
battle went from 57 to 59.8 fps), and a hard freeze in compiled code was closed, backed
by 36 unattended hardware runs and 1440 save-state reloads without a lockup.

### 2.0.x

Mystery Gift from an Android phone, the three fast-forward presets, the Marquee and Shelf
browsers with box art and hero art, wake from sleep with the Media Engine live, the
translation gates that took Pokémon Unbound from 29 to 59.9 fps, and the wall clock for
the GBA RTC.

The full notes for each are on the
[releases page](https://github.com/ShoshinFauteux/GBAdhoc/releases).

</details>

---

## Playing together

Two PSPs, two ways to link them, over the PSP's own ad-hoc Wi-Fi: no router, no internet,
no cable. <kbd>NEW</kbd> Or across the internet: see [Online play](#online-play).

| Mode | For | What crosses the air |
|---|---|---|
| **Link Cable** | GBA link-cable games, and every GB/GBC link game | only the buttons each player presses |
| **Wireless Adapter** | Pokémon Emerald, FireRed and LeafGreen through the AGB-015 adapter | the adapter's radio traffic |

**The game picks the mode.** *Settings → Wireless → Default host link* shows what the game will use:
*Auto: Link Cable*, *Auto: Wireless Adapter*, or *Auto: ask* for the games that do both
(Pokémon Emerald, FireRed and LeafGreen, Mega Man Battle Network 5 and 6, Mario Tennis:
Power Tour), which ask *How will the other PSP connect?* when you host. You can override
it per game; the choice is kept in `roms/linkmode.txt`. Games that only link through the
adapter (Mario Golf: Advance Tour among them) stay on the adapter.

### Link Cable: how it works

<p align="center">
  <img src="gpsp/docs/img/link-diagram.png" alt="Your PSP runs your game on screen and an invisible copy of your friend's, joined by a perfect cable in memory; your friend's PSP does the same the other way round. Only the buttons cross the air." width="880">
</p>

A real link cable answers in microseconds; PSP WiFi answers in milliseconds. Sending the
cable over the air can't work, so GBAdhoc doesn't. **Each PSP runs both games**: yours,
the one you see and hear, plus an invisible copy of your friend's, and the two are
joined by a perfect cable in memory. The only thing that crosses the air is **which
buttons each player pressed**, one tiny message per frame (about 2.4 KB a second). Both
PSPs get the same buttons in the same order, so they compute exactly the same race,
battle or trade. No game needs special code for it: if it links by cable, it can link
this way.

Game Boy links work the same way, with one difference: **only one PSP needs the
cartridge.** If your friend doesn't have it, it is sent over for the session (*Receiving
… MB*), kept in memory, checked, and never written to their Memory Stick.

### Starting a link

1. Open the game on both PSPs (for Game Boy, only the host needs it).
2. **Host:** in-game menu → *Wireless* → *Host*. A toast says *Hosting Room 7 by Link
   Cable. Waiting for the other PSP.*; keep playing.
3. **Join:** in-game menu → *Wireless* → *Join: scan for rooms*, and pick the room. Or
   *Join room* to go straight to a room number.
4. The LINKING screen runs once on both PSPs, then you're in. The chip in the corner reads
   *Link Cable · Room 7 · P1* on the host and *P2* on the joiner.

Rooms are numbered 0 to 99; yours is the first row of the *Wireless* screen, changed with ← / → (Room 7 unless you
change it). In the scan list, a room you can't enter is dimmed, and ✕ on it says why (*Room 3 is
playing Mario Kart Super Circuit. Open it to join.*).

<table>
<tr><td width="34%"><img src="gpsp/docs/img/shot-hosting.png" alt="Hosting: the game keeps running with the toast and the waiting chip"></td><td width="33%"><img src="gpsp/docs/img/shot-join-scan.png" alt="The scan list: Room 7, Link Cable, Mario Kart Super Circuit"></td><td width="33%"><img src="gpsp/docs/img/shot-linking.png" alt="LINKING: Sharing where you are, both games carry on from where they are"></td></tr>
<tr><td><sub><b>Host</b>, and keep playing.</sub></td><td><sub><b>Join</b>: the rooms in range.</sub></td><td><sub><b>LINKING</b>, once, then play.</sub></td></tr>
</table>

<details>
<summary><b>If a link won't start</b></summary>

| The PSP says | What to do |
|---|---|
| *A game file did not check out: damaged or different.* | For a GBA game, both PSPs need the same ROM. For Game Boy, try again. |
| *The other PSP runs a different GBAdhoc version.* | Update both PSPs to the same release. |
| *Room 7 is full: 2 players.* | Wait for a seat, or host your own room. |
| *Room 7 not found - is the host still there?* | Have them host again, then rescan. |
| *Nobody joined Room 7.* (Game Boy) | Host again when the other PSP is ready. |
| *The link could not start: not enough memory.* | Quit to the game list, open the game, try again. |
| *Room 7 is a Wireless Adapter room. This game links by cable.* | The host picked the adapter; host or join by cable instead. |

</details>

### Wireless Adapter

The AGB-015 Wireless Adapter is emulated in full (that work is
[davidgfnet's](#credits-this-project-stands-on-other-peoples-work)); GBAdhoc carries its
radio traffic over the PSP's ad-hoc WiFi with a reliable transport of its own. Union Room
trades, link battles (singles and doubles), the Trade Center and Mystery Gift, between
any of Emerald, FireRed and LeafGreen. <kbd>NEW</kbd> The adapter's traffic is
scheduled frame by frame, so lag no longer builds up, and a session runs as fast as the
slower PSP allows (4.5.0 capped it at 57 fps). At each battle menu the
games themselves pause for about a second while both consoles sync, exactly as they do
through the real adapter.

<p align="center">
  <picture>
    <source srcset="gpsp/docs/img/link-demo.webp" type="image/webp">
    <img src="gpsp/docs/img/link-demo-poster.jpg" alt="Two PSPs trading Pokémon over the emulated Wireless Adapter, then fighting a link double battle, both at 59.9 fps" width="560">
  </picture>
  <br>
  <sub><b>Real hardware, no cables:</b> a PSP-1000 and a PSP-3000 trade over the emulated Wireless Adapter, then fight a link double battle. <a href="gpsp/docs/video/link-demo.mp4">MP4</a></sub>
</p>

### ⚠ Read this before you link two PSPs

**1. The physical WLAN switch must be ON.** It is in a different place on every model,
and the PSP Go has no switch at all, it is a setting. If it is off you get a message that
says so.

**2. Both consoles must be on the SAME FIXED ad-hoc channel, not "Automatic".**
GBAdhoc uses the channel the XMB sets under `Settings → Network Settings → Ad Hoc Mode`;
the in-game menu's *Wireless → Ad hoc channel* changes that same setting.
Pick **1**, **6** or **11** and set the same one on both consoles, and pick one that is
*away from your router*. "Automatic" lets the two consoles choose different channels,
and two radios on different channels cannot hear each other no matter how correct
everything else is.

**3. Start the session from the in-game menu**, *Wireless*, on both PSPs. Save states are
locked while a session is live, because a mid-session load would desync both games.

**4. Both PSPs need GBAdhoc 5.0.0.** In a Link Cable session each PSP runs both players'
games, so the two PSPs must run the same emulator. It also links with 5.0.0 beta 7, but players on it should update to 5.0.0 for the
best experience. It does not link with 4.5.0 or older. A PSP on a version it
can't link with is turned away before the session starts, and both are told why.

---

## Online play

<kbd>NEW</kbd> **Experimental.** Two PSPs on different networks link over the internet: the
same Link Cable, Wireless Adapter and Game Boy link sessions as ad hoc, with a friend anywhere.

1. **On both PSPs:** save a Wi-Fi connection in the XMB (*Settings → Network Settings →
   Infrastructure Mode*) and check it with *Test Connection*. Then turn on ***Settings →
   Wireless → Online play*** in GBAdhoc.
2. **Both players open the game,** then the in-game menu → ***Wireless → Online***. *Network*
   can stay on *Automatic*, or pick one of your saved connections by name.
3. **The host** picks ***Create room***. Leave *Code* on *random*, or type a four-letter code you
   both agree on, and tell it to your friend. The room waits for them.
4. **The other player** types the same *Code* and picks ***Join with code***.
5. The LINKING screen runs on both PSPs, then you play. In Pokémon, walk into the Pokémon
   Center's Cable Club or Union Room as usual.

The chip in the corner shows the connection: ***Direct*** with the ping when the two PSPs talk
to each other, or ***Via relay*** when the GBAdhoc server passes the link traffic between them.

### Open rooms, Find a match and USB (5.0.2 beta 1)

<kbd>NEW</kbd> **Experimental, in the 5.0.2 beta 1 pre-release.**

- **Open rooms:** **R** on the game list shows every online room open right now, the ones you
  can join first (*On this PSP*). Pick one: the game boots and joins the room by itself, and a
  toast says what to do next in the game. △ hosts instead: pick one of your games (and its link
  type, for a game that has both), and it boots with its room listed for everyone. Wi-Fi comes
  up only when you open the list; ○ goes back offline.
- **Find a match:** in game, ***Wireless → Online → Find a match*** lists the rooms open for your
  game; ✕ joins one. ***Quick match*** (△) pairs you with the next player whose game links with
  yours. *Create room* and *Join with code* work as before.
- **USB (via PC):** ***Settings → Wireless → Network → USB (via PC)*** sends the PSP's online
  traffic over its USB cable to [GBAdhoc XMB](https://github.com/ShoshinFauteux/GBAdhoc-XMB)
  1.0.4 for Windows, which passes it on through the PC's connection. Its installer sets up the
  USB driver Windows needs. Tested on a PSP Go so far.
- After an online session, *Quit Game* restarts GBAdhoc: the PSP's network starts once per run,
  and Wi-Fi and USB never share a run.

### Online play: FAQ

<details open>
<summary><b>What do both players need?</b></summary>

- **GBAdhoc 5.0.0 on both PSPs** (see [Install](#install)). 5.0.0 also links with 5.0.0 beta 7,
  but update it for the best experience; it does not link with 4.5.0 or older.
- **Their own copy of the game.** For a GBA game it must be the same ROM on both PSPs. For a
  Game Boy or Game Boy Color game only the host needs it.
- **The same BIOS setup, and the simplest one is none.** The smoothest start is a fresh 5.0.0
  install with **no `gba_bios.bin` on either PSP** (the bundled BIOS is all you need). If one PSP
  has `gba_bios.bin` and the other doesn't, the two would fall out of step within seconds, so the
  link is refused (*One PSP lacks gba_bios.bin.*). Delete it, or both players add it.
- **A 2.4 GHz Wi-Fi connection saved in the XMB** (next question).

</details>

<details open>
<summary><b>My PSP can't see or join my Wi-Fi.</b></summary>

- **The PSP only sees 2.4 GHz networks.** Many routers and phones use 5 GHz by default, or one
  name for both bands. Turn on the 2.4 GHz band; giving it its own name makes it easy to pick.
- **WPA2 needs ARK-4's WPA2 plugin.** The PSP's own firmware stops at WPA. WPA3 networks don't
  work at all: use **WPA2-Personal**.
- **The WLAN switch must be on** (on the PSP Go it is a setting).
- Test the connection in the XMB first. If *Test Connection* fails there, GBAdhoc can't connect
  either.

</details>

<details open>
<summary><b>Can I use my phone's hotspot?</b></summary>

Yes, and that is how online play is often tested.

- **Set the hotspot to 2.4 GHz** (on many phones the option is called *Maximize compatibility*
  or a band setting) and **WPA2-Personal**, then save it in the XMB like any Wi-Fi.
- **Turn the phone's own Wi-Fi off,** so the hotspot shares mobile data. A phone that shares a
  Wi-Fi network it is itself connected to can fail to pass the link through.
- **Expect the relay.** Phone networks put many users behind one shared address, which rarely
  allows a direct connection.
- **Hotspots can go quiet for a few seconds** now and then. The game waits for the other player
  meanwhile; if the silence lasts 8 seconds during play, the session ends.

</details>

<details open>
<summary><b>How much input delay is there?</b></summary>

- **Link Cable and Game Boy link:** online, every player's buttons are used 6 frames after they
  are pressed, about 100 ms (over ad hoc: 3 frames, 50 ms). Both players feel the same delay;
  that is how both PSPs stay in step.
- **Wireless Adapter games:** your own buttons are not delayed. The other PSP's adapter data
  gets 7 frames (about 117 ms) to arrive.
- **On a very lossy connection,** the host can raise the delay with `gblink_delay` in
  `config.ini` (in frames, 1 to 30; 8 = about 134 ms). It applies to every Link Cable and Game
  Boy session, ad hoc too, so remove the line afterwards.

</details>

<details open>
<summary><b>Which games work online?</b></summary>

- **Pokémon:** Emerald, FireRed and LeafGreen's Trade Center, Union Room and link battles, and
  the Game Boy and Game Boy Color trades. In Pokémon Emerald's Trade Center, a PSP on a phone
  hotspot linked with a PSP at home runs at about 52 fps by Link Cable and up to 55-57 over the
  Wireless Adapter.
- **Mario Kart: Super Circuit:** race a friend anywhere. You will feel the input delay, and over
  a phone hotspot expect about 50 fps with short pauses now and then.
- **Advance Wars:** turn-based games hide the delay well.
- **And more:** online play uses the same link sessions as ad hoc, so games that link over ad
  hoc link online too. Fast action games feel the delay most.

</details>

<details open>
<summary><b>Direct or Via relay: does it matter, and can I get Direct?</b></summary>

The game plays the same either way; *Direct* answers sooner. Home Wi-Fi on both sides often
connects directly. **For the best chance, the player on home Wi-Fi hosts.** On that router,
forward **UDP port 27500** to the hosting PSP, and give the PSP a fixed address in the router
so the forward keeps working.

</details>

<details open>
<summary><b>We're in the same house. Should we use online?</b></summary>

No: use ad hoc (*Wireless → Host* and *Join: scan for rooms*, see
[Playing together](#playing-together)). It needs no internet, it has half the input delay, and
two PSPs on the same home network often can't reach each other directly online.

</details>

<details open>
<summary><b>The game froze with "Waiting for the other player..."</b></summary>

The other PSP's data is late, and your game waits for it so both stay in step. It carries on by
itself as soon as the data arrives. If the other PSP is silent for 8 seconds during play, the
session ends.

</details>

<details open>
<summary><b>It won't connect. What do the messages mean?</b></summary>

| The PSP says | What it means, and what to try |
|---|---|
| *no such room* | The code is wrong, or the host's room is gone. Check the code; the host creates the room again. |
| *no room/answer*, *no answer* | Nothing came back from the server. Check the connection with the XMB's *Test Connection*; on a hotspot, check it has mobile data. If it still fails, the server may be down: try again later. |
| *the host did not answer* | (invite code) You reached the address in the code, but not the host. The host starts hosting again and sends a new code. |
| *The other PSP runs a different GBAdhoc version.* | Both players update to 5.0.0. |
| *One PSP lacks gba_bios.bin.* | One PSP has a real BIOS and the other doesn't. Easiest fix: delete `gba_bios.bin` from `PSP/GAME/GBAdhoc/` (or both players add it). |

A message may carry a code and some network detail after it. Copy all of it into a bug report.

</details>

<details open>
<summary><b>What passes through the server? Is it private?</b></summary>

The server introduces the two PSPs and, when they can't connect directly, passes the link
traffic between them: button presses, the games' link data, and what the PSPs exchange when a
link starts (the game's state, and for Game Boy a missing cartridge). It stores none of it, and
there are no accounts. The PSP can't encrypt this traffic, so don't treat a session as private.

</details>

<details open>
<summary><b>Can I host the server myself, or play with someone hosting on a PC?</b></summary>

- **On a PC:** [GBAdhoc XMB](https://github.com/ShoshinFauteux/GBAdhoc-XMB) for Windows (0.2.0-beta.1 or
  later) can host an online room and gives an 8- or 11-character invite code, which *Join with code*
  accepts.
- **Your own server:** `online_relay = host:port` in `config.ini` points GBAdhoc at it. The
  server's source is in [`gpsp/tools/relay`](gpsp/tools/relay).

</details>

<details open>
<summary><b>Before you open an issue about online play</b></summary>

Please check the answers above first. If it is still broken, open an issue with:

- both PSP models and both GBAdhoc versions (shown under the *SETTINGS* title);
- how each PSP was connected (home Wi-Fi, phone hotspot) and, if you saw it, the chip's
  *Direct* or *Via relay* and ping;
- the game, the link type (Link Cable, Wireless Adapter, Game Boy) and what you were doing;
- the exact message on screen, including any code after it.

</details>

---

## Mystery Gift

Gen-3 Mystery Gift works, from an Android phone. The phone stands in for Nintendo's
distribution station, and the game receives a real Wonder Card through its own Mystery
Gift menu; nothing is written into your save by the emulator.

**Get the app:** [**Mystery Gift Station**](https://github.com/ShoshinFauteux/MysteryGiftStation)

1. Open Mystery Gift Station on the phone and pick a gift. The app starts its own
   Wi-Fi Direct access point named **`Mystery Gift`**.
2. On the PSP, in-game, press **SELECT + DOWN**. GBAdhoc joins that access point and
   starts listening; it creates the connection profile itself, so there is nothing to set
   up in the PSP's network settings.
3. In the game, go to **Mystery Gift** on the title screen and receive the card as you
   normally would.

**SELECT + DOWN** again stops it (remappable under *Controls*). Mystery Gift and a link
session cannot run at the same time; the emulator will tell you to stop one before
starting the other. Full protocol notes, the gift list and troubleshooting live in the
app's repository.

---

## Screenshots

The menus in the dark theme. The 3.0.0 screens (both browsers, every console skin,
favourites, the state shelf) are unchanged and still apply.

<table>
<tr>
<td width="50%"><img src="gpsp/docs/img/shot-menu-overlay.png" alt="The in-game menu over the paused game"><br><sub><b>The in-game menu</b>, over the paused game.</sub></td>
<td width="50%"><img src="gpsp/docs/img/shot-save-states.png" alt="The Save States page"><br><sub><b>Save States.</b> Five slots, a picture and a time each.</sub></td>
</tr>
<tr>
<td><img src="gpsp/docs/img/shot-controls-two.png" alt="The Controls page: GBA L on L and Square, GBA R on R and Triangle"><br><sub><b>Controls.</b> Game buttons, shortcuts and turbo buttons; <kbd>NEW</kbd> up to two PSP buttons per game button.</sub></td>
<td><img src="gpsp/docs/img/shot-settings.png" alt="Settings: six groups, each with a summary, over the selected game's art"><br><sub><b>Settings</b>, over the selected game's art: six groups on one page, each with a summary of what's set.</sub></td>
</tr>
<tr>
<td><img src="gpsp/docs/img/shot-loading-minish.png" alt="The loading screen over The Minish Cap's art"><br><sub><b>Loading</b>, over the game's own art.</sub></td>
<td><img src="gpsp/docs/img/shot-returning.png" alt="Returning to game list"><br><sub><b>Quit to game list.</b> The game fades into the library, no relaunch.</sub></td>
</tr>
<tr>
<td><img src="gpsp/docs/img/shot-linked-chip.png" alt="In game, linked as P2"><br><sub><b>Linked.</b> The chip says which room and which player.</sub></td>
<td><img src="gpsp/docs/img/shot-marquee-art.png" alt="The Marquee browser with Mario Kart: Super Circuit's hero art"><br><sub><b>Marquee</b>, with the game's hero art.</sub></td>
</tr>
</table>

---

## Everything it does

<details open>
<summary><b>The full feature list</b></summary>

**Consoles**
- Game Boy Advance on the gpSP core with its MIPS dynarec and the translation gates that
  make CFRU hacks (Pokémon Unbound, Heart & Soul) playable at about 59 fps.
- Pokémon MonoMyth compatibility, through live timer counters and the ARM7 prefetch window,
  with no game-specific hacks.
- Game Boy and Game Boy Color on TGB Dual, at about 59.8 fps with sound, with Super Game Boy
  palettes, a GB palette setting and a cartridge real-time clock.
  GBC colour correction modelled on the real screen.
- No BIOS needed: an open-source replacement is bundled. Drop a real `gba_bios.bin` in
  the app folder if you prefer.

**Playing together**
- GBA link cable between two PSPs (Link Cable mode).
- GB/GBC link cable between two PSPs; only one needs the cartridge.
- AGB-015 Wireless Adapter emulation over PSP ad-hoc: Union Room, Trade Center, link
  battles, Mystery Gift; <kbd>NEW</kbd> scheduled frame by frame, with no fps cap.
- <kbd>NEW</kbd> Online play over the internet (experimental): Link Cable, Wireless Adapter and
  Game Boy link, direct between the PSPs when the routers allow it, through the relay when not.
- <kbd>NEW</kbd> Link Cable over ad hoc with 3 frames of input delay (50 ms), spare copies of every
  input, and *Waiting for the other player...* when a session holds your game.
- Mystery Gift from an Android phone (Mystery Gift Station).
- Fast link, an option for games that run slowly when linked.
- Share game data: send save files and save states between two PSPs.
- Save auto-backup before every session; save states locked while linked.

**Performance**
- The renderer runs on the PSP's Media Engine, so both processors work on every frame.
- Five fast-forward presets: <kbd>NEW</kbd> **1.5x** and <kbd>NEW</kbd> **2x** (a gentle
  speed-up, with a new picture on every screen refresh), **3x** (the default),
  **Unlimited** (flat out, drawing fewer frames) and **Unlimited Smooth** (flat out, up
  to 60 drawn). Hold or toggle.
- Dynarec optimisations and a pinned instruction-cache layout.
- Much faster self-modifying GBA code: exact retirement, translation reuse and in-place
  immediate patching.
- <kbd>NEW</kbd> A faster translation cache, cheaper idle stretches and a faster picture copy on
  the second processor: up to 8 fps more in the heaviest GBA scenes.
- Lower input latency, and a fresher button read just before each frame.
- A faster Game Boy core, and faster Game Boy link sessions.
- <kbd>NEW</kbd> About 1.4 MB more free memory on the PSP-1000 than 4.5.0.

**The browser**
- Two shells, **Marquee** and **Shelf**, each in **dark** or **light**.
- One list per console, △ to switch with the flare, per-console skins.
- Favourites with □ and SELECT, stored in `roms/favourites.txt`.
- Box art and hero art matched by filename.
- Settings over the selected game's art; a loading screen with the art.
- <kbd>NEW</kbd> Settings in six groups on one page, L / R to slide between them; **R** on the
  game list opens *Wireless*.

**Playing**
- Rewind for GBA games: hold a button to run the game backwards.
- Per-game cheats: CodeBreaker and raw codes for GBA, GameShark for GB/GBC.
- Turbo buttons: four, each with its own button, speed and hold/toggle mode.
- The thumbstick as a second d-pad, or bound per direction.
- The in-game menu over the paused game.
- Reset game, from the in-game menu.
- Remap every button and shortcut, with <kbd>NEW</kbd> up to two PSP buttons per game button;
  HOME as the menu button if you want it.
- Per-console picture: scale (1x, fit, stretch, integer 2x), <kbd>NEW</kbd> smoothing
  (nearest, bilinear, sharp bilinear), a screen effect lined up with the game's pixels
  (LCD grid, dot grid, scanlines, vintage LCD; RGB stripes for GB/GBC at Stretch) and, for
  GBA, colour (native, GBA LCD colour, black & white); Ambient bars (art, or <kbd>NEW</kbd> a live
  edge glow), GB palette (<kbd>NEW</kbd> with the Game Boy Color's own palettes).

**Saving**
- <kbd>NEW</kbd> Battery saves in `saves/` and save states in `states/`, mirroring `roms/`.
- Five save-state slots per game with pictures and times, the state shelf
  in the browser (LEFT). <kbd>NEW</kbd> The game list's `◀ states` / `▶ cheats` hints light
  up when the highlighted game has states or a cheats file, a long name scrolls on the
  selected row, and a thin bar beside the list shows where you are in it.
- <kbd>NEW</kbd> On the in-game *Save States* page ✕ saves, □ loads and △ deletes; on the
  game list's state shelf ✕ loads and △ deletes. Saving over a saved slot, loading and
  deleting each ask first: ✕ answers, any other button keeps what you have.
- Select + L / Select + R for a quick save and load of slot 1 (the load asks first, unless
  you turn *Settings → Controls → Confirm quick load* off; <kbd>NEW</kbd> while it asks, ↑/↓ picks
  any of your saved slots, with its picture and time; <kbd>NEW</kbd> the save can ask before
  overwriting with *Settings → Controls → Confirm quick save*).
- Battery saves flushed on exit, on HOME, on Quit to game list, and
  periodically as you play, with a `.sav.bak` kept. Sleeping never touches the save.

**The console**
- Wake from sleep: slide it shut, flick the switch, come back whenever.
- All three PSP models, tested on hardware. 333 MHz by default; <kbd>NEW</kbd> 222 MHz or
  your CFW's own clock under *Settings → System → CPU clock*.
- Screenshots as named PNG files in `PICTURE/GBAdhoc` for the XMB's Photo column, or BMP, or
  beside the app; <kbd>NEW</kbd> of the screen as you see it, or of the game alone.
- <kbd>NEW</kbd> Launch a game straight from its own XMB entry.

</details>

<details>
<summary><b>In-game controls</b> (all remappable under <i>Settings → Controls → Button mapping</i>)</summary>

| PSP (default) | Does |
|---|---|
| D-pad | D-pad |
| **○** | **A** |
| **×** | **B** |
| L / R | GBA L / R |
| Start / Select | Start / Select |
| **□** | Fast-forward (hold by default; preset and hold/toggle in Settings) |
| **△** | Rewind, while held (when *Rewind* is on; GBA) |
| *(unbound)* | Cycle video preset |
| **Select + L** | Quick save, slot 1 |
| **Select + R** | Quick load (<kbd>NEW</kbd> asks first, on slot 1: ↑/↓ picks another saved slot, ✕ loads, ○ keeps playing) |
| **Select + △** | Pause screen |
| **Select + Down** | Mystery Gift listener on/off |
| **L + R + Select** | Screenshot |
| **Start + Select**, held ~¼ s | In-game menu (or **HOME**, if you choose it) |
| **Start + Select**, held 1.5 s | Quit |

In *Button mapping*, ✕ rebinds a row (press the new button or chord), □ sets it to
none, △ restores its default. On a game button's row, **SELECT** adds a second PSP button,
so that, say, both L and □ press GBA L; the row shows them as `L / □`, and ✕, □ and △
go back to one or none. A shortcut can be a chord of up to four buttons, but never
START and SELECT together. Each PSP button does one job: taking one that another row uses
moves it (□ given to L stops being Fast-forward), the other row keeps its other button or
goes blank, and the page tells you. The menus themselves always use ✕ to
confirm and ○ to go back.

</details>

<details>
<summary><b>Settings</b></summary>

<kbd>NEW</kbd> Settings opens on a page of six groups, each showing a summary of what's
set. ✕ (or →) opens a group, ○ goes back, and L / R slide to the previous or next group
without going back. Every group fits on one screen. A greyed-out option can still be
highlighted: the line above the button hints says why it can't be changed.

| Group | Setting | |
|---|---|---|
| Display (per console) | Video scale | 1x, fit, stretch, 2x (integer) |
| | Smoothing | nearest, bilinear, sharp bilinear |
| | Screen effect | none, LCD grid, dot grid, scanlines, vintage LCD; GB/GBC also RGB stripes and RGB stripes strong (Stretch only). Off at 1x |
| | Colour (GBA) | native, GBA LCD colour, black & white |
| | GB palette (GB) | Auto, Grey, DMG green, Pocket, GBC (auto) (the Game Boy Color's own colours for each original Game Boy game), and the 12 GBC button palettes (GBC Up ... GBC Right+B) |
| | Ambient bars | None, Art (else the edge glow), Game (live edge glow) |
| System | Volume | 0 to 100 in steps of 10 (100, the default, is the full volume of every earlier release) |
| | FPS counter | on or off |
| | CPU clock | 333 MHz (default), 222 MHz, or System (your firmware's or CFW's own); heavy games and link play need 333 |
| | Theme | dark or light |
| | Menu style | Marquee or Shelf |
| Features | Rewind | on or off; a change applies from the next game you open (*On (next game)*) |
| | Rewind length | Short, Medium or Long |
| | Fast-forward speed | 1.5x, 2x, 3x, Unlimited, Unlimited Smooth (3x is the default) |
| | Fast-forward button | hold or toggle |
| Captures | Capture source | As displayed (default: the whole screen, without menus or messages) or Game only |
| | File format | PNG or BMP |
| | Save folder | `PICTURE/GBAdhoc`, or *GBAdhoc/Screenshots* |
| Controls | Button mapping | every button and shortcut; the menu button |
| | Thumbstick | off, moves (a second d-pad) or custom |
| | Turbo buttons | four turbo actions: button, rate, hold or toggle |
| | Confirm quick load | on (default) or off: the quick load opens *Save States* with the question (the d-pad picks another saved slot), or loads slot 1 at once |
| | Confirm quick save | off (default) or on: over a saved slot 1 the quick save asks "Overwrite Slot 1?" first |
| Wireless | Online play | off (default) or on: turns on *Online* in the in-game *Wireless* menu (experimental) |
| | Default host link | Auto, Link Cable or Wireless Adapter, per game |
| | Ad hoc channel | Automatic, 1, 6 or 11: the PSP's own setting, the one the XMB sets |
| | Room | 0 to 99, changed with ← / → |
| | Session overlay | show or hide the session chip during play |
| | Fast link | for GBA Link Cable games that run slowly when linked |

The Room, Ad hoc channel and Fast link are also on the *Wireless* screen (in-game menu →
*Wireless*, or **R** on the game list, which also has *Share game data* and *Join: scan for
rooms*). All three are greyed while a link session is up.

Under the *SETTINGS* title: the build you are running, e.g. *GBAdhoc
5.0.0 (abc1234)*, from the `VERSION.txt` that ships beside the EBOOT.

The *Display* group is labelled with the console it applies to (*DISPLAY (GBA)*, *(GB)*
or *(GBC)*): from the browser it edits the highlighted game's console, in game the
running one. A few more keys live only in `config.ini`: `quick_return = 0` brings back
the old relaunching Quit to game list, `gbc_color_correction = 0` the old GBC colours,
`loading_art = 0` a plain loading screen, and `gblink_delay` (1–30 frames) the input delay
of every Link Cable and Game Boy session (unset, it is 3 over ad hoc and 6 online). The screenshot settings are `screenshot_source` (`displayed` or `game`), `screenshot_format`
(`png` or `bmp`) and `screenshot_folder` (`picture` or `app`); the CPU clock is
`cpu_clock` (`333`, `222`, or `0` for System), and the quick load's question is
`quick_load_ask` (`1`, or `0` to load at once).

</details>

<details>
<summary><b>Where things are saved</b></summary>

- <kbd>NEW</kbd> **Battery saves**: `saves/<game>.sav` for GBA, `saves/<game>.gb.sav` and
  `saves/<game>.gbc.sav` for Game Boy. A `.sav.bak` is kept.
- <kbd>NEW</kbd> **Save states**: `states/<game>.st0` … `.st4`, and `.gb.st0` / `.gbc.st0` …
  likewise, each with a `.thumb` beside it and a `.shot` (the full-size picture on the Save
  States page).
- `saves/` and `states/` mirror `roms/`: `roms/GBA/hacks/Game.gba` saves to
  `saves/GBA/hacks/Game.sav`, so two games with the same name in different folders never
  share a file. A game an XMB entry starts from outside `roms/` keeps its files beside it.
- **Saves from 4.5.0 and earlier** (beside the ROM in `roms/`) move to `saves/` and
  `states/` the first time you open that game: each file is copied, the copy is read back and
  checked against the original, and only then is the original removed. If anything goes
  wrong the game keeps using the old files and tries again next time. ROMs are never moved.
  **This is the last release that moves them:** the next one looks only in `saves/` and
  `states/`. **Going back to 4.5.0 after that:** it looks only in `roms/`, so move the files
  back from `saves/` and `states/` by hand first.
- **Favourites**: `roms/favourites.txt`. **Link mode overrides**:
  `roms/linkmode.txt`.
- **Cheats**: `cheats/<game>.cht`, which you write, and `cheats/<game>.on`, where the
  menu remembers what is switched on.
- **Screenshots**: `PICTURE/GBAdhoc/` at the root of the Memory Stick (or of a Go's internal
  storage), or <kbd>NEW</kbd> `Screenshots/` in the app folder if you choose
  *GBAdhoc/Screenshots*.
- **A real GBA BIOS** (optional): `gba_bios.bin` in the app folder. **Box art and hero art**:
  `boxart/` and `hero/`, loose, named like the ROM.
- **Settings**: `config.ini` in the app folder.

</details>

---

## Install

1. Download `GBAdhoc-5.0.0.zip` from the
   [latest release](https://github.com/ShoshinFauteux/GBAdhoc/releases/latest).
2. **Extract it to the root of your Memory Stick** (on a PSP Go, the root of its internal
   storage if you play from there): the top level, where the `PSP` folder is, **not inside the
   `PSP` folder**. The zip holds `PSP/GAME/GBAdhoc`, so GBAdhoc lands in `PSP/GAME/GBAdhoc`. If
   you end up with `PSP/PSP/GAME/...`, it went one level too deep. (`LICENSE`, `README.txt` and
   `VERSION.txt` from the zip land at the root too; you can delete them.)
3. **Already have GBAdhoc?** Extracting over it updates it in place: let it replace the files it
   asks about. Your `roms/`, `saves/`, `states/`, `config.ini`, cheats and art stay as they are;
   the zip carries none of them, only empty folders and how-to notes.
4. Put your `.gba`, `.gb` and `.gbc` files in `GBAdhoc/roms/`, loose or in subfolders
   (two levels). `roms/GBA`, `roms/GB` and `roms/GBC` are made for you on first run if you
   like to sort by console; a game's console comes from its file type, not its folder.
5. Optional: box art in `GBAdhoc/boxart/`, hero art in `GBAdhoc/hero/` (see
   [Artwork](#artwork)), cheat files in `GBAdhoc/cheats/`, and a real GBA BIOS as
   `GBAdhoc/gba_bios.bin`.
6. Launch it from the XMB. No BIOS needed.

**Requirements:** a PSP running custom firmware (developed and tested on **ARK-4**);
PSP-1000, 2000/3000 and Go are all tested. To play together: two PSPs, both with the
WLAN switch on, both on the same fixed ad-hoc channel. To play online: a 2.4 GHz Wi-Fi
connection saved in each PSP's XMB (see the [Online play FAQ](#online-play-faq)).

**Upgrading from 4.5.0 or a beta:** extract the zip as in steps 2 and 3. If you copy files by
hand instead, copy at least `EBOOT.PBP`, `gbadhoc_me.prx`, `gbadhoc_home.prx` **and the new
`gbadhoc_online.prx`**, always all four together. Your `config.ini` carries over. Your ROMs
are never moved; battery saves and save states move from `roms/` to `saves/` and `states/` as
you open each game (see the table at the top). **Update both PSPs before you play together:**
5.0.0 links with 5.0.0, and also with 5.0.0 beta 7 (update it for the best
experience), but not with 4.5.0 or older.

**Coming from 4.1.0?** It installed into its own `PSP/GAME/GBAdhoc410` folder. Copy anything
you want to keep from there (saves, save states, `config.ini`, your `cheats` folder) into
`PSP/GAME/GBAdhoc`, then delete `GBAdhoc410`.

### Artwork

Two optional kinds of picture: **box art**, the small cover in the Shelf layout, and
**hero art**, the full-screen 480x272 backdrop behind Marquee, Settings and the loading
screen. The browser works fine without either. **A picture is matched to a game by
filename and nothing else:**

```
roms/Pokemon - LeafGreen Version (USA).gba
hero/Pokemon - LeafGreen Version (USA).png     <- found
hero/Pokemon LeafGreen.png                     <- silently ignored
```

No database, no fuzzy matching, and a mismatch prints no warning; the game just shows
no art. **If a card is not showing up, the name is wrong.** Same rule for `boxart/`, and
the same for `.gb` and `.gbc` games.

Ready-made packs, a tool that renames a pack to match the ROMs you actually have, and a
script that derives a backdrop from box art are in the art repository:
[**GBAdhoc-heroart**](https://github.com/ShoshinFauteux/GBAdhoc-heroart). The packs are
generated images, not scans and not official artwork, and they are kept out of this
repository because hero art derives from copyrighted box art.

---

## Performance by game

Average frame rate in one saved scene per game, measured on real consoles, 4.5.0 against
5.0.0. A real GBA runs at about 59.7 fps. These are single scenes, so other parts of a game
can run faster or slower.

### Game Boy Advance

| Game | 4.5.0, PSP-1000 | 5.0.0, PSP-1000 | 4.5.0, PSP-3000 | 5.0.0, PSP-3000 |
|---|--:|--:|--:|--:|
| Advance Wars 2: map battle | 59.8 | 59.8 | 59.8 | 59.8 |
| Advance Wars 2: second scene | 59.8 | 59.7 | 59.8 | 59.8 |
| Back to Stone | 59.7 | 59.7 | 59.7 | 59.7 |
| Big Mutha Truckers | 59.7 | 59.7 | 59.7 | 59.7 |
| Doom II | 59.0 | **59.6** | 59.5 | **59.7** |
| Driver 2 Advance | 59.8 | 59.9 | 59.8 | 59.9 |
| Duke Nukem Advance | 57.6 | **59.7** | 57.9 | **59.7** |
| FIFA 07 | 59.6 | 59.6 | 59.6 | 59.6 |
| Fire Emblem: The Sacred Stones | 59.7 | 59.8 | 59.7 | 59.7 |
| Ford Racing 3 | 59.7 | 59.7 | 59.7 | 59.7 |
| Hot Wheels: Stunt Track Challenge | 49.4 | **58.1** | 49.4 | **57.6** |
| Ice Nine | 58.2 | **59.6** | 58.3 | **59.6** |
| Kill.Switch | 58.3 | 58.1 | 58.4 | 58.1 |
| LEGO Drome Racers | 56.8 | **59.7** | 56.7 | **59.8** |
| Mario Tennis: Power Tour | 59.6 | 59.7 | 59.7 | 59.7 |
| Mario Tennis: Power Tour, second scene | 59.7 | 59.7 | 59.7 | 59.7 |
| Max Payne | 59.6 | 59.6 | 59.7 | 59.7 |
| Mortal Kombat: Deadly Alliance | 59.6 | 59.6 | 59.7 | 59.7 |
| Need for Speed Carbon: Own the City | 59.7 | 59.7 | 59.7 | 59.7 |
| Need for Speed: Most Wanted | 59.7 | 59.7 | 59.7 | 59.7 |
| Need for Speed: Underground | 59.7 | 59.7 | 59.7 | 59.7 |
| Need for Speed: Underground 2 | 59.9 | 59.9 | 59.9 | 59.9 |
| OpenLara | 59.3 | 59.3 | 59.3 | 59.3 |
| Pokémon Emerald: battle | 59.7 | 59.7 | 59.7 | 59.6 |
| Pokémon FireRed | 59.7 | 59.7 | 59.7 | 59.7 |
| Pokémon Heart & Soul: heavy-music battle | 59.3 | 59.3 | 59.4 | 59.4 |
| Pokémon Heart & Soul: light-music battle | 59.4 | 59.4 | 59.5 | 59.5 |
| Pokémon MonoMyth: trainer battle | 58.6 | 58.9 | 59.2 | 59.2 |
| Pokémon Unbound: double battle, high music | 59.1 | 59.2 | 59.4 | 59.4 |
| Pokémon Unbound: double battle, medium music | 59.2 | 59.2 | 59.3 | 59.3 |
| Pokémon Unbound: overworld | 59.0 | 59.1 | 59.2 | 59.2 |
| Pokémon Unbound: rival battle, high music | 58.7 | **59.2** | 59.2 | 59.3 |
| Pokémon Unbound: rival battle, medium music | 59.1 | 59.3 | 59.5 | 59.5 |
| Smashing Drive | 59.7 | 59.7 | 59.7 | 59.7 |
| SSX 3 | 59.6 | 59.7 | 59.6 | 59.7 |
| Street Racing Syndicate | 59.6 | 59.5 | 59.6 | 59.5 |
| Top Gear Rally | 56.4 | 55.2 | 56.4 | 55.1 |

Payback (about 6 fps on 4.5.0) is not in this table; it is still far below 58 fps. FIFA 07's
matches run at the rate above, but its 3-D replays are very slow.

**Tips:** set Pokémon Unbound to its **medium music preset** and Pokémon Heart & Soul's sound to **mono** for the best results.

### Game Boy and Game Boy Color

| Game | 4.5.0, PSP-1000 | 5.0.0, PSP-1000 | 4.5.0, PSP-3000 | 5.0.0, PSP-3000 |
|---|--:|--:|--:|--:|
| Kirby's Dream Land | 59.9 | 59.9 | 59.8 | 59.8 |
| Kirby's Dream Land 2 | 59.9 | 59.9 | 59.9 | 59.8 |
| Pokémon Crystal | 59.8 | 59.8 | 59.8 | 59.8 |
| Pokémon Crystal: walking | 59.9 | 59.9 | 59.9 | 59.8 |
| Pokémon Red | 59.8 | 59.9 | 59.9 | 59.9 |
| Pokémon Yellow | 59.8 | 59.8 | 59.8 | 59.8 |
| Pokémon Yellow: route walk | 59.8 | 59.8 | 59.8 | 59.8 |
| Shantae: Scuttle Town | 59.8 | 59.8 | 59.8 | 59.9 |
| Shantae: status screen | 59.8 | 59.8 | 59.8 | 59.9 |
| Super Mario Land | 59.8 | 59.9 | 59.8 | 59.8 |
| The Legend of Zelda: Link's Awakening DX | 59.9 | 59.9 | 59.8 | 59.8 |
| The Legend of Zelda: Oracle of Ages | 59.8 | 59.9 | 59.8 | 59.8 |

Shantae is playable but shows glitches on this core.

### Link Cable play

Mario Kart: Super Circuit, linked between a PSP-1000 and a PSP-3000 over ad hoc, each PSP's
own frame rate:

| | 4.5.0 | 5.0.0 |
|---|--:|--:|
| PSP-1000 | 59.2 | 59.3 |
| PSP-3000 | 59.0 | 59.2 |

5.0.0 uses the other player's buttons a frame sooner (50 ms instead of 67) and pauses less
often (see [Smoother link play over ad hoc](#new-smoother-link-play-over-ad-hoc)). Mario
Golf: Advance Tour's cable link doesn't form, so GBAdhoc offers it the Wireless Adapter
instead.

---

## Status and known limitations

**Known issues in 5.0.0:**

- **Online play is experimental.** Link Cable games carry about 100 ms of input delay online,
  so fast action games feel it; Mario Kart: Super Circuit pauses now and then over a phone
  hotspot; a phone hotspot that goes silent for 8 seconds ends the session. See the
  [Online play FAQ](#online-play-faq).
- **Mario Golf: Advance Tour's adapter lobby** can stick when both players press at the same
  moment: leave and rejoin.
- **Still below 58 fps:** Hot Wheels: Stunt Track Challenge on the PSP-3000, Top Gear Rally
  and Payback. **FIFA 07's 3-D replays** are very slow; the matches themselves are not.
- **Saves still move by themselves in this release only.** The next release looks only in
  `saves/` and `states/` (see the table at the top).

**Works, tested on hardware, on all three PSP models:** Wireless Adapter link battles and
trades, sleep/wake with the Media Engine live, GB/GBC games, and Quit to game
list (520 returns on a PSP-1000 and a PSP-3000, about a second each, against three for a
fresh boot). **On a PSP-3000 + PSP-1000 pair:** GBA Link Cable (Advance
Wars 2, Mario Kart: Super Circuit) and the Game Boy link (24 of 24 trade, battle and
cartridge-transfer runs).

**Rough edges, honestly:**

- **Link Cable is two players,** and both need the **same cartridge**: two-cartridge
  pairs such as Ruby with Sapphire can't link by cable (FireRed and LeafGreen still trade
  through the Wireless Adapter).
- **Rewind is GBA only,** and it is off during link play. With *Rewind* on, a
  GBA game gives up a little memory to the history: on a PSP-1000 that comes out of the
  part of a large cartridge kept in memory, about 0.7 MB at Medium and 2.7 MB at Long,
  and it stays reserved during a link session. Use Short or Medium on a PSP-1000.
- **Cheats:** a code that patches the cartridge, or an encrypted CodeBreaker code, cannot
  be switched on. GameShark and Action Replay codes are limited to a RAM-only subset.
- **On a PSP-1000**, link support keeps about 2 MB less of the cartridge in memory in
  single player (the second GBA's code stays loaded; its working memory is lent back to
  your game until a session starts). A very large cartridge may page from the Memory
  Stick a little more.
- <kbd>NEW</kbd> **A PSP-1000 has about 1.4 MB more free memory at boot than on 4.5.0**
  (1,440 KB), which goes to the part of a large cartridge kept in memory.
- **Some games still run below 58 fps:** see [Performance by game](#performance-by-game).
- **Sleep waits for a reload to finish.** While a game boots, a link session starts or
  ends, or Quit to game list unloads, the POWER switch is held for that second or two,
  then the PSP sleeps. While joining a room that has just disappeared it can wait up to
  about 15 seconds. <kbd>NEW</kbd> The same goes for picking a game in the list and for
  connecting to an online room; ○ cancels an online connection.
- The wake prompt appears a beat after the screen lights: the LCD shows video memory the
  instant it powers on, and we blank it at suspend, so you get black then the prompt.
- HOME as the menu button needs `gbadhoc_home.prx` beside the EBOOT; without it you get
  a message and START+SELECT keeps the job.
- Hero art is not included in this repository; see
  [GBAdhoc-heroart](https://github.com/ShoshinFauteux/GBAdhoc-heroart).
- Single-core rendering is **deprecated** but kept for diagnostics (`me_mode = 0`).
- If a game ever faults, it is reset with a short message (*Emulation fault, game was
  reset*) and your battery save stays in memory. If the PSP itself ever faults, the
  screen shows a diagnostic page; a photo of it is the most useful thing a bug report can
  carry.

### <kbd>NEW</kbd> Launch a game straight from the XMB (#29)

New in 5.0.0: each game can have its own XMB entry, with its own icon and background,
that opens straight into the game. Entries are made with the
[GBAdhoc XMB](https://github.com/ShoshinFauteux/GBAdhoc-XMB) apps for Windows and the PSP,
which ship separately. How it works
([`gpsp/docs/XMB-LAUNCH.md`](gpsp/docs/XMB-LAUNCH.md)):

- **A small launcher per game, not a copy of the emulator.** The entry's EBOOT holds the
  icon (ICON0, 144×80), the background (PIC1, 480×272), the title and a small launcher
  (about 130 KB) that starts the installed GBAdhoc with the ROM's path. Updating GBAdhoc
  updates every entry. Saves, save states, settings, cheats and sleep stay in one place: a
  game is the same game from its entry or from the game list.
- **The ROM is not copied into the entry.** The launcher points at your ROM in GBAdhoc's
  `roms` folder, on the Memory Stick or the Go's internal storage, so an entry is never a
  shareable copy of a game.
- **GBAdhoc's launch mode:** given a ROM, it opens that game. *Exit* returns to the XMB and
  *Quit to game list* opens the list.
- **Two ways to make an entry, one format:** with **GBAdhoc XMB Entry Maker** on Windows
  (pick the game in GBAdhoc's `roms` folder with the PSP in USB mode; GBAdhoc's own box and
  hero art are filled in, and you can choose your own), or on the PSP itself. Both use the
  same EBOOT-building code, so they make identical entries.

---

## The second processor

The PSP has two CPUs. The second one, Sony's Media Engine, sits idle in almost every
homebrew emulator; GBAdhoc gives it the entire GBA renderer, and that is a big part of why
heavy games run as fast as they do.

A GBA draws its screen one line at a time, and a game can change scrolling, colours and
sprites between lines. So while the main CPU runs the game, it writes down, line by line,
everything the picture needs: each line's display settings and any graphics the game
changes on the way down the screen. The instant line 160 is done the picture is final;
nothing the game does for the rest of the frame can change it. The frame is handed to the
Media Engine there, and it draws all 160 lines from that record while the main CPU is
already running the next frame. The Media Engine's first act is to take a private copy of
what it needs, and it copies only the video memory the game actually wrote, typically 8 KB
of 96 KB, tracked by a per-page map.

---

## Building from source

Docker supplies the toolchain, so the build is reproducible on any machine.

```bash
# one profile name, one artifact, one manifest
gpsp/tools/build.sh release      # what a player installs
gpsp/tools/build.sh harness      # an automated test build
gpsp/tools/build.sh diagnostic   # release plus instruments
# -> gpsp/psp/EBOOT.PBP
```

There are six profiles in all: `release`, `harness`, `harness64`, `lab`, `diagnostic` and
`soak`; [`gpsp/docs/BUILD-PROFILES.md`](gpsp/docs/BUILD-PROFILES.md) says what each is for.
They share the same dynarec configuration deliberately: a diagnostic build must be the
*same emulator* as the release, or it answers a different question. What differs is the
frontend: **release** has telemetry compiled out entirely; the **harness** builds add
telemetry and the autopilot so a job file can drive a console unattended (titled
*GBAdhoc HARNESS* on the XMB so it is never mistaken for a playable build);
**diagnostic** is release plus instruments that write to the Memory Stick. The GBA Link
Cable is built in. Contributors and AI agents start with [`AGENTS.md`](AGENTS.md). The reproducible release procedure (`tools/build.sh release`, nothing else) and the feature
set (`gpsp/gpsp_features.h`) are in [`gpsp/docs/RELEASE.md`](gpsp/docs/RELEASE.md).

## Documentation

- [`docs/ARCHITECTURE.md`](gpsp/docs/ARCHITECTURE.md), how the pieces fit together
- [`docs/GBA-LINK-MIRROR.md`](gpsp/docs/GBA-LINK-MIRROR.md), the GBA Link
  Cable: both games on each PSP, lockstep, and the hardware results
- [`docs/GBA-LINK-UI.md`](gpsp/docs/GBA-LINK-UI.md), the link menus, rooms
  and messages
- [`docs/GB-LINK.md`](gpsp/docs/GB-LINK.md), the Game Boy link and its
  hardware runs
- [`docs/UI-OVERLAY.md`](gpsp/docs/UI-OVERLAY.md), the in-game menu and the
  Save States page
- [`docs/CONTROL-REMAP.md`](gpsp/docs/CONTROL-REMAP.md), button mapping
  and HOME as the menu
- [`docs/DISPLAY-FEATURES.md`](gpsp/docs/DISPLAY-FEATURES.md) and
  [`docs/SHARP-BILINEAR.md`](gpsp/docs/SHARP-BILINEAR.md), the picture settings
- [`docs/INPROC-RETURN.md`](gpsp/docs/INPROC-RETURN.md), Quit to game
  list without a relaunch
- [`docs/ADHOC-NOTES.md`](gpsp/docs/ADHOC-NOTES.md), the RFU protocol as we found it
- [`docs/ONLINE-TUNNEL.md`](gpsp/docs/ONLINE-TUNNEL.md), how online play carries the link
  over the internet: the relay, the direct path and the input delay
- [`docs/LOW-LATENCY.md`](gpsp/docs/LOW-LATENCY.md), where input latency comes from and
  how it was cut
- [`docs/GB-CORE-PERF.md`](gpsp/docs/GB-CORE-PERF.md), the Game Boy core's speed work
- [`docs/DECISIONS.md`](gpsp/docs/DECISIONS.md), every design decision and why, including
  the ones that were wrong
- [`docs/TESTING.md`](gpsp/docs/TESTING.md), how the emulator is tested: host suites,
  the dynarec oracle, the build gates and the hardware harness
- [`docs/BUILD-PROFILES.md`](gpsp/docs/BUILD-PROFILES.md), the six build profiles
- [`AGENTS.md`](AGENTS.md), the rules for changing the code safely
- [`docs/RELEASE.md`](gpsp/docs/RELEASE.md), how a release is built and verified
- [`gbcore/tgbdual/LOCAL-PATCHES.md`](gpsp/gbcore/tgbdual/LOCAL-PATCHES.md), every change
  to the Game Boy core

## Credits, this project stands on other people's work

**Everything that makes wireless multiplayer possible was built by other people. We wrote
a PSP shell and a radio transport around it.**

- **David Guillen Fandos (davidgfnet)**, maintainer and principal author of the modern
  gpSP core. He **reverse-engineered the GBA Wireless Adapter and implemented its
  emulation** (`rfu.c`, `serial_proto.c`), which is the single hardest and most valuable
  piece of this entire stack. His write-up:
  <https://www.davidgf.net/2024/01/13/gba-wireless-adapter/>. Repo:
  <https://github.com/davidgfnet/gpsp>.
- **Hii**, author of **TGB Dual**, the Game Boy / Game Boy Color emulator that runs the
  `.gb` and `.gbc` games; it was built to run two Game Boys joined by a cable, which is
  exactly what each PSP does in a Game Boy link. And **Brunni**, whose **MasterBoy**
  ported it to the PSP (with
  earlier PSP work by LCK, ruka and RIN) and made it fast enough to run well. GBAdhoc
  vendors MasterBoy's core only, with its changes listed in
  `gbcore/tgbdual/LOCAL-PATCHES.md`. Its Super Game Boy support descends from **GEST**
  (TM) and **VisualBoyAdvance** (Forgotten). All GPL v2 or later.
- **mcidclan (m-c/d)**, the reason sleep/wake works at all. The PSP cannot resume with
  custom code on the Media Engine, because the kernel's own ME driver owns a system
  event handler that runs during suspend and finds hardware it no longer understands.
  His libraries identified and solved this, and GBAdhoc uses his mechanism (MIT):
  [psp-media-engine-custom-core](https://github.com/mcidclan/psp-media-engine-custom-core)
  and [psp-media-engine-safe-task](https://github.com/mcidclan/psp-media-engine-safe-task).
- **ShoshinFauteux**, project lead. Set the direction, ran every hardware test on three
  consoles, pushed for sleep/wake after being told it probably was not worth the risk,
  designed the wake prompt, and reported what actually happened, including the times it
  contradicted what a build was meant to prove.
- **Chandler Hardy**, Fire Emblem: The Morrow's Golden Country
  ([#26](https://github.com/ShoshinFauteux/GBAdhoc/pull/26),
  [#27](https://github.com/ShoshinFauteux/GBAdhoc/pull/27),
  [#30](https://github.com/ShoshinFauteux/GBAdhoc/pull/30)), loading a state asks first
  ([#32](https://github.com/ShoshinFauteux/GBAdhoc/pull/32)), the diagnosis of the sleep bug
  in [#28](https://github.com/ShoshinFauteux/GBAdhoc/issues/28), and earlier sleep fixes
  ([#15](https://github.com/ShoshinFauteux/GBAdhoc/pull/15),
  [#16](https://github.com/ShoshinFauteux/GBAdhoc/pull/16),
  [#20](https://github.com/ShoshinFauteux/GBAdhoc/pull/20)).
- **KarnFu** ([#9](https://github.com/ShoshinFauteux/GBAdhoc/issues/9)), who sent save
  states for the games that ran badly or not at all and retested build after build on a
  PSP-1000. The six game fixes and the biggest speed gains in this release were found from
  those states, and two PSP buttons for one game button was their request
  ([#39](https://github.com/ShoshinFauteux/GBAdhoc/issues/39)).
- **Everyone who asked and reported:** MXPHunter
  ([#31](https://github.com/ShoshinFauteux/GBAdhoc/issues/31): saves and states folders,
  Volume, the game list marks and more), lipowskm (XMB launch,
  [#29](https://github.com/ShoshinFauteux/GBAdhoc/issues/29)), dragofintio (1.5x and 2x
  fast-forward, [#37](https://github.com/ShoshinFauteux/GBAdhoc/issues/37)), nunobfreire
  (Game Boy Color palettes, [#34](https://github.com/ShoshinFauteux/GBAdhoc/issues/34)),
  Ledoeye (GBA LCD colour, [#40](https://github.com/ShoshinFauteux/GBAdhoc/issues/40)) and
  ingo3643 (smooth play at 222 MHz).
- **u/Far_Froyo_6317**, the community patch behind the grid filters.
- **Rodrigo Alfonso (afska)** and **Corwin (kuiper.dev)**, the community protocol work on
  the Wireless Adapter that the emulation is built on and cross-checked against:
  [gba-link-connection's `wireless_adapter.md`](https://github.com/afska/gba-link-connection/blob/master/docs/wireless_adapter.md)
  and [blog.kuiper.dev/gba-wireless-adapter](https://blog.kuiper.dev/gba-wireless-adapter).
- **libretro/gpsp**, the upstream repository this is forked from
  (<https://github.com/libretro/gpsp>), including its MIPS32 dynarec (which is why a PSP
  can run this at all), the rewritten video renderer, and the bundled open-source BIOS
  replacement. gpSP itself descends from **Exophase**'s original gpSP and **notaz**'s fork.
- **The libretro project**, the `retro_netpacket_callback` interface (env call 78) that
  lets a frontend carry a core's link traffic over any transport it likes.
- **pret** (`pokeemerald` / `pokefirered` decompilations), used to understand game-side
  RFU behaviour while debugging the input-eating gates.
- **PSPSDK / pspdev**, the toolchain and the `sceNetAdhoc` documentation-by-source.
- **Inter** by Rasmus Andersson (SIL Open Font License), the UI typeface.
- **The PSP in the renders** on this page is
  [*Sony PSP*](https://sketchfab.com/3d-models/sony-psp-dca89d10ec304d0cab76837750df7761)
  by [Ilya Ostrovsky](https://sketchfab.com/strov), licensed
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/); modified: re-lit, screen
  replaced with GBAdhoc footage. The renders, the trailer included, are ours; the game
  content on the screens is the games'.

- **"San Francisco Knights"** by People Under The Stairs, the music of the 5.0.0 trailer.
- **Voxel Revolution** by Kevin MacLeod ([incompetech.com](https://incompetech.com/music/royalty-free/index.html?isrc=USUAN2000025)), licensed [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/); excerpted and crossfaded for the 4.0.0 trailer.

Licensed **GPL-2.0**, same as gpSP (see `COPYING`). Upstream copyright headers are intact.
Changes to the core itself are kept minimal and are intended to be offered upstream.

## License

GPL-2.0. See `COPYING`.
