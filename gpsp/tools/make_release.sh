#!/usr/bin/env bash
# make_release.sh — assemble the distributable GBAdhoc zip.
#
# This script BUILDS NOTHING.  It takes an already-built EBOOT.PBP, lays out
# the memory-stick tree a stranger can drag onto their PSP, stamps it with the
# version + commit, and zips it.  Build first (docs/RELEASE.md), with no
# environment and nothing else on the line:
#
#   tools/build.sh release --out dist/release-build
#
# It refuses any other build: the manifest beside the EBOOT must say profile
# release and name the EBOOT and every PRX you gave it, and its resolved features
# must be exactly gpsp_features.h plus GBA_LINK and REWIND, with the release
# frontend defines and the shipped layout.  The build must also be of the commit
# you are releasing (sourceCommit = git rev-parse HEAD) from a clean tree, and the
# tracked files must be unchanged now.  Nothing here takes an override for that.
#
# Usage:
#   tools/make_release.sh [EBOOT.PBP] [options]
#     EBOOT.PBP          path to the prebuilt EBOOT (default: psp/EBOOT.PBP)
#     --version X.Y.Z    release version (default: git tag, else 0.1.0)
#     --out DIR          output directory   (default: dist/)
#
# Produces:
#   <out>/GBAdhoc-<version>.zip      the release; PSP/ sits at the zip's root
#   <out>/GBAdhoc-<version>/         the staging tree it was zipped from
#   a manifest on stdout: every packaged file with size + sha256, then the
#   zip's own size + sha256.
#
# REFUSES to package ROMs, BIOS images, or save files.  Not a warning — the
# script exits non-zero and deletes nothing so you can see what it found.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$SCRIPT_DIR/.." && pwd)"

# Every release installs here, so unzipping over an install upgrades it.
# Never version this folder: 4.1.0 did, and players got a second install.
APPDIR_NAME="GBAdhoc"             # ms0:/PSP/GAME/<this>/
PRODUCT="GBAdhoc"

die()  { echo "FATAL: $*" >&2; exit 1; }
note() { echo "== $*"; }

# ------------------------------------------------------------------ args ---
EBOOT=""; VERSION=""; OUTDIR=""
while [ $# -gt 0 ]; do
  case "$1" in
    --version)     VERSION="${2:-}"; shift 2 ;;
    --out)         OUTDIR="${2:-}";  shift 2 ;;
    -h|--help)     sed -n '2,32p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    -*)            die "unknown option: $1" ;;
    *)             [ -z "$EBOOT" ] || die "unexpected argument: $1"
                   EBOOT="$1"; shift ;;
  esac
done
[ -n "$EBOOT" ]  || EBOOT="$REPO/psp/EBOOT.PBP"
[ -n "$OUTDIR" ] || OUTDIR="$REPO/dist"
EBOOT_DIR="$(cd "$(dirname "$EBOOT")" && pwd)"
EBOOT="$EBOOT_DIR/$(basename "$EBOOT")"

# ----------------------------------------------------------- the EBOOT -----
[ -f "$EBOOT" ] || die "no EBOOT at '$EBOOT'.
  Nothing is built by this script.  Build it first:
    tools/build.sh release --out dist/release-build"

EBOOT_SIZE=$(wc -c < "$EBOOT" | tr -d ' ')
[ "$EBOOT_SIZE" -gt 262144 ] || die "EBOOT at '$EBOOT' is only $EBOOT_SIZE bytes.
  That is far too small to contain the gpSP core — this looks like a failed or
  partial build, not a release candidate."

