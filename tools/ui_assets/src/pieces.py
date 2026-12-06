"""pieces.py -- bakes every piece into ../pieces/ and writes ../pieces/pieces.json.

    python -I src/pieces.py

A piece is a WHITE ALPHA MASK at 1:1 PSP size; the PSP tints it at draw time, so one piece serves night and day and
every status colour.  Stretchable shapes are 9-slice: corners drawn 1:1, edges and centre stretched; the insets are in
pieces.json.  Shapes are rasterised at 8x and box-filtered, then stored at 4 bits of alpha (16 levels), which is the
format assumed for the PSP (GU_PSM_T4 with a 16-entry alpha ramp).  The PNGs hold exactly those 16 levels.

The logo is the one piece that carries its own colours (letters, five arcs, seven-colour rule): one 8-bit index
picture and one 256-entry palette per theme (GU_PSM_T8 + CLUT 8888).  Its letters come from the project's own
grid-snapping renderer at 3 px stems (today's wordmark is the same letters at 4 px).
"""
import os, sys, json, math
sys.path.append(r'C:\Users\DrSto\AppData\Roaming\Python\Python314\site-packages'); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
import logo as LG

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, '..', 'pieces'))
F = 8
LOGO_STROKE = 3                                                      # size C, the owner's choice: 114 x 33


def ss(w, h, fn):
    im = Image.new('L', (w * F, h * F), 0)
    fn(ImageDraw.Draw(im), im)
    return np.asarray(im, np.float32).reshape(h, F, w, F).mean((1, 3))


def rr(d, x0, y0, x1, y1, r, fill=255):
    d.rounded_rectangle([x0 * F, y0 * F, x1 * F - 1, y1 * F - 1], radius=r * F, fill=fill)


def round_fill(r):
    n = 2 * r + 1
    return ss(n, n, lambda d, im: rr(d, 0, 0, n, n, r))


def round_line(r, t=1.0, n=None):
    n = n or 2 * r + 1
    def fn(d, im):
        rr(d, 0, 0, n, n, r); rr(d, t, t, n - t, n - t, max(0, r - t), 0)
    return ss(n, n, fn)


def band():
    return ss(8, 15, lambda d, im: rr(d, -8, 0, 8, 15, 7))


def shadow():
    im = Image.new('L', (33, 33), 0)
    ImageDraw.Draw(im).rounded_rectangle([7, 7, 25, 25], radius=7, fill=150)
    return np.asarray(im.filter(ImageFilter.GaussianBlur(3.5)), np.float32)


def dot(n):
    return ss(n, n, lambda d, im: d.ellipse([0, 0, n * F - 1, n * F - 1], fill=255))


def button(kind):
    """The PSP face buttons as the matchmaking mockup draws them (screens.html GL): a 6.6 px ring, 1.3 px strokes."""
    s = 1.3 * F
    def fn(d, im):
        c = 7.5 * F
        d.ellipse([c - 6.6 * F - s / 2, c - 6.6 * F - s / 2, c + 6.6 * F + s / 2, c + 6.6 * F + s / 2], outline=255, width=int(round(s)))
        if kind == 'cross':
            d.line([5 * F, 5 * F, 10 * F, 10 * F], fill=255, width=int(round(s))); d.line([10 * F, 5 * F, 5 * F, 10 * F], fill=255, width=int(round(s)))
        elif kind == 'circle':
            d.ellipse([c - 2.7 * F - s / 2, c - 2.7 * F - s / 2, c + 2.7 * F + s / 2, c + 2.7 * F + s / 2], outline=255, width=int(round(s)))
        elif kind == 'triangle':
            p = [(7.5 * F, 4.4 * F), (10.5 * F, 9.6 * F), (4.5 * F, 9.6 * F)]
            d.line(p + [p[0], p[1]], fill=255, width=int(round(s)), joint='curve')
        else:
            d.rectangle([5 * F - s / 2, 5 * F - s / 2, 10 * F + s / 2, 10 * F + s / 2], outline=255, width=int(round(s)))
    return ss(15, 15, fn)


def battery():
    a = np.zeros((10, 16), np.float32)                               # ov_battery: 1 px outline, the terminal
    a[0, :14] = a[9, :14] = 255; a[1:9, 0] = a[1:9, 13] = 255; a[3:7, 14:16] = 255
    return a


def bolt():
    a = np.zeros((7, 5), np.float32)                                 # ov_battery's bolt rows
    for y, (x, w) in enumerate(((3, 2), (2, 2), (1, 2), (0, 5), (2, 2), (1, 2), (0, 2))):
        a[y, x:x + w] = 255
    return a


