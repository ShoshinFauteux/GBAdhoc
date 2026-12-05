"""Paint the PSP's woodblock backgrounds and write them as .565 textures.

    python -I tools/woodblock/make_plates.py [--png DIR]

writes gpsp/assets/woodblock/{night,day,list-night,list-day}.565 (about 30 s).  tools/make_release.sh ships them
in PSP/GAME/GBAdhoc/woodblock/, and the frontend reads them from there (psp/ui_psp.c, "WOODBLOCK BACKGROUNDS").

  night / day            the loading screen: sheet, ridges, clouds and the moon (112 px, centred at x 240, y 90)
  list-night / list-day  the Shelf game list: the same sheet with the ridges 16 px lower, the clouds gathered under
                         the art panel so no row of the list has a cloud behind it, and no moon

Night goes with the Dark theme, day with the Light theme.

Every plate is painted at the PSP's own 480 x 272, at one pixel per paper unit, so the paper grain is at the
screen's pixel size: nothing is scaled.  The PSP screen shows the trailer's whole 1920-unit frame (0.25 px per
drawing unit).  Each plate is composed in 8 bits and ordered-dithered to RGB565 once, with the hero pipeline's
4x4 pattern (tools/heroforge/raw565.py), so the console reads the texture with no conversion.

The painter in wb/ is the woodblock plates' own (noise, sheet, scene), copied unchanged; paint() and moon() below
are its render code with the file writing taken out.  Needs numpy and Pillow.  --png DIR also writes the 8-bit
layers, to compare with the painter's own output.

.565 layout (the hero format, psp/ui_psp.c art_load_565): a 16-byte header, magic '565R', u16 width, height,
stride, flags (bit 0: dithered), 4 reserved; then height rows of stride u16 texels, little-endian, in the GE's
5650 order (R in the low bits).  The stride is 480: the frontend copies rows into its own 512-wide texture.
"""
import os
import site
import struct
import sys

sys.path.append(site.getusersitepackages())       # python -I leaves out the user site, where numpy may be
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import numpy as np
from PIL import Image
from wb import scene as sc
from wb.noise import fbm
from wb.paper import Sheet, A_TOOTH

REPO = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(REPO, 'gpsp', 'assets', 'woodblock')
W, H = 480, 272
MOON_D, MOON_CX, MOON_CY = 112, 240, 90


def log(*a):
    print(*a, flush=True)


class Plate:
    """w x h output pixels; qd pixels per drawing unit, qt pixels per paper unit; x0 = drawing x of the left edge.
    The bottom edge is always drawing y = 1080 (the trailer frame's bottom edge)."""

    def __init__(self, w, h, qd, qt, x0, bumps, mid, near, ridge_fine=(0.0, 1.2, 2.2), paper_origin=(0.0, 0.0), seeds=(80, 100)):
        self.w, self.h, self.qd, self.qt, self.x0 = int(round(w)), int(round(h)), float(qd), float(qt), float(x0)
        self.y0 = 1080.0 - self.h / float(qd)
        self.bumps = tuple(tuple((x + x0, hgt, wid) for (x, hgt, wid) in b) for b in bumps)
        self.mid = tuple((s[0] + x0,) + tuple(s[1:]) for s in mid)
        self.near = tuple((s[0] + x0,) + tuple(s[1:]) for s in near)
        self.ridge_fine, self.paper_origin, self.seeds = ridge_fine, paper_origin, seeds


# The PSP layouts, in drawing units (x from 0 to 1920).
#        x centre, base y, w, h, r_lo, r_hi, fade up, fade
MID = ((250, 975, 520, 128, 20, 60, 76, 72), (1010, 985, 400, 110, 18, 50, 70, 66), (1560, 962, 600, 150, 22, 70, 84, 80))
NEAR = ((90, 1152, 700, 270, 32, 100, -200, 60), (960, 1160, 600, 228, 30, 86, -200, 60), (1790, 1150, 820, 300, 36, 116, -200, 60))
BUMPS = (((1300, 30, 300), (300, 18, 240)), ((800, 28, 300), (1750, 26, 280)), ((300, 24, 260), (1500, 30, 300)))
# The Shelf list: painted 288 rows tall and cut to the top 272, so the ridges sit 16 px lower.
LIST_MID = ((1560, 985, 420, 120, 20, 60, 76, 72),)
LIST_NEAR = ((1690, 1150, 700, 330, 36, 116, -200, 60), (1250, 1165, 420, 235, 28, 80, -200, 60))
QD = 0.25


def strips(h, step=256):
    return [(a, min(h, a + step)) for a in range(0, h, step)]