ME_PRX="$EBOOT_DIR/gbadhoc_me.prx"
[ -f "$ME_PRX" ] || ME_PRX="$REPO/psp/me/gbadhoc_me.prx"
[ -f "$ME_PRX" ] || die "no Media Engine module at '$ME_PRX'. Build the PSP frontend before packaging."
HOME_PRX="$EBOOT_DIR/gbadhoc_home.prx"
[ -f "$HOME_PRX" ] || HOME_PRX="$REPO/psp/home/gbadhoc_home.prx"
[ -f "$HOME_PRX" ] || die "no HOME-button module at '$HOME_PRX'. Build the PSP frontend before packaging."
# The on-demand online-play module (psp/online/, ONLINE=1 builds; docs/ONLINE-TUNNEL.md
# section 8).  Required when the build manifest says ONLINE=1 (checked below).
ONLINE_PRX="$EBOOT_DIR/gbadhoc_online.prx"
[ -f "$ONLINE_PRX" ] || ONLINE_PRX="$REPO/psp/online/gbadhoc_online.prx"
ROOMS_PRX="$EBOOT_DIR/gbadhoc_rooms.prx"
[ -f "$ROOMS_PRX" ] || ROOMS_PRX="$REPO/psp/rooms/gbadhoc_rooms.prx"
USBNET_PRX="$EBOOT_DIR/gbadhoc_usbnet.prx"
[ -f "$USBNET_PRX" ] || USBNET_PRX="$REPO/psp/usbnet/gbadhoc_usbnet.prx"
USB_PRX="$EBOOT_DIR/gbadhoc_usb.prx"
[ -f "$USB_PRX" ] || USB_PRX="$REPO/psp/usb/gbadhoc_usb.prx"
WANT_ONLINE=0
if grep -q 'ONLINE=1' "$EBOOT_DIR/build-manifest.json" 2>/dev/null; then
  WANT_ONLINE=1
  [ -f "$ONLINE_PRX" ] || die "no online-play module at '$ONLINE_PRX' (the build has ONLINE=1). Build the PSP frontend before packaging."
  [ -f "$ROOMS_PRX" ] || die "no Open rooms module at '$ROOMS_PRX' (the build has ONLINE=1). Build the PSP frontend before packaging."
fi

# THE RELEASE IS THE COMMIT THE BUILD RECORDED.  The manifest names the commit
# it was built from and whether that tree was clean; the release must be that
# commit, with its tracked files unchanged, and every packaged binary must hash
# as the manifest says (make_release_check.py).  Then the package holds exactly
# that commit's build, whichever directories the change touched.  Untracked
# files are not asked about here: the build's own tree check covered them, and
# a build leaves some behind.
HEAD_COMMIT=$(git -C "$REPO" rev-parse --verify 'HEAD^{commit}' 2>/dev/null) || \
  die "cannot read the commit being released (git rev-parse HEAD in '$REPO')"
TRACKED_CHANGES=$(git -C "$REPO" status --porcelain --untracked-files=no -- . 2>/dev/null) || \
  die "cannot read the working tree's status (git status in '$REPO')"
[ -z "$TRACKED_CHANGES" ] || die "tracked files differ from commit ${HEAD_COMMIT:0:7}; release a commit, not a working tree:
$(echo "$TRACKED_CHANGES" | sed 's/^/  /')"

# Confirm that this is the player profile and that the supplied EBOOT and PRXs
# are the exact set recorded by the build, rather than unrelated fresh files.
BUILD_MANIFEST="$EBOOT_DIR/build-manifest.json"
[ -f "$BUILD_MANIFEST" ] || die "no build-manifest.json beside '$EBOOT'; build with tools/build.sh release --out DIR"
# The tree's flags against tools/flags.lock, and this build's manifest against
# the tree.  Same rule as below: no override.
python3 "$REPO/tools/check_flags.py" --build "$EBOOT_DIR" || die "the build flags drifted (docs/BUILD-SWITCHES.md, The drift check)"
python3 -I "$SCRIPT_DIR/make_release_check.py" "$BUILD_MANIFEST" "$EBOOT" "$ME_PRX" "$REPO/gpsp_features.h" "$REPO/psp/Makefile" \
  "$HOME_PRX" "$ONLINE_PRX" "$HEAD_COMMIT" "$ROOMS_PRX" || die "build manifest does not describe a release built by: tools/build.sh release"
BUILD_ID=$(python3 -I "$SCRIPT_DIR/make_release_buildid.py" "$BUILD_MANIFEST")
# THE LINK STAMP: the EBOOT must present exactly GPSP_VERSION-<LINK_STAMP>, the
# string link admission, online rooms and save-state sharing compare.
LINK_STAMP=$(grep -v '^[[:space:]]*#' "$REPO/LINK_STAMP" 2>/dev/null | tr -d ' \t\r\n')
[ -n "$LINK_STAMP" ] || die "no link stamp in $REPO/LINK_STAMP"
GPSP_VER=$(sed -n 's/^#define GPSP_VERSION *"\(.*\)"/\1/p' "$REPO/gpsp_config.h")
[ -n "$GPSP_VER" ] || die "cannot read GPSP_VERSION from gpsp_config.h"
grep -aq "$GPSP_VER-$LINK_STAMP" "$EBOOT" || die "the EBOOT does not carry the link stamp $GPSP_VER-$LINK_STAMP (LINK_STAMP)"

