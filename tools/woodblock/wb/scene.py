"""The print: sky wash, three ridges, mist, cumulus with key lines.  Derived from the 5.0.0 trailer's title card
(scenes/s2/tools/v3/art.py, variant a); see README.md for every change.

Two scales, both in output pixels:
  qd  pixels per drawing unit.  A drawing unit is one pixel of the trailer's 1920 x 1080 frame; the bottom edge of
      every plate is the frame's bottom edge (y = 1080), and x runs as far as the plate is wide.
  qt  pixels per paper unit (wb/paper.py).

Nothing here is resampled: every edge is cut against the output pixel grid (one pixel of antialiasing), so a plate
rendered at 2 px per unit has twice the trailer's line resolution, not a stretched copy of it.
"""
import math
import numpy as np
from .noise import fbm, fbm1, gauss, sstep, urand

# ---------------------------------------------------------------- the trailer's palette (art.py, variant a)
PAPER = np.array([0.937, 0.890, 0.765], np.float32)
T_WASH = np.array([0.800, 0.762, 0.700], np.float32)
T_MIST = np.array([0.46, 0.42, 0.90], np.float32)
T_RIDGE = [np.array(c, np.float32) for c in ((0.80, 0.79, 0.93), (0.60, 0.58, 0.84), (0.40, 0.39, 0.68))]
T_INK = np.array([0.150, 0.165, 0.345], np.float32)
T_SHADE = np.array([0.80, 0.77, 0.90], np.float32)
C_LINE = np.array([0.42, 0.36, 0.46], np.float32)
# ---------------------------------------------------------------- new: the grounds the plates run into
BG_DAY = np.array([235, 226, 203], np.float32) / 255.0       # #ebe2cb, the mockup's and the lobby's paper
BG_NIGHT = np.array([14, 14, 19], np.float32) / 255.0        # #0e0e13, the site's night ground
MOON_DAY = np.array([245, 238, 217], np.float32) / 255.0     # #f5eed9
MOON_NIGHT = np.array([36, 34, 47], np.float32) / 255.0      # #24222f
FADE = (732.0, 948.0)                                        # the print fades up into the ground between these y


class Knobs:
    """Everything tuned for the plates (not in the trailer)."""
    cloud_tone = np.array([0.990, 0.992, 0.992], np.float32)  # the clouds' paper as the mockup's strip shows it (video levels)
    ridge_speck = 0.16         # ink missing the deepest tooth, on the ridges
    mist_speck = 0.10
    sky_speck = 0.08           # the trailer's value
    line_floor = 0.55          # how faint the thinnest stretch of a key line may get before it breaks
    night_form = 5.0           # dense ink at night: how much more the sheet shows through it than through none
    night_tooth = 8.0
    night_speck = 0.32
    night_fib = 11.0
    night_fib_lights = 0.65    # fibres under the night grade in the lights (the grade multiplies them about five times)
    night_fine_lights = 0.60   # and the tooth finer than about 2 px: paper, not noise
    night_dark = (0.10, 0.30)  # the dense-ink texture is full where the night print is darker than the first, gone above the second
    moon_night = 0.75          # the night moon carries type in the app: a little less of that texture


K = Knobs


def dusk(a, light=1.0):
    """The mockup's night grade (builds/xmb-brand/src/night.py), unchanged but in float: ink where the paper was,
    cool in the darks, the paper's own warmth kept in the lights."""
    L = a @ np.array([0.299, 0.587, 0.114], np.float32)
    s = np.clip((L - 0.55) / 0.40, 0, 1)
    ss = s * s * (3 - 2 * s)
    k = 0.05 + 0.30 * L + 0.50 * light * ss ** 1.6
    cool = np.array([0.70, 0.74, 1.16], np.float32)
    tint = cool[None, None, :] + (1 - cool[None, None, :]) * (ss * ss)[..., None]
    return a * k[..., None] * tint + np.array([0.030, 0.027, 0.050], np.float32)


