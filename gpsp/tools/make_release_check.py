#!/usr/bin/env python3
# make_release_check.py MANIFEST EBOOT ME_PRX gpsp_features.h psp/Makefile
#                       HOME_PRX ONLINE_PRX HEAD_COMMIT
# Called by make_release.sh: refuses any build that is not the release set, or
# not a clean build of HEAD_COMMIT (the commit being released).
# Text inputs are read as UTF-8 with errors replaced (psp/Makefile carries a
# cp1252 dash in a comment; every pattern matched here is ASCII).
import hashlib, json, pathlib, re, sys
m = json.loads(pathlib.Path(sys.argv[1]).read_text(encoding="utf-8"))
def sha(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()
if m.get("profile") != "release":
    raise SystemExit("manifest profile is not release")
if m.get("eboot", {}).get("sha256") != sha(sys.argv[2]):
    raise SystemExit("EBOOT hash differs from build manifest")
if m.get("mePrxSha256") != sha(sys.argv[3]):
    raise SystemExit("Media Engine PRX hash differs from build manifest")
if m.get("homePrxSha256") != sha(sys.argv[6]):
    raise SystemExit("HOME-button PRX hash differs from build manifest")
# A release always carries online play (ONLINE=1, checked below).
if not pathlib.Path(sys.argv[7]).is_file():
    raise SystemExit("no online-play PRX at %s" % sys.argv[7])
if m.get("onlinePrxSha256") != sha(sys.argv[7]):
    raise SystemExit("online-play PRX hash differs from build manifest")
# Open rooms, the multiplayer game list, ships with online play.
if len(sys.argv) > 9:
    if not pathlib.Path(sys.argv[9]).is_file():
        raise SystemExit("no Open rooms PRX at %s" % sys.argv[9])
    if m.get("roomsPrxSha256") != sha(sys.argv[9]):
        raise SystemExit("Open rooms PRX hash differs from build manifest")
# THE COMMIT BEING RELEASED.  With the hashes above, this binds every packaged
# binary to that commit's sources, whatever directory a change touched.
if m.get("sourceCommit") != sys.argv[8]:
    raise SystemExit("the build is of commit %s, not of the commit being released (%s): "
                     "rebuild at this commit" % (m.get("sourceCommit"), sys.argv[8]))
if m.get("workingTreeClean") is not True:
    raise SystemExit("the build was made from a dirty working tree (workingTreeClean=%r): "
                     "rebuild from a clean checkout" % m.get("workingTreeClean"))
# THE RIGHT BUILD, not merely a matching one.  A make line that drops a feature,
# or an instrument that slipped in, still says profile=release and hashes fine.
features = pathlib.Path(sys.argv[4]).read_text(encoding="utf-8", errors="replace")
want = {"%s=%s" % (n, v) for n, v in re.findall(r"^#define (\w+) (\S+)$", features, re.M)}
# 20 since code-health A-6 baked 51 (7 oracle what-ifs + 13 names B-1 built in but
# kept as header lines, for coreFlags and the Lab's fixture `requires`); fewer
# means the header was not parsed, or a later batch dropped lines and must lower
# this bound in the same commit.
if len(want) < 20:
    raise SystemExit("gpsp_features.h lists only %d features" % len(want))
want |= {"GPSP_PROFILE=release", "GBA_LINK=1", "REWIND=1"}
have = set(m.get("coreFlags", "").split())
# RFU_SCHED is no switch since C-4 (adapter ticks are unconditional): a coreFlags
# or pspMakeFlags that still names it fails as "extra" below.
if have != want:
    raise SystemExit("coreFlags are not the release feature set: missing %s, extra %s"
                     % (sorted(want - have), sorted(have - want)))
fe = {"-DGPSP_PLAYABLE", "-DGPSP_PROFILE_RELEASE=1"}
fe |= {"-D%s=%s" % (n, v) for n, v in re.findall(r"^#define (\w+) (\S+)$",
                                                 pathlib.Path(sys.argv[5]).with_name("fe_features.h").read_text(encoding="utf-8", errors="replace"), re.M)}
if set(m.get("frontendDefines", "").split()) != fe:
    raise SystemExit("frontendDefines are not the release set: %s" % m.get("frontendDefines"))
psp = set(m.get("pspMakeFlags", "").split())
need = {"ME_CATCH=1", "PSP_EBOOT_ICON1=assets/gbadhoc_icon1.pmf", "GBA_LINK=1", "REWIND=1", "HOT_DATA_GUARD=1"}
# ONLINE=1 is baked (tools/build.sh, flags.lock): the release carries online play,
# off in Settings until the player turns it on (docs/ONLINE-TUNNEL.md).
need.add("ONLINE=1")
# MGIFT=1 is baked too (tools/build.sh default, flags.lock): Mystery Gift ships.
need.add("MGIFT=1")
if psp != need:
    raise SystemExit("pspMakeFlags are not the release set: missing %s, extra %s"
                     % (sorted(need - psp), sorted(psp - need)))
# The pins (code-health C3-3): the release links with layout.lock [release]'s
# pins, every one where the lock puts it (layoutPins has a gap for each, never
# MOVED/MISSING; the layoutLock check below holds the addresses).
pins = str(m.get("layoutPins", "")).split()
if (m.get("layoutPin") != 1 or not pins or pins[0] != "release" or len(pins) < 2
        or any(not p.split("=", 1)[-1].isdigit() for p in pins[1:])):
    raise SystemExit("layout is not the release layout: LAYOUT_PIN=%s layoutPins=%r"
                     % (m.get("layoutPin"), m.get("layoutPins")))
# THE LOCKED LAYOUT (critique-8 MF2).  tools/build.sh enforces layout.lock only
# for the default switch set; a release built any other way records
# "release:differs" and would ship an unchecked layout (docs/LAYOUT-PINNING.md,
# "Keeping the pads").
if m.get("layoutLock") != "release:ok":
    raise SystemExit("layout.lock [release] did not pass: layoutLock=%r (docs/LAYOUT-PINNING.md)"
                     % m.get("layoutLock"))
if m.get("title") != "GBAdhoc" or m.get("cleanRebuild") is not True:
    raise SystemExit("not a clean build titled GBAdhoc: title=%r cleanRebuild=%r"
                     % (m.get("title"), m.get("cleanRebuild")))
