"""Noise that can be evaluated on any window of a plate, at any resolution.

The trailer's art.py draws its noise from one random lattice per call, sized to the 1920 x 1080 frame.  Here every
lattice value is a hash of its integer lattice position, so a strip of a 5120-wide plate, a 2560-wide plate and a
3840 x 2160 plate all read the same field, and nothing has to be held for the whole plate at once.

Coordinates are design units (one unit = one pixel of the trailer's 1920 x 1080 frame), not output pixels.
"""
import math
import numpy as np

_M = np.uint64(0xFFFFFFFF)
_S16, _S15, _S8 = np.uint64(16), np.uint64(15), np.uint64(8)
_K1, _K2 = np.uint64(0x7FEB352D), np.uint64(0x846CA68B)


def _mix(h):
    h = h ^ (h >> _S16); h = (h * _K1) & _M
    h = h ^ (h >> _S15); h = (h * _K2) & _M
    return h ^ (h >> _S16)


def hash2(ix, iy, seed):
    """32-bit hash of integer lattice positions (arrays that broadcast against each other)."""
    a = np.asarray(ix, np.int64).astype(np.uint64) & _M
    b = np.asarray(iy, np.int64).astype(np.uint64) & _M
    h = _mix(b ^ np.uint64((int(seed) * 0x9E3779B9 + 0x1B873593) & 0xFFFFFFFF))
    return _mix(a ^ h)


def urand(ix, iy, seed):
    """Uniform [0, 1) float32 for each lattice position."""
    return (hash2(ix, iy, seed) >> _S8).astype(np.float32) * np.float32(1.0 / 16777216.0)


def sstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------- smooth isotropic noise (cubic B-spline lattice)
_BNORM = np.float32(1.0 / (math.sqrt(1.0 / 12.0) * (151.0 / 315.0)))   # makes the result unit variance


def _bw(f):
    f2 = f * f; f3 = f2 * f
    return ((1 - 3 * f + 3 * f2 - f3) / 6.0, (3 * f3 - 6 * f2 + 4) / 6.0, (-3 * f3 + 3 * f2 + 3 * f + 1) / 6.0, f3 / 6.0)


def _lattice(gx, gy, seed, nx=None, ny=None):
    ix = np.floor(gx).astype(np.int64); iy = np.floor(gy).astype(np.int64)
    fx = (gx - ix).astype(np.float32); fy = (gy - iy).astype(np.float32)
    x0, y0 = int(ix.min()) - 1, int(iy.min()) - 1
    lx = np.arange(x0, int(ix.max()) + 3, dtype=np.int64); ly = np.arange(y0, int(iy.max()) + 3, dtype=np.int64)
    if nx: lx = lx % nx                                       # a sheet that repeats every nx cells (the seamless tile)
    if ny: ly = ly % ny
    g = urand(lx[None, :], ly[:, None], seed) - np.float32(0.5)
    wy = _bw(fy); wx = _bw(fx)
    jy = iy - y0 - 1; jx = ix - x0 - 1
    r = np.zeros((len(jy), g.shape[1]), np.float32)
    for k in range(4): r += wy[k][:, None] * g[jy + k, :]
    out = np.zeros((len(jy), len(jx)), np.float32)
    for k in range(4): out += wx[k][None, :] * r[:, jx + k]
    return out


def bnoise(xu, yu, cell, seed, ax=1.0, period=None):
    """Zero mean, unit variance, isotropic smooth noise.  xu (w,), yu (h,): design coordinates of the columns and
    rows.  cell: feature size; ax stretches the cells along x (wood grain).
    Two lattices half a cell apart are summed: one alone is a little stronger on its lattice points than between
    them, which shows as a faint weave once a grade amplifies it."""
    cx, cy = cell * ax, cell
    nx = ny = None
    if period:
        nx = max(1, int(round(period[0] / cx))); ny = max(1, int(round(period[1] / cy)))
        cx, cy = period[0] / nx, period[1] / ny
    gx = np.asarray(xu, np.float64) / cx; gy = np.asarray(yu, np.float64) / cy
    out = _lattice(gx, gy, seed, nx, ny)
    out += _lattice(gx + 0.5, gy + 0.5, seed + 7919, nx, ny)
    out *= np.float32(_BNORM / math.sqrt(2.0))
    return out


