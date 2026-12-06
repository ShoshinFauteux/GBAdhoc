"""logo.py -- the GBAdhoc logo (the brand's SVG lockup: letters, five arcs, seven-colour rule) at the PSP's own sizes.

    python -I src/logo.py     -> a study sheet (src/work/logo-study.png); pieces.py calls lockup() for the shipped logo

The logo is PLACED, never redrawn.
  svg58   the SVG as both earlier mockups show it (60 px box): the SVG's own letter mask, arcs and rule, rasterised at
          8x and box-filtered.  Nothing is snapped except the rule's row.
  s2, s3  the same lockup with the letters from the project's own grid-snapping renderer (tools/logo/logomark.py, the
          one that bakes today's psp/logo_ui.h), stems 2 px / 3 px on whole pixels.  Arcs and rule: the SVG's geometry
          and colours at that scale.
The one liberty is the one the project's baker already takes (logomark.bar_layers, "pixel-snapped"): the rule lands on
whole rows.  t8() then stores the result the way the PSP would: ONE 8-bit texture and a 256-entry palette per theme.
The worktree is only read (no bytecode is written into it).
"""
import os, re, sys, io, base64, math
sys.path.append(r'C:\Users\DrSto\AppData\Roaming\Python\Python314\site-packages')
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
A = os.path.join(HERE, 'assets')
SS = 8
CROP = (38.0, 38.0, 364.0, 107.0)        # the lockup's box in the SVG's 440 x 160 (as both earlier mockups crop it)
GROUND = dict(night=(14, 14, 19), day=(235, 226, 203))


def hexc(s):
    s = s.lstrip('#'); return tuple(int(s[i:i + 2], 16) for i in (0, 2, 4))


def parse(theme):
    src = open(os.path.join(A, 'logo-%s.svg' % ('dark' if theme == 'night' else 'light')), encoding='utf-8').read()
    mask = Image.open(io.BytesIO(base64.b64decode(re.search(r'base64,([^"]+)"', src).group(1)))).convert('RGBA')
    m = np.asarray(mask, np.float32)
    lum = m[..., :3].mean(-1) / 255.0 * (m[..., 3] / 255.0)            # an SVG mask is luminance x alpha
    box = tuple(float(v) for v in re.search(r'<image[^>]*x="([\d.]+)" y="([\d.]+)" width="([\d.]+)" height="([\d.]+)"', src).groups())
    ink = re.search(r'<rect[^>]*fill="(#\w+)" mask', src).group(1)
    arcs = [(float(a), float(b), float(r), float(c), float(d), col, float(sw)) for a, b, r, c, d, col, sw in
            re.findall(r'<path d="M([\d.]+) ([\d.]+) A([\d.]+) [\d.]+ 0 0 1 ([\d.]+) ([\d.]+)"[^>]*stroke="(#\w+)" stroke-width="([\d.]+)"', src)]
    bars = [(float(x), float(y), float(w), float(h), col) for x, y, w, h, col in
            re.findall(r'<rect x="([\d.]+)" y="([\d.]+)" width="([\d.]+)" height="([\d.]+)" fill="(#\w+)"/>', src)]
    return lum, box, ink, arcs, bars


def _arc(size, cx, cy, R, wpx, a1):
    """One arc (180 deg -> a1, clockwise over the top), round caps, on a supersampled canvas; cx, cy, R, wpx in big px."""
    im = Image.new('L', size, 0); d = ImageDraw.Draw(im)
    d.arc([cx - R - wpx / 2, cy - R - wpx / 2, cx + R + wpx / 2, cy + R + wpx / 2], 180, a1 % 360, fill=255, width=max(1, int(round(wpx))))
    for ang in (180.0, a1):
        px, py = cx + R * math.cos(math.radians(ang)), cy + R * math.sin(math.radians(ang))
        d.ellipse([px - wpx / 2, py - wpx / 2, px + wpx / 2, py + wpx / 2], fill=255)
    return np.asarray(im, np.float32) / 255.0