# name, mask, 9-slice insets (l, t, r, b) or None, what it is
MASKS = [
    ('round2', lambda: round_fill(2), (2, 2, 2, 2), 'Filled rounded box, radius 2: progress bar track and fill.'),
    ('round2-line', lambda: round_line(2), (2, 2, 2, 2), '1 px outline, radius 2: the frame round a cover.'),
    ('round3', lambda: round_fill(3), (3, 3, 3, 3), 'Filled rounded box, radius 3: the paper slip (chip, toast), room-code tiles, the console badge, the star counter.'),
    ('round3-line', lambda: round_line(3), (3, 3, 3, 3), '1 px outline, radius 3: the paper slip\'s hairline, the tiles of a room that cannot link.'),
    ('round10', lambda: round_fill(10), (10, 10, 10, 10), 'Filled rounded box, radius 10: pills (any height from 20), status chips, cards and dialogs.'),
    ('round10-line', lambda: round_line(10), (10, 10, 10, 10), '1 px outline, radius 10: the hairline of pills, chips, cards and dialogs.'),
    ('focus13', lambda: round_line(13, 2.0), (13, 13, 13, 13), '2 px ring, radius 13: the focus ring, drawn 3 px outside a focused pill.'),
    ('band', band, (1, 7, 7, 7), 'The selection band: flat on the left (it bleeds off the screen edge), radius 7 on the right. The 4 px ink edge at x 0 is a plain rectangle.'),
    ('shadow', shadow, (16, 16, 16, 16), 'Soft shadow under a dialog; drawn 7 px larger than the dialog on every side, 4 px lower.'),
    ('dot7', lambda: dot(7), None, 'Status dot, 7 px: green linked / ok, amber waiting, red wrong, grey idle.'),
    ('dot4', lambda: dot(4), None, 'Small dot, 4 px: the three "searching" dots.'),
    ('btn-cross', lambda: button('cross'), None, 'The CROSS button, for hints and primary pills.'),
    ('btn-circle', lambda: button('circle'), None, 'The CIRCLE button.'),
    ('btn-triangle', lambda: button('triangle'), None, 'The TRIANGLE button.'),
    ('btn-square', lambda: button('square'), None, 'The SQUARE button.'),
    ('battery', battery, None, 'The battery cell outline and terminal; the charge is a plain rectangle inside it.'),
    ('bolt', bolt, None, 'The charging bolt, left of the cell.'),
]


def a4(a):
    return (np.clip(np.round(np.asarray(a, np.float32) / 17.0), 0, 15) * 17).astype(np.uint8)


def joint_t8(night, day):
    """ONE index picture for both themes: k-means on the two pictures' premultiplied colours together, so the same
    index means the right colour in each theme's palette."""
    h, w = night.shape[:2]
    both = np.concatenate([night.reshape(-1, 4), day.reshape(-1, 4)], 1)
    uniq, inv = np.unique(both, axis=0, return_inverse=True); inv = inv.reshape(-1)
    pm = uniq.astype(np.float32)
    for o in (0, 4):
        pm[:, o:o + 3] *= pm[:, o + 3:o + 4] / 255.0
    if len(uniq) <= 256:
        cen, lab = pm, np.arange(len(uniq))
    else:
        cen = pm[np.random.default_rng(1).choice(len(pm), 256, replace=False)].copy()
        for _ in range(60):
            lab = ((pm[:, None, :] - cen[None]) ** 2).sum(-1).argmin(1)
            for j in range(256):
                if (lab == j).any(): cen[j] = pm[lab == j].mean(0)
        lab = ((pm[:, None, :] - cen[None]) ** 2).sum(-1).argmin(1)
    pals = []
    for o in (0, 4):
        p = np.zeros((len(cen), 4), np.float32); p[:, 3] = cen[:, o + 3]
        p[:, :3] = cen[:, o:o + 3] / np.maximum(cen[:, o + 3:o + 4], 1e-6) * 255.0
        pals.append(np.clip(p + 0.5, 0, 255).astype(np.uint8))
    idx = lab[inv].reshape(h, w)
    return idx.astype(np.uint8), pals[0], pals[1]


def pack(sizes, width):
    """Shelf-pack (name, w, h) with a 1 px gutter; returns {name: (x, y)} and the height used."""
    pos = {}; x = y = rowh = 0
    for name, w, h in sorted(sizes, key=lambda s: -s[2]):
        if x + w > width: x, y, rowh = 0, y + rowh + 1, 0
        pos[name] = (x, y); x += w + 1; rowh = max(rowh, h)
    return pos, y + rowh