# ---------------------------------------------------------- version/stamp --
if [ -z "$VERSION" ]; then
  VERSION="$(git -C "$REPO" describe --tags --abbrev=0 2>/dev/null || true)"
  VERSION="${VERSION#v}"
  [ -n "$VERSION" ] || VERSION="0.1.0"
fi
echo "$VERSION" | grep -qE '^[0-9]+\.[0-9]+\.[0-9]+([-.][A-Za-z0-9]+)*$' || \
  die "version '$VERSION' does not look like X.Y.Z"

BUILD_COMMIT="${BUILD_ID%%|*}"
BUILD_CLEAN="${BUILD_ID#*|}"
COMMIT="${BUILD_COMMIT:0:7}"
DIRTY=""
[ "$BUILD_CLEAN" = clean ] || DIRTY="-dirty"
BUILT="$(date -u '+%Y-%m-%d %H:%M:%S UTC')"

note "packaging $PRODUCT v$VERSION (commit ${COMMIT}${DIRTY})"
note "EBOOT: $EBOOT ($EBOOT_SIZE bytes)"
note "link stamp: $GPSP_VER-$LINK_STAMP (links with every build that carries it)"

# ------------------------------------------------------------- staging -----
REL="$PRODUCT-$VERSION"
STAGE="$OUTDIR/$REL"
APP="$STAGE/PSP/GAME/$APPDIR_NAME"
rm -rf "$STAGE"
mkdir -p "$APP/roms" "$APP/saves" "$APP/states" "$APP/log"

cp "$EBOOT" "$APP/EBOOT.PBP"
[ -f "$ME_PRX" ] || die "no Media Engine module at '$ME_PRX' — build the PSP frontend before packaging"
cp "$ME_PRX" "$APP/gbadhoc_me.prx"
cp "$HOME_PRX" "$APP/gbadhoc_home.prx"
[ "$WANT_ONLINE" = 1 ] && cp "$ONLINE_PRX" "$APP/gbadhoc_online.prx"
[ "$WANT_ONLINE" = 1 ] && cp "$ROOMS_PRX" "$APP/gbadhoc_rooms.prx"
[ "$WANT_ONLINE" = 1 ] && { [ -f "$USB_PRX" ] || die "no USB connection module at '$USB_PRX'"; cp "$USB_PRX" "$APP/gbadhoc_usb.prx"; }
[ "$WANT_ONLINE" = 1 ] && { [ -f "$USBNET_PRX" ] || die "no USB connection module at '$USBNET_PRX'"; cp "$USBNET_PRX" "$APP/gbadhoc_usbnet.prx"; }
# Keep the empty folders alive through zip/unzip on every extractor.
: > "$APP/roms/.keep"; : > "$APP/saves/.keep"; : > "$APP/states/.keep"; : > "$APP/log/.keep"
# cheats/: where a player's own per-game cheat files go (docs/CHEATS.md).
# Only the how-to ships -- never a cheat database.
if [ -f "$REPO/assets/cheats/README.txt" ]; then
  mkdir -p "$APP/cheats"
  cp "$REPO/assets/cheats/README.txt" "$APP/cheats/README.txt"
fi
# boxart/ and hero/: the browser's optional artwork, matched to a ROM by
# filename (ui_psp.c art_load_any).  Shipped empty but for the how-to, so a
# player never has to guess the folder names.  Never any art itself.
for d in boxart hero; do
  [ -f "$REPO/assets/$d/README.txt" ] || die "no assets/$d/README.txt"
  mkdir -p "$APP/$d"
  cp "$REPO/assets/$d/README.txt" "$APP/$d/README.txt"
done

# woodblock/: the loading screen's and the Shelf list's backgrounds, read
# from the memory stick (psp/ui_psp.c, WOODBLOCK BACKGROUNDS), so they cost
# the EBOOT nothing.  Made by tools/woodblock/make_plates.py at the repo root.
WB_PLATES="night day list-night list-day"
mkdir -p "$APP/woodblock"
for p in $WB_PLATES; do
  [ -f "$REPO/assets/woodblock/$p.565" ] || die "no woodblock plate assets/woodblock/$p.565 (python -I tools/woodblock/make_plates.py)"
  cp "$REPO/assets/woodblock/$p.565" "$APP/woodblock/$p.565"
done

