"""The sheet of washi, as fields in design units, readable strip by strip at any resolution.

The trailer's paper_plate() is: blotches (two fbm), a tooth (white noise blurred to sigma 1.41 px), 5200 soft fibres
and toned edges, all sized for one 1920 x 1080 frame.  Stretched over a 2560 or 5120 px window it is soft, because
nothing in it is smaller than about 3 px.  Here the same sheet is described at every scale down to the output pixel:

  form     blotches, cells 260 and 46 units (the trailer's two fbm, same amplitudes)
  tooth    the trailer's grain as its coarsest octave (2.4 units), plus finer octaves down to one output pixel
  fibres   the trailer's own felt (its 5200 soft fibres per frame, sigma 1.41 units, at the trailer's density) and
           over it three populations of distinct fibres (long kozo strands, fibres, fibrils); each is drawn as an
           antialiased line of its own width, so at 2 px per unit a fibre is a crisp hair, not a blurred smear
  no toned edges: a background plate has to run into the page

q = output pixels per unit.  A unit is one CSS pixel at the size the plate is meant to be shown.
"""
import math
import numpy as np
from .noise import pnoise, fbm, gauss, sstep

A_F1, A_F2, A_MOT, A_TOOTH = 0.030, 0.026, 0.020, 0.032     # trailer: 0.030, 0.022, none, 0.026
TOOTH_SIG, TOOTH_GAIN = 1.39, (1.0, 0.80, 0.55, 0.32, 0.35)     # sigma of the coarsest octave (the trailer's 1.41 px), gains
FIB_CLIP = (-0.050, 0.085)
CELL = 256.0
FELT_GAIN = 0.85            # the trailer's felt, a little under its full strength: the distinct fibres add to it
#        name      per 1e6 u^2  length (u)   sigma (u)      peak            darker  bend sd  wobble        fade in and out
POPS = (('felt',    2360,      (22, 330),   (1.41, 1.41),  (0.0057, 0.0169), 0.25, 0.0,    (0.0, 0.0),   (0.0, 0.0)),    # art.py paper_plate()
        ('strand',  460,       (60, 260),   (0.55, 0.95),  (0.011, 0.025), 0.16,  0.50,    (0.04, 0.20), (0.30, 0.90)),
        ('fibre',   2700,      (18, 120),   (0.26, 0.44),  (0.014, 0.036), 0.24,  0.70,    (0.05, 0.28), (0.20, 0.75)),
        ('fibril',  7000,      (5, 30),     (0.15, 0.26),  (0.012, 0.030), 0.30,  0.90,    (0.05, 0.30), (0.00, 0.50)))