# ---------------------------------------------------------------- ridges
RIDGES = ((836, 46, 300, 31), (902, 60, 230, 32), (968, 74, 190, 33))     # base y, amplitude, cell, seed (art.py)


def ridge_profile(k, xt, bumps, fine=0.0):
    """Crest height (y) of ridge k (0 far .. 2 near) at design x.  The trailer's formula; its single swell per ridge
    becomes a list, so a plate wider than 1920 has more than one."""
    base, amp, cell, seed = RIDGES[k]
    prof = fbm1(xt, cell, seed, 5)
    y = base - amp * (prof + 0.35 * np.sin(xt / 1920.0 * math.pi * (1.3 + k) + k * 1.7))
    for (xc, hgt, wid) in bumps:
        y = y - hgt * np.exp(-((xt - xc) / wid) ** 2)
    if fine:                                                  # detail below the trailer's finest octave, for 2 px per unit
        y = y - fine * (fbm1(xt, cell / 32.0, seed + 100, 2))
    return y.astype(np.float32)


def under_strip(P, ya, yb, pf):
    """Paper and the washes that lie under the clouds, rows ya..yb of plate P.  pf: paper fields of the same rows."""
    w, qd = P.w, P.qd
    xt = P.x0 + (np.arange(w) + 0.5) / qd
    yt = P.y0 + (np.arange(ya, yb) + 0.5) / qd
    yy = yt[:, None].astype(np.float32)
    wood = fbm(xt, yt, 18.0, 21, 2, ax=40.0, q=qd)            # the block's grain shows in flat colour
    mott = fbm(xt, yt, 70.0, 22, 3, q=qd)
    speck = sstep(0.50, 0.95, pf['pit'])
    img = np.empty((yb - ya, w, 3), np.float32); img[:] = PAPER

    def wash(alpha, T):                                       # a transparent wash multiplies what is under it
        a = np.clip(alpha, 0, 1)[..., None]
        np.multiply(img, 1 - a * (1 - T), out=img)

    sky = (0.98 - 0.46 * sstep(120.0, 800.0, yy)) * (1 + 0.035 * wood + 0.06 * mott) * (1 - K.sky_speck * speck)
    wash(sky, T_WASH)
    for k, (fade, dens) in enumerate(((150, 0.80), (170, 0.86), (200, 0.92))):
        below = yy - ridge_profile(k, xt, P.bumps[k], P.ridge_fine[k])[None, :]
        a = np.clip(below * qd + 0.5, 0, 1) * (1 - sstep(0.0, float(fade), below)) ** 1.3 * dens * (1 + 0.035 * wood + 0.05 * mott)
        a *= 1 + 0.16 * np.exp(-(np.maximum(below, 0) / 2.0) ** 2)          # pigment gathers along the crest
        a *= 1 - K.ridge_speck * speck
        wash(a, T_RIDGE[k])
    mist = sstep(0.0, 1.0, (yy - (770 + 26 * fbm(xt, yt, 260.0, 25, 2, ax=5.0, q=qd))) / 330.0) ** 1.25 * (0.95 + 0.035 * wood + 0.05 * mott)
    wash(mist * 0.93 * (1 - K.mist_speck * speck), T_MIST)
    return img


