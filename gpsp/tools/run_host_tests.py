#!/usr/bin/env python3
"""run_host_tests.py -- THE host test command.

    python tools/run_host_tests.py [--json PATH] [--only NAME ...] [--strict]

Every host-runnable test in one place, with one rule: a suite that cannot run
says so, by name and with a reason.  Nothing is allowed to disappear quietly.

WHY THIS EXISTS.  The suites were four separate scripts plus three test files
with no runner at all (test_perf_rig.c, test_video_buffers.c,
test_mgift_profiles.c were documented in docs/ and invoked by hand), so
"the host tests pass" meant whichever ones the person remembered.  Worse, a
suite that could not build looked identical to one that had no failures.

TWO ENVIRONMENT PROBLEMS IT SOLVES, both specific to this repo on Windows:

  * There is no native gcc.  The only C compiler is inside WSL, so a suite that
    compiles something is re-run there.  Paths are translated; nothing else
    about the suite changes.
  * A git worktree's .git file holds a WINDOWS path, which git inside WSL
    cannot resolve -- so a suite that shells out to `git show` for a baseline
    fails with exit 128 in every worktree.  The baseline is therefore extracted
    HERE, with the Windows git that can see it, into a directory handed to the
    suite as GBADHOC_BASELINE_DIR.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]

PASS, FAIL, SKIP = "pass", "fail", "skip"
# A sanity bound on the registry, not a budget.  It used to be 30, and the
# cap pushed unrelated tests into shared `a && b && c` suites: a failure was
# reported under another test's name and hid every test chained after it
# (4.6.0-beta.4 shipped with rtc_clock, state_delete, sleep_q, fe_share and
# ini_doc never run, behind a brittle wiring check in fe_ini_bounds).  One
# suite per subject; older comments that say "here for the suite cap"
# describe where a test came from, not a rule.
MAX_HOST_SUITES = 96


# --------------------------------------------------------------- environment
def have(cmd: str) -> bool:
    return shutil.which(cmd) is not None


def native_cc() -> str | None:
    for c in ("cc", "gcc", "clang"):
        if have(c):
            return c
    return None


def wsl_available() -> bool:
    if not have("wsl"):
        return False
    try:
        r = subprocess.run(["wsl", "-e", "sh", "-c", "command -v gcc"],
                           capture_output=True, timeout=60)
        return r.returncode == 0
    except Exception:
        return False


def wsl_path(p: Path) -> str:
    """C:\\a\\b -> /mnt/c/a/b.  wslpath is authoritative when present."""
    try:
        r = subprocess.run(["wsl", "-e", "wslpath", "-a", str(p).replace("\\", "/")],
                           capture_output=True, text=True, timeout=60)
        if r.returncode == 0 and r.stdout.strip():
            return r.stdout.strip()
    except Exception:
        pass
    s = str(p).replace("\\", "/")
    if len(s) > 1 and s[1] == ":":
        return "/mnt/" + s[0].lower() + s[2:]
    return s


class Env:
    """How to run a shell command that may need a C compiler."""

    def __init__(self) -> None:
        self.cc = native_cc()
        self.wsl = False if self.cc else wsl_available()

    @property
    def can_compile(self) -> bool:
        return bool(self.cc) or self.wsl

    def why_not(self) -> str:
        return ("no C compiler: none of cc/gcc/clang on PATH, and WSL is "
                "unavailable or has no gcc")

    def run_path(self, p: Path) -> str:
        """A path spelled the way commands from run() will see it."""
        return wsl_path(p) if self.wsl else str(p)

    def run(self, shell_cmd: str, extra_env: dict[str, str] | None = None,
            timeout: int = 900) -> subprocess.CompletedProcess:
        env = dict(os.environ)
        if extra_env:
            env.update(extra_env)
        if self.wsl:
            exports = ""
            if extra_env:
                exports = "".join(
                    "export %s=%s; " % (k, shlex.quote(
                        wsl_path(Path(v)) if os.path.isabs(v) else v))
                    for k, v in extra_env.items())
            cmd = ["wsl", "-e", "sh", "-c",
                   "cd %s && %s%s" % (shlex.quote(wsl_path(REPO)), exports, shell_cmd)]
            return subprocess.run(cmd, capture_output=True, text=True,
                                  timeout=timeout)
        if self.cc and self.cc != "gcc":
            shell_cmd = re.sub(r"\bgcc\b", self.cc, shell_cmd)
        return subprocess.run(["bash", "-c", shell_cmd], cwd=str(REPO), env=env,
                              capture_output=True, text=True, timeout=timeout)


# ------------------------------------------------------------------ baseline
# run_rom_load_tests compares the current ROM loader against a fixed commit.
BASELINE_COMMIT = "ecdd8bcfa7396a41523bcf3d4230d3f1ee99da7f"
BASELINE_FILES = ("psp/config_psp.c", "psp/config_psp.h", "gba_memory.c")


def extract_baseline(dest: Path) -> tuple[bool, str]:
    """Materialise the baseline files with the git that can actually see the
    repo.  Returns (ok, detail)."""
    try:
        subprocess.run(["git", "cat-file", "-e", BASELINE_COMMIT + "^{commit}"],
                       cwd=str(REPO), capture_output=True, check=True)
    except Exception:
        return False, "baseline commit %s is not in this repository" % BASELINE_COMMIT[:12]
    for rel in BASELINE_FILES:
        try:
            blob = subprocess.run(["git", "show", "%s:%s" % (BASELINE_COMMIT, rel)],
                                  cwd=str(REPO), capture_output=True, check=True)
        except subprocess.CalledProcessError:
            return False, "baseline lacks %s" % rel
        out = dest / rel
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(blob.stdout)
    ok, gb_detail = extract_gb_baseline(dest / "gb")
    if not ok:
        return False, gb_detail
    return True, "extracted %d files at %s; %s" % (
        len(BASELINE_FILES), BASELINE_COMMIT[:12], gb_detail)


# run_gb_tests proves single-player GB/GBC bit-identical to the 3.0.0 release
# (gbcore/tests/bitident.c): the whole GB core and adapter of that commit.
GB_BASELINE_COMMIT = "696ad10a21d92e83400d5fb45a2856e6032d2824"
GB_BASELINE_PATHS = ("gbcore", "frontend-common/fe_console.h")


def extract_gb_baseline(dest: Path) -> tuple[bool, str]:
    try:
        names = subprocess.run(
            ["git", "ls-tree", "-r", "--full-tree", "--name-only", GB_BASELINE_COMMIT,
             *GB_BASELINE_PATHS], cwd=str(REPO), capture_output=True,
            check=True, text=True).stdout.split()
    except Exception:
        return False, "GB baseline commit %s is not in this repository" % GB_BASELINE_COMMIT[:12]
    for rel in names:
        blob = subprocess.run(["git", "show", "%s:%s" % (GB_BASELINE_COMMIT, rel)],
                              cwd=str(REPO), capture_output=True, check=True)
        out = dest / rel
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(blob.stdout)
    return True, "GB baseline %d files at %s" % (len(names), GB_BASELINE_COMMIT[:12])


# -------------------------------------------------------------------- suites
SDK_CACHE = REPO / ".sdk-include" / "sdk"


def psp_sdk_include() -> Path | None:
    """The PSP SDK headers.

    Two suites include production PSP code (psp/video_psp.c, psp/mgift_net.c),
    so they need <pspkernel.h> and friends.  Those headers live in the pspdev
    docker image, so they are cached once into .sdk-include/ (gitignored, about
    1 MB) and reused.  Only the sdk/ subtree: pspdev's psp/include is a full
    newlib tree, and putting that on the path makes assert() resolve to newlib's
    __assert_func, which then fails to link against glibc.
    """
    if (SDK_CACHE / "pspgu.h").exists():
        return SDK_CACHE
    for cand in (os.environ.get("PSPDEV", ""), "/usr/local/pspdev"):
        if cand and (Path(cand) / "psp/sdk/include/pspgu.h").exists():
            return Path(cand) / "psp/sdk/include"
    if have("docker"):
        try:
            SDK_CACHE.parent.mkdir(parents=True, exist_ok=True)
            env = dict(os.environ, MSYS_NO_PATHCONV="1", MSYS2_ARG_CONV_EXCL="*")
            subprocess.run(
                ["docker", "run", "--rm",
                 "-v", "%s:/out" % SDK_CACHE.parent, "pspdev/pspdev",
                 "sh", "-c", "cp -r /usr/local/pspdev/psp/sdk/include /out/sdk"],
                capture_output=True, timeout=300, check=True, env=env)
            if (SDK_CACHE / "pspgu.h").exists():
                print("sdk: cached PSP SDK headers into %s" % SDK_CACHE)
                return SDK_CACHE
        except Exception as e:
            print("sdk: could not cache headers from the pspdev image (%s)" % e)
    return None


def suites(env: Env, baseline: Path | None):
    """name -> (needs_compiler, precondition() -> reason|None, shell command)"""

    def no_baseline():
        return None if baseline else "baseline unavailable (see log)"

    def no_sdk():
        return None if psp_sdk_include() else (
            "PSP SDK headers unavailable: not on this host, and they could not "
            "be cached from the pspdev docker image")

    sdk_path = psp_sdk_include()
    # Commands run with the repo as cwd, and under WSL a Windows absolute path
    # is meaningless -- so express the include as a repo-relative path whenever
    # it lives inside the tree (which the cached copy always does).
    if sdk_path is None:
        sdk = "/nonexistent"
    else:
        try:
            sdk = sdk_path.relative_to(REPO).as_posix()
        except ValueError:
            sdk = env.run_path(sdk_path)
    return [
        # name, needs_cc, precondition, command
        ("smc_safety", True, lambda: None,
         "gcc -Wall -Wextra -O1 -o /tmp/t_smc tools/test_smc_safety.c && /tmp/t_smc"),

        # Every SPSC ring publish/release behind its compiler barrier, and
        # the Mystery Gift game gate: exactly the cart's codes, before Wi-Fi.
        ("spsc_mg_wiring", True, lambda: None,
         "python3 tools/tests/test_spsc_mg_wiring.py"),

        ("ff", True, lambda: None,
         # + the low-latency tier-1 policy (docs/LOW-LATENCY.md): the
         # production wait/present code in a model of the vblank, GE and ME
         "python3 tools/run_ff_tests.py && "
         "python3 tools/tests/test_lowlat_policy.py"),

        # The browser's favourites list (roms/favourites.txt): in-place parse,
        # hashed lookup, add/remove compaction, serialise, and the full-list /
        # full-pool / oversized-file edges.  Pure code shared with the PSP.
        # Also its sibling beside it on the stick, linkmode.txt, with the
        # link table and the room names (docs/GBA-LINK-UI.md): the suite
        # cap is 30, so the two browser-side files share one suite.
        ("fe_favs", True, lambda: None,
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
         "-fsanitize=address,undefined -Ifrontend-common "
         "-o /tmp/t_fe_favs tools/test_fe_favs.c && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_fe_favs && "
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
         "-fsanitize=address,undefined -Ifrontend-common "
         "-o /tmp/t_link_mode tools/test_link_mode.c && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_link_mode && "
         # ...and the browser's non-ASCII file names (psp/text_fold.h,
         # issue #19): the display fold and the FAT long/short name choice.
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
         "-fsanitize=address,undefined "
         "-o /tmp/t_text_fold tools/tests/test_text_fold.c && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_text_fold && "
         # ...and the screenshot PNG writer (frontend-common/fe_png.c, issue
         # #13): every test frame decoded by Python's zlib (and Pillow when
         # present) back to the exact pixels; plus the screenshot file name.
         "rm -rf /tmp/t_png && mkdir -p /tmp/t_png && "
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
         "-fsanitize=address,undefined -Ifrontend-common "
         "-o /tmp/t_fe_png tools/tests/test_fe_png.c frontend-common/fe_png.c "
         "frontend-common/fe_util.c && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_fe_png /tmp/t_png && "
         "python3 tools/tests/check_png.py /tmp/t_png && "
         "rm -rf /tmp/t_png4 && mkdir -p /tmp/t_png4 && "
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror -DFE_PNG_LOW_DEPTH "
         "-fsanitize=address,undefined -Ifrontend-common "
         "-o /tmp/t_fe_png4 tools/tests/test_fe_png.c frontend-common/fe_png.c "
         "frontend-common/fe_util.c && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_fe_png4 /tmp/t_png4 && "
         "python3 tools/tests/check_png.py /tmp/t_png4 && "
         # ...and the zero-heap streamer of the "As displayed" screenshots
         # (fe_png_stream): both sizes, row order, CRCs and Adler-32 by an
         # independent decoder; then the same frames with every allocation
         # inside the streamer counted (must be none).
         "rm -rf /tmp/t_pngs && mkdir -p /tmp/t_pngs && "
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
         "-fsanitize=address,undefined -Ifrontend-common "
         "-o /tmp/t_fe_pngs tools/tests/test_fe_png_stream.c "
         "frontend-common/fe_png_stream.c "
         "frontend-common/fe_png.c frontend-common/fe_util.c && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_fe_pngs /tmp/t_pngs && "
         "python3 tools/tests/check_png.py /tmp/t_pngs && "
         "rm -rf /tmp/t_pngsh && mkdir -p /tmp/t_pngsh && "
         "gcc -std=gnu99 -O2 -Wall -Wextra -Werror -DFE_PNG_STREAM_HEAPCHECK "
         "-Ifrontend-common -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc "
         "-o /tmp/t_fe_pngsh tools/tests/test_fe_png_stream.c "
         "frontend-common/fe_png_stream.c "
         "frontend-common/fe_png.c frontend-common/fe_util.c && "
         "/tmp/t_fe_pngsh /tmp/t_pngsh && "
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
         "-fsanitize=address,undefined "
         "-o /tmp/t_shot_name tools/tests/test_shot_name.c && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_shot_name && "
         # ...and the rewind core (frontend-common/fe_rewind.c, a REWIND=1
         # prototype) against a fake machine: any pattern of taps on the
         # control, every frame checked against a run that never rewound,
         # ring consistency and bounded work per tick (docs/REWIND.md).
         # Pure frontend-common code like the two above; same suite for the
         # same reason, the cap.
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
         "-fsanitize=address,undefined -Ifrontend-common "
         "-o /tmp/t_fe_rewind tools/tests/test_fe_rewind.c "
         "frontend-common/fe_rewind.c frontend-common/fe_rewind_pack.c && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_fe_rewind && "
         "python3 tools/run_clock_reliability.py --out /tmp/clock-rewind && "
         "gcc -std=gnu99 -O1 -g -DREWIND -ffunction-sections -fdata-sections "
         "-fsanitize=address,undefined -I. -Inetdrv -Ifrontend-common "
         "-Ilibretro -Ilibretro/libretro-common/include "
         "tools/tests/test_rewind_host_fault.c -Wl,--gc-sections "
         "-o /tmp/t_rewind_host_fault && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_rewind_host_fault"),

        ("mystery_gift", True, lambda: None,
         "python3 tools/run_mgift_tests.py"),

        # Exercise the real GBP latch and rumble timer after a savestate clock
        # rewind, including restored GPIO rumble and fractional frame duty.
        ("gbp_rumble_restore", True, lambda: None,
          ("gcc -std=gnu99 -w -DINLINE=inline -ffunction-sections "
           "-fdata-sections -Ilibretro/libretro-common/include "
           "-o /tmp/t_gbp_rumble tools/tests/test_gbp_rumble_restore.c "
           "-Wl,--gc-sections && /tmp/t_gbp_rumble")),

        # Regression coverage for nested channel-validation loops in the real
        # savestate preflight.  Malformed late channels must be rejected before
        # any component's state-reading function is entered.
        ("savestate_preflight_loops", True, lambda: None,
         ("gcc -std=gnu99 -O1 -g -w -fsanitize=address,undefined "
          "-ffunction-sections -fdata-sections "
          "-DINLINE=inline -Ilibretro/libretro-common/include "
          "-Ifrontend-common tools/test_savestate_preflight_loops.c input.c main.c "
          "savestate.c gba_memory.c sound.c -Wl,--gc-sections "
          "-Wl,--allow-multiple-definition "
          "-o /tmp/t_savestate_preflight_loops && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_savestate_preflight_loops")),

        ("cpu_interrupt_policy", True, lambda: None,
         "gcc -std=gnu99 -Wall -Wextra -Werror "
         "-o /tmp/t_cpu_interrupt_policy "
         "tools/tests/test_cpu_interrupt_policy.c && "
         "/tmp/t_cpu_interrupt_policy"),

        ("sram_interrupted_write", True, lambda: None,
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Wno-unused-parameter "
         "-fsanitize=address,undefined -ffunction-sections -fdata-sections "
         "-Ifrontend-common -Inetdrv -Ilibretro/libretro-common/include "
         "-o /tmp/t_sram_interrupted_write "
         "tools/test_sram_interrupted_write.c -Wl,--gc-sections && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_sram_interrupted_write && "
         "gcc -std=gnu99 -O1 -g -w -fsanitize=address,undefined "
         "-ffunction-sections -fdata-sections -Ilibretro "
         "-Ilibretro/libretro-common/include -Ifrontend-common -Inetdrv "
         "tools/tests/test_review_persistence.c -Wl,--gc-sections "
         "-o /tmp/t_review_persistence && "
         "ASAN_OPTIONS=detect_leaks=1 /tmp/t_review_persistence && "
         "gcc -std=gnu99 -O1 -g -w -fsanitize=address,undefined "
         "-ffunction-sections -fdata-sections -Ilibretro "
         "-Ilibretro/libretro-common/include -Ifrontend-common -Inetdrv "
         "tools/tests/test_battery_persistence.c -Wl,--gc-sections "
         "-o /tmp/t_battery_persistence && "
         "ASAN_OPTIONS=detect_leaks=1 /tmp/t_battery_persistence && "
         "gcc -std=gnu99 -O1 -g -w -DGBA_LINK -fsanitize=address,undefined "
         "-ffunction-sections -fdata-sections -Ilibretro "
         "-Ilibretro/libretro-common/include -Ifrontend-common -Inetdrv "
         "tools/tests/test_gba_save_handoff.c -Wl,--gc-sections "
         "-o /tmp/t_gba_save_handoff && "
         "ASAN_OPTIONS=detect_leaks=1 /tmp/t_gba_save_handoff"),

        # FF durability nudge: a battery save made during fast-forward is
        # persisted without waiting for FF to end; zero yields when nothing
        # is pending; a write racing the writer's scan is never credited.
        ("sram_ff_nudge", True, lambda: None,
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Wno-unused-parameter "
         "-fsanitize=address,undefined -ffunction-sections -fdata-sections "
         "-Ifrontend-common -Inetdrv -Ilibretro/libretro-common/include "
         "-o /tmp/t_sram_ff_nudge "
         "tools/tests/test_sram_ff_nudge.c -Wl,--gc-sections && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_sram_ff_nudge && "
         # ...and the exit path: a delta write that fails (the held-open .sav
         # handle dies across a PSP sleep) must still end in a whole-image
         # rewrite before the file is closed.  Same suite, so the suite count
         # stays under MAX_HOST_SUITES.
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Wno-unused-parameter "
         "-fsanitize=address,undefined -ffunction-sections -fdata-sections "
         "-Ifrontend-common -Inetdrv -Ilibretro/libretro-common/include "
         "-o /tmp/t_sram_exit_retry "
         "tools/tests/test_sram_exit_retry.c -Wl,--gc-sections && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_sram_exit_retry"),

        # The gamepak buffers: file lifecycle, then the ROM page cache's
        # startup budget (docs/ROM-RESIDENCY.md) -- the real
        # init_gamepak_buffer against a byte-budgeted malloc: the post-load
        # floor, the paged fallback, the PSP-1000's unchanged mallocs and the
        # spare pool that must never reach free().
        ("gamepak_file_lifecycle", True, lambda: None,
         "gcc -std=gnu99 -O1 -g -w -ffunction-sections -fdata-sections "
         "-DINLINE=inline -Ilibretro/libretro-common/include "
         "-Ifrontend-common -o /tmp/t_gamepak_file_lifecycle "
         "tools/test_gamepak_file_lifecycle.c -Wl,--gc-sections && "
         "/tmp/t_gamepak_file_lifecycle && "
         "gcc -std=gnu99 -O1 -g -w -fsanitize=address,undefined "
         "-ffunction-sections -fdata-sections "
         "-DINLINE=inline -Ilibretro/libretro-common/include "
         "-Ifrontend-common -o /tmp/t_gamepak_residency_budget "
         "tools/tests/test_gamepak_residency_budget.c -Wl,--gc-sections && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_gamepak_residency_budget"),

        # A ROM file that goes away mid-run (code-health B-3): a page the
        # file cannot supply is zeros, not 0xFF, the sticky flag goes up
        # after one reopen, and gamepak_read_retry unmaps only the failed
        # pages and flushes the ROM translations (HAVE_DYNAREC, as on PSP).
        ("gamepak_read_fail", True, lambda: None,
         "gcc -std=gnu99 -O1 -g -w -fsanitize=address,undefined "
         "-ffunction-sections -fdata-sections -DINLINE=inline -DHAVE_DYNAREC "
         "-Ilibretro/libretro-common/include -Ifrontend-common "
         "-o /tmp/t_gamepak_read_fail "
         "tools/tests/test_gamepak_read_fail.c -Wl,--gc-sections && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_gamepak_read_fail"),

        # Exercise the production DMA span planner across paired region
        # transitions, including decrementing and staggered boundaries.
        ("dma_region_segments", True, lambda: None,
         ("gcc -std=gnu99 -O1 -g -w -fsanitize=address,undefined "
          "-ffunction-sections -fdata-sections -DINLINE=inline "
          "-Ilibretro/libretro-common/include -Ifrontend-common "
          "-o /tmp/t_dma_region_segments "
          "tools/tests/test_dma_region_segments.c -Wl,--gc-sections "
          "-Wl,--allow-multiple-definition && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_dma_region_segments")),

        # The ME mid-frame log's palette/OAM write maps: every C store and
        # DMA marks exactly the rows it changes; six mutants must be caught.
        ("me_wmap", True, lambda: None,
         "bash tools/tests/run_me_wmap_tests.sh"),

        ("gpio_savestate_mirror", True, lambda: None,
         "gcc -std=gnu99 -O1 -g -w -ffunction-sections -fdata-sections "
         "-DINLINE=inline -Ilibretro/libretro-common/include "
         "-Ifrontend-common -o /tmp/t_gpio_savestate_mirror "
         "tools/tests/test_gpio_savestate_mirror.c savestate.c "
         "-Wl,--gc-sections && "
         "/tmp/t_gpio_savestate_mirror"),

        ("rtc_protocol", True, lambda: None,
         "gcc -std=gnu99 -O1 -g -w -ffunction-sections -fdata-sections "
         "-DINLINE=inline -Ilibretro/libretro-common/include "
         "-Ifrontend-common -o /tmp/t_rtc_protocol "
         "tools/tests/test_rtc_protocol.c -Wl,--gc-sections && "
         "/tmp/t_rtc_protocol"),

        ("cheat_codebreaker_bounds", True, lambda: None,
         "gcc -std=gnu99 -O1 -g -w -fsanitize=address,undefined "
         "-ffunction-sections -fdata-sections "
         "-DINLINE=inline -Ilibretro/libretro-common/include -Ifrontend-common "
         "-o /tmp/t_cheat_codebreaker_bounds "
         "tools/test_cheat_codebreaker_bounds.c cheats.c "
         "-Wl,--gc-sections && ASAN_OPTIONS=detect_leaks=0 "
         "/tmp/t_cheat_codebreaker_bounds && "
         # GPSP_CHEATS (docs/CHEATS.md), in this suite because the suite cap
         # is 30: the strict parser, the RAM-only accessors, the translated-
         # code flush trigger, cheat files, the .on state, GB codes, fuzz.
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
         "-Wno-old-style-declaration -Wno-unused-parameter "
         "-fsanitize=address,undefined -ffunction-sections -fdata-sections "
         "-DGPSP_CHEATS=1 -DHAVE_DYNAREC -DREWIND -DINLINE=inline "
         "-Ilibretro/libretro-common/include -Ifrontend-common "
         "-o /tmp/t_fe_cheats tools/test_fe_cheats.c cheats.c "
         "frontend-common/fe_cheats.c -Wl,--gc-sections && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_fe_cheats"),

        ("savestate_bson_bounds", True, lambda: None,
         "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
         "-Wno-old-style-declaration -fsanitize=address,undefined "
         "-ffunction-sections -fdata-sections -DINLINE=inline "
         "-Ilibretro/libretro-common/include -Ifrontend-common "
         "-o /tmp/t_savestate_bson_bounds "
         "tools/test_savestate_bson_bounds.c -Wl,--gc-sections && "
         "ASAN_OPTIONS=detect_leaks=0 /tmp/t_savestate_bson_bounds"),

        # Includes psp/mgift_net.c, which includes <pspkernel.h>: the SDK stubs
        # in the test replace the FUNCTIONS, not the headers.
        ("mystery_gift_profiles", True, no_sdk,
         ("gcc -std=gnu99 -w -ffunction-sections -fdata-sections -I%s "
          "-Ifrontend-common -Ipsp -Ilibretro/libretro-common/include "
          "tools/test_mgift_profiles.c -Wl,--gc-sections -o /tmp/t_mgp "
          "&& /tmp/t_mgp && gcc -std=gnu99 -Wall -Wextra -Werror "
          "-o /tmp/t_olroom tools/test_online_room.c && /tmp/t_olroom") % sdk),

        # The matchmaking datagrams (psp/online/mm_wire.h): offsets, padding,
        # the decoder's refusals (docs/ONLINE-MATCHMAKING.md).
        ("online_mm_wire", True, lambda: None,
         "gcc -std=gnu99 -Wall -Wextra -Werror "
         "-o /tmp/t_mmwire tools/test_mm_wire.c && /tmp/t_mmwire"),

        ("rom_load", True, no_baseline,
         "python3 tools/run_rom_load_tests.py"),

        ("perf_rig", True, lambda: None,
         "gcc -std=gnu99 -Wall -Wextra -Ifrontend-common "
         "-o /tmp/t_rig tools/test_perf_rig.c && /tmp/t_rig"),

        # Compile the real autopilot parser in both profiles: the rig raises
        # its file-step limit and enables the harness-only `state` command.
        # The runner also checks committed fixtures and predicate duration
        # bounds, which vary with when a RAM/SRAM predicate becomes true.
         ("autopilot_script", True, lambda: None,
         ("gcc -std=gnu99 -Wall -Wextra -Werror -Ifrontend-common -o /tmp/t_ap_release "
          "tools/test_autopilot_script.c && "
          "gcc -std=gnu99 -Wall -Wextra -Werror -DGPSP_PERF_RIG -Ifrontend-common "
          "-o /tmp/t_ap_rig tools/test_autopilot_script.c && "
          "python3 tools/run_autopilot_script_tests.py "
          "/tmp/t_ap_release /tmp/t_ap_rig")),

        # Exercise the production RFU packet handler with hostile and valid
        # peer identities.  Sanitizers are useful here because this is a
        # white-box protocol test with deliberately malformed packets.
        ("rfu_peer_binding", True, lambda: None,
         ("gcc -std=gnu99 -O1 -g -Wall -Wextra "
          "-Wno-old-style-declaration -Wno-missing-field-initializers "
          "-fsanitize=address,undefined -ffunction-sections -fdata-sections "
          "-DINLINE=inline -Ilibretro/libretro-common/include "
          "-Ifrontend-common -o /tmp/t_rfu_peer_binding "
          "tools/tests/test_rfu_peer_binding.c -Wl,--gc-sections && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_rfu_peer_binding && "
          # The link lifecycle: who may end a link, peer loss, room close.
          "gcc -std=gnu99 -O1 -g -Wall -Wextra "
          "-Wno-old-style-declaration -Wno-missing-field-initializers "
          "-fsanitize=address,undefined -ffunction-sections -fdata-sections "
          "-DINLINE=inline -Ilibretro/libretro-common/include "
          "-Ifrontend-common -o /tmp/t_rfu_lifecycle "
          "tools/tests/test_rfu_lifecycle.c -Wl,--gc-sections && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_rfu_lifecycle")),

        # -ffunction-sections/-fdata-sections are REQUIRED: without them
        # --gc-sections has nothing to discard, so every GU call video_psp.c
        # makes stays undefined and the link fails.  The command documented in
        # docs/FF-ARTIFACT-FIX.md omitted them, which is why this suite was
        # only ever run by hand.  (Triple buffering is unconditional since
        # code-health A-7; the tests no longer define VID_TRIPLE.)
        # The census of the link backlog (rfu_backlog) over the production
        # rfu.c queues, driven by a scripted host and game: a stall stands in
        # the queue and the census reports it, plus the content-free
        # classifier (rfu_empty), host-queue order and the fault injection.
        # (Shedding, which it once proved, went with the rules in C-4.)
        ("rfu_link_backlog", True, lambda: None,
         ("gcc -std=gnu99 -O1 -g -Wall -Wextra "
          "-Wno-old-style-declaration -Wno-missing-field-initializers "
          "-fsanitize=address,undefined -ffunction-sections -fdata-sections "
          "-DINLINE=inline -Ilibretro/libretro-common/include "
          "-Ifrontend-common -o /tmp/t_rfu_link_backlog "
          "tools/tests/test_rfu_link_backlog.c -Wl,--gc-sections && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_rfu_link_backlog")),

        # Scheduled ticks, the adapter's one protocol (C-4): two production
        # rfu.c instances, the second's globals renamed rsb_* (objcopy), over
        # an in-memory wire.  Then the two mutants -- D = 0 on one console,
        # the frame mark stripped -- must make it fail.
        ("rfu_sched", True, lambda: None,
         ("RS='gcc -std=gnu99 -O1 -g -Wall -Wextra "
          "-Wno-old-style-declaration -Wno-missing-field-initializers "
          "-fsanitize=address,undefined -ffunction-sections -fdata-sections "
          "-DINLINE=inline -Ilibretro/libretro-common/include "
          "-Ifrontend-common' && "
          "$RS -DRFU_SCHED_INSTANCE -c -o /tmp/t_rs_a.o "
          "tools/tests/test_rfu_sched.c && "
          "nm -g --defined-only /tmp/t_rs_a.o | "
          "awk 'NF == 3 { print $3 \" rsb_\" $3 }' > /tmp/t_rs_b.syms && "
          "objcopy --redefine-syms=/tmp/t_rs_b.syms /tmp/t_rs_a.o /tmp/t_rs_b.o && "
          "$RS -o /tmp/t_rfu_sched tools/tests/test_rfu_sched.c "
          "/tmp/t_rs_a.o /tmp/t_rs_b.o -Wl,--gc-sections && "
          "export ASAN_OPTIONS=detect_leaks=0 && /tmp/t_rfu_sched && "
          "! /tmp/t_rfu_sched d0 > /dev/null && "
          "! /tmp/t_rfu_sched nomark > /dev/null && "
          "echo 'rfu sched: mutants d0 and nomark fail, as they must'")),

        # The rig's honesty invariants (docs/RIG-DOUBLE-BATTLE.md §2): the
        # autopilot's it=/crc=/val=/logbytes output, the in-band evt_gap
        # marker under injected writer starvation, and the ini lookup audit
        # that names a misspelled key.
        ("rig_telemetry", True, lambda: None,
         ("gcc -std=gnu99 -Wall -Wextra -Ifrontend-common "
          "-o /tmp/t_ap_engine tools/tests/test_ap_engine.c && /tmp/t_ap_engine && "
          "gcc -std=gnu99 -Wall -Wextra -Wno-unused-function -Ifrontend-common "
          "-o /tmp/t_evt_gap tools/tests/test_evt_gap_ini_audit.c && "
          "/tmp/t_evt_gap")),

        # The rig's PC side: the golden-save editor (synthetic-save round
        # trip, sector isolation, refusal of a corrupt input), hw_loop against
        # fake consoles, and the scorer against synthetic and deliberately
        # corrupted logs (G3).  One suite: the runner caps the suite count.
        ("rig_pc", False, lambda: None,
         "python3 tools/rig/test_make_rig_golden.py && "
         "python3 tools/rig/test_hw_loop.py && "
         "python3 tools/rig/test_summarize_battle.py"),

        # + the scale geometry and TRIANGLE presets (integer 2x included),
        # from the same production file (docs/DISPLAY-FEATURES.md).
        ("video_buffers", True, no_sdk,
         ("gcc -std=gnu99 -w -DGPSP_PLAYABLE -ffunction-sections -fdata-sections "
          "-I%s -Ifrontend-common -Ipsp tools/test_video_buffers.c "
          "-Wl,--gc-sections -o /tmp/t_vb && /tmp/t_vb && "
          # "As displayed" screenshots: the source picture and the grab
          # before an overlay, on a real mapping of the uncached eDRAM alias.
          "gcc -std=gnu99 -w -DGPSP_PLAYABLE -ffunction-sections -fdata-sections "
          "-I%s -Ifrontend-common -Ipsp tools/test_video_capture.c "
          "-Wl,--gc-sections -o /tmp/t_vcap && /tmp/t_vcap && "
          "gcc -std=gnu99 -w -DGPSP_PLAYABLE -ffunction-sections -fdata-sections "
          "-I%s -Ifrontend-common -Ipsp tools/test_video_geometry.c "
          "-Wl,--gc-sections -o /tmp/t_vgeo && /tmp/t_vgeo && "
          "gcc -std=gnu99 -w -DGPSP_PLAYABLE -DUSE_PSP_RGB565_FORMAT "
          "-ffunction-sections -fdata-sections "
          "-I%s -Ifrontend-common -Ipsp tools/test_video_geometry.c "
          "-Wl,--gc-sections -o /tmp/t_vgeo565 && /tmp/t_vgeo565 && "
          # Filters v2's Colour row: the model video.cc and the ME run
          # (video_color.h) against gba_cc_lut, both pixel orders; and the
          # three-row config mapping (it also rides in the ff suite, whose
          # pipeline step fails first on this tree).
          "{ echo 'typedef unsigned short u16;'; grep -v '#include' "
          "gba_cc_lut.c; } > /tmp/t_cclut.c && "
          "gcc -std=gnu99 -O2 tools/test_color_rows.c /tmp/t_cclut.c "
          "-o /tmp/t_col && /tmp/t_col && "
          "gcc -std=gnu99 -O2 -DUSE_PSP_RGB565_FORMAT tools/test_color_rows.c "
          "/tmp/t_cclut.c -o /tmp/t_col565 && /tmp/t_col565 && "
          "gcc -std=gnu99 -O2 -DGPSP_PLAYABLE -Ifrontend-common -Ipsp "
          "tools/test_display_profiles.c psp/config_psp.c psp/ctl_map.c "
          "frontend-common/fe_util.c -Wl,--wrap=fopen -o /tmp/t_dprof && "
          "/tmp/t_dprof")
         % (sdk, sdk, sdk, sdk)),

        ("sleep_power", True, lambda: None, (
          "python3 tools/tests/test_psp_runtime.py && "
          "python3 tools/tests/test_power_callback.py && "
          # The in-game sleep quiesce (psp/sleep_q.h): the production park
          # side of the handshake, extracted from main_psp.c, plus mutants.
          "python3 tools/tests/test_sleep_quiesce.py && "
          # The audio worker's channel across a terminate-and-restart.
          "python3 tools/tests/test_audio_channel.py && "
          # A sleep from the in-game menu / pause screen: the menu branch's
          # wake and the overlay's yield to the loop-top park (main_psp.c +
          # ui_psp.c), mutants.
          "python3 tools/tests/test_sleep_menu.py && "
          # A sleep from the game list (after a game was left): the list
          # parks like the game loop (browser_park + ui_browser), mutants.
          "python3 tools/tests/test_sleep_browser.py && "
          # The holds around the renderer's suspend/resume in the bring-ups,
          # a boot's notice, the online cancel's screen and the harness's
          # ME-quiet log (main_psp.c), mutants.
          "python3 tools/tests/test_sleep_holds.py")),

        # HOME during a quit (PLAN HW-2 F1/F12, F3's flush): main()'s
        # teardown, exit_cb and inproc_refusal, extracted and run with a HOME
        # pressed at each window, plus mutants of each part of the fix.
        ("exit_req", True, lambda: None,
         "python3 tools/tests/test_exit_req.py"),

        # The wireless bring-up's failure codes (PLAN HW-2 r3-B1): an online
        # or netdrv failure is never -1 (ADHOC_ERR_WLAN_OFF), plus the toasts.
        ("net_codes", True, lambda: None,
         "python3 tools/tests/test_net_codes.py"),

        # The pre-session .sav backup (PLAN HW-2 r3-B2): write/read/close/
        # rename faults never cost the old .bak; mutants of the old writer.
        ("backup_save", True, lambda: None,
         "python3 tools/tests/test_backup_save.py"),

        # The six player exits no fixture reaches (the menu's Exit,
        # START+SELECT, an unreadable save, HOME, a profile change, a failed
        # reset): each trigger and main()'s teardown, extracted from
        # main_psp.c and run with recording stubs, plus mutants.
        ("exit_paths", True, lambda: None,
         "python3 tools/tests/test_exit_paths.py"),

        # The in-process return's reset (Epoch C C3-1, session_reset): the
        # start tree's list in its order, called with each local's own
        # address, plus mutants (a dropped/swapped statement or argument).
        ("session_reset", True, lambda: None,
         "python3 tools/tests/test_session_reset.py"),

        # The in-process return's unload unit (Epoch C C3-2a, inproc_unload):
        # the start tree's U1-U12 in their order, called once under the
        # refusal's yes and right before the census's snapshot, plus mutants.
        ("inproc_unload", True, lambda: None,
         "python3 tools/tests/test_inproc_unload.py"),

        ("perf_loop", False, lambda: None,
         "python3 tools/test_perf_loop.py"),

        # The layout lock checker (tools/layout/layout_lock.py) and the
        # committed lock / lab pad set: moved symbols, closed holes, a
        # resized main and a missing pad symbol must fail; solve's shifts.
        ("layout_lock", False, lambda: None,
         "python3 tools/tests/test_layout_lock.py"),

        # The hot-core guard (tools/layout/hot_budget.py) counts 32 B slots:
        # growth inside a slot passes, a crossed step or a gap fails.
        ("hot_budget", False, lambda: None,
         "python3 tools/tests/test_hot_budget.py"),

        # The frame-parity gate (tools/layout/frame_parity.py, owner decision
        # 2026-11-17; flavours.sh gate FP): the committed spec and 624af868
        # baseline parse, and the ratchet's rules on synthetic rows (a
        # release-only hunk, a lost shared I-cache set, a hot-block move, a
        # callee leaving one build: each fails; alike changes pass).
        ("frame_parity", False, lambda: None,
         "python3 tools/tests/test_frame_parity.py"),

        # tools/workdirs.sh and workdirs.py: GBADHOC_WORK is the local work
        # folder above the main checkout, never a checkout's own tracked
        # builds/ (a worktree inside the work folder, one elsewhere, an
        # export with no git), and an explicit GBADHOC_WORK wins.
        ("workdirs", False, lambda: None,
         "python3 tools/tests/test_workdirs.py"),

        # fe_host.c's core links (T14 fehost, tools/refactor/abi_asserts.py):
        # no hand copy of a core_fe.h name, every weak core reference listed
        # in abi_asserts.weak and defined by the core sources; mutants (a
        # renamed core name, a copy, a weak attribute, an unlisted pragma, an
        # ELF without a name its profile must define) must each fail.
        ("core_links", False, lambda: None,
         "python3 tools/refactor/abi_asserts.py fehost-selftest"),

        # The layout groups (tier C C3-2, tools/layout/groups_ld.sh): grouped
        # text is byte-identical to the default statement's, an object in no
        # group fails the link, `:FILE` is exact, OBJS is only the groups.
        ("layout_groups", True, lambda: None,
         "python3 tools/tests/test_layout_groups.py"),

        # The harness-ini key table the Lab validates staged keys against
        # (tools/refactor/generated/harness_keys.tsv, tier C C2-0): it still
        # matches the source, its key count is pinned, a default with a side
        # effect is refused; ci_greps R7 (raw harness reads; fail mode since
        # C2-1, the frame loop's rewind_gedump KNOWN).
        ("harness_keys", False, lambda: None,
         "python3 tools/tests/test_harness_keys.py"),

        # The residency rig's summarizer refuses runs it cannot vouch for:
        # wrong arm, foreign EBOOT, un-echoed or unknown keys, applied values
        # that differ from the staged ones, and a diverged or missing oracle.
        ("resrig_summary", False, lambda: None,
         "python3 tools/rig/test_resrig_summary.py"),

        # Keep the standalone transport protocol/queue suite in the same
        # aggregate gate as the emulator-side RFU tests.
        ("netdrv", True,
         lambda: None if (env.wsl or have("make")) else "make not found",
         ("make -C netdrv test && "
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -fsanitize=address,undefined "
          "-Inetdrv tools/tests/test_review_network.c netdrv/netdrv.c "
          "-o /tmp/t_review_network && "
          "ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 "
          "/tmp/t_review_network && "
          # the PSP profile (psp/fe_features.h), window included: the
          # suite never ran ND_WINDOW=256 before round 10 (critique-9 SF2)
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -fsanitize=address,undefined "
          "-DND_MAX_PAYLOAD=144 -DND_TXQ_CAP=384 -DND_WINDOW=256 -Inetdrv "
          "tools/tests/test_review_network.c netdrv/netdrv.c "
          "-o /tmp/t_review_network_psp && "
          "ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 "
          "/tmp/t_review_network_psp && "
          # the direct-mapped reorder buffer against the old scan as a
          # reference model, packet by packet, at both windows
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -fsanitize=address,undefined "
          "-Inetdrv tools/tests/test_netdrv_reorder.c -o /tmp/t_netdrv_reorder && "
          "/tmp/t_netdrv_reorder && "
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -fsanitize=address,undefined "
          "-DND_MAX_PAYLOAD=144 -DND_TXQ_CAP=384 -DND_WINDOW=256 -Inetdrv "
          "tools/tests/test_netdrv_reorder.c -o /tmp/t_netdrv_reorder_psp && "
          "/tmp/t_netdrv_reorder_psp && "
          # redundant DATA (online adapter rooms): gap fill under loss and
          # reorder, the size bound, at both sizes
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -fsanitize=address,undefined "
          "-Inetdrv tools/tests/test_netdrv_redund.c -o /tmp/t_netdrv_redund && "
          "ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 "
          "/tmp/t_netdrv_redund && "
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -fsanitize=address,undefined "
          "-DND_MAX_PAYLOAD=144 -DND_TXQ_CAP=384 -DND_WINDOW=256 -Inetdrv "
          "tools/tests/test_netdrv_redund.c -o /tmp/t_netdrv_redund_psp && "
          "ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 "
          "/tmp/t_netdrv_redund_psp")),

        # The dynarec SMC tables' block: a refused malloc fails the game
        # load instead of abort()ing (instance B's session start on a
        # starved PSP-1000 heap), and init/release cycles balance.  Mutants.
        ("xs_heap_refuse", True, lambda: None,
         "python3 tools/tests/test_xs_heap_refuse.py"),

        ("sound_timer_step", True, lambda: None,
         ("gcc -std=gnu99 -Wall -Wextra -Wno-old-style-declaration "
          "-ffunction-sections -fdata-sections -DINLINE=inline -I. "
          "-Ilibretro/libretro-common/include "
          "-o /tmp/t_sound_timer_step "
          "tools/test_sound_timer_step.c -Wl,--gc-sections && "
          "/tmp/t_sound_timer_step && "
          # the rewind capture rules (SOUND_REWIND_DS_AHEAD) are REWIND-only
          "gcc -std=gnu99 -Wall -Wextra -Wno-old-style-declaration "
          "-ffunction-sections -fdata-sections -DINLINE=inline -DREWIND -I. "
          "-Ilibretro/libretro-common/include "
          "-o /tmp/t_sound_timer_step_rw "
          "tools/test_sound_timer_step.c -Wl,--gc-sections && "
          "/tmp/t_sound_timer_step_rw")),

        # GB/GBC: gb_link protocol, GB netpacket routing, browser console
        # filter, TGB Dual smoke and serial hook, and the production fe_host
        # GB boot/save/state path (tools/run_gb_tests.py builds the vendored
        # core once for all of them).
        ("gb", True, lambda: None,
         "python3 tools/run_gb_tests.py"),

        # The ROM hash link play compares (frontend-common/fe_util.c):
        # fe_sha1_hex and the streaming fe_sha1_* against known digests at
        # both padding boundaries.  A 56-63 byte tail once overran a 72-byte
        # pad buffer and refused link for those carts (rom_hash_mismatch).
        # Built plain (wrong digests from stack garbage) and with ASan (the
        # overrun itself).
        ("fe_sha1", True, lambda: None,
         ("gcc -std=gnu99 -O2 -Wall -Wextra -Werror -Ifrontend-common "
          "-o /tmp/t_fe_sha1 tools/tests/test_fe_sha1.c "
          "frontend-common/fe_util.c && /tmp/t_fe_sha1 && "
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
          "-fsanitize=address,undefined -fno-sanitize-recover=all "
          "-Ifrontend-common -o /tmp/t_fe_sha1_asan "
          "tools/tests/test_fe_sha1.c frontend-common/fe_util.c && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_fe_sha1_asan")),

        # CONFIG.INI: the reader's bounds, then the control-remap table
        # (psp/ctl_map.c: defaults == 3.0 over every pad transition, the
        # conflict rule, validation and save/load) in both build flavours.
        # One suite because the runner caps the suite count.
        ("fe_ini_bounds", True, lambda: None,
         ("gcc -std=gnu99 -Wall -Wextra -Werror -ffunction-sections "
          "-fdata-sections -Ifrontend-common -o /tmp/t_fe_ini_bounds "
          "tools/test_fe_ini_bounds.c -Wl,--gc-sections && "
          "/tmp/t_fe_ini_bounds")),

        ("sidecar_dirs", True, lambda: None, (
          # The saves/ and states/ folders (psp/sidecar_dirs.c, 4.6.0-beta.4):
          # path mapping, mirrored subpaths, launch-mode ROM paths and the
          # one-time move with failure injection.  Here for the suite cap; first,
          # so a later suite's failure cannot hide it.
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror -Wno-format-truncation "
          "-fsanitize=address,undefined -DSC_HOST_TEST -Ipsp -Ifrontend-common "
          "-o /tmp/t_sidecar_dirs tools/tests/test_sidecar_dirs.c "
          "psp/sidecar_dirs.c frontend-common/fe_util.c "
          "frontend-common/fe_share.c && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_sidecar_dirs")),

        ("ctl_map", True, lambda: None, (
          # -DGBADHOC_MGIFT: the shipped table (psp/Makefile MGIFT=1).
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror -DGBADHOC_MGIFT "
          "-fsanitize=address,undefined -Ifrontend-common -Ipsp "
          "-o /tmp/t_ctl_map tools/tests/test_ctl_map.c psp/ctl_map.c "
          "psp/config_psp.c frontend-common/fe_util.c && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_ctl_map && "
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror -DGPSP_PLAYABLE "
          "-DGPSP_CATCH_SELFTEST -DGBADHOC_MGIFT -Ifrontend-common -Ipsp "
          "-o /tmp/t_ctl_map_rel tools/tests/test_ctl_map.c psp/ctl_map.c "
          "psp/config_psp.c frontend-common/fe_util.c && /tmp/t_ctl_map_rel && "
          # The REWIND flavour of the table (rewind the last shortcut, the
          # turbo rows after it): test_turbo_rewind only -- the rest of the
          # file restates 3.0's defaults, which REWIND changes.
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror -DREWIND "
          "-DGBADHOC_MGIFT -fsanitize=address,undefined -Ifrontend-common -Ipsp "
          "-o /tmp/t_ctl_map_rw tools/tests/test_ctl_map.c psp/ctl_map.c "
          "psp/config_psp.c frontend-common/fe_util.c && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_ctl_map_rw && "
          # MGIFT=0 (MF1): the Mystery Gift binding is unavailable -- no
          # SELECT+DOWN default, no steal, no bind_mystery_gift written.
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
          "-fsanitize=address,undefined -Ifrontend-common -Ipsp "
          "-o /tmp/t_ctl_map_nomg tools/tests/test_ctl_map.c psp/ctl_map.c "
          "psp/config_psp.c frontend-common/fe_util.c && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_ctl_map_nomg && "
          # The button that answers an in-game UI (the menu's Resume, a
          # state load, the pause screen / wake overlay) is not the game's
          # until released: main_psp.c's pad swallow and its wiring, mutants.
          "python3 tools/tests/test_menu_press.py")),

        ("rtc_clock", True, lambda: None, (
          # The GBA cartridge clock's source rule (rtc_clock.h): frames
          # unchanged, wall clock immune to fast-forward / sleep / state
          # load, the guard, the link-session hand-over.
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
          "-fsanitize=address,undefined -I. -o /tmp/t_rtc_clock "
          "tools/tests/test_rtc_clock.c && /tmp/t_rtc_clock")),

        ("state_ui", True, lambda: None, (
          # Save-state delete (docs/CONTROL-REMAP.md section 11): the one
          # function that names the files a delete removes.  Here because the
          # runner caps the suite count and this suite owns ctl_map, whose
          # Controls page sits beside it.
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
          "-fsanitize=address,undefined -Ifrontend-common -Ipsp "
          "-o /tmp/t_state_delete tools/tests/test_state_delete.c && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_state_delete && "
          # A state load asks first, as overwrite and delete do, and the
          # quick load asks too unless config.ini quick_load_ask = 0: the
          # page's real screen_state_slots, main_psp.c's real quick-load
          # dispatch and config_psp.c's key, each with mutants.
          "python3 tools/tests/test_state_load_ask.py && "
          # The save-state buttons (issue #31): the page's X save / SQUARE
          # load / TRIANGLE delete and the shelf's X load / TRIANGLE delete,
          # the real page and shelf block, with mutants.
          "python3 tools/tests/test_state_buttons.py && "
          # The quick save's optional overwrite question (quick_save_ask,
          # off by default): page, call site and config key, with mutants.
          "python3 tools/tests/test_quick_save_ask.py && "
          # Settings' build line from VERSION.txt (issue #31), with mutants.
          "python3 tools/tests/test_build_line.py && "
          # Settings > Volume (issue #31): the key, the channel volume, the
          # audio thread's one output call, with mutants.
          "python3 tools/tests/test_volume.py && "
          # The game list's marks, marquee and position bar (issue #31).
          "python3 tools/tests/test_list_marks.py && "
          # Settings > Controls: every chip row fits beside its label, for
          # every binding a row can hold (GitHub #39), with mutants.
          "python3 tools/tests/test_ctl_chips.py && "
          # Its per-game facts cache and idle pump (psp/list_marks.h, the
          # beta.4 list lag): no I/O to draw or move, with mutants.
          "python3 tools/tests/test_list_marks_cache.py")),

        ("sleep_q", True, lambda: None, (
          # The sleep quiesce's order (psp/sleep_q.c).  Here for the same
          # reason.
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
          "-fsanitize=address,undefined -Ipsp "
          "-o /tmp/t_sleep_q tools/tests/test_sleep_q.c psp/sleep_q.c && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_sleep_q")),

        ("fe_share", True, lambda: None, (
          # Share game data (docs/SAVE-SHARE.md): the protocol with both ends
          # in one process over a lossy fake radio, hostile requests, mixed
          # versions and the temp/verify/swap commit.  Here for the same
          # reason as the delete test (the suite cap); it shares its files.
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
          "-fsanitize=address,undefined -Ifrontend-common "
          "-o /tmp/t_fe_share tools/tests/test_fe_share.c "
          "frontend-common/fe_share.c && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_fe_share")),

        ("ini_doc", True, lambda: None, (
          # CONFIG.INI read once / written once (fe_ini_doc): the unit tests,
          # then the same pcfg_load/pcfg_save built on the old per-key path
          # (-DFE_INI_DOC_LEGACY) against the new one, on a real 3.0.0 and a
          # real 3.1 beta CONFIG.INI: identical g_pcfg/g_pdisp, identical
          # saved bytes.  Here for the same reason as the delete test.
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror "
          "-fsanitize=address,undefined -Ifrontend-common -Ipsp "
          "-o /tmp/t_ini_doc tools/tests/test_ini_doc.c psp/ctl_map.c "
          "psp/config_psp.c frontend-common/fe_util.c && "
          "gcc -std=gnu99 -O1 -g -Wall -Wextra -Werror -DFE_INI_DOC_LEGACY "
          "-Ifrontend-common -Ipsp "
          "-o /tmp/t_ini_doc_legacy tools/tests/test_ini_doc.c psp/ctl_map.c "
          "psp/config_psp.c frontend-common/fe_util.c && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_ini_doc "
          "tools/tests/fixtures/config-3.0.0.ini "
          "tools/tests/fixtures/config-3.1-beta.ini && "
          "for c in 3.0.0 3.1-beta; do "
          "cp tools/tests/fixtures/config-$c.ini /tmp/ini-n-$c.ini && "
          "cp tools/tests/fixtures/config-$c.ini /tmp/ini-l-$c.ini && "
          "ASAN_OPTIONS=detect_leaks=0 /tmp/t_ini_doc dump /tmp/ini-n-$c.ini "
          "/tmp/ini-n-$c.dump && "
          "/tmp/t_ini_doc_legacy dump /tmp/ini-l-$c.ini /tmp/ini-l-$c.dump && "
          "cmp /tmp/ini-n-$c.dump /tmp/ini-l-$c.dump && "
          "cmp /tmp/ini-n-$c.ini /tmp/ini-l-$c.ini && "
          # keys no build reads any more (C-4: rfu_pace_max_hold; B-2:
          # rfu_rx_cap) stay in a player's file, untouched
          "grep -q '^rfu_pace_max_hold = 24' /tmp/ini-n-$c.ini && "
          "grep -q '^rfu_rx_cap = 0' /tmp/ini-n-$c.ini || exit 1; "
          "echo \"PASS $c config: same fields loaded, same bytes saved\"; "
          "done")),

        # The GBA core's savestate validators against their real writers
        # (cpu.cc, gba_memory.c, main.c's timers, sound.c): a corrupted field
        # is refused, a real state round-trips; plain and REWIND arms.
        ("gba_state", True, lambda: None,
         "python3 tools/tests/run_gba_state_checks.py"),

        # Online play's desktop pieces (docs/ONLINE-TUNNEL.md): build all of
        # tools/relay (server, client, fuzzer included), then the in-process
        # NAT model, the directory/desktop-host model and the invite codes.
        ("relay", True, lambda: None,
         "rm -rf /tmp/t_relay && bash tools/relay/build.sh /tmp/t_relay && "
         "/tmp/t_relay/test_relay_nat && /tmp/t_relay/test_relay_desktop && "
         "/tmp/t_relay/test_invite"),

        # USB connection mode (docs/USB-LINK.md): the wire, the rings, the
        # module's batching, sockets through the fake cable and GBAdhoc Link's
        # core, then a netdrv session over the cable through a private
        # 127.0.0.1 relay (direct, relay-only, lossy cable).
        ("usblink", True, lambda: None,
         "rm -rf /tmp/t_usbl && bash tools/usblink/build.sh /tmp/t_usbl && "
         "/tmp/t_usbl/test_usblink && bash tools/usblink/run_e2e.sh /tmp/t_usbl"),

        # psp/fe/README.md is generated (tools/refactor/fe_readme.py): the
        # committed file must be what the generator gives for this tree.
        ("fe_readme", False, lambda: None,
         "python3 tools/refactor/fe_readme.py --check"),

        # The flavours gate's own tests: the gate line and its expected-change
        # mode (flavours_gate.py), then flavours.sh against a throwaway repo
        # with a fake build.sh and docker (no PSP build).
        ("flavours", False, lambda: None,
         "python3 tools/refactor/flavours_gate.py --selftest && "
         "bash tools/refactor/tests/test_flavours.sh"),
    ]


# ------------------------------------------------- every test file is run
# A test file nothing runs looks exactly like a passing one.  So every test_*
# file under TEST_ROOTS must be reached from a suite's command or be listed in
# NOT_HOST_SUITES with the reason it is not a host suite; the runner refuses to
# run (exit 2) otherwise.  --check-registry runs only this check.
#
# Reached means named, as a path or a file name, by a suite's command; or by a
# file a command names; or, from there on, by a runner (run_*), a test
# (test_*, or any file in a tests/ directory) or the Makefile of a
# `make -C DIR`.  Other tools a test merely reads (a test of make_release.sh
# reads that script, which names half the tree) are not followed, and a bare
# file name that several files share resolves only to the one beside the file
# that names it.
TEST_ROOTS = ("tools", "netdrv")
TEST_FILE = re.compile(r"^test_[A-Za-z0-9_.-]*\.(?:c|cc|py|sh)$")
NOT_HOST_SUITES = {
    "tools/refactor/tests/test_exit_model.c":
        "T8's host half: its expectations come from psp-gcc -E of main_psp.c "
        "(docker pspdev); run by tools/refactor/tests/abi-exit-ci_test_exit.sh",
    "tools/xmbwrap/test_xmbwrap.sh":
        "needs psp/launcher/EBOOT.PBP built and the pspdev docker image "
        "(docs/XMB-LAUNCH.md)",
}
_TEXT = (".py", ".sh", ".c", ".cc", ".h")
_TOKEN = re.compile(r"[A-Za-z0-9_./$-]+")
_MAKE_C = re.compile(r"\bmake\s+(?:-\S+\s+)*-C\s+([A-Za-z0-9_./-]+)")
SELF = Path(__file__).resolve().relative_to(REPO).as_posix()


def _runs_tests(rel: str) -> bool:
    """A file whose references are followed past the first step."""
    base = rel.rsplit("/", 1)[-1]
    return (base.startswith(("run_", "test_")) or "/tests/" in "/" + rel
            or base == "Makefile")


def reached_files(commands: list[str]) -> set[str]:
    """Repo-relative paths of the files the suite commands reach."""
    index: dict[str, list[str]] = {}
    for root in TEST_ROOTS + ("gbcore",):
        for d, dirs, files in os.walk(REPO / root):
            dirs[:] = [x for x in dirs if x not in ("__pycache__", ".git")]
            for f in files:
                rel = (Path(d) / f).relative_to(REPO).as_posix()
                index.setdefault(f, []).append(rel)

    def resolve(tok: str, here: str) -> list[str]:
        if "$" in tok:   # $HERE/x/y.c: a path relative to the variable
            tok = tok.split("$")[-1].partition("/")[2]
        tok = tok.lstrip("/")
        if tok.startswith("./"):
            tok = tok[2:]
        base = tok.rsplit("/", 1)[-1]
        cands = index.get(base, [])
        exact = [c for c in cands if c == tok or c.endswith("/" + tok)]
        if "/" in tok or len(cands) == 1:
            return exact
        return [c for c in cands if here and c == "%s/%s" % (here, base)]

    seen: set[str] = set()
    todo = [(c, "", True) for c in commands]
    while todo:
        text, here, from_suite = todo.pop()
        found = [m.rstrip("/") + "/Makefile" for m in _MAKE_C.findall(text)]
        for tok in _TOKEN.findall(text):
            found += resolve(tok, here)
        for rel in found:
            # this file names every suite's tests: reading it reaches them all
            if rel in seen or rel == SELF or not (REPO / rel).is_file():
                continue
            seen.add(rel)
            if ((from_suite or _runs_tests(rel))
                    and (rel.endswith(_TEXT) or rel.endswith("Makefile"))):
                todo.append(((REPO / rel).read_text(errors="replace"),
                             rel.rsplit("/", 1)[0], False))
    return seen


def unreached_tests(commands: list[str]) -> tuple[list[str], int, list[str]]:
    """-> (test files no suite reaches and NOT_HOST_SUITES does not list,
    number reached, NOT_HOST_SUITES entries that name no file)."""
    tests = []
    for root in TEST_ROOTS:
        for d, dirs, files in os.walk(REPO / root):
            dirs[:] = [x for x in dirs if x not in ("__pycache__", ".git")]
            tests += [(Path(d) / f).relative_to(REPO).as_posix()
                      for f in files if TEST_FILE.match(f)]
    reached = reached_files(commands)
    missing = sorted(t for t in tests if t not in reached and t not in NOT_HOST_SUITES)
    stale = sorted(p for p in NOT_HOST_SUITES if not (REPO / p).is_file())
    return missing, sum(1 for t in tests if t in reached), stale


# ---------------------------------------------------------------------- main
def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--json", default=str(REPO / "host-test-results.json"))
    ap.add_argument("--only", nargs="*", default=None)
    ap.add_argument("--strict", action="store_true",
                    help="return failure if any registered suite is skipped")
    ap.add_argument("-v", "--verbose", action="store_true")
    ap.add_argument("--check-registry", action="store_true",
                    help="only check that every test file is run by a suite "
                         "or listed in NOT_HOST_SUITES")
    args = ap.parse_args()
    if args.only is not None and not args.only:
        ap.error("--only requires at least one suite name")

    env = Env()
    where = ("native %s" % env.cc) if env.cc else ("wsl gcc" if env.wsl else "none")
    print("compiler: %s" % where)

    tmp = Path(tempfile.mkdtemp(prefix="gbadhoc-host-tests-"))
    baseline: Path | None = None
    bdir = tmp / "baseline"
    ok, detail = extract_baseline(bdir)
    print("baseline: %s" % detail)
    if ok:
        baseline = bdir

    all_suites = suites(env, baseline)
    if len(all_suites) > MAX_HOST_SUITES:
        print("host suite cap exceeded: %d registered; maximum is %d"
              % (len(all_suites), MAX_HOST_SUITES), file=sys.stderr)
        return 2
    missing, n_reached, stale = unreached_tests([c for _, _, _, c in all_suites])
    if missing or stale:
        for t in missing:
            print("test file run by no suite: %s (register it, or list it in "
                  "NOT_HOST_SUITES with the reason)" % t, file=sys.stderr)
        for t in stale:
            print("NOT_HOST_SUITES names a file that does not exist: %s" % t,
                  file=sys.stderr)
        return 2
    print("test files: %d reached by a suite, %d listed as not host suites"
          % (n_reached, len(NOT_HOST_SUITES)))
    if args.check_registry:
        return 0
    suite_names = {name for name, _, _, _ in all_suites}
    unknown = sorted(set(args.only or ()) - suite_names)
    if unknown:
        ap.error("unknown test suite name(s): %s" % ", ".join(unknown))

    results = []
    for name, needs_cc, pre, cmd in all_suites:
        if args.only and name not in args.only:
            continue
        reason = None
        if needs_cc and not env.can_compile:
            reason = env.why_not()
        if reason is None:
            reason = pre()
        if reason is not None:
            print("  SKIP %-22s %s" % (name, reason))
            results.append({"suite": name, "status": SKIP, "reason": reason})
            continue

        extra = {"GBADHOC_BASELINE_DIR": str(baseline)} if baseline else None
        t0 = time.time()
        try:
            r = env.run(cmd, extra_env=extra)
            out = (r.stdout or "") + (r.stderr or "")
            status = PASS if r.returncode == 0 else FAIL
            code = r.returncode
        except subprocess.TimeoutExpired:
            out, status, code = "timed out", FAIL, -1
        dt = time.time() - t0
        print("  %-4s %-22s %5.1fs" % (status.upper(), name, dt))
        if status == FAIL or args.verbose:
            for line in out.strip().splitlines()[-25:]:
                print("       | %s" % line)
        results.append({"suite": name, "status": status, "exit": code,
                        "seconds": round(dt, 2),
                        "output": out[-4000:] if status == FAIL else ""})

    counts = {s: sum(1 for r in results if r["status"] == s) for s in (PASS, FAIL, SKIP)}
    git_status = subprocess.run(["git", "status", "--porcelain=v1",
                                 "--untracked-files=all"], cwd=str(REPO),
                                capture_output=True, text=True).stdout.splitlines()
    manifest = {
        "generatedAt": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "repo": str(REPO),
        "commit": subprocess.run(["git", "rev-parse", "HEAD"], cwd=str(REPO),
                                 capture_output=True, text=True).stdout.strip(),
        "workingTreeClean": not git_status,
        "workingTreeChanges": git_status,
        "compiler": where,
        "baseline": detail,
        "counts": counts,
        "suites": results,
    }
    Path(args.json).write_text(json.dumps(manifest, indent=2))

    print("\n%d passed, %d failed, %d skipped -> %s"
          % (counts[PASS], counts[FAIL], counts[SKIP], args.json))
    if counts[SKIP]:
        print("SKIPPED suites are not passes. Each reason is in the manifest.")
    return 1 if counts[FAIL] or (args.strict and counts[SKIP]) else 0


if __name__ == "__main__":
    sys.exit(main())