def _population(pi, spec, x_lo, x_hi, y_lo, y_hi, seed, period=None):
    """Every fibre of one population whose cell touches the window (design units).  A cell's fibres depend only on
    the cell, so any plate that shows this part of the sheet gets the same fibres."""
    name, dens, (l0, l1), (s0, s1), (a0, a1), dark, bend, (w0, w1), (m0, m1) = spec
    out = {k: [] for k in ('x', 'y', 'ang', 'len', 'sig', 'amp', 'curl', 'wa', 'wl', 'wp', 'ma', 'ml', 'mp')}
    if period:                                               # a sheet that repeats: each of its cells once
        ys = range(int(round(period[1] / CELL))); xs_ = range(int(round(period[0] / CELL)))
    else:
        ys = range(int(math.floor((y_lo - l1) / CELL)), int(math.floor((y_hi + l1) / CELL)) + 1)
        xs_ = range(int(math.floor((x_lo - l1) / CELL)), int(math.floor((x_hi + l1) / CELL)) + 1)
    for cy in ys:
        for cx in xs_:
            rng = np.random.default_rng([seed, pi, cx & 0xFFFFFFFF, cy & 0xFFFFFFFF])
            n = int(rng.poisson(dens * CELL * CELL / 1e6))
            if n == 0: continue
            out['x'].append((cx + rng.random(n)) * CELL); out['y'].append((cy + rng.random(n)) * CELL)
            out['ang'].append(rng.uniform(0, 2 * math.pi, n))
            if name == 'felt':                                            # the trailer's draws: length, curl, lighter or darker
                ln = rng.uniform(22, 150, n) * rng.choice([1.0, 1.0, 2.2], n)
                out['len'].append(ln)
                out['sig'].append(np.full(n, s0))
                out['amp'].append(rng.uniform(a0, a1, n) * rng.choice([1.0, 1.0, 1.0, -1.15], n) * FELT_GAIN)
                out['curl'].append(rng.normal(0, 0.012, n))
            else:
                ln = l0 * (l1 / l0) ** (rng.random(n) ** 1.5)           # many short, a few long
                out['len'].append(ln)
                out['sig'].append(rng.uniform(s0, s1, n))
                out['amp'].append(rng.uniform(a0, a1, n) * np.where(rng.random(n) < dark, -0.75, 1.0))
                out['curl'].append(rng.normal(0, bend, n) / ln)           # the whole fibre bends by about 'bend' radians
            out['wa'].append(rng.uniform(w0, w1, n)); out['wl'].append(ln * rng.uniform(0.5, 1.6, n)); out['wp'].append(rng.uniform(0, 2 * math.pi, n))
            out['ma'].append(rng.uniform(m0, m1, n)); out['ml'].append(ln * rng.uniform(0.25, 0.9, n)); out['mp'].append(rng.uniform(0, 2 * math.pi, n))
    return {k: (np.concatenate(v) if v else np.zeros(0)) for k, v in out.items()}


def fibre_field(w, h, q, seed=11, origin=(0.0, 0.0), gain=1.0, log=None, period=None):
    """(h, w) float32: what the fibres add to the sheet's lightness (mostly positive: kozo fibres are paler than
    the sheet, a few are darker)."""
    ox, oy = origin
    total = np.zeros((h, w), np.float32)
    ds = 0.5                                                             # output px between samples along a fibre
    for pi, spec in enumerate(POPS):
        F = _population(pi, spec, ox, ox + w / q, oy, oy + h / q, seed, period)
        n = len(F['x'])
        if n == 0: continue
        s0, s1 = spec[3]
        nb = 3 if s1 > s0 else 1
        bins = np.minimum(((F['sig'] - s0) / max(s1 - s0, 1e-9) * nb).astype(int), nb - 1)
        for b in range(nb):
            sel = np.nonzero(bins == b)[0]
            if len(sel) == 0: continue
            sig_u = s0 + (b + 0.5) * (s1 - s0) / nb
            acc = np.zeros(h * w, np.float64)
            sel = sel[np.argsort(F['len'][sel])]
            for lo in range(0, len(sel), 384):
                s = sel[lo:lo + 384]
                L = F['len'][s]
                nmax = int(math.ceil(L.max() * q / ds)) + 1
                tu = (np.arange(nmax) * ds / q)[None, :]
                a = F['ang'][s, None] + F['curl'][s, None] * tu + F['wa'][s, None] * np.sin(2 * math.pi * tu / F['wl'][s, None] + F['wp'][s, None])
                xs = (F['x'][s, None] - ox) * q + np.cumsum(np.cos(a), axis=1) * ds
                ys = (F['y'][s, None] - oy) * q + np.cumsum(np.sin(a), axis=1) * ds
                u = np.clip(tu / L[:, None], 0, 1)
                prof = np.sin(math.pi * u) ** 0.5 * (1 - F['ma'][s, None] * (0.5 + 0.5 * np.sin(2 * math.pi * tu / F['ml'][s, None] + F['mp'][s, None])))
                wgt = (F['amp'][s, None] * (sig_u * q * math.sqrt(2 * math.pi) * ds)) * prof * (tu < L[:, None])
                xs -= 0.5; ys -= 0.5                                      # pixel centres
                xi = np.floor(xs).astype(np.int64); yi = np.floor(ys).astype(np.int64); fx = xs - xi; fy = ys - yi
                for dx, dy, wq in ((0, 0, (1 - fx) * (1 - fy)), (1, 0, fx * (1 - fy)), (0, 1, (1 - fx) * fy), (1, 1, fx * fy)):
                    xx, yy = xi + dx, yi + dy
                    if period: xx = xx % w; yy = yy % h
                    ok = (xx >= 0) & (xx < w) & (yy >= 0) & (yy < h) & (wgt != 0)
                    if ok.any(): acc += np.bincount((yy[ok] * w + xx[ok]), weights=(wgt * wq)[ok], minlength=h * w)
            acc = acc.reshape(h, w).astype(np.float32)
            sb = math.sqrt(max((sig_u * q) ** 2 - 1.0 / 6.0, 0.0))        # the splat itself is about 0.41 px wide
            total += gauss(acc, sb, wrap=bool(period)) if sb > 0.12 else acc
            del acc
        if log: log('  fibres: %-6s %6d' % (spec[0], n))
    total *= gain
    np.clip(total, FIB_CLIP[0], FIB_CLIP[1], out=total)
    total -= total.mean(dtype=np.float64)
    return total