# ---------------------------------------------------------------- clouds (art.py's cumulus / dome / cloud)
def cumulus(wp, hp, lobes, bodies, base_y, fade, seed, shade, line, q):
    """One printed cloud on a wp x hp plate in drawing units, rendered at q pixels per unit (premultiplied RGBA)."""
    W, H = int(math.ceil(wp * q)), int(math.ceil(hp * q))
    xl = (np.arange(W) + 0.5) / q; yl = (np.arange(H) + 0.5) / q
    xx = xl[None, :].astype(np.float32); yy = yl[:, None].astype(np.float32)
    d = np.full((H, W), 1e6, np.float32); cres = np.zeros((H, W), np.float32)
    for (cx, cy, r) in lobes:
        m = 8
        ya, yb = max(0, int((cy - r - m) * q)), min(H, int((cy + r + m) * q) + 1)
        xa, xb = max(0, int((cx - r - m) * q)), min(W, int((cx + r + m) * q) + 1)
        if xa >= xb or ya >= yb: continue
        dx, dy = (xx[:, xa:xb] - cx) / r, (yy[ya:yb] - cy) / r
        rad = np.hypot(dx, dy)
        d[ya:yb, xa:xb] = np.minimum(d[ya:yb, xa:xb], (rad - 1) * r)
        c = np.exp(-((rad - 0.62) / 0.24) ** 2) * sstep(0.05, 0.80, (dx * 0.42 + dy * 0.91) / np.maximum(rad, 1e-3)) * (rad < 1.0)
        cres[ya:yb, xa:xb] = np.maximum(cres[ya:yb, xa:xb], c * min(1.0, r / 55.0))
    for (cx, base, a, b) in bodies:
        dy = np.minimum(yy - base, 0) / b                       # below its base the body just runs straight down
        d = np.minimum(d, (np.hypot((xx - cx) / a, dy) - 1) * min(a, b))
    d += 1.3 * fbm(xl, yl, 26.0, seed, 2, q=q) + 0.5 * fbm(xl, yl, 7.0, seed + 1, 2, q=q)   # the cut edge is not ruled
    cov = np.clip(0.5 - d * q, 0, 1)
    foot = 1 - sstep(base_y, base_y + fade, yy + 10 * fbm(xl, yl, 90.0, seed + 2, 2, ax=4.0, q=q))
    soft = gauss(cov, 20.0 * q)
    low = sstep(base_y - 120, base_y + 20, yy) * sstep(0.60, 0.98, soft)
    sh = shade * (0.55 * low + 0.80 * gauss(cres, 3.5 * q) * (0.25 + 0.75 * (1 - sstep(0.84, 0.99, soft)))) * (1 + 0.10 * fbm(xl, yl, 50.0, seed + 3, 3, q=q))
    del cres, soft, low
    rgb = (PAPER * K.cloud_tone)[None, None, :] * (1 - np.clip(sh, 0, 1)[..., None] * (1 - T_SHADE))
    del sh
    lw = 0.95 + 0.95 * fbm(xl, yl, 30.0, seed + 4, 2, q=q)       # the line swells, thins and in places breaks
    ln = np.clip((lw - np.abs(d + 0.6)) * q, 0, 1)
    ln *= np.clip(lw, 0, 1) ** K.line_floor * (line * 0.82)      # a thin stretch is also a pale one, as at 1 px per unit
    rgb = rgb * (1 - ln[..., None]) + C_LINE[None, None, :] * ln[..., None]
    a = (cov * foot).astype(np.float32)
    return np.concatenate([rgb * a[..., None], a[..., None]], axis=2).astype(np.float32)


def dome(cx, base, a, b, r_lo, r_hi, rng):
    out = []; th = math.pi + 0.12
    while th > -0.12:
        s = max(math.sin(th), 0.0)
        r = r_lo + (r_hi - r_lo) * s ** 1.3 * rng.uniform(0.45, 1.0)
        px, py = cx + a * math.cos(th), base - b * s
        nx, ny = cx - px, (base - 0.30 * b) - py; nl = math.hypot(nx, ny) + 1e-6
        out.append((px + nx / nl * 0.50 * r, py + ny / nl * 0.50 * r, r))
        th -= r * rng.uniform(1.0, 1.5) / max(math.hypot(a * math.sin(th), b * math.cos(th)), 1e-3)
    return out, (cx, base, max(a - 0.45 * r_lo, 4), max(b - 0.45 * r_lo, 4))