# ui/: the menus' baked pieces, logo and fonts, read into VRAM (psp/
# ui_bake.inc.c), so they cost the EBOOT and the heap nothing.  Made by
# tools/ui_assets/bake.py at the repo root; the fonts' licences go with them.
mkdir -p "$APP/ui"
for f in ui.pak mm-night.pak mm-day.pak OFL.txt OFL-ShipporiMincho.txt; do
  [ -f "$REPO/assets/ui/$f" ] || die "no UI asset assets/ui/$f (python -I tools/ui_assets/bake.py)"
  cp "$REPO/assets/ui/$f" "$APP/ui/$f"
done

[ -f "$REPO/COPYING" ] || die "no COPYING in the repo — refusing to ship unlicensed"
cp "$REPO/COPYING" "$STAGE/LICENSE"

cat > "$STAGE/VERSION.txt" <<EOF
GBAdhoc
version : $VERSION
commit  : ${COMMIT}${DIRTY}
built   : $BUILT
license : GPL-2.0-or-later (see LICENSE)
EOF
cp "$STAGE/VERSION.txt" "$APP/VERSION.txt"

cat > "$STAGE/README.txt" <<EOF
GBAdhoc v$VERSION  (${COMMIT}${DIRTY})
GBA, Game Boy and Game Boy Color emulation for CFW PSP, with link play between two PSPs.

================================================================
READ THIS FIRST — the two things that stop wireless from working
================================================================

1) TURN THE WLAN SWITCH ON.  It is a PHYSICAL switch, and it is in a
   different place depending on your model:
       PSP-1000 (fat)   -> LEFT EDGE, below the volume controls
       PSP-2000 / 3000  -> TOP EDGE, right next to the L button
   If you own both models you will look in the wrong place on one of them.

2) PUT BOTH CONSOLES ON THE SAME FIXED AD-HOC CHANNEL.
       XMB -> Settings -> Network Settings -> Ad Hoc Mode -> Ch 1  (or 6, or 11)
   The SAME channel on both.  NOT "Automatic".
   On Automatic each PSP picks its own channel, each creates its own room with
   the same name, and they NEVER see each other — with no error message at all.

================================================================
INSTALL
================================================================

Copy the "PSP" folder in this zip to the ROOT of your memory stick.  You get:

    ms0:/PSP/GAME/$APPDIR_NAME/
        EBOOT.PBP     the app
        gbadhoc_me.prx  Media Engine renderer module
        gbadhoc_home.prx  HOME-as-menu-button module (Settings > Controls)
        gbadhoc_online.prx  online play module (experimental; loaded only online)
        gbadhoc_rooms.prx  Open rooms, the multiplayer game list (R; loaded only there)
        gbadhoc_usb.prx, gbadhoc_usbnet.prx  online over USB via a PC (loaded only for Network: USB)
        roms/         <- put your own .gba, .gb and .gbc files here
        cheats/       your own per-game cheat files (see cheats/README.txt)
        boxart/       optional game covers (see boxart/README.txt)
        hero/         optional full-screen backdrops (see hero/README.txt)
        woodblock/    background pictures for the game list and loading screen
        ui/           the menus' pictures and fonts (fonts: SIL Open Font License)
        saves/        battery saves
        states/       save states
        log/          empty: release builds write no log file

Put your legally dumped ROMs in roms/ (subfolders are fine).
Optional: a real GBA BIOS dump as gba_bios.bin in the $APPDIR_NAME folder.
Without it the built-in open-source BIOS replacement is used, which is fine.
For online play both PSPs need gba_bios.bin, or neither.

To link two PSPs, do all of this on BOTH consoles.
Launch: XMB -> Game -> Memory Stick -> GBAdhoc

UPGRADING: copy the "PSP" folder over your install, or at least EBOOT.PBP,
gbadhoc_me.prx, gbadhoc_home.prx, gbadhoc_online.prx and gbadhoc_rooms.prx together.  Your config.ini, saves and save
states carry over.
Coming from 4.1.0: it installed to PSP/GAME/GBAdhoc410.  Copy what you want to
keep into PSP/GAME/$APPDIR_NAME, then delete GBAdhoc410.

================================================================
CONTROLS AND LINK PLAY
================================================================

Select + Start opens the in-game menu (HOME can do it too: Settings > Controls).
Wireless Adapter and Link Cable play start from that menu: Host on one PSP,
Join on the other, with the same ROM on both for GBA games.

Full guide: https://github.com/ShoshinFauteux/GBAdhoc#readme

================================================================
CREDITS
================================================================

Wireless Adapter reverse-engineering and emulation: David Guillen Fandos
(davidgfnet) — https://github.com/davidgfnet/gpsp
Protocol documentation: Rodrigo Alfonso (afska), Corwin (blog.kuiper.dev)
Emulator core: gpSP, https://github.com/libretro/gpsp (Exophase, notaz,
davidgfnet and contributors)
GB/GBC core: TGB Dual by Hii, as ported to the PSP in Brunni's MasterBoy