def pot(n):
    return 1 << max(0, (n - 1).bit_length())


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    pieces = []; sizes = []
    for name, fn, inset, what in MASKS:
        a = a4(fn())
        h, w = a.shape
        rgba = np.zeros((h, w, 4), np.uint8); rgba[..., :3] = 255; rgba[..., 3] = a
        Image.fromarray(rgba, 'RGBA').save(os.path.join(OUT, name + '.png'))
        pieces.append(dict(name=name, file=name + '.png', w=w, h=h, kind='mask', tint='live', slice=(dict(zip('ltrb', inset)) if inset else None),
                           format='A4 (GU_PSM_T4, 16-level alpha ramp)', bytes=int(math.ceil(w * h / 2)), what=what, used_by=[]))
        sizes.append((name, w, h))
    aw = 128
    pos, used = pack(sizes, aw)
    ah = pot(used)
    atlas = np.zeros((ah, aw), np.uint8)
    for p in pieces:
        x, y = pos[p['name']]; p['atlas'] = dict(x=x, y=y)
        atlas[y:y + p['h'], x:x + p['w']] = np.asarray(Image.open(os.path.join(OUT, p['file'])))[..., 3]
    Image.fromarray(atlas).save(os.path.join(OUT, '_atlas-a4.png'))

    # the logo
    night, base = LG.lockup('night', LOGO_STROKE); day, _ = LG.lockup('day', LOGO_STROKE)
    idx, pn, pd = joint_t8(night, day)
    h, w = idx.shape
    err = max(np.abs(LG.over(p[idx], LG.GROUND[t]) - LG.over(src, LG.GROUND[t])).max() for p, src, t in ((pn, night, 'night'), (pd, day, 'day')))
    Image.fromarray(pn[idx], 'RGBA').save(os.path.join(OUT, 'logo-night.png'))
    Image.fromarray(pd[idx], 'RGBA').save(os.path.join(OUT, 'logo-day.png'))
    Image.fromarray(idx).save(os.path.join(OUT, 'logo-index.png'))
    json.dump(dict(night=pn.tolist(), day=pd.tolist()), open(os.path.join(OUT, 'logo-palettes.json'), 'w'))
    tw, th = pot(w), pot(h)
    logo = dict(name='logo', file={'night': 'logo-night.png', 'day': 'logo-day.png'}, index='logo-index.png', palettes='logo-palettes.json',
                w=w, h=h, baseline_row=int(base), kind='colour', tint='none: carries its own colours, one palette per theme', slice=None,
                format='T8 index + CLUT 8888 (GU_PSM_T8), %dx%d texture, one 256-entry palette per theme' % (tw, th),
                bytes=tw * th, palette_bytes=2 * 1024,
                why_colour='The five arcs and the seven-colour rule are fixed brand colours and the letters are a different ink per theme; a single tint cannot express that. One shared index picture and two palettes do.',
                palette_error='worst channel error on the ground after the palette: %.1f / 255' % err,
                what='The GBAdhoc logo: size C. Letters with 3 px stems on whole pixels (today\'s wordmark is the same letters at 4 px), five arcs, colour rule. The letters\' baseline is row %d.' % base,
                note='The two palettes (2 x 1024 B) fit in the texture\'s unused rows %d to %d, so the logo is one %d B object.' % (h, th - 1, tw * th), used_by=[])
    total_masks = sum(p['bytes'] for p in pieces)
    doc = dict(
        about='Baked pieces for the GBAdhoc PSP UI. Masks are white with 4-bit alpha and are tinted at draw time; the logo carries its own colours. All at 1:1 PSP size.',
        nine_slice='slice = insets in px {l, t, r, b}: the four corners are drawn 1:1, the edges stretch along one axis, the centre along both. A piece with slice null is drawn as it is.',
        memory=dict(
            masks_tight_bytes=total_masks,
            masks_atlas=dict(file='_atlas-a4.png', w=aw, h=ah, rows_used=used, format='A4 (GU_PSM_T4)', bytes=aw * ah // 2, clut_bytes=64,
                             note='All masks packed in one texture with a 1 px gutter. 9-slice pieces must be sampled NEAREST so the gutter never bleeds.'),
            logo_bytes=logo['bytes'], logo_today_bytes=8192,
            total_bytes=aw * ah // 2 + 64 + logo['bytes'],
            net_new_bytes=aw * ah // 2 + 64 + logo['bytes'] - 8192,
            fonts='see ../fonts.json: no new atlas; the title face replaces the headline atlas in place'),
        pieces=pieces + [logo])
    json.dump(doc, open(os.path.join(OUT, 'pieces.json'), 'w'), indent=1)
    for p in pieces + [logo]:
        print('%-13s %3dx%-3d %6d B  %s' % (p['name'], p['w'], p['h'], p['bytes'], 'slice %s' % p['slice'] if p['slice'] else ''))
    print('masks tight %d B; atlas %dx%d A4 = %d B (+64 B ramp), rows used %d; logo %d B (%s); total %d B, net new %d B'
          % (total_masks, aw, ah, aw * ah // 2, used, logo['bytes'], logo['palette_error'], doc['memory']['total_bytes'], doc['memory']['net_new_bytes']))