def cloud(w, h, r_lo, r_hi, seed, fade_up, fade, shade, line, q, frac=(0.0, 0.0)):
    """A cumulus of three domes, about w wide and h tall (drawing units).  Returns (plate, x of its left edge
    relative to its centre, y of its top edge relative to its base), the offsets in drawing units.  frac shifts the
    cloud inside its plate by a fraction of an output pixel, so the plate lands on the pixel grid."""
    rng = np.random.default_rng(seed)
    m = int(r_hi + 30); wp, hp = int(w + 2 * m), int(h + m + fade + 20)
    base = h + m + frac[1]; cx = wp / 2 + frac[0]
    lobes, bodies = [], []
    side = rng.choice([-1, 1])
    for (ox, a, b, k) in ((0.06 * side, 0.33, 1.0, 1.0), (-0.27 * side, 0.22, 0.66, 0.8), (0.30 * side, 0.19, 0.50, 0.7)):
        l, bd = dome(cx + ox * w, base, a * w, b * h, r_lo, max(r_lo + 2, r_hi * k), rng)
        lobes += l; bodies.append(bd)
    return cumulus(wp + 1, hp + 1, lobes, bodies, base - fade_up, fade, seed + 7, shade, line, q), -(wp / 2), -(h + m)


def over(dst, src, x, y):
    """Premultiplied 'over' of plate src onto dst at integer pixel (x, y)."""
    h, w = src.shape[:2]
    ya, yb, xa, xb = max(0, y), min(dst.shape[0], y + h), max(0, x), min(dst.shape[1], x + w)
    if ya >= yb or xa >= xb: return
    s = src[ya - y:yb - y, xa - x:xb - x]
    dst[ya:yb, xa:xb] = dst[ya:yb, xa:xb] * (1 - s[..., 3:4]) + s[..., :3]


def lay_clouds(P, img, specs, seed, shade, line, log=None):
    """specs: (x centre, base y, w, h, r_lo, r_hi, fade up, fade) in drawing units, as in art.py's cloud_layers()."""
    qd = P.qd
    for i, (x, base, w, h, r_lo, r_hi, fade_up, fade) in enumerate(specs):
        m = int(r_hi + 30); wp = int(w + 2 * m)
        px = (x - wp / 2 - P.x0) * qd; py = (base - (h + m) - P.y0) * qd       # where the plate's corner falls
        ix, iy = int(math.floor(px)), int(math.floor(py))
        c, _, _ = cloud(w, h, r_lo, r_hi, seed + i, fade_up, fade, shade, line, qd, frac=((px - ix) / qd, (py - iy) / qd))
        over(img, c, ix, iy)
        if log: log('  cloud %d: %d x %d px' % (seed + i, c.shape[1], c.shape[0]))
        del c


# ---------------------------------------------------------------- geese (art.py's goose, unchanged shape)
def goose(X, Y, x, y, size, flap, q=1.0):
    """Ink coverage of one goose flying left, wingspan about 'size' units, flap -1 (wings low) .. 1 (wings high).
    X, Y in drawing units; q output pixels per unit (for the one-pixel edge)."""
    s = size / 54.0

    def cone(ax, ay, bx, by, ra, rb):
        ax, ay, bx, by = x + ax * s, y + ay * s, x + bx * s, y + by * s
        L2 = (bx - ax) ** 2 + (by - ay) ** 2
        t = np.clip(((X - ax) * (bx - ax) + (Y - ay) * (by - ay)) / L2, 0, 1)
        return np.hypot(X - ax - t * (bx - ax), Y - ay - t * (by - ay)) - (ra + (rb - ra) * t) * s
    d = np.minimum(cone(-7, 0.5, 9, 0, 3.6, 2.6), cone(9, 0, 15, -0.6, 2.6, 0.7))      # body, tail
    d = np.minimum(d, cone(-7, 0.5, -19, -2.2, 2.4, 1.3))                              # neck stretched forward
    d = np.minimum(d, cone(-19, -2.2, -23.5, -1.6, 1.5, 0.5))                          # head and bill
    a = math.radians(8 + 52 * flap)                                                    # near wing
    wx, wy = 1 + 13 * math.cos(a) * 0.55 + 3, -1 - 13 * math.sin(a)
    tx, ty = wx + 15 * math.cos(a * 0.55 - 0.25) * 0.75 + 4, wy - 15 * math.sin(a * 0.55 - 0.25)
    d = np.minimum(d, np.minimum(cone(1, -1, wx, wy, 3.0, 2.3), cone(wx, wy, tx, ty, 2.3, 0.5)))
    a2 = math.radians(4 + 44 * flap)                                                   # far wing, foreshortened
    wx, wy = -3 + 9 * math.cos(a2) * 0.4, -1 - 10 * math.sin(a2)
    tx, ty = wx - 2 + 10 * math.cos(a2 * 0.5), wy - 11 * math.sin(a2 * 0.5 - 0.1)
    d = np.minimum(d, np.minimum(cone(-3, -1, wx, wy, 2.4, 1.8), cone(wx, wy, tx, ty, 1.8, 0.4)))
    return d