def _flatten(layers, H, W):
    rgb = np.zeros((H, W, 3), np.float32); a = np.zeros((H, W), np.float32)
    for col, c in layers:                                            # "over", in file order
        rgb = rgb * (1 - c[..., None]) + np.array(col, np.float32) * c[..., None] * 1.0
        a = a + c * (1 - a)
    out = np.zeros((H, W, 4), np.uint8)
    out[..., :3] = np.clip(rgb / np.maximum(a, 1e-6)[..., None] + 0.5, 0, 255)
    out[..., 3] = np.clip(a * 255 + 0.5, 0, 255)
    return out


def _down(c, H, W):
    return c.reshape(H, SS, W, SS).mean((1, 3))


def render(theme, width):
    """The SVG as it is, `width` px across its 364-unit box -> RGBA (straight alpha), trimmed."""
    lum, (mx, my, mw, mh), ink, arcs, bars = parse(theme)
    k = width / CROP[2]
    W, H = width, int(math.ceil(CROP[3] * k))
    cx0, cy0 = CROP[0], CROP[1]
    ry = (bars[0][1] - cy0) * k
    cy0 += (ry - round(ry)) / k                                      # the rule's top on a pixel row
    big = (W * SS, H * SS); f = k * SS
    L = Image.fromarray((lum * 255 + 0.5).astype(np.uint8))
    L = L.resize((int(round(mw * f)), int(round(mh * f))), Image.BOX)   # 1440 px wide: always a reduction
    cov = Image.new('L', big, 0); cov.paste(L, (int(round((mx - cx0) * f)), int(round((my - cy0) * f))))
    layers = [(hexc(ink), _down(np.asarray(cov, np.float32) / 255.0, H, W))]
    for (x0, y0, r, x1, y1, col, sw) in arcs:
        a1 = math.degrees(math.atan2(y1 - y0, x1 - (x0 + r)))
        layers.append((hexc(col), _down(_arc(big, (x0 + r - cx0) * f, (y0 - cy0) * f, r * f, sw * f, a1), H, W)))
    for (x, y, w, h, col) in bars:
        c = np.zeros((H, W), np.float32)
        ya = int(round((y - cy0) * k)); hh = max(1, int(round(h * k)))
        c[ya:ya + hh, int(round((x - cx0) * k)):int(round((x + w - cx0) * k))] = 1
        layers.append((hexc(col), c))
    a = _flatten(layers, H, W)
    ys, xs = np.where(a[..., 3] > 0)
    return a[ys.min():ys.max() + 1, xs.min():xs.max() + 1]


def lockup(theme, stroke_px):
    """The lockup with grid-snapped letters -> (RGBA, the letters' baseline row)."""
    sys.dont_write_bytecode = True                                   # nothing is written into the worktree
    p = os.path.normpath(os.path.join(HERE, '..', '..', 'mm-integ-worktree', 'gpsp', 'tools', 'logo'))
    if p not in sys.path: sys.path.insert(0, p)
    import logomark as M
    lum, box, ink, arcs, bars = parse(theme)
    Lc, s = M.render_letters(stroke_px=stroke_px, hint=True)         # coverage, lh x lw
    lh, lw = Lc.shape
    x_l, x_r = bars[0][0], bars[-1][0] + bars[-1][2]                  # the rule spans the letters' width exactly
    k = lw / (x_r - x_l)
    y_top = arcs[0][1]                                               # the arcs' centre line is the letters' top
    top = int(math.ceil((max(a[2] for a in arcs) + arcs[0][6] / 2) * k))
    ry = int(round((bars[0][1] - y_top) * k)); rh = max(1, int(round(bars[0][3] * k)))
    H, W = top + ry + rh, lw
    c = np.zeros((H, W), np.float32); c[top:top + lh] = Lc
    layers = [(hexc(ink), c)]
    f = k * SS
    for (x0, y0, r, x1, y1, col, sw) in arcs:
        a1 = math.degrees(math.atan2(y1 - y0, x1 - (x0 + r)))
        layers.append((hexc(col), _down(_arc((W * SS, H * SS), (x0 + r - x_l) * f, top * SS, r * f, sw * f, a1), H, W)))
    for (x, y, w, h, col) in bars:
        c = np.zeros((H, W), np.float32)
        c[top + ry:top + ry + rh, int(round((x - x_l) * k)):int(round((x + w - x_l) * k))] = 1
        layers.append((hexc(col), c))
    return _flatten(layers, H, W), top + lh