def paint(P):
    """Plate P as (night, day) uint8 RGB arrays."""
    w, h = P.w, P.h
    S = Sheet(w, h, P.qt, seed=11, origin=P.paper_origin, log=log)
    D = np.empty((h, w, 3), np.float32)
    M = np.empty((h, w), np.float32)
    R = np.empty((h, w), np.float32)
    N = np.empty((h, w), np.float32)
    for ya, yb in strips(h):
        pf = S.strip(ya, yb)
        D[ya:yb] = sc.under_strip(P, ya, yb, pf)
        M[ya:yb] = pf['m']; R[ya:yb] = sc.ink_texture(pf)
        N[ya:yb] = (1 - sc.K.night_fib_lights) * pf['fib'] + (1 - sc.K.night_fine_lights) * A_TOOTH * pf['fine']
    sc.lay_clouds(P, D, P.mid, P.seeds[0], 0.54, 0.82, log)
    sc.lay_clouds(P, D, P.near, P.seeds[1], 0.60, 0.92, log)
    top = max(64, int((sc.FADE[0] - 40 - P.y0) * P.qd))
    R -= R[:top].mean(dtype=np.float64)
    M /= M[:top].mean(dtype=np.float64)
    day8 = np.empty((h, w, 3), np.uint8); night8 = np.empty((h, w, 3), np.uint8)
    for ya, yb in strips(h):
        m = M[ya:yb, :, None]
        tone = sc.edge_tone(P, ya, yb)
        pr = D[ya:yb] * m * tone
        A = sc.fade_mask(P, ya, yb)[..., None]
        day = sc.BG_DAY * m * (1 - A) + pr * A
        mn = m - N[ya:yb, :, None]
        night = sc.night(sc.dusk(D[ya:yb] * mn * tone), A, R[ya:yb])
        day8[ya:yb] = sc.to8(day, 0, ya, 977); night8[ya:yb] = sc.to8(night, 0, ya, 978)
    return night8, day8


def moon(d):
    """The moon, d px across, cut and grained at 1 px per paper unit: {'night', 'day'} -> uint8 RGBA."""
    q = 1.0
    c = d / 2.0; rad = c - 1.0
    S = Sheet(d, d, q, seed=11, origin=(9000.0, 7000.0), log=log)
    pf = S.strip(0, d)
    M = pf['m'].copy(); Rr = sc.ink_texture(pf)
    xs = np.arange(d) + 0.5
    dist = np.hypot(xs[None, :] - c, xs[:, None] - c) - rad + 0.5 * q * fbm(pf['xu'], pf['yu'], 30.0, 23, 2, q=q)
    A = np.clip(0.5 - dist, 0, 1)
    ws = float(A.sum()); M /= float((M * A).sum()) / ws; Rr = Rr - float((Rr * A).sum()) / ws
    out = {}
    for tag, rgb in (('day', sc.MOON_DAY[None, None, :] * M[..., None]),
                     ('night', sc.MOON_NIGHT[None, None, :] * np.maximum(1 + sc.K.moon_night * Rr, 0.25)[..., None])):
        o = np.empty((d, d, 4), np.uint8)
        o[..., :3] = sc.to8(rgb, 0, 0, 979)
        o[..., 3] = np.clip(A * 255.0 + 0.5, 0, 255).astype(np.uint8)
        out[tag] = o
    return out


BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]])


def to565(a):
    """uint8 RGB (h, w, 3) -> uint16 texels in the GE's 5650 order, ordered-dithered as tools/heroforge/raw565.py."""
    a = a.astype(np.int32)
    h, w = a.shape[:2]
    t = np.tile(BAYER, (h // 4 + 1, w // 4 + 1))[:h, :w] - 8
    r = np.clip(a[..., 0] + (t >> 1), 0, 255) >> 3
    g = np.clip(a[..., 1] + (t >> 2), 0, 255) >> 2
    b = np.clip(a[..., 2] + (t >> 1), 0, 255) >> 3
    return (r | (g << 5) | (b << 11)).astype('<u2')


def write565(path, tex):
    h, w = tex.shape
    with open(path, 'wb') as fh:
        fh.write(struct.pack('<4sHHHHI', b'565R', w, h, w, 1, 0))
        fh.write(tex.tobytes())


def main():
    png = sys.argv[sys.argv.index('--png') + 1] if '--png' in sys.argv else None
    os.makedirs(OUT, exist_ok=True)
    full = paint(Plate(W, H, QD, 1.0, 6000.0, BUMPS, MID, NEAR, paper_origin=(7000.0, 5000.0), seeds=(280, 300)))
    tall = paint(Plate(W, 288, QD, 1.0, 6000.0, BUMPS, LIST_MID, LIST_NEAR, paper_origin=(7000.0, 5000.0), seeds=(280, 300)))
    moons = moon(MOON_D)
    for i, tag in enumerate(('night', 'day')):
        mo = moons[tag]
        im = Image.fromarray(full[i])
        lo = Image.fromarray(tall[i]).crop((0, 0, W, H))
        if png:
            os.makedirs(png, exist_ok=True)
            im.save(os.path.join(png, 'psp-%s-480.png' % tag))
            lo.save(os.path.join(png, 'psp-low-%s-480.png' % tag))
            Image.fromarray(mo).save(os.path.join(png, 'moon-%s-%d.png' % (tag, MOON_D)))
        m = Image.fromarray(mo)
        im.paste(m, (MOON_CX - MOON_D // 2, MOON_CY - MOON_D // 2), m)
        for name, pic in ((tag, im), ('list-' + tag, lo)):
            p = os.path.join(OUT, name + '.565')
            write565(p, to565(np.asarray(pic.convert('RGB'))))
            log('wrote', os.path.relpath(p, REPO), os.path.getsize(p), 'B')
    return 0


if __name__ == '__main__':
    sys.exit(main())
