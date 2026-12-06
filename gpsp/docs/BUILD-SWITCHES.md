# BUILD SWITCHES — the inventory

What a PSP build is made of, in four parts:

1. **[Ships](#ships)**: every switch that is on in the release, as one table per
   header (`gpsp_features.h` for the core, `psp/fe_features.h` for the
   frontend), plus the make features that choose what is linked.
2. **[Measurement tools](#measurement-tools)**: diagnostics, oracles, mutants and
   profile defines that are kept because a profile, a tool, a test or the Lab
   uses them. None of them is in a release; `gpsp_profile.h` refuses the ones
   that must never be.
3. **[Removed](#removed)**: deleted switches, which `tools/check_flags.py` keeps
   out of the tree.
4. **[The rule for adding one](#the-rule-for-adding-one)**.

**Why this exists.** A flag with no verdict is worse than no flag: it looks like
an option. A few unreferenced experiments and diagnostics are still in the
source and are scheduled for deletion (code-health tier A); they are deliberately
not described here, so nothing below should be read as "there is a flag for that".

## How the shipped set is built

**`tools/release.sh X.Y.Z` makes a release** (docs/RELEASE.md), and
**`tools/build.sh release`, with no environment, is the release build.** The core
switches that ship are lines in `gpsp_features.h`, which the root Makefile
force-includes (`-include`) into every core object of `platform=psp1` and
`platform=drprof-mipsel`, assembler included. The frontend's constants are lines
in `psp/fe_features.h`, force-included by `psp/Makefile`: the `ND_*` transport
profile and `PLAY_INPUT_FRESH` (every psp/Makefile build is `GPSP_PLAYABLE`).
No recipe lists any of them, and `tools/flags.lock` pins
all of them (see **The drift check** below).

The two sides do not share defines. The frontend never tests a core feature (it
would always read as off there; core features reach it as weak symbols) and the
core never tests a frontend one.

Other platforms never see the headers. `platform=unix`, the SDL desktop build and
the host tests compile the 7 remaining switches off. Since code-health B-1 that
is all they compile off: the 13 features those builds used to compile off are
*(built in)*, their dynarec-only code wherever `HAVE_DYNAREC` is and `SPIN_SKIP`
wherever `MIPS_ARCH` is, so the desktop and the host tests run the arms that ship.

| to do this | write this |
|---|---|
| one feature off, an A/B arm | `CORE_EXTRA="XLAT_FAST=0" tools/build.sh harness` (root make `XLAT_FAST=0`, which is `-DGPSP_NO_XLAT_FAST`). Only the 8 switches still in `gpsp_features.h` (the 13 built-in names there are refused); a *(built in)* feature has no off arm. A release refuses `CORE_EXTRA`. |
| a different value | none left: every value feature is *(built in)* and the root make refuses another value (`SMC_SINGLE_HOT=64`, `SMC_SAME_REPROBE=1024`, ...) |
| the link, the rewind off | `GBA_LINK=0`, `REWIND=0` (both makes get the value); `INPUT_FRESH=0`; `ONLINE=0`, `MGIFT=0` (frontend only). Layout pinning and the GB lazy timer have no off arm since code-health A-7 (both makes refuse `LAYOUT_PIN`/`TGB_LAZY_TIMER` other than 1) |
| a frontend value | `FE_EXTRA="-DND_WINDOW=128"`: a `-D` wins over `psp/fe_features.h`; `-DGPSP_NO_PLAY_INPUT_FRESH` drops the playable default (what `INPUT_FRESH=0` passes) |
| a twin variant | `VDEFS` is the complete list: `tools/drprof/Makefile` defaults to `FEATURES=explicit` (`-DGPSP_FEATURES_EXPLICIT`, the header defines nothing), so a switch a variant omits is off and `-UDISPATCH_CACHE` works; the *(built in)* features are on whatever `VDEFS` says. It stays the default because GBAdhoc-Lab builds its gate, profiler and lockstep twins with it |
| a twin of what ships | `FEATURES=baked tools/drprof/dr_build.sh ship`; add `-DGPSP_NO_NAME` to drop one |
| one-off variants of a non-release profile | `tools/build.sh` takes `CORE_EXTRA=...` / `FE_EXTRA=...` / `PSP_EXTRA=...`; it refuses them with `release` |

**`-UNAME` does not switch a baked feature off**: gcc applies `-D`/`-U` before any
`-include`, so the header would define it again. That is what `GPSP_NO_NAME` is
for. `gpsp_profile.h` still refuses a combination that is silently wrong, so
turning off something another feature needs is a compile error.

`CAND1`, `CAND2`, `COMBO3` and `MSR_FAST` as `tools/build.sh` switches are gone:
`=1` from an old recipe does nothing, anything else fails the build.

**The manifest.** `coreFlags` in `build-manifest.json` is what the compiler
resolved (`make print-features`, `-dM` on the exact make line), not a copy of a
recipe. GBAdhoc-Lab's `gate_twin.py` rebuilds the twin from it and its scheduler
matches fixture `requires` against it, so an empty list would degrade both
silently; `tools/build.sh` fails instead. `tools/make_release.sh` refuses any
build whose list is not exactly the header's. `frontendDefines` is resolved the
same way (`make -C psp print-features`): the profile's defines plus what
`psp/fe_features.h` gave that make line.

**The drift check.** `tools/check_flags.py` needs no build and takes a second;
`--compile` adds what the compilers resolve (docker), `--build DIR` a release
manifest. `tools/make_release.sh` runs the first and last and `tools/release.sh`
all three. It fails when:

| area | what drifted |
|---|---|
| `lock` | a feature list, make default or profile recipe differs from `tools/flags.lock` |
| `recipes` | a profile, makefile or wrapper restates a baked feature, or a force-include is gone |
| `removed` | a switch in **Removed** below is back in an `#if`, a `-D` or a make conditional |
| `dead` | something is baked or passed and no source tests it |
| `sides` | the frontend tests a core feature, or the core a frontend one |
| `docs` | a baked switch has no line in this file |
| `oracles` | the twin's tables or `dr_build.sh` name a `-D` no source mentions |

Changing a shipped flag is deliberate: edit the header, run
`tools/check_flags.py --update`, and commit the lock with it.

---

## Ships

### Core: `gpsp_features.h`

Every row is on in every PSP profile (release, lab, harness, diagnostic, soak) and
in the twin's `FEATURES=baked`. Changing one changes emulation or speed. The
order is the header's. "Exact" means the same guest state as without it (speed
only); the root Makefile's comment above each `ifeq` and the cited doc have the
measurements. Values other than 1 are given.

Rows marked *(built in)* are no longer switches (code-health batch A-6): their
code is unconditional in `cpu_threaded.c`, `mips/` and `jit_code.h`, the header
line, the root Makefile's `ifeq` and the `NAME=0` / `-DGPSP_NO_NAME` arm are gone,
and `coreFlags` no longer lists them. They are kept here for what they do. The
dispatch refinements (`DISPATCH_PRECISE`, `DISPATCH_ASSOC`, `DISPATCH_LOOKUP_PC`)
are part of `DISPATCH_CACHE` now: switching that oracle arm off removes them too.

Rows marked *(built in, B-1)* were built in by code-health batch B-1: no source
tests them, in any build (the dynarec-only ones are compiled wherever
`HAVE_DYNAREC` is, `SPIN_SKIP` wherever `MIPS_ARCH` is). Unlike A-6's, their
`gpsp_features.h` lines stay, as names only, so a manifest's `coreFlags`, the
Lab registry's fixture `requires` (`VRAM_EXEC=1`, `TIMER_RELOAD_FIX=1`,
`FIQ_BANK_FIX=1`), `make_release_check.py` and `flags.lock` still list them;
the root make refuses `NAME=0` (and `SMC_SINGLE_HOT` other than 64) and
`-DGPSP_NO_NAME` stops the compile. `MSR_FAST` (part of `FIQ_BANK_FIX`) and
`DMA_SMC_ADAPT` / `DMA_ADAPT_V2` (part of `DMA_SMC_RETIRE`) are therefore in
every twin variant too, whatever its `VDEFS`.

| switch | what it does |
|---|---|
| **SMC translation gates** | |
| `SMC_GATES` *(built in, B-1)* | put a translation gate at a self-modified address so later blocks split there. Deliberately independent of `SMC_PARTIAL*`: gates bought Unbound its speed and also broke its audio, so the two must be testable apart. |
| `SMC_GATES_SIMPLE` *(built in)* | the 2.0.1 add-only gate rule. Once placed, a gate never moves, so an already-translated block can never disagree with the table. 2.0.2's evicting rule is what crashed Heart & Soul (see **The rejected evicting rule** below). |
| `SMC_GATES_RANKED` *(built in)* | promote after 64 observed writes when at least half changed the word (see **What `SMC_GATES_RANKED` requires** below). Counts are lifetime within one ROM. |
| `SMC_GATE_BITMAP` *(built in)* | same gate table and boundaries, tested through a bitmap instead of comparing every live gate per compiled instruction. |
| `SMC_GATE_CHARGE` *(built in)* | a block that ends at a translation gate subtracts its pending cycles before the gate's indirect exit; upstream's gate exit charged nothing, so code in front of a gate ran for free (the Heart & Soul mixer's audio split). Only gated blocks change. |
| `SMC_GATE_SELFPATCH` *(built in)* | the ranked rule also promotes a store patching the code just ahead of itself, even re-storing the same bytes, and gates the lowest word written (Mario Golf's table gate). Needs `SMC_GATES_RANKED`. |
| `ENTRY_GATES` *(built in)* | when the RAM translation cache is exhausted, every RAM block start becomes a gate and the gated block jumps straight to its continuation, so a routine entered at many points is translated once (Driver 2: 887 cache-full flushes -> 1 at 384 KiB, 24-35 -> 59.7 fps on a PSP-3000's small tier). Armed only by an exhaustion flush. Requires `SMC_GATE_BITMAP`. |
| `ENTRY_GATES_RANGE` *(built in)* | the exhaustion-time gate harvest walks only the tag range the following full flush clears. Needs `ENTRY_GATES`. |
| `ENTRY_GATES_FAST` *(built in)* | the entry-gate harvest tests four tag slots per load. Exact. |
| **Selective SMC retirement** | |
| `SMC_PARTIAL_SAFE` *(built in, B-1)* | after a reported SMC trap, selectively retires ranges for a bounded ARM STMIA/LR shape (M4A-motivated, not ROM-specific); other writes use the full flush. See the M4A range-gate caveat below. |
| `SMC_PARTIAL_STABLE_THUNK` *(built in)* | a permanent per-block RAM entry thunk, so retiring a block redirects the thunk rather than orphaning inbound links. |
| `SMC_PARTIAL_DIRECT_LINKS` *(built in)* | keep RAM->RAM links direct; route only persistent ROM->RAM links through an island. Requires the stable thunk. |
| `SMC_RETIRE_WINDOW` *(built in)* | bound `flush_translation_cache_ram_range`'s tag walk by the longest live block extent since the last full RAM flush instead of `MAX_BLOCK_SIZE*4`. Oracle IDENTICAL on 7 fixtures; twin -6..-12 % on SMC games. |
| `SMC_RETIRE_LOCAL` *(built in)* | retire walks start at a per-64-byte bound on where a covering block can start. Same retirements, shorter walks. Needs `SMC_RETIRE_WINDOW`. |
| `SMC_RETIRE_LIST` *(built in)* | `smc_retire_span`'s validation walk lists the block-start tags and the retire pass visits only those. Same retirements. |
| **Single-store and block-store SMC coverage** | |
| `SMC_PARTIAL_SINGLE` *(built in)* | with `SMC_PARTIAL_SAFE`, also admit single-word ARM stores from IWRAM code into IWRAM to selective retirement (`smc_writer_safe_range`). |
| `SMC_SINGLE_THUMB`, `SMC_SINGLE_HALF` *(built in)* | the same from Thumb STR/STRH/STRB and from ARM STRH single stores. |
| `SMC_SINGLE_ANYPC`, `SMC_SINGLE_EWRAM` *(built in)* | the same for writers outside IWRAM (ROM, EWRAM, BIOS) and for EWRAM targets. |
| `SMC_SINGLE_UNTAG` *(built in)* | also lift dead block-start tags in the written range. |
| `SMC_SINGLE_HOT` *(built in, B-1)* | **64**: the widened single-store classes engage only after this many of their traps (or once selective retirement is already active). |
| `SMC_STM_RANGE` *(built in)* | a short writeback STMIA from IWRAM into IWRAM retires its own span instead of a full RAM flush (FIFA 07's code generator). |
| `SMC_STM_CHAIN` *(built in)* | a non-final block-store word landing on tagged RAM marks the next word, so the final word's checked store traps (the STM hole). Needs `SMC_STM_RANGE`. |
| `SMC_STM_WIDE` *(built in)* | widens `SMC_STM_RANGE` to 1-16 registers (one register: tonc's `memcpy32` leftover words, MonoMyth) and lets such a store activate selective retirement (Hot Wheels). |
| `SMC_STM_AHEAD` *(built in)* | `SMC_STM_WIDE` retires forward over the tagged run after an advancing copy's write. Needs `SMC_STM_WIDE`. |
| `SMC_STM_FIXED` | the same span retirement for a fixed-base `STMIA Rn,{..}` (no writeback), with no forward widening: ipatix's ImprovedSoundMixer pastes its IWRAM resampling loop this way (The Morrow's Golden Country, ~4 full RAM flushes a frame without it). Changes block boundaries, so timing; not exact. Needs `SMC_STM_RANGE`. |
| **Unchanged-code filters and in-place patching** | |
| `SMC_SAME_SKIP` *(built in)* | for every IWRAM halfword a RAM scan reads, record the value it read; a single-store SMC trap in IWRAM then skips `smc_retire_span` when every block it would retire matches its records over its whole source extent (retiring it would only retranslate identical code). The trap and re-dispatch are unchanged. Not the shelved `SMC_SKIP_SAME` (see Removed). Twin: Doom core -15.9 %, Duke -11.4 %; `EXEC_STALE_CHECK` 0 hits; its mutant `SMC_SAME_SKIP_MUTANT_NOCHECK` is caught (111k stale executions on Doom in 600 frames). Changes timing; judged by the Lab gate's replayed lockstep. |
| `SMC_SAME_ADAPT` *(built in)* | record halfwords for `SMC_SAME_SKIP` only while it pays: recorded in bulk per translated block (`xs_note_block`); after each 65536 recorded halfwords with fewer than 256 skips, recording and checking stop; a re-probe follows single-word retirements. Exact like `SMC_SAME_SKIP` (it only skips less). Hot Wheels +0.00 % (`SMC_SAME_SKIP` alone +13.5 %). Mutant `SMC_SAME_ADAPT_MUTANT_NOREC` is caught by `tools/drprof/synth/xs_norec.s`. |
| `SMC_SAME_REPROBE` *(built in)* | **1024**: `SMC_SAME_ADAPT`'s first re-probe threshold, in single-word retirements while off. |
| `SMC_IMM_PATCH` *(built in)* | an IWRAM ARM immediate the game keeps rewriting is emitted in a fixed lui/ori form and patched in place instead of retiring the block (Doom II, Duke, Ice Nine). Needs `JIT_CODE_DISCIPLINE`. |
| `XS_HEAP` *(built in, B-1)* | the `SMC_SAME_SKIP` and `SMC_RETIRE_LOCAL` tables (up to 69 KiB) come from one heap block, so the hot arrays after them in `.bss` keep their D-cache sets. |
| `XS_WALK_PAIR` *(built in)* | `xs_blocks_current` tests two tag slots per aligned load. Same blocks, same order. |
| `XS_NOTE_FAST` *(built in)* | `xs_note_block` records eight halfwords at a time. Exact. |
| **Translated code size** | |
| `PCARG_SIDE` *(built in)* | a single load or store calls its stub without the PC-argument word (about 8 % of hot translated bytes); the stubs' slow paths recover it from a side table outside the translation caches (docs/PCARG-SIDE.md). Exact per access; smaller RAM code can move a full flush (timing). `PCARG_SIDE_PAD=1` (twin oracle only) pads every site back to the base's size. |
| **Translation reuse across full flushes** | |
| `XLAT_PURE` *(built in)* | `scan_block` clears every instruction's update-cycles slot, so a block's translation depends only on its own guest bytes (the precondition of reuse). Changes timing where a stale slot used to be 1. |
| `SMC_REUSE` *(built in)* | a full RAM flush keeps the native code; a RAM block whose guest bytes are unchanged is revived instead of translated again. Speed only; needs `XLAT_PURE`. |
| `SMC_REUSE_SPARE_KB` *(built in)* | **384**: the RAM code cache's spare, in KiB, that `SMC_REUSE` keeps. |
| `SMC_REUSE_MODE` *(built in)* | **3**: 0 off, 1 record only, 2 on, 3 on without cost rules (ships), as one initialised word so hardware arms share a layout. |
| **DMA onto translated code** | |
| `DMA_SMC_FLUSH` *(built in, B-1)* | an HBlank/VBlank DMA onto code tagged as translated full-flushes the RAM translation cache and re-dispatches, as the CPU-triggered DMA path always did; upstream `update_gba` discarded the alert, leaving stale translations live. |
| `DMA_SMC_RETIRE` *(built in, B-1)* | a DMA onto translated code retires exactly the tagged words it wrote instead of a full flush (Top Gear Rally's overlays). Needs `SMC_STM_RANGE`. |
| `DMA_SMC_ADAPT` *(built in)* | `DMA_SMC_RETIRE` only while it measures cheaper than the flush (probe and back off). |
| `DMA_ADAPT_V2` *(built in)* | `DMA_SMC_ADAPT`'s cost model re-priced from the twin; ties go to the full flush. |
| **Dispatch and translator speed** | (docs/DYNAREC-PROFILE.md) |
| `DISPATCH_CACHE` | `mips_indirect_branch_*` probe a {guest pc -> host entry} table in asm before `save_registers` and the C block lookup; filled by the C lookup, emptied by every flush entry point. The cycle check still runs first. Oracle IDENTICAL on 7 fixtures; twin -4..-23 % core instructions. |
| `DISPATCH_PRECISE` *(built in)* | SMC retirement forgets only the retired block's entry instead of emptying both tables; only canonical RAM pcs are cached (a mirrored pc shares the tag, not the key). Twin: Doom -4.6 %, Duke -4.7 %, state hashes identical. |
| `DISPATCH_ASSOC` *(built in)* | the dispatch cache's 4 KiB per ISA as 256 2-way sets instead of 512 direct-mapped slots; `mips_indirect_branch_dual` enters the ARM/Thumb probe; `DC_STUB_FILL` keeps `mips_stub.o(.text)` its old size so the pinned hot order does not move. Same entries, keys and invalidation points. Twin: C fall-throughs per frame Doom II 140 -> 55, Duke 193 -> 50, Ice Nine 83 -> 47. |
| `DISPATCH_LOOKUP_PC` *(built in)* | `lookup_pc` (I/O write epilogue, `update_gba` PC change, halt wake) probes the dispatch cache when no JIT publish is owed, else makes the C lookup as before. 98-99 % hits on the twin. Off under `JIT_CODE_AB`: the gate is `#if defined(DISPATCH_CACHE) && !defined(JIT_CODE_AB)` in `mips/mips_stub.S`. |
| `XLAT_FAST` | translator host-work speedups; emitted code, tags and counters unchanged. |
| `ROM_ENTRY_GATES` | (5.0.1-beta.1, GitHub #42) at a ROM-cache EXHAUSTION flush, every cartridge address where a ROM block started becomes a gate; later ROM scans stop there and jump on (the RAM entry gates' exit). No exhaustion, no gate: byte-identical ROM code. Never acts in a GBA cable link session (no harvest while linked; the cold start empties the table). 8192 addresses, 32,772 B .bss per core instance (PSP-1000 boot heap -72 KiB). Run-time kill switch `rom_entry_gates` (config.ini, harness key). Monomyth's double-battle intro on the PSP-1000 50 s -> 5.2 s; corpus 36/36 identical; interpreter replay matched. |
| `JIT_COST` *(built in)* | the cost of producing translated code (docs/JIT-COST.md). Exact. |
| `JIT_CODE_DISCIPLINE` *(built in)* | code zones that own whole cache lines, one writer API recording every code write, one publish point (D writeback + I invalidate of exactly the recorded lines), whole I invalidate after every ownership change (docs/JIT-CODE-DISCIPLINE.md). Oracle and PPSSPP IDENTICAL; `JIT_CODE_AUDIT` 0 unrecorded writes. |
| `SPIN_SKIP` *(built in, B-1)* | the translator proves a backward branch closes a side-effect-free loop (loads without writeback, ALU ops, compares; every read register never written in the loop or written earlier in the same iteration); the taken back-edge asks `update_gba` whether to end the slice when every load address is RAM, palette, VRAM, OAM, ROM or a few event-only I/O registers. Anything else vetoes the loop. Not keyed on any address or ROM. Moves timing by less than one loop iteration per event; judged by the Lab gate's replayed lockstep. Oracle `SPIN_SKIP_VERIFY`; mutants `SPIN_SKIP_MUTANT_REGS`, `SPIN_SKIP_MUTANT_STORE`, `SPIN_SKIP_MUTANT_INSKIP`. |
| **Scheduler, interrupt and serial fast paths** | |
| `SCHED_FAST` *(built in, B-1)* | scheduler fast paths in `update_gba`, compiled in; the run-time `sched_fast` turns them on. Exact. |
| `IRQ_IO_FAST` *(built in)* | IE/IF/IME stores inline in the I/O store stub, compiled in; the run-time `irq_io_fast` turns them on. Exact. |
| `SERIAL_IDLE_FAST` *(built in, B-1)* | skips `update_serial`'s call chain with no transfer pending and no link client role. Exact. |
| `MSR_FAST` *(built in)* | CPSR writes that switch mode and SPSR restores bank the registers in `mips_stub.S` instead of calling C (OpenLara, IRQ dispatchers); the pending-IRQ case keeps the C path. Exact. Run-time kill switch `msr_fast`. Needs `FIQ_BANK_FIX`. |
| `HALT_HOP` *(built in, B-1)* | while the CPU is halted, one scheduler jump over the H-blank edges nothing can see (`main.c` `halt_hop_begin`); the run-time mask `timer_lazy` (bit 1 HALT_HOP, bit 2 HOP_DRAWN) starts at `HALT_HOP_DEFAULT` 6. Exact: corpus 35/35, pair-twin hashes equal to beta.4 on Kirby AM / NiDL. |
| **Guest correctness** | |
| `GBA_PC_MASK` *(built in)* | mask the emulated pc to 28 bits before the region lookup, as the GBA does. Not sufficient alone: a masked garbage target can land in a region the translator handles. |
| `BADJUMP_SAFE` *(built in)* | an unmappable guest pc soft-resets the GBA instead of `jr`-ing to it. The path it replaces crashes every time. |
| `DISPATCH_CYCLE_CHECK` *(built in)* | `mips_indirect_branch_arm`/`_thumb` call `mips_update_gba` when the cycle budget is spent, as direct branches do; without it a loop closed only by indirect branches or gate exits never completes a frame. `_dual` (BX) is not checked. |
| `FIQ_BANK_FIX` *(built in, B-1)* | bank FIQ's r8-r12 correctly in `set_cpu_mode` (OpenLara). |
| `BX_ALIGN_FIX` *(built in)* | a BX into ARM state with bit 1 set goes to the word below, as on the ARM7TDMI. |
| `BACKUP_BUS_FIX` *(built in)* | a 16/32-bit dynarec load from SRAM/flash returns the byte in every lane, as the 8-bit bus does. |
| `COND_ENTRY_FIX` *(built in)* | a branch into the middle of a run of same-condition ARM instructions gets its own condition check. |
| `NV_COND_FIX` | an ARM word with condition 0xF (NV) is never executed, as on the ARM7TDMI (gpSP crashed in the translator on one, issue #10). Blocks without NV words are byte-identical. |
| `BIOS_BOUND_FIX` | a region-0 pc above the 16 KiB BIOS is unmappable: exits to it go through the dispatcher instead of translating ROM pages as BIOS code (issue #10). |
| `XLAT_LAST_TRY_LAZY` | the last of a lookup's four translation tries links every exit through the dispatcher, so a legal pc whose eager links filled a cache is not reset by `BADJUMP_SAFE`. |
| `RAM_MIRROR_FIX` | a RAM pc reached through a mirror alias shares the canonical tag, but each translation records the alias it was made at; a lookup at another alias flushes the RAM cache and retranslates, and a block exit to another alias is linked lazily. Code that really runs at an alias sees the alias's pc, as on the GBA (The Morrow's Golden Country, Pokemon MonoMyth: fixture mono_trainer_crash). Twin counters: `RAM_MIRROR conflicts= alias_xlat=`. |
| `TIMER_RELOAD_FIX` *(built in, B-1)* | a timer that has just overflowed reads its reload value, not 0 (Need for Speed Underground). Guest-visible. |
| `VRAM_EXEC` *(built in, B-1)* | translate and run code the game copied into VRAM (Big Mutha Truckers, Street Racing Syndicate, jsmolka nes.gba). |
| **Data placement** | |
| `HOT_DATA_GUARD` *(built in)* | the stub's hot data block (memory map, `reg`, palette/OAM, spsr, patcher tables) at a fixed D-cache set offset (`mips_stub.S`, `hot_data_guard.ld`). |
| `HOT_DATA_OFFSET` *(built in)* | **0x1b00**: where `HOT_DATA_GUARD` places the block in its 8 KiB way. |

**Open (known, not done):** an SMC coverage probe for the unchecked words of block
stores (P4 in the 2026-09-24 dynarec audit); a cycle check in
`mips_indirect_branch_dual` (BX-closed loops can still spin without a frame: it
needs the T-bit settled before an IRQ can be taken); and the I/O alerts that
non-final STM words drop (`mips_emit.h`, `strop == 3` in the I/O store stub).

**M4A range-gate caveat:** `smc_partial_install_range_gate()` inserts its
computed endpoints directly. It bypasses `SMC_GATE_EARNED` and the normal gate
filter, and those endpoints persist across soundtrack changes until a new ROM
loads. Selective retirement requires both normalized endpoints to be present; if
gate-table capacity leaves either one missing, it falls back to a full RAM-cache
flush. There is no hardware evidence that the old half-installed case caused a
freeze, or that a Heart & Soul soundtrack switch installs an invalid endpoint.

#### What `SMC_GATES_RANKED` requires

Two conditions, in `cpu_threaded.c`'s `smc_gate_earned`:

```
SMC_GATE_MIN_SAMPLE    64 writes of evidence
chg * 2 >= hits        at least half of them CHANGED the word
```

A staleness rule (`SMC_CAND_STALE_FRAMES`) was proposed and **withdrawn**; it is
not in the code. An earlier comment described an `SMC_GATE_PROMOTE_HITS`
threshold (default 256) that the code never had. Measured on the Heart & Soul
rival battle, over one 8000-flush window:

| address | same | changed | what it is |
|---|---:|---:|---|
| `0300168c` | 120 | 62953 | real code being patched — the gate that matters, 97.8% of all flushes |
| `03001404` | 66 | 1 | a constant re-stored into a code block — the address that crashed us |

That gap is structural, not tuned. Frequency was the wrong discriminator and
failed twice: an absolute threshold is outgrown by any cold address, and a ratio
to the hottest candidate degenerates because a promoted gate stops counting and
the maximum freezes. Both crashed.

#### The rejected evicting rule

2.0.2's evicting gate rule (no flag: the `#else` branch when `SMC_GATES_SIMPLE`
is off) reassigns a gate's address while blocks compiled against the old layout
are live, and gpSP's tag map holds one slot per halfword, so it cannot represent
the resulting overlap. This is the Heart & Soul crash. It stays in the source
for the desktop build until that bakes `SMC_GATES_SIMPLE` too.

#### Tunables and core defaults outside the header

| name | what it is |
|---|---|
| `ROM_BUFFER_SIZE` | **15** (root Makefile; `ROM_BUFFER_SIZE=N` overrides): the default of the run-time ROM page-cache cap `gamepak_buffer_cap`. CONFIG.INI `rom_resident = 1` (default since 3.0.0) raises the cap to the cart's size when every block fits while the 1 MiB post-load reserve is held (64 MiB consoles only; a 1000 stops at ~13). See docs/ROM-RESIDENCY.md before changing it. |
| `GATE_SLOTS`, `GATE_RATIO` | root make overrides of `MAX_TRANSLATION_GATES` and `SMC_GATE_RATIO`. Tuning knobs, unset in every profile. |
| `ROM_BRANCH_HASH_BITS_SMALL`, `ROM_BRANCH_HASH_BITS_LARGE` | the ROM block hash (`rom_branch_hash`, gpsp_config.h): 14 bits (64 KiB) on every PSP build, 16 only without `SMALL_TRANSLATION_CACHE` (other platforms, the twin's 10 MiB model). `#ifndef` overrides for the twin's sizing studies; a shipped build never sets them. |
| `DISPATCH_CACHE_BITS` | 9 (cpu.h): 512 entries per ISA. |
| `MSR_FAST_DEFAULT` | 1 (cpu_threaded.c): the start value of the run-time `msr_fast`. `MSR_FAST_DEFAULT=0` (root make) builds the same code with the fast path off, a layout-identical A/B arm. CONFIG.INI `msr_fast = 0` is the player's kill switch. |
| `IRQ_IO_FAST_DEFAULT` | 0 (cpu_threaded.c): the start value of the run-time `irq_io_fast`, before the frontend sets it from CONFIG.INI (`irq_io_fast`, default `PLAY_IRQ_IO_FAST`). |
| `ME_AFFINE_LINES`, `ME_MIDFRAME_LOG` | video.h, default 1: the Media Engine capture records the affine reference counters per line, and logs palette/OAM/VRAM written during the visible lines for the engine to apply line by line (docs/ME-MIDFRAME.md). |
| `OVERCLOCK_60FPS` | upstream's 60 fps overclock build. Untouched by this project; in no profile. |

### Frontend: `psp/fe_features.h`

Its comments keep the field logs behind each value.

| define | ships at | what it does |
|---|---|---|
| `ND_MAX_PAYLOAD` | 144 | largest reliable payload; netdrv refuses anything bigger, loudly |
| `ND_WINDOW` | 256 | ARQ window, and the per-peer reorder buffer |
| `ND_TXQ_CAP` | 384 | per-peer reliable backlog |
| `ND_RTO_MIN_US` | 200000 | retransmit floor |
| `ND_RTO_MAX_US` | 2500000 | retransmit ceiling; must not sit below what the estimator computes |
| `PLAY_INPUT_FRESH` | 1 | the low-latency pad re-peek on by default (`INPUT_FRESH=0` on `tools/build.sh` turns it off; that arm is kept for an owner call, code-health A-7) |

### Make features: what is compiled and linked

These change what is linked, so they stay make variables; `tools/flags.lock` pins
their defaults.

| variable | default | what it does |
|---|---|---|
| `GBA_LINK`, `REWIND`, `CHEATS` | 1 (both makes) | the GBA link pair, rewind and the per-game cheats menu (docs/CHEATS.md). `tools/build.sh` passes one value to both makes. |
| `LAYOUT_PIN` | *(built in, code-health A-7)* | the pinned layout (docs/LAYOUT-PINNING.md): `-ffunction-sections -DLAYOUT_PIN=1` in the root make, the hot.ord link, cold tail and layout pins in psp/Makefile, always. Both makes refuse any other value, so the pre-pinning layout (`LAYOUT_PIN=0`) cannot be built; `tools/build.sh` keeps the variable (only 1) for the manifest's `layoutPin`. The source keeps `#if defined(LAYOUT_PIN)` because the twin is unpinned unless a variant asks (dr_corpus `allpin`, `beta`). |
| `ONLINE` | 1 (psp/Makefile) | experimental online play (docs/ONLINE-TUNNEL.md), compiled in and off until Settings > Online play is turned on; `ONLINE=0` compiles it out. |
| `MGIFT` | 1 (psp/Makefile, tools/build.sh) | Mystery Gift, the Wonder Card receiver for FireRed/LeafGreen/Emerald (psp/mgift_*.c). `MGIFT=0` compiles out its objects, the Wireless > Mystery Gift row and screen, the Controls binding row, the chord and the per-frame poll; the infrastructure Wi-Fi bring-up (mgift_net.o) stays while online play is in. MGIFT=0 is a variant arm (the lock is reported, not enforced) and would need its own re-pin to ship (`main` shrinks 684 B). |
| `RFU_SCHED` | *(built in, code-health C-4)* | scheduled ticks for the emulated Wireless Adapter (docs/RFU-COUPLING.md): each console publishes its frame's adapter traffic with a tick, the partner's game gets it D = 2 frames later. Compiled into every build since C-4: no make variable, no `#ifdef`, no `tools/release.sh` version branch (stable 5.0.0 ships it, owner A-0). `tools/build.sh` accepts `RFU_SCHED=1` as a no-op so the kit recipes reproduce and refuses any other value. It changes the wire format: netdrv refuses a session with a console that is not running ticks (`ND_FEAT_RFU_SCHED`), which includes 4.5.0. Harness key `rfu_sched` = D (desktop `--rfu-sched D`, default 2 there too), 0 = raw queues for that run (a diagnostic arm). The older delivery rules it replaced (frame pace, max hold, shedding, hold, supersede) and their keys were deleted in C4-2/C4-3. |
| `ME_CATCH` | 1 in the release and harness64 profiles | links `psp/me/catcher.c` and `catcher_vec.S` into the Media Engine PRX: an exception handler that draws EPC / BadVAddr / Cause / GPRs / nearby memory / the ME mailbox into all three framebuffers on any unhandled CPU exception. The EBOOT does not change and every existing PRX symbol keeps its address (the two entry points are wrapped). Only effective when the ME boots. |
| `TGB_LAZY_TIMER` | *(built in, code-health A-7)* | psp/Makefile always adds `-DTGB_LAZY_TIMER` to the GB core's objects and refuses any value but 1. `gbcore/tgbdual/cpu.c` keeps the eager timer walk as its `#else` because the host tools build that as the reference (tools/gbref `GBREF_DEFS`, tools/gblink, the twin's GB library, gbcore/Makefile smoke). |
| `PSP_LARGE_MEMORY` | 1 (psp/Makefile); 0 in harness, lab, soak | the 64 MiB memory layout flag in the EBOOT. |
| `PSP_PIXFMT` | psp5650 (both makes) | a variable because it reaches the ME sub-make. |
| `HOT_DATA_GUARD` | 1 (psp/Makefile) | the link script that follows the core's `HOT_DATA_GUARD`. |

**The layout pins** (code-health C-3; docs/LAYOUT-PINNING.md "Pins", "Row
pins"). There are no layout pads any more: every place the layout holds is a
`pin` line per profile in `tools/layout/layout.lock`, chosen with
`LAYOUT_FLAVOUR` (the profile; a lab build with `LAB_PADS=0` takes the
release's). The regions after `main` and the one in front of it are pins since
C3-3, `.rodata` since C3-4 (`pin ro`), and the hot order's holds since C3-5
(`@pin` rows of psp/layout/hot_order.txt, `pin row_*` in the lock: the warm
tail's holes, the SMC profile's places, the ME capture's helpers, A's and B's
translator holds and B's `update_scanline`). psp/Makefile and build.sh refuse
every old `LAYOUT_PAD_*_BYTES`. A sweep (`LAYOUT_PAD_TEXT`/`_BSS`, through
`PSP_EXTRA=`, which build.sh refuses for the release profile) moves the
frontend's pins. `tools/layout/layout.lock` also records where symbols that
carry the layout land; build.sh fails a release, or a lab build with the committed
set, that differs (`LAYOUT_LOCK=0` lets a lab build through during a re-pin,
never a release). The manifest records the result as `layoutLock`, and
tools/make_release.sh packages only `release:ok`. `HOT_ORD` (default
`layout/hot.ord`) names the ordering file.

**Build plumbing, not experiments:** `HAVE_DYNAREC`, `CROSS_COMPILE`,
`FORCE_32BIT_ARCH`, `SMALL_TRANSLATION_CACHE`, `RUNTIME_JIT_CACHE`,
`FRONTEND_SUPPORTS_RGB565`, `GPSP_PROFILE`, `platform=drprof-mipsel` (the PSP's
translator as a static Linux mipsel archive for qemu, `tools/drprof/Makefile`).
`RUNTIME_JIT_CACHE` (always on for `platform=psp1`) sizes the translation caches
at startup, so one EBOOT serves every model: the SMALL tier (2 MB ROM / 384 KB
RAM code, static) is what a PSP-1000 always gets; `retro_init` tries one `malloc`
of the LARGE tier (10 MB / 384 KB) plus 20 MB of headroom and keeps the static
arrays if it does not fit. Harness builds log `EVT jit_cache tier=... reason=...`
and `EVT heap_budget`; `jit_small = 1` in `.gpsp-harness.ini` forces the SMALL
tier. `BIG_JIT=1` (the old compile-time LARGE tier) is refused by the root
Makefile.

**The SMC profile switch (ADR-0030; main.c, main.h `SMC_PROFILE`).** The
store/DMA profile (page buckets, exact-address slots, the block/writer probe and
their two takes) is compiled into every profile but the release, and runs while
`smc_blk_watch != 0` (`SMC_BLK_WATCH_DEFAULT`; the harness key `smc_watch` aims
it).  Since code-health B-4 a release does not link it at all:
`smc_prof_note_store` only records `smc_last_write_addr` (the partial
invalidation's input), `smc_prof_note_iwram/ewram` are empty, and `smc_fill_*`
zeros (main.c, rows of psp/layout/hot_order.txt) keep the removed functions'
places in the pinned warm tail.  `smc_blk_watch` itself stays (0) for
cpu_threaded.c's flush timer.  `-DGPSP_SMC_PROFILE` keeps the profile in a
release (a variant arm: the frontend's FE_SMC_PROFILE, psp/fe/input.b.inc.c,
needs the same define in FE_EXTRA to log it); `-DGPSP_NO_SMC_PROFILE` takes it
out of any core (the twin's `fr` variants).  On a PSP lab/harness build the
frontend still calls `smc_prof_take`, so a core built with
`-DGPSP_NO_SMC_PROFILE` there fails to link: that arm is for the twin.  Verify
an arm from its ELF: `smc_prof_take` is present only with the profile.

**Rig-only objects (code-health B-4).** `usb_handoff.o` (ADR-0053, the rig's
USB hand-to-PC loop) links only into GPSP_PERF_RIG builds; a player build's
harness ini can never enable it, and psp/usb_handoff.h gives it the disabled
functions (empty, `noipa` so `main`'s frame loop keeps its code).
`heap_trace.o` links only with `HEAP_TRACE=1`; otherwise psp/heap_trace.h
compiles its three calls to nothing.

---

## Measurement tools

None of these is in a release. Each is kept because a profile, a tool, a test or
the Lab names it; the "used by" column says which. `gpsp_profile.h` refuses the
ones marked "refused in a release".

### Profile defines (frontend)

| define | meaning |
|---|---|
| `GPSP_PLAYABLE` | build a binary for someone to play (ADR-0067); every `tools/build.sh` profile sets it, and `psp/Makefile` refuses a build (any goal but `clean`) whose `EXTRA_DEFS` lacks it: the bare-`make` flavour without it, whose arms only that never-shipped build compiled, was removed in code-health A-5. The host tests still compile `config_psp.c`, `fe_util.c`, `fe_evt.h` and `fe_autopilot.c` both with and without it, so those keep both arms. Among other things it points the harness ini at a filename that cannot exist, so a leftover `.gpsp-harness.ini` on a player's card is inert. |
| `HARNESS_FOLD` | derived in psp/fe/fe_priv.h, never set on the command line (setting it is an `#error`): 1 without `GPSP_PERF_RIG` (release, diagnostic), 0 in rig builds. At 1 every harness read (`HARNESS_INT`, `HARNESS_STR`, `HARNESS_FPS_X100`, `HARNESS_PRESENT`) compiles to its default (code-health C2-3; ADR-0067 amended: the same source expression in both builds, the defaults checked equal by `tools/refactor/harness_keys.py` check (b) instead of being compiled into every player's EBOOT). |
| `GPSP_KEEP_TELEMETRY` | keep the EVT logger. Without it `fe_evt()` compiles to `((void)0)` and does **not** evaluate its arguments (ADR-0067b). |
| `GPSP_PERF_RIG` | the performance harness: autopilot plus perf windows. Requires `GPSP_KEEP_TELEMETRY`. |
| `LAB_HARNESS` | the lab profile's Lab-driven harness (psp/lab_harness.c). |
| `GPSP_ROMLOAD_DIAGNOSTICS` | ROM-load instrumentation. Refused in a release. |
| `GPSP_STANDBY_NOTES` | standby/resume tracing (the Lab names it). |
| `GPSP_STALL_RECORDER` | hard-freeze bisect arm: the harness stall watch (a 0x10-priority thread that wakes once a second) in a playable build, always on at 6 s. Writes `log/stall.txt` (main-thread state, loop phase, ME mailbox) only when the main loop has not iterated for 6 s. Adds two stores per loop iteration. |
| `GPSP_CATCH_SELFTEST` | L+R+UP+TRIANGLE stores to address 0, so the `ME_CATCH` screen can be seen working once. Refused in a release. |
| `GPSP_HEAP_TRACE` | `HEAP_TRACE=1` on psp/Makefile: the heap census (psp/heap_trace.c). |
| `GPSP_MEM_BUDGET` | the memory-budget instrumentation (docs/MEMORY-BUDGET.md). |
| `JIT_COST_KEYS` | the harness ini keys for `JIT_COST`'s pieces. In no profile: Lab candidate builds add `FE_EXTRA=-DJIT_COST_KEYS`, so compare a Lab EBOOT only with one built the same way. |
| `FX_SWEEP` | with `GPSP_PERF_RIG`: the harness steps through the display effects and times the ME renderer per step (`fx_sweep_step`). |
| `ROM_HASH_CENSUS` | see below; needs the core half too. |

`ME_CATCH_NOREG=1`, `ME_PAD_RODATA=N` and `ME_PAD_BSS=N` (psp/me) are the
hard-freeze bisect's layout arms for the ME PRX, all appended after every
existing object: the first swaps the catcher's registration for the
already-imported release call (same size, nothing registered), the second moves
all of the ME's `.bss` by N (3856 reproduces the catch data addresses; 12528 with
`ME_CATCH=1` puts them at stock + 16 KB), the third moves only `_end`.

### Core diagnostics

| switch | what it measures | used by |
|---|---|---|
| `BADJUMP_REPORT` | `ms0:/badjump.txt`: registers, gate table, previous block entry; re-enables `badjump_recover`'s file append | `diagnostic`, `soak` profiles; refused in a release |
| `SMC_WRITE_HISTO` | `ms0:/smchisto.txt` every 4000 flushes: write addresses and storing pcs bucketed, plus unmappable block exits contained | root make; refused in a release |
| `XLAT_DEPTH_PROBE` | the deepest nested block translation and the lowest frame address at translation entry (`xlat_depth_max`, `xlat_sp_min`), printed by the `core_health` EVT line as `xlat_depth` / `stack_used`. Each nesting level costs ~380-430 B of the 256 KB main-thread stack. | `soak`, `diagnostic`; refused in a release |
| `IRQ_INTEGRITY_CHECK` | snapshots r0-r14, CPSR and the return address at every IRQ entry and compares them at the matching return; a mismatch appends to `ms0:/irqchk.txt` and dumps guest RAM for the first two. `IRQ_INTEGRITY_SUMMARY` adds a heartbeat line every 16384 returns (PPSSPP only). It also compiles out the assembler MSR fast path (`MSR_FAST_ON` in `mips/mips_stub.S`), so soak and diagnostic builds run mode switches through C. | `soak`, `diagnostic`; refused in a release |
| `LAB_LOCKSTEP` | the Lab gate's lockstep twin: a per-instruction trace hook (`trace_instruction` -> `lab_trace`, mips/mips_emit.h) that loads each opcode the way `EXEC_STALE_CHECK` does, so `SMC_IMM_PATCH` sites compare correctly, and a 16x RAM-cache size for `SMC_REUSE` (gpsp_config.h) | twin only (the Lab's gate) |
| `STALE_CHECK` | snapshots the guest words of every translated IWRAM block and reports a block still live after its source changed without an SMC event (`ms0:/stale.txt`). `STALE_DISPATCH_ONLY` restricts the per-dispatch work to the block entered; `STALE_CHECK_ALL_ENTRIES` routes every RAM-bound exit through the dispatcher so every entry is seen (changes timing); `STALE_ABORT` makes a stale entry abort (the twin/corpus oracle's "assert" kind). Far too slow for hardware. | PPSSPP; refused in a release |
| `EXEC_STALE_CHECK` | every executed RAM instruction re-reads its guest opcode and compares it with the one it was translated from; counts to stderr (`EXEC_STALE_ABORT=1` aborts on the first). The 0-hit counts behind the `SMC_SAME_*` verdicts. | twin |
| `ROM_HASH_CENSUS` | walks `rom_branch_hash` at every 10th heartbeat and every other `core_health` EVT and logs `EVT rom_hash` (chain depths, buckets used, walk cost). Both halves or it does not link: `CORE_EXTRA="EXTRA_CFLAGS=-DROM_HASH_CENSUS" FE_EXTRA=-DROM_HASH_CENSUS`. Cold code: the arm's layout differs from the lab's. | in no profile |
| `SMC_CLASS_PROBE` | classifies every SMC trap by writer shape to `ms0:/smcclass.txt` | root make |
| `SMC_WRITER_PROBE` | dumps the distinct ARM block-store shapes `smc_writer_safe_range()` is asked about to `log/writer.txt` | root make |
| `SMC_FALLBACK_STATS` | counts why SMC traps fall back to a full RAM flush (`EVT core_health smcfb=`) | root make, tools/drprof |
| `SMC_RETIRE_WINDOW_CHECK`, `SMC_RETIRE_LOCAL_CHECK`, `ENTRY_GATES_RANGE_CHECK` | also walk what the bound skips and count (twin: abort on) a live block it would miss | root make, twin |
| `XLAT_SPLIT_DIAG` | the translator's scan/emit time split | root make |
| `TRACE_INSTRUCTIONS`, `TRACE_REGISTERS`, `TRACE_EVENTS`, `PC_RING` | interpreter/dynarec traces (`PC_RING`: the last 256k instructions, dumped when `$PC_RING_PC` is entered with r1 negative) | root make, twin |
| `RTC_PIN=<epoch>` | fixed RTC, so boot is deterministic across runs | gate-layout apparatus below |
| `STATE_HASH_TRACE` | `ms0:/statehash.txt`: per-frame ticks, PC, IWRAM and EWRAM hashes; `STATE_DUMP_LO/HI` add raw dumps | gate-layout apparatus |
| `UPDATE_TRACE_LO/HI` | `ms0:/utrace.txt`: every `update_gba` entry and every SMC event in the frame window; `UTRACE_DUMP_T/T0` dump RAM at exact tick values | gate-layout apparatus |
| `STALE_STACKNOTE` | log IWRAM translations above 0x03007000 (H&S runs ARM routines copied onto the stack) | gate-layout apparatus |
| `DRPROF_HW` | phase word `reg[40]` + a 1 kHz sampler thread; `EVT drprof` windows. Root make **and** `-DDRPROF_HW` frontend. PPSSPP: hash-identical to base, +4 % cost. | `GBADHOC-DRPROF` rig; refused in a release |
| `DRPROF_TWIN` | translation-time class map + zone markers for the qemu plugin; emitted code unchanged | twin only; refused in a release |
| `XS_COST_PROBE` | `XS_COST` / `RS_COST` counters on the twin's exit line (xs_blocks_current and smc_retire_span work) | twin VDEFS |
| `SMC_COST_VERIFY` | runs the reference `xs_blocks_current` and the retired-tag table's linear search beside the fast ones; `SMC_COST_VERIFY xs_mismatch= rt_mismatch=` on exit (0 on Hot Wheels, Doom II, Duke, Ice Nine, Payback) | twin VDEFS |
| `SMC_REUSE_DEBUG` | the twin's self-check of `SMC_REUSE`'s contract (tools/drprof/pcarg_check.py) | twin; refused in a console build |
| `JIT_CODE_CHECK` | zone asserts on every record and every lookup return | twin/desktop; refused in a release |
| `JIT_CODE_AUDIT` | shadows both code zones; flags any code word changed without a record (0 on 7 fixtures + soak) | twin only |
| `JIT_SYNC_STATS` | counts of the original cache-sync path | twin only; refused in a release |
| `JITCOH_PSP_CACHE` | runs the PSP cache-sync code against hooked kernel calls (docs/JIT-COHERENCY.md) | tools/jitcoh |
| `SPIN_SKIP_VERIFY` | never skips; checks at the next event that registers and RAM/VRAM/OAM/palette/IO are unchanged | twin oracle |
| `SMC_BLOCK_EXACT` | the corpus oracle's exact-block class | tools/drprof/dr_corpus.py |
| `GPSP_TEST_GAMEPAK_BUDGET` | builds the ROM page cache's PSP branch for a host test | tools/tests/test_gamepak_residency_budget.c |
| `LINKBENCH`, `LINKBENCH_AWFIX` | the link bench's FIFO counters (docs/GBA-LINK-FEASIBILITY.md) | tools/linkbench |
| `RFU_FLIGHT` | the RFU flight recorder, live where its dump can be read (lab) | lab build |
| `RAM_CACHE_KB` | the RAM code cache size for the twin's sizing studies | twin only |
| `XLAT_NO_LIMITS`, `XLAT_NO_GATEMAP`, `XLAT_NO_EXITPF`, `XLAT_NO_RAMEND`, `XLAT_NO_DCLEAR`, `XLAT_NO_SCANFN` | switch one `XLAT_FAST` piece off (root make `XLAT_NO=PIECE[:PIECE...]`) | GBAdhoc-Lab `analysis sweep --xlat-pieces` (backend/analysis/sweep.py, twin.py); `XLAT_NO_EXITPF`'s line is mutant-patch context (tools/drprof/mutants) |
| `JIT_COST_NO_SCANWIN` | ablation of `JIT_COST`'s windowed gate scan | tools/drprof/mutants (patch context) |
| `SMC_BLOCK_SAME` | (with `SMC_BLOCK_EXACT`) a block-store word that hits code but leaves it unchanged is skipped | root make; tools/drprof/dr_corpus.py class `CLS_H` |
| `TIMER_LAZY` | prototype, guest-visible: timers with no IRQ and no cascade stop stopping the CPU (docs/GBA-LINK-MIRROR.md section 26); run-time key `timer_lazy` | root make; tools/drprof/dr_corpus.py what-if `tlazy` |
| `GBALINK_LEAN_OUTLINE` | the four lean cable hooks (serial.h) out of line | `GBALINK_LEAN_OUTLINE=1 tools/build.sh`; tools/layout/layout_lock.py exempts it |
| `FE_INI_DOC_LEGACY`, `SC_HOST_TEST` | host-test hooks | tools/tests |
| `FE_PNG_LOW_DEPTH` | 1/2/4-bit indexed screenshots (off in every console build) | tools/run_host_tests.py builds both depths |
| `SMC_EVTRACE` | one line per SMC event (writer, word, retirements, fallback reason) to `$SMC_EVT_FILE` between frames `$SMC_EVT_LO..HI` | twin VDEFS; tools/drprof/dr_profile.sh forwards the variables |
| `JIT_CODE_AB` | the original sync model compiled in beside the discipline; harness key `jit_code_mode` selects it. Oracle and PPSSPP IDENTICAL in every mode. | root make, harness; tools/drprof/jc_build_hw.sh, jc_variants.sh; refused in a release |
| `LAYOUT_PAD_TEXT` / `LAYOUT_PAD_BSS` | hardware layout sweeps: TEXT moves the pins fe_head, fe_common, fe_tail, core and ro N bytes (tools/layout/pins.awk `sweep`), so all code after main and A's .rodata tables move N mod 8 KiB; BSS links `psp/layout_pad.S` first so every object's bss moves N | `PSP_EXTRA=`; refused with `release` |

`DRPROF_NEGCTL` (+1 cycle per Thumb instruction) is the twin oracle's negative
control: it must FAIL the oracle, and it does on all 7 fixtures.

### Oracle mutants

Each breaks one rule on purpose, to prove an oracle or a test catches that class
of bug. They are never in a build that is handed to anyone.

| mutant | breaks | caught by |
|---|---|---|
| `SPIN_SKIP_MUTANT_REGS`, `SPIN_SKIP_MUTANT_STORE`, `SPIN_SKIP_MUTANT_INSKIP` | drops `SPIN_SKIP`'s register rule / allows stores / drops the in-skip check | twin oracle (`tools/drprof/synth/spin_inskip.s`) |
| `SMC_SAME_SKIP_MUTANT_NOCHECK` | trusts any covering block | `EXEC_STALE_CHECK` (111k stale executions on Doom, 600 f) |
| `SMC_SAME_ADAPT_MUTANT_NOREC` | skips without a recorded translation | `tools/drprof/synth/xs_norec.s` |
| `XS_WALK_PAIR_MUTANT` | the paired tag walk | `tools/drprof/synth/xs_pair.s` |
| `SMC_STM_RANGE_MUTANT_LASTWORD`, `SMC_STM_CHAIN_MUTANT`, `SMC_STM_CHAIN_MUTANT_NOPENDING`, `SMC_STM_CHAIN_MUTANT_NOFILTER`, `SMC_STM_AHEAD_MUTANT` | the block-store coverage rules | `tools/drprof/synth/stm_*.s` (root make sets them) |
| `SMC_COVERAGE_MUTANT_SKIP_LAST`, `SMC_COVERAGE_MUTANT_BLOCK_IGNORE` | the SMC coverage checks | root make (smc-coverage) |
| `VX_DMA_NOTE_MUTANT` | VRAM_EXEC's DMA note | `tools/drprof/synth/vram_dma.s` |
| `JIT_CODE_AUDIT_NEGCTL` | drops one code-write record | `JIT_CODE_AUDIT` (60,672 on H&S heavy) |
| `ME_WMAP_MUTANT` | the ME write maps' markers | tools/tests/run_me_wmap_tests.sh |
| `SMC_RETIRE_LOCAL_MUTANT` | `smc_back_note` forgets the last chunk of every block | `SMC_RETIRE_LOCAL_CHECK` (tools/drprof/dr_corpus.py `m_rl_last`) |
| `ENTRY_GATES_RANGE_MUTANT` | the entry-gate harvest range drops the upper half of the code range | `ENTRY_GATES_RANGE_CHECK` (tools/drprof/dr_corpus.py `m_eg_last`) |
| `SMC_IMM_PATCH_MUTANT_ONESITE` | `SMC_IMM_PATCH` rewrites only the first site of a learned word | `EXEC_STALE_CHECK` (1169 hits on Doom, 162 on Ice Nine; inert on Duke, whose words have one site each) |
| `SMC_IMM_PATCH_MUTANT_ALU` | the first site's ALU immediate written with bit 0 flipped, its opcode load right (invisible to `EXEC_STALE_CHECK`) | `IMMP_VERIFY` (rides on `EXEC_STALE_CHECK`; 56639 / 49637 / 70314 hits on Doom / Duke / Ice Nine) |
| `SMC_REUSE_IMMP_MUTANT` | drops the `SMC_REUSE` x `SMC_IMM_PATCH` interlock (R1 no record, R2 no revival) | twin oracle self-test; its only proof (no recorded run), so kept |
| `REWIND_MUTANT=n` | a store path that forgets the rewind's written-page map | tools/rewind_test.py |

### The ROM-residency A/B apparatus (2026-09-26)

Harness keys in `.gpsp-harness.ini`, read by `tools/build.sh harness64` EBOOTs
(`harness` pins the 32 MiB layout and cannot hold a 32 MiB cart). All six were
checked bit-identical to the default over 9,270 post-load frames of
`unbound_double_high` in PPSSPP, so each arm differs from the control only in the
hardware variable it names. Protocol: docs/ROM-RESIDENCY.md.

| key | effect |
|---|---|
| `rom_cap = N` | ROM page-cache cap in 1 MiB blocks (1..32), no probe. `32` holds a 32 MiB cart whole on a 64 MiB console |
| `swap_stubs = 1` | a resident cart still gets the paged-ROM load stubs (NULL-page check), so its JIT code and layout match a paged run exactly |
| `cache_paranoid = 1` | every JIT cache sync becomes a full D-cache writeback-invalidate plus full I-cache invalidate |
| `rom_ballast_kb = N` | hold N KiB of heap before the ROM cache, so the blocks land higher |
| `jit_coherency_scan = N` | every N frames, count RAM-translation-cache words whose cached view differs from memory: `EVT jit_coh` |
| `shash = 1` | one line per frame to `log/shash.txt`: audio hash, r0-r15/CPSR, IWRAM, EWRAM, I/O, palette, OAM, VRAM hashes. `shash_dump_from/_to` add raw dumps. Independent of `vhash` (harness builds only) |

### The 2026-09-24 gate-layout A/B apparatus

`RTC_PIN`, `STATE_HASH_TRACE`, `UPDATE_TRACE_LO/HI` and `STALE_STACKNOTE` above,
passed through `CODE_DEFINES='-D...'` on the root make; each is refused in a
release. With gate exits skipping the cycle check, no partial retirement and
`RTC_PIN`, the one-gate and two-gate layouts are timing-identical. Before the
gate-word tagging fix they diverged at H&S frame 23100 in exactly one mixed
sample (stale `adds sb, r6, sb, asr #23` at 0x03001688); after it they are
bit-identical over 1001 frames (audio `84b2bbff`). The arms that answered this
question are under Removed.

---

## Removed

Deleted in 4.6.0: rejected, superseded or spent, and in no oracle, mutant or Lab
script. The code is in the 4.5.0 tag. The two defects found while first
compiling this list (comment blocks attributed to the wrong `ifeq`, and an
`SMC_GATE_PROMOTE_HITS` threshold the code never had) were fixed then.

| switch | what it was |
|---|---|
| `GATE_NOCHECK`, `GATE_ONLY_FULLFLUSH`, `GATE_HIGH_ONLY`, `NO_GATE_TAG_FIX`, `NO_BL_FIX` | The 2026-09-24 gate-layout A/B arms: gate exits past the cycle check, endpoint gates without partial retirement, the one-gate layout, and the pre-fix behaviour of the gate-word tag and BL fixes. Their question is answered above. |
| `SMC_REUSE_ARMING` | bb8b7b2's arming window for `SMC_REUSE`, kept as a cost knob. The spare invariant made reuse exact everywhere, so no arming was left to do. |
| `SMC_SKIP_SAME` | **White-screens Heart & Soul at boot** — the idempotent-store compare is wrong. Measured dead on the merits too: at the H&S hot word 0x0300168c the stored value changed 11,613 times against 24 identical, so a working filter would remove 0.2 % of the flushes. `SMC_SAME_SKIP`, which compares what each translation read, is the idea done right. |
| `SMC_PARTIAL` | Superseded by `SMC_PARTIAL_SAFE`. Its block-copy detector is the ancestor of the current writer fingerprint. |
| `SMC_PARTIAL_SAFE_FRAMEFULL` | One full flush per frame regardless. Never measured; no comment in the Makefile. |
| `SMC_PARTIAL_SAFE_NO_TRAMP` | Selective retirement without the trampoline. Never measured; no comment. |
| `SMC_PARTIAL_DIRECT_GATE` | Patch the gate fall-through directly instead of through the dispatcher. Never measured; no comment. |
| `SMC_PARTIAL_SAFE_CONTROL` | The A/B control arm: selective invalidation off, everything else in place. |
| `SMC_GATES_CODED` | Demands the write address itself already be a block start, which rejects `0300168c` because at the moment of the write that address is *interior* to its block. 59.9 → 46-58 fps. |
| `SMC_GATES_SNAP` | Snaps backwards to the block head: valid, but the block starting at that head still spans the SMC region, so isolation is lost. 1.43M flushes, 31-48 fps, against 116k and a locked 59.9 for add-only. |
| `SMC_GATES_SNAPF` | Snap the gate *forward* to the first proven boundary at or after the write, which is the only variant designed to keep validity **and** isolation. Never measured. The most interesting unexplored option here. |
| `SMC_GATES_CLUSTER` | Add-only plus 2.0.2's cluster grouping, without its eviction — keeps the half that cut dispatcher lookups (196k → 59k) and drops the half that crashed H&S. Never measured on hardware. |
| `SMC_SCAN_SPCLAMP` | End `scan_block` at the stack pointer instead of the top of IWRAM, so scans stop tagging the live stack as code (10122 flushes measured in one battle from exactly that). Never measured. Plausible performance win. |
| `SMC_SP_CHECKED` | Send SP-based block stores down the general path so their final word reaches the SMC check; Thumb `PUSH {..., LR}` also uses the checked helper for LR. Never measured. Does not check every word in a multiword store, so it is only a partial coverage fix. Likely costs speed on a hot memory path; measure on hardware. |
| `STATIC_ALU_PC` | root make (`STATIC_ALU_PC=1`, MIPS only; needs `DISPATCH_CYCLE_CHECK`) `add pc, pc, #imm` / `sub pc, pc, #imm` with S clear (any condition) jumps to a constant (instruction + 8 +/- imm). Translated as the direct branch a `b`/`bcc` to that address gets, instead of an indirect jump through `mips_indirect_branch_arm` (dispatch-cache probe or lookup on every taken pass). It is always linked as an external exit to the block that starts at the target, which is the block the dispatcher found, so the scan, block extents and cycle-update points do not change. Cycle charging matches (conditional: neither path charges the pending count; unconditional: both do, then both run update_gba with the target when the budget is spent). Not converted: S set, an unaligned target, a target in another region, more than 8 in one block. `STATIC_ALU_PC_MUTANT` (oracle test) biases the target by one word. cpu-levers 2026-10-26. Off by default. Guest state is bit-identical while the RAM translation cache is not under pressure (twin, Duke with an 8 MiB RAM cache: 600 f identical). At the shipped 512/384 KiB the different code size moves full-flush timing, which moves gated block layouts (Duke diverges intermittently from f54, reconverges), the same class as any codegen change. Twin: Doom -0.36 %, Duke -1.04 % core work (disp -7.8k / -21.6k host instructions per frame). The mutant is caught on Doom and Duke. |
| `NO_GAME_SPEED_HINTS`, `NO_GAME_IDLE_HINT`, `NO_GAME_GATE_HINTS` | Ignore the game table's idle-loop and gate seeds. `gba_memory.c` keeps what the twin study found them worth. The table stays. |
| `XLAT_CENSUS`, `XLAT_REUSE_SIM`, `SMC_DIFF_CENSUS`, `XLAT_PURE_PROBE`, `SMC_EVTRACE_XLAT` | Code-health A-2. One-off twin studies (2026-10-27/28) sizing translation reuse, translation purity and SMC immediate rewrites (the levers they sized, `SMC_REUSE`, `XLAT_PURE` and `SMC_IMM_PATCH`, carry their own notes). No tool or Lab script built them. |
| `IDLE_STATS`, `IDLE_VERIFY` | Code-health A-2. Twin counters/oracle for the game table's idle branch. Finding kept in `gba_memory.c` (Advance Wars' entry is not a wait). `SPIN_SKIP_VERIFY` stays. |
| `SMC_WORK_STATS`, `SMC_WORK_WINDOWS` | Code-health A-2. Twin dumps of the SMC work counters, used once to fit `DMA_ADAPT_V2`'s prices. The counters stay under `DMA_SMC_ADAPT`. |
| `CORE_PHASE_FORCE`, `LAYOUT_PROBE_PAD` | Code-health A-2. A pinned `core_phase` for one measurement build; a twin cache-address shift (layout-dependence probe). |
| `PERF_TEST`, `RFU_DEBUG`, `SERIALPROTO_DEBUG`, `REGISTER_USAGE_ANALYZE`, `MEMORY_STATS_ANALYZE` | Code-health A-2. Upstream gpSP's libretro perf counters, debug printfs and interpreter counters, never built here. The debug-print, memory-stats and register-usage call sites stay as no-op macros. |
| `JIT_COST_NO_PUBINL`, `JIT_COST_NO_SCANCOND` | Code-health A-3. `JIT_COST` ablations: the kernel cache calls instead of user-mode line ops at publish (the run-time key `jit_pub_inline = 0` still selects them), and the arm_set_condition switch instead of the flag-set table in the fast scan. The table's own mutant (`jc_scancond_bit7.patch`) stays. |
| `DMA_ADAPT_TIE_FLUSH` | Code-health A-3. `DMA_ADAPT_V2` with ties going to the flush: Mario Golf left retire on a 7 % flush probe and never came back (-3.6 % vs -5.0 %), TGR gained nothing (the finding is in the comment above `da2_cost`). |
| `SMC_REUSE_WHOLE_I` | Code-health A-3. A hardware A/B arm: the whole I-cache invalidated on a virtual (`SMC_REUSE`) flush as well. |
| `SMC_UNTAG_MARKS_ONLY` | Code-health A-3. `SMC_SINGLE_UNTAG` lifting only interior marks, not retired blocks' own tags. |
| `TGB_FAST_TILE` | Code-health A-3. GB tile rows decoded by a 1 KiB table: exact, but no gain on hardware (gbp-c2 vs gbp-b2, 13/13 "same", mean ~+0.7 % worse; docs/GB-CORE-PERF.md). |
| `DR2NFSU_MUTANT_WORDTAG` | Code-health A-4. Reverted the dr2-nfsu per-halfword tag fix (the "TAG EACH HALFWORD" comment in `cpu_threaded.c`) to validate the checker; no tool or Lab script set it, and its corpus arm `m_nfsu_word_t` is gone. The question is answered by the real bug: `EXEC_STALE_CHECK` found the unfixed hole on NFSU (2 hits at 030066dc, 0 on the fixed build, commit 9314946b), and `SMC_IMM_PATCH_MUTANT_ONESITE` still proves that checker on the same class (stale code executed). |
| `VID_TRIPLE`, `GPSP_NO_VID_TRIPLE` | Code-health A-7. Triple buffering is unconditional in psp/video_psp.c (three framebuffers; the fast-forward black-bar artifact is resolved by `g_fb_filled` plus `vid_swap()`'s display-ownership read-back, docs/FF-ARTIFACT-FIX.md). The 2.0.3 double-buffered `sceGuSwapBuffers` arm, which no profile built, is gone. |
| `PLAY_FF_FLIP_PACE`, `GPSP_NO_PLAY_FF_FLIP_PACE` | Code-health A-7. Fast-forward presentation pacing (docs/FF-PRESETS.md) is `g_ff_flip_pace`'s initial 7 in psp/fe/pacing.a.inc.c: bit 0 no early flip over an unlatched one under 3x, bit 1 the Smooth/Unlimited hold, bit 2 3x through the draw gate under a 3-frames-per-vblank ceiling. The harness key `ff_flip_pace` still sets it. |
| `XLAT_THUMB_NO_UNSWITCH` | Deleted after 5.0.0-beta.6 (ablation study, 2026-11-20). An empty asm on `ram_region` kept psp-gcc 15.2 -O3 from unswitching `translate_block_thumb`'s loop, which had compiled the Thumb decoder twice (37.7k instructions) and spilled `translation_ptr` (1545 stack stores). The compiler no longer unswitches that loop (one copy, about 24.3k instructions, 865 stack stores with the switch off), so the switch saved nothing, and with it on the build failed its own spill guard (866 > 700). The guard, `tools/xlat_spill_guard.sh`, went with it. It never changed the code the dynarec emits. |

Files removed with no switch of their own: `netdrv/transport_inet.{c,h}` and its
psp/Makefile rule (code-health A-1): a sceNetInet netdrv backend that no `OBJS`
list ever linked; Mystery Gift owns its socket in `psp/mgift_net.c`.

---

## The rule for adding one

A switch that ships goes in `gpsp_features.h` (`psp/fe_features.h` for the frontend),
and only there, with `tools/flags.lock` updated in the same commit and a row in
**Ships** above. A measurement tool needs three things or it is an experiment
waiting to be deleted:

1. A comment **immediately above its own `ifeq`** (or its `#if`), saying what it
   does and what it would prove.
2. A row under **Measurement tools** naming the profile, tool, test or Lab job
   that uses it, and the measured number once there is one.
3. A `gpsp_profile.h` check if it must never reach a release, or if it silently
   shadows another switch.