def t8(rgba):
    """What the PSP holds: an 8-bit index per texel and a 256-entry RGBA palette (GU_PSM_T8 + CLUT 8888).
    Returns (indices, palette, the picture as the palette shows it)."""
    h, w = rgba.shape[:2]
    uniq, inv = np.unique(rgba.reshape(-1, 4), axis=0, return_inverse=True)
    inv = inv.reshape(-1)
    if len(uniq) <= 256:
        pal = uniq
    else:                                                            # k-means on premultiplied colour (what the eye gets)
        pm = uniq.astype(np.float32); pm[:, :3] *= pm[:, 3:4] / 255.0
        rng = np.random.default_rng(1)
        cen = pm[rng.choice(len(pm), 256, replace=False)]
        for _ in range(40):
            lab = ((pm[:, None, :] - cen[None]) ** 2).sum(-1).argmin(1)
            for j in range(256):
                if (lab == j).any(): cen[j] = pm[lab == j].mean(0)
        lab = ((pm[:, None, :] - cen[None]) ** 2).sum(-1).argmin(1)
        pal = np.zeros((256, 4), np.float32); pal[:, 3] = cen[:, 3]
        pal[:, :3] = cen[:, :3] / np.maximum(cen[:, 3:4], 1e-6) * 255.0
        pal = np.clip(pal + 0.5, 0, 255).astype(np.uint8)
        inv = lab[inv]
    return inv.reshape(h, w), pal, pal[inv].reshape(h, w, 4)


def over(rgba, bg):
    a = rgba[..., 3:4].astype(np.float32) / 255.0
    return rgba[..., :3] * a + np.array(bg, np.float32) * (1 - a)


def bake():
    """Every candidate, through the palette.  Returns {(name, theme): (PIL RGBA, baseline row or None)}."""
    out = {}
    for name, fn in (('svg58', lambda th: (render(th, 60), None)), ('s2', lambda th: lockup(th, 2)), ('s3', lambda th: lockup(th, 3))):
        for th in ('night', 'day'):
            r, base = fn(th)
            idx, pal, back = t8(r)
            err = np.abs(over(back, GROUND[th]) - over(r, GROUND[th])).max()
            im = Image.fromarray(back, 'RGBA')
            im.save(os.path.join(A, 'wm-%s-%s.png' % (name, th)))
            print('%-5s %-5s drawn %3dx%-2d baseline row %s, %4d colours before the palette, worst error on the ground after it %.1f / 255'
                  % (name, th, r.shape[1], r.shape[0], base, len(np.unique(r.reshape(-1, 4), axis=0)), err))
            out[(name, th)] = (im, base)
    return out


if __name__ == '__main__':
    os.makedirs(os.path.join(HERE, 'work'), exist_ok=True)
    bake()
    sh = Image.new('RGB', (1260, 300))
    for j, th in enumerate(('night', 'day')):
        row = Image.new('RGB', (1260, 150), GROUND[th]); x = 10
        for name in ('svg58', 's2', 's3'):
            im = Image.open(os.path.join(A, 'wm-%s-%s.png' % (name, th)))
            row.paste(im, (x, 10), im); x += im.width + 12
            b = im.resize((im.width * 3, im.height * 3), Image.NEAREST)
            row.paste(b, (x, 10), b); x += b.width + 24
        sh.paste(row, (0, 150 * j))
    sh.save(os.path.join(HERE, 'work', 'logo-study.png'))
