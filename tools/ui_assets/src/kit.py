"""kit.py -- GBAdhoc's own drawing calls, in Python (the harmony mockup's pspui.py, extended for the shared design).

Faces
  body   Inter Regular 15: the atlas the PSP build carries (psp/font_ui.h "ui"), read from the integration worktree
         and drawn 1:1 the way fu_draw does, so a screen made here has the PSP's own pixels.
  title  Shippori Mincho ExtraBold 19, rasterised by FreeType with the build's headline metrics (ascent 19): the face
         that replaces Inter SemiBold 19 ("hd") in the build.  The PSP's button glyphs are kept from the Inter bake.
  hd     today's headline face, only for "today" drawings.
EXTRA glyphs (middle dot, e-acute, single guillemet) are rasterised by FreeType from the same TTFs for both faces.
Nothing in the worktree is written.
"""
import os, re, sys
sys.path.append(r'C:\Users\DrSto\AppData\Roaming\Python\Python314\site-packages')
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
B = os.path.normpath(os.path.join(HERE, '..', '..'))                 # builds/
PSP = os.path.join(B, 'mm-integ-worktree', 'gpsp', 'psp')
FONT_DIR = os.path.join(B, 'mm-integ-worktree', 'gpsp', 'assets', 'fonts')
W, H = 480, 272
TRI, O, X, SQ, STAR, STAR_O, LEFT, RIGHT, UP, DOWN = (chr(c) for c in range(0x7F, 0x89))
FIRST = 32
EXTRA = '\u00b7\u00e9\u203a'                                         # middle dot, e-acute, single right guillemet
EXTRA_CODE = {ch: 0x89 + i for i, ch in enumerate(EXTRA)}            # their slots after the ten button glyphs


def _ints(s):
    return [int(v) for v in re.findall(r'-?\d+', s)]


def _load_fonts():
    src = open(os.path.join(PSP, 'font_ui.h'), encoding='utf-8', errors='replace').read()
    faces = {}
    for n in ('ui', 'hd'):
        g = re.search(r'fu_%s_g\[FU_COUNT\] = \{(.*?)\n\};' % n, src, re.S).group(1)
        gl = [tuple(_ints(m)) for m in re.findall(r'\{([^{}]*)\}', g)]
        a = re.search(r'fu_%s_a\[(\d+)\] = \{(.*?)\};' % n, src, re.S)
        aw = int(re.search(r'FU_%s_W\s+(\d+)' % n.upper(), src).group(1))
        atlas = np.array(_ints(a.group(2)), np.uint8).reshape(-1, aw)
        faces[n] = [(atlas[gy:gy + gh, gx:gx + gw], xo, yo, adv) for gx, gy, gw, gh, xo, yo, adv in gl]
        faces[n + '_rows_used'] = int(max(gy + gh for gx, gy, gw, gh, xo, yo, adv in gl))
    return faces


def _ft(font, ch, size, asc):
    adv = int(round(font.getlength(ch)))
    im = Image.new('L', (size * 3, size * 3), 0)
    ImageDraw.Draw(im).text((size, asc), ch, font=font, fill=255, anchor='ls')
    a = np.asarray(im)
    ys, xs = np.where(a > 0)
    if len(ys) == 0:
        return (np.zeros((0, 0), np.uint8), 0, 0, adv)
    return (a[ys.min():ys.max() + 1, xs.min():xs.max() + 1].copy(), int(xs.min()) - size, int(ys.min()), adv)


def _pack_rows(glyphs, width=256):
    x = y = rowh = 0
    for g, _, _, _ in glyphs:
        h, w = g.shape
        if x + w + 1 > width: x, y, rowh = 0, y + rowh + 1, 0
        x += w + 1; rowh = max(rowh, h)
    return y + rowh


_raw = _load_fonts()
FACES = {'hd': _raw['hd']}
_inter = ImageFont.truetype(os.path.join(FONT_DIR, 'Inter-Regular.ttf'), 15)
_serif = ImageFont.truetype(os.path.join(HERE, 'assets', 'ShipporiMincho-800-latin.ttf'), 19)
FACES['body'] = list(_raw['ui']) + [_ft(_inter, ch, 15, 15) for ch in EXTRA]
FACES['title'] = [_ft(_serif, chr(c), 19, 19) for c in range(FIRST, 0x7F)] + list(_raw['hd'][0x7F - FIRST:]) + [_ft(_serif, ch, 19, 19) for ch in EXTRA]
ATLAS_ROWS = dict(body_today=_raw['ui_rows_used'], body_extra=_pack_rows(FACES['body'][-len(EXTRA):]), title=_pack_rows(FACES['title']))


def c565(v):
    r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))


def q565(rgb):
    """An 8-bit colour as the PSP shows it after RGB565."""
    r, g, b = rgb
    return c565(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))


def hexc(s):
    s = s.lstrip('#')
    return tuple(int(s[i:i + 2], 16) for i in (0, 2, 4))


def hq(s):
    return q565(hexc(s))