GEESE = [(0, 0, 58, 0.0), (66, 24, 54, 0.9), (128, 54, 52, 1.9), (80, -38, 52, 2.7), (154, -66, 48, 3.8), (212, 90, 46, 4.6), (240, -100, 44, 5.5)]


# ---------------------------------------------------------------- grounds, fade, grades
def fade_mask(P, ya, yb):
    """How much of the print shows at each pixel: none above FADE[0], all of it below FADE[1], wiped by hand in
    between (the mockup's CSS mask, as a bokashi)."""
    xt = P.x0 + (np.arange(P.w) + 0.5) / P.qd
    yt = P.y0 + (np.arange(ya, yb) + 0.5) / P.qd
    y = yt[:, None] + 11.0 * fbm(xt, yt, 300.0, 61, 2, ax=5.0, q=P.qd)
    return sstep(FADE[0], FADE[1], y).astype(np.float32)


def edge_tone(P, ya, yb):
    """The trailer's sheet has toned towards its edges (paper_plate(): up to 7.5 % darker and warmer within 300 px).
    A background plate cannot keep the top and side edges (they would show as a frame), but the bottom one is why
    the mockup's clouds run from pale tops to grey feet, so the print keeps it: (h, w, 3) multiplier."""
    xt = P.x0 + (np.arange(P.w) + 0.5) / P.qd
    yt = P.y0 + (np.arange(ya, yb) + 0.5) / P.qd
    e = (1 - sstep(0.0, 300.0, (1080.0 - yt)[:, None] + 26 * fbm(xt, yt, 120.0, 5, 3, q=P.qd))) ** 2
    m = 1 - 0.075 * e
    return np.stack([m, m * (1 - 0.012 * e), m * (1 - 0.050 * e)], axis=2).astype(np.float32)


def ink_texture(pf):
    """Dense ink over the sheet.  Paper barely shows through it, but what shows is the sheet: fibres stand a little
    proud and take less ink, the deepest tooth takes none.  A relative modulation, mean about zero."""
    t = pf['tooth']
    r = K.night_form * pf['form'] + K.night_tooth * 0.032 * t + K.night_speck * sstep(0.50, 1.0, pf['pit']) + K.night_fib * np.maximum(pf['fib'], -0.01)
    return r.astype(np.float32)


def night(pr_n, A, R):
    """The night plate: the ground and the dusk-graded print pr_n, mixed by the fade A.  The ground carries the
    dense-ink texture R; so does the print wherever it is itself dark (ridges, mist).  Where the print is light (sky
    wash, clouds) the grade's own amplified grain is the texture."""
    Lp = pr_n @ np.array([0.299, 0.587, 0.114], np.float32)
    wd = 1 - sstep(K.night_dark[0], K.night_dark[1], Lp)
    return (BG_NIGHT * (1 - A)) * np.maximum(1 + R, 0.25)[..., None] + (pr_n * A) * np.maximum(1 + wd * R, 0.25)[..., None]


def to8(x, px0, py0, seed=977):
    """Float 0..1 to 8 bits with a hashed dither (the trailer's to8(), but the same for every strip and run)."""
    h, w = x.shape[:2]
    d = urand(np.arange(px0, px0 + w)[None, :], np.arange(py0, py0 + h)[:, None], seed)
    return np.clip(x * 255.0 + d[..., None], 0, 255).astype(np.uint8)