def pnoise(w, ya, yb, sigma, seed, period=None, x0=0):
    """Zero mean, unit variance noise on the OUTPUT pixel grid: hashed white noise blurred to sigma pixels.
    Stationary at any sigma, which a lattice finer than a few pixels is not.  Rows ya..yb, columns x0..x0+w."""
    r = 0 if sigma < 0.30 else max(1, int(math.ceil(3.2 * sigma)))
    lx = np.arange(x0 - r, x0 + w + r, dtype=np.int64); ly = np.arange(ya - r, yb + r, dtype=np.int64)
    if period: lx = lx % period[0]; ly = ly % period[1]
    n = urand(lx[None, :], ly[:, None], seed) - np.float32(0.5)
    if r == 0: return n * np.float32(math.sqrt(12.0))
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2).astype(np.float32); k /= k.sum()
    h = yb - ya
    t = np.zeros((h, n.shape[1]), np.float32)
    for j in range(2 * r + 1): t += k[j] * n[j:j + h]
    out = np.zeros((h, w), np.float32)
    for j in range(2 * r + 1): out += k[j] * t[:, j:j + w]
    out *= np.float32(math.sqrt(12.0) / float((k * k).sum()))
    return out


def _trailer_std(octaves, gain):
    """Standard deviation of the trailer's fbm() (value noise, smoothstep) for this many octaves."""
    s2 = sum(gain ** (2 * o) for o in range(octaves)); s1 = sum(gain ** o for o in range(octaves))
    return 0.2144 * math.sqrt(s2) / (0.5 * s1)


def fbm(xu, yu, cell, seed, octaves=4, ax=1.0, gain=0.5, q=None, min_px=2.0, period=None):
    """Fractal noise with the amplitude of the trailer's fbm() (about -1..1, standard deviation 0.26..0.32), so the
    trailer's constants carry over, but isotropic and resolution independent.  Octaves whose cell would be smaller
    than min_px output pixels (q = output pixels per unit) are left out instead of being clamped."""
    out = None; amp = 1.0; tot2 = 0.0
    for o in range(octaves):
        c = cell / 2 ** o
        tot2 += amp * amp
        if q is None or c * q >= min_px:
            n = bnoise(xu, yu, c, seed * 31 + o, ax, period)
            if amp != 1.0: n *= np.float32(amp)
            out = n if out is None else out + n
        amp *= gain
    if out is None: return np.zeros((len(yu), len(xu)), np.float32)
    out *= np.float32(_trailer_std(octaves, gain) / math.sqrt(tot2))
    return np.clip(out, -1.0, 1.0, out=out)


# ---------------------------------------------------------------- the trailer's own value noise, for ridge profiles
def vnoise1(x, cell, seed):
    g = np.asarray(x, np.float64) / cell
    i = np.floor(g).astype(np.int64); f = (g - i).astype(np.float32); f = f * f * (3 - 2 * f)
    return urand(i, 0, seed) * (1 - f) + urand(i + 1, 0, seed) * f


def fbm1(x, cell, seed, octaves=5, gain=0.5):
    """One row of the trailer's fbm(): roughly -1..1."""
    out = np.zeros(len(x), np.float32); amp, tot = 1.0, 0.0
    for o in range(octaves):
        out += amp * (vnoise1(x, max(cell / 2 ** o, 1.5), seed * 31 + o) - 0.5); tot += amp * 0.5; amp *= gain
    return out / tot


# ---------------------------------------------------------------- blur
def box1(a, r, axis):
    if r < 1: return a
    pad = [(0, 0)] * a.ndim; pad[axis] = (r + 1, r)
    c = np.cumsum(np.pad(a, pad, mode='edge'), axis=axis, dtype=np.float64)
    n = a.shape[axis]
    return ((np.take(c, np.arange(2 * r + 1, 2 * r + 1 + n), axis=axis) - np.take(c, np.arange(0, n), axis=axis)) / (2 * r + 1)).astype(np.float32)


def gauss(a, sigma, axes=(0, 1), wrap=False):
    """Gaussian blur.  Small sigmas use an explicit kernel (the trailer's three box blurs cannot go below
    sigma 1.41 px, which is what made its tooth soft); large ones use three box blurs."""
    if sigma <= 0.05: return a
    if sigma < 6.0:
        r = max(1, int(math.ceil(3.2 * sigma)))
        k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2).astype(np.float32); k /= k.sum()
        for ax in axes:
            pad = [(0, 0)] * a.ndim; pad[ax] = (r, r)
            p = np.pad(a, pad, mode='wrap' if wrap else 'edge'); n = a.shape[ax]
            out = np.zeros_like(a, dtype=np.float32)
            for j in range(2 * r + 1):
                sl = [slice(None)] * a.ndim; sl[ax] = slice(j, j + n)
                out += k[j] * p[tuple(sl)]
            a = out
        return a
    r = max(1, int(round(math.sqrt(sigma * sigma / 3 + 0.25))))
    for ax in axes:
        for _ in range(3): a = box1(a, r, ax)
    return a