def _glyph(face, ch):
    gl = FACES[face]
    c = EXTRA_CODE.get(ch, ord(ch))
    if c < FIRST or c - FIRST >= len(gl): c = ord('?')
    return gl[c - FIRST]


def text_w(s, face='body'):
    return sum(_glyph(face, c)[3] for c in s)


def clip_title(t, px, face='body'):
    if text_w(t, face) <= px: return t
    while len(t) > 1:
        t = t[:-1]
        if text_w(t, face) + text_w('...', face) <= px: break
    return t.rstrip(' -') + '...'


def cap(face='body'):
    g = _glyph(face, 'H')
    return g[2], g[0].shape[0]                                       # top row offset, height


def band_y(text_y, band_h, face='body'):                             # vid_band_y
    top, h = cap(face)
    return text_y + top - (band_h - h) // 2


class Scr:
    def __init__(self, bg=(0, 0, 0)):
        self.a = np.empty((H, W, 3), np.float32); self.a[:] = bg
        self.clip = (0, 0, W, H)

    def set_clip(self, x=0, y=0, w=W, h=H):
        self.clip = (x, y, x + w, y + h)

    def _box(self, x, y, w, h):
        x0, y0, x1, y1 = max(x, self.clip[0]), max(y, self.clip[1]), min(x + w, self.clip[2]), min(y + h, self.clip[3])
        return (x0, y0, x1, y1) if x1 > x0 and y1 > y0 else None

    def rect(self, x, y, w, h, col, alpha=255):
        b = self._box(x, y, w, h)
        if not b: return
        x0, y0, x1, y1 = b; t = alpha / 255.0
        self.a[y0:y1, x0:x1] = self.a[y0:y1, x0:x1] * (1 - t) + np.array(col, np.float32) * t

    def grad_a(self, x, y, w, h, col, a_top, a_bot):
        b = self._box(x, y, w, h)
        if not b: return
        x0, y0, x1, y1 = b
        t = (a_top + (a_bot - a_top) * ((np.arange(y0, y1) + 0.5 - y) / h)) / 255.0
        t = t[:, None, None]
        self.a[y0:y1, x0:x1] = self.a[y0:y1, x0:x1] * (1 - t) + np.array(col, np.float32) * t

    def cov(self, x, y, m, col, alpha=255):
        """8-bit coverage m at (x, y) in colour col."""
        h, w = m.shape
        b = self._box(x, y, w, h)
        if not b: return
        x0, y0, x1, y1 = b
        t = (m[y0 - y:y1 - y, x0 - x:x1 - x].astype(np.float32) / 255.0 * (alpha / 255.0))[..., None]
        self.a[y0:y1, x0:x1] = self.a[y0:y1, x0:x1] * (1 - t) + np.array(col, np.float32) * t

    def nine(self, x, y, w, h, m, inset, col, alpha=255):
        """A 9-slice mask: corners 1:1, edges and centre stretched (nearest)."""
        l, t, r, b = inset
        mh, mw = m.shape
        xs = list(range(l)) + [l + (i * (mw - l - r)) // max(1, w - l - r) for i in range(w - l - r)] + list(range(mw - r, mw))
        ys = list(range(t)) + [t + (i * (mh - t - b)) // max(1, h - t - b) for i in range(h - t - b)] + list(range(mh - b, mh))
        self.cov(x, y, m[np.ix_(ys, xs)], col, alpha)

    def text(self, x, y, s, col, face='body'):
        for ch in s:
            g, xo, yo, adv = _glyph(face, ch)
            if g.size: self.cov(x + xo, y + yo, g, col)
            x += adv
        return x

    def image(self, x, y, im, alpha=255):
        """A PIL image, 1:1 (RGBA uses its own alpha as well)."""
        im = im.convert('RGBA'); p = np.asarray(im, np.float32)
        b = self._box(x, y, im.width, im.height)
        if not b: return
        x0, y0, x1, y1 = b; s = p[y0 - y:y1 - y, x0 - x:x1 - x]
        t = s[..., 3:4] / 255.0 * (alpha / 255.0)
        self.a[y0:y1, x0:x1] = self.a[y0:y1, x0:x1] * (1 - t) + s[..., :3] * t

    def png(self):
        return Image.fromarray(np.clip(self.a + 0.5, 0, 255).astype(np.uint8))


BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]])


def to565(a, dither):
    """uint8 RGB -> what a 565 texture or frame buffer holds (the project's hero-art dither when dithered)."""
    a = a.astype(np.int32)
    if dither:
        h, w = a.shape[:2]
        t = np.tile(BAYER, (h // 4 + 1, w // 4 + 1))[:h, :w] - 8
        a = a.copy()
        a[..., 0] = np.clip(a[..., 0] + (t >> 1), 0, 255); a[..., 1] = np.clip(a[..., 1] + (t >> 2), 0, 255); a[..., 2] = np.clip(a[..., 2] + (t >> 1), 0, 255)
    r, g, b = a[..., 0] >> 3, a[..., 1] >> 2, a[..., 2] >> 3
    return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], -1).astype(np.uint8)