GPL-2.0-or-later — see LICENSE.  No ROMs or BIOS images are included.

Full documentation: https://github.com/ShoshinFauteux/GBAdhoc#readme
EOF

# ------------------------------------------- refuse to ship anyone's data --
note "checking the package for ROMs / BIOS / saves"
FORBIDDEN=$(find "$STAGE" -type f \( \
      -iname '*.gba'  -o -iname '*.gb'   -o -iname '*.gbc'  -o -iname '*.agb' \
   -o -iname '*.zip'  -o -iname '*.7z'   -o -iname '*.rar' \
   -o -iname '*.sav'  -o -iname '*.srm'  -o -iname '*.sav.bak' -o -iname '*.st[0-9]' \
   -o -iname '*bios*' -o -iname '*.bin' \) -print | sed "s|^$STAGE/||" || true)
if [ -n "$FORBIDDEN" ]; then
  echo "FATAL: refusing to build a release containing ROMs / BIOS / saves:" >&2
  echo "$FORBIDDEN" | sed 's/^/  /' >&2
  echo "  Staging tree left at: $STAGE" >&2
  exit 1
fi
# Belt and braces: nothing in the package may carry a GBA ROM header magic.
while IFS= read -r f; do
  if head -c 4 "$f" 2>/dev/null | od -An -tx1 | tr -d ' \n' | grep -qi '^2e0000ea$'; then
    die "'$f' starts with a GBA ROM header — refusing to package it"
  fi
done < <(find "$STAGE" -type f ! -name 'EBOOT.PBP')
note "clean: no ROMs, BIOS images or saves in the package"

# ------------------------------------------------------------------- zip ---
ZIP="$OUTDIR/$REL.zip"
rm -f "$ZIP"
# From inside the stage: PSP/ has to land at the zip's root to unzip onto a stick.
if command -v zip >/dev/null 2>&1; then
  ( cd "$STAGE" && zip -qr "../$REL.zip" . )
elif command -v python3 >/dev/null 2>&1; then
  ( cd "$STAGE" && python3 -m zipfile -c "../$REL.zip" PSP LICENSE README.txt VERSION.txt )
elif command -v powershell >/dev/null 2>&1; then
  powershell -NoProfile -Command \
    "Compress-Archive -Path '$STAGE/*' -DestinationPath '$ZIP' -Force" >/dev/null
else
  die "no zip, python3 or powershell available to make the archive"
fi
[ -f "$ZIP" ] || die "zip step produced no archive at $ZIP"
unzip -l "$ZIP" | grep " PSP/GAME/$APPDIR_NAME/EBOOT.PBP$" >/dev/null || die "zip has no PSP/GAME/$APPDIR_NAME/EBOOT.PBP at its root"

# -------------------------------------------------------------- manifest ---
sha256_of() {
  if   command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1
  elif command -v shasum    >/dev/null 2>&1; then shasum -a 256 "$1" | cut -d' ' -f1
  elif command -v openssl   >/dev/null 2>&1; then openssl dgst -sha256 "$1" | awk '{print $NF}'
  else echo "(no sha256 tool)"; fi
}

echo
echo "================ MANIFEST — $PRODUCT v$VERSION ================"
printf '%-12s %s\n' "version:" "$VERSION"
printf '%-12s %s\n' "commit:"  "${COMMIT}${DIRTY}"
printf '%-12s %s\n' "stamp:""$GPSP_VER-$LINK_STAMP"
printf '%-12s %s\n' "built:"   "$BUILT"
echo "---------------------------------------------------------------"
printf '%12s  %-64s  %s\n' "BYTES" "SHA256" "PATH"
find "$STAGE" -type f | LC_ALL=C sort | while IFS= read -r f; do
  printf '%12s  %-64s  %s\n' \
    "$(wc -c < "$f" | tr -d ' ')" "$(sha256_of "$f")" "${f#$STAGE/}"
done
echo "---------------------------------------------------------------"
printf '%12s  %-64s  %s\n' \
  "$(wc -c < "$ZIP" | tr -d ' ')" "$(sha256_of "$ZIP")" "$(basename "$ZIP")"
echo "==============================================================="
echo
note "release  : $ZIP"
note "staging  : $STAGE"
note "next     : docs/RELEASE.md (tag, attach, upstream courtesy step)"