class Sheet:
    """One sheet of paper under a plate of w x h output pixels at q pixels per unit."""

    def __init__(self, w, h, q, seed=11, origin=(0.0, 0.0), fibre_gain=1.0, log=None, periodic=False):
        self.w, self.h, self.q, self.seed, self.origin = w, h, float(q), seed, origin
        self.per_u = (w / self.q, h / self.q) if periodic else None       # periodic: the sheet repeats exactly every w x h pixels
        self.per_px = (w, h) if periodic else None
        if log: log('paper: fibres')
        self.fib = fibre_field(w, h, self.q, seed, origin if not periodic else (0.0, 0.0), fibre_gain, log, self.per_u)

    def coords(self, ya, yb):
        xu = self.origin[0] + (np.arange(self.w) + 0.5) / self.q
        yu = self.origin[1] + (np.arange(ya, yb) + 0.5) / self.q
        return xu, yu

    def strip(self, ya, yb):
        """Fields for rows ya..yb: form (blotches, about +-0.03), tooth (-1..1, standard deviation 0.385 like the
        trailer's grain), fib, and m, the multiplier laid over a finished print."""
        xu, yu = self.coords(ya, yb); q = self.q; s = self.seed
        pu = self.per_u
        form = A_F1 * fbm(xu, yu, 260.0, s * 7 + 1, 3, q=q, period=pu) + A_F2 * fbm(xu, yu, 46.0, s * 7 + 2, 3, q=q, period=pu)
        form += A_MOT * fbm(xu, yu, 12.0, s * 7 + 3, 3, q=q, period=pu)     # the scale between blotch and tooth
        t = None; pit = None; n2 = 0.0; p2 = 0.0
        for k, g in enumerate(TOOTH_GAIN):
            sg = TOOTH_SIG / 2 ** k * q                                   # in output pixels
            if k < 3: n2 += g * g
            if sg < 0.30: break
            o = pnoise(self.w, ya, yb, sg, s * 7 + 10 + k, self.per_px); o *= np.float32(g)
            t = o if t is None else t + o
            if k >= 1:                                                    # the pits ink cannot reach are the fine tooth
                pit = o.copy() if pit is None else pit + o; p2 += g * g
        t *= np.float32(0.385 / math.sqrt(n2))
        np.clip(t, -1.0, 1.0, out=t)
        fine = pit * np.float32(0.385 / math.sqrt(n2))                   # the fine octaves' share of the tooth, in its units
        pit *= np.float32(0.385 / math.sqrt(p2))
        np.clip(pit, -1.0, 1.0, out=pit)
        fib = self.fib[ya:yb]
        m = 1.0 + form + A_TOOTH * t + fib
        return dict(form=form, tooth=t, pit=pit, fine=fine, fib=fib, m=m.astype(np.float32), xu=xu, yu=yu)
