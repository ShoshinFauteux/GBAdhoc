"""Bake the shared UI design into the PSP's one UI asset file.

    python -I tools/ui_assets/bake.py                 bake from the snapshot in tools/ui_assets/design/
    python -I tools/ui_assets/bake.py --sync DIR      copy DIR's pieces/, *.json into the snapshot first
                                                      (DIR = the shared design folder: tokens.json, pieces/)

writes
  gpsp/assets/ui/ui.pak        the file the EBOOT reads into VRAM (psp/ui_bake.inc.c); make_release.sh ships it
                               as PSP/GAME/GBAdhoc/ui/ui.pak
  gpsp/assets/ui/ui-pak.json   what is in it and what each part costs
  gpsp/psp/ui_pak.h            the piece ids and the header's offsets, for the C side (GENERATED)

THE METHOD.  The design is baked PIECES (small white alpha masks, 9-slice insets, the logo with its own palettes)
and two text faces.  The C code places, tints and fades them; it never redraws a mockup.  The masks, the atlas
positions and the logo come from the design's own generator (src/pieces.py, src/logo.py, copied unchanged from the
design folder), so the PSP draws the design's own pixels.

THE FACES, 4-bit (GU_PSM_T4, 16 levels of coverage through a 16-entry alpha ramp):
  body   Inter Regular 15: today's atlas (psp/font_ui.h fu_ui, the EBOOT's own) quantised to 16 levels, plus the
         three extra glyphs (middle dot, e-acute, single guillemet) rasterised from gpsp/assets/fonts/Inter-Regular.ttf.
  title  Shippori Mincho ExtraBold 19 (gpsp/assets/fonts/ShipporiMincho-ExtraBold-latin.ttf, SIL OFL 1.1) for ASCII
         and the extras, the button glyphs kept from today's headline face (fu_hd), ascent 19, line 24.
  Both cover bytes 32..139: ASCII, the ten button glyphs 0x7F..0x88, then 0x89 middle dot, 0x8A e-acute,
  0x8B guillemet.  A C string writes the extras as those bytes.

THE FILE is the VRAM image itself: the EBOOT copies it in and points the GE at it, no decoding.  Little-endian:
  0   'UIP1'          4  size            8  version (1)      12 piece count
  16  pieces          (8 B each: x, y, w, h, l, t, r, b; atlas texels and 9-slice insets, 0 = none)
  20  mask texture    (T4, MASK_W x MASK_H)                  24 ramp (16 x 8888: alpha i * 17, white)
  28  logo texture    (T8, LOGO_TW x TH)                   32 logo palette night   36 logo palette day (256 x 8888)
  40  body glyphs     44 body texture (T4 256 x 128)         48 u16 w, h     52 u8 ascent, line, first, last
  56  title glyphs    60 title texture                       64 u16 w, h     68 u8 ascent, line, first, last
  72  u16 mask w, h   76 u16 logo w, h   80 u16 logo texture w, h   84 u16 baseline row
  every part 64-byte aligned; a glyph is psp/font_ui.h's fu_glyph (u16 x, y; u8 w, h; s8 xoff, yoff, xadv; pad).

Needs numpy and Pillow (user site).
"""
import json
import os
import re
import shutil
import site
import struct
import sys

sys.path.append(site.getusersitepackages())
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
GPSP = os.path.join(REPO, 'gpsp')
SNAP = os.path.join(HERE, 'design')
OUT = os.path.join(GPSP, 'assets', 'ui')
HDR = os.path.join(GPSP, 'psp', 'ui_pak.h')
FONTS = os.path.join(GPSP, 'assets', 'fonts')
FIRST, LAST = 32, 0x8B
EXTRA = '\u00b7\u00e9\u203a'                       # 0x89, 0x8A, 0x8B
MAGIC = 0x31504955                                 # 'UIP1'
HDR_BYTES = 128


def ints(s):
    return [int(v) for v in re.findall(r'-?\d+', s)]


def font_ui_h():
    """Today's two faces from psp/font_ui.h: [(coverage, xoff, yoff, xadv)] for bytes 32..136."""
    src = open(os.path.join(GPSP, 'psp', 'font_ui.h'), encoding='utf-8', errors='replace').read()
    out = {}
    for n in ('ui', 'hd'):
        g = re.search(r'fu_%s_g\[FU_COUNT\] = \{(.*?)\n\};' % n, src, re.S).group(1)
        gl = [tuple(ints(m)) for m in re.findall(r'\{([^{}]*)\}', g)]
        a = re.search(r'fu_%s_a\[(\d+)\] = \{(.*?)\};' % n, src, re.S)
        aw = int(re.search(r'FU_%s_W\s+(\d+)' % n.upper(), src).group(1))
        atlas = np.array(ints(a.group(2)), np.uint8).reshape(-1, aw)
        out[n] = [(atlas[gy:gy + gh, gx:gx + gw], xo, yo, adv) for gx, gy, gw, gh, xo, yo, adv in gl]
    return out


def ft(font, ch, size, asc):
    """One glyph by FreeType, as the design's kit.py draws it: coverage, xoff, yoff (from the line top), advance."""
    adv = int(round(font.getlength(ch)))
    im = Image.new('L', (size * 3, size * 3), 0)
    ImageDraw.Draw(im).text((size, asc), ch, font=font, fill=255, anchor='ls')
    a = np.asarray(im)
    ys, xs = np.where(a > 0)
    if len(ys) == 0:
        return (np.zeros((0, 0), np.uint8), 0, 0, adv)
    return (a[ys.min():ys.max() + 1, xs.min():xs.max() + 1].copy(), int(xs.min()) - size, int(ys.min()), adv)


def q4(a):
    """8-bit coverage -> 16 levels (index i means alpha i * 17)."""
    return np.clip(np.round(np.asarray(a, np.float32) / 17.0), 0, 15).astype(np.uint8)


def pack_face(glyphs, aw=256, ah=128):
    """Row-pack with a 1 px gutter; returns (index atlas, [(x, y, w, h, xoff, yoff, adv)])."""
    atlas = np.zeros((ah, aw), np.uint8)
    recs = []
    x = y = rowh = 0
    for g, xo, yo, adv in glyphs:
        h, w = g.shape if g.size else (0, 0)
        if not (w and h):
            recs.append((0, 0, 0, 0, 0, 0, adv))
            continue
        if x + w > aw:
            x, y, rowh = 0, y + rowh + 1, 0
        if y + h > ah:
            raise SystemExit('face atlas %dx%d too small' % (aw, ah))
        atlas[y:y + h, x:x + w] = q4(g)
        recs.append((x, y, w, h, xo, yo, adv))
        x += w + 1
        rowh = max(rowh, h)
    return atlas, recs, y + rowh


def t4(idx):
    """Index picture (values 0..15) -> PSP T4 bytes: the low nibble is the left texel."""
    idx = idx.astype(np.uint8)
    return (idx[:, 0::2] | (idx[:, 1::2] << 4)).tobytes()


def abgr(rgba):
    r, g, b, a = (int(v) for v in rgba)
    return struct.pack('<I', (a << 24) | (b << 16) | (g << 8) | r)


def sync(src):
    if os.path.isdir(SNAP):
        shutil.rmtree(SNAP)
    os.makedirs(os.path.join(SNAP, 'pieces'))
    for f in ('tokens.json', 'fonts.json'):
        shutil.copy(os.path.join(src, f), SNAP)
    for f in os.listdir(os.path.join(src, 'pieces')):
        if f.endswith(('.png', '.json')):
            shutil.copy(os.path.join(src, 'pieces', f), os.path.join(SNAP, 'pieces'))


def c_name(n):
    return 'UIP_' + re.sub(r'[^A-Z0-9]', '_', n.upper())


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--sync':
        sync(sys.argv[2])
    doc = json.load(open(os.path.join(SNAP, 'pieces', 'pieces.json')))
    masks = [p for p in doc['pieces'] if p['kind'] == 'mask']
    logo = next(p for p in doc['pieces'] if p['name'] == 'logo')

    # masks: the design's own atlas, at its own positions, checked against each piece's file
    at = doc['memory']['masks_atlas']
    mw, mh = at['w'], at['h']
    matlas = np.zeros((mh, mw), np.uint8)
    for p in masks:
        a = np.asarray(Image.open(os.path.join(SNAP, 'pieces', p['file'])).convert('RGBA'))[..., 3]
        x, y = p['atlas']['x'], p['atlas']['y']
        matlas[y:y + p['h'], x:x + p['w']] = q4(a)
        if (q4(a).astype(int) * 17 != a).any():
            raise SystemExit('%s: not a 16-level mask' % p['name'])

    # logo: one index picture, two palettes
    lidx = np.asarray(Image.open(os.path.join(SNAP, 'pieces', logo['index'])))
    lh, lw = lidx.shape
    lth = 1 << (lh - 1).bit_length()
    ltw = 1 << (lw - 1).bit_length()
    ltex = np.zeros((lth, ltw), np.uint8)
    ltex[:lh, :lw] = lidx
    pals = json.load(open(os.path.join(SNAP, 'pieces', logo['palettes'])))

    # faces
    today = font_ui_h()
    inter = ImageFont.truetype(os.path.join(FONTS, 'Inter-Regular.ttf'), 15)
    serif = ImageFont.truetype(os.path.join(FONTS, 'ShipporiMincho-ExtraBold-latin.ttf'), 19)
    body = list(today['ui']) + [ft(inter, ch, 15, 15) for ch in EXTRA]
    # The face buttons in the body face ARE the design's round button pieces (btn-triangle, -circle, -cross,
    # -square at 0x7F..0x82), so every hint string ("\x81 select") draws them with no new code: one row lower
    # than the line top (the specs: text y 254, piece y 255) and 16 px of advance, so with the space after it
    # the word starts 20 px after the piece's left edge (btn_x + 15 + 5).
    for i, name in enumerate(('btn-triangle', 'btn-circle', 'btn-cross', 'btn-square')):
        a = np.asarray(Image.open(os.path.join(SNAP, 'pieces', name + '.png')).convert('RGBA'))[..., 3]
        body[0x7F - FIRST + i] = (a, 0, 1, 16)
    title = ([ft(serif, chr(c), 19, 19) for c in range(FIRST, 0x7F)] + list(today['hd'][0x7F - FIRST:])
             + [ft(serif, ch, 19, 19) for ch in EXTRA])
    assert len(body) == len(title) == LAST - FIRST + 1
    faces = []
    for name, gl, asc, lhgt in (('body', body, 15, 19), ('title', title, 19, 24)):
        atl, recs, used = pack_face(gl)
        faces.append(dict(name=name, atlas=atl, recs=recs, asc=asc, lh=lhgt, rows=used))

    # lay the file out
    blob = bytearray(HDR_BYTES)
    parts = {}

    def put(name, data):
        while len(blob) % 64:
            blob.append(0)
        parts[name] = (len(blob), len(data))
        blob.extend(data)
        return parts[name][0]

    ptab = b''.join(struct.pack('<8B', p['atlas']['x'], p['atlas']['y'], p['w'], p['h'],
                                *((p['slice'][k] for k in 'ltrb') if p['slice'] else (0, 0, 0, 0))) for p in masks)
    o_pieces = put('piece table', ptab)
    o_mask = put('mask atlas (T4 %dx%d)' % (mw, mh), t4(matlas))
    o_ramp = put('alpha ramp (16 x 8888)', b''.join(struct.pack('<I', (i * 17) << 24 | 0xFFFFFF) for i in range(16)))
    o_logo = put('logo (T8 %dx%d)' % (ltw, lth), ltex.tobytes())
    o_pn = put('logo palette night', b''.join(abgr(c) for c in (pals['night'] + [[0, 0, 0, 0]] * 256)[:256]))
    o_pd = put('logo palette day', b''.join(abgr(c) for c in (pals['day'] + [[0, 0, 0, 0]] * 256)[:256]))
    fo = []
    for f in faces:
        g = b''.join(struct.pack('<HHBBbbbx', *r) for r in f['recs'])
        fo.append((put('%s glyphs' % f['name'], g), put('%s atlas (T4 256x128)' % f['name'], t4(f['atlas']))))
    while len(blob) % 64:
        blob.append(0)
    hdr = struct.pack('<4I', MAGIC, len(blob), 1, len(masks))
    hdr += struct.pack('<6I', o_pieces, o_mask, o_ramp, o_logo, o_pn, o_pd)
    for (og, ot), f in zip(fo, faces):
        hdr += struct.pack('<2I2H4B', og, ot, 256, 128, f['asc'], f['lh'], FIRST, LAST)
    hdr += struct.pack('<7H', mw, mh, lw, lh, ltw, lth, logo.get('baseline_row', 0))
    assert len(hdr) <= HDR_BYTES
    blob[:len(hdr)] = hdr

    os.makedirs(OUT, exist_ok=True)
    open(os.path.join(OUT, 'ui.pak'), 'wb').write(bytes(blob))
    for f in ('OFL.txt', 'OFL-ShipporiMincho.txt'):
        shutil.copy(os.path.join(FONTS, f), os.path.join(OUT, f))
    report = dict(file='ui.pak', bytes=len(blob), vram='all of it, in the free VRAM above the screenshot buffer; 0 heap',
                  parts={k: dict(offset=v[0], bytes=v[1]) for k, v in parts.items()},
                  pieces=[dict(name=p['name'], w=p['w'], h=p['h'], slice=p['slice'], bytes_t4=(p['w'] * p['h'] + 1) // 2)
                          for p in masks],
                  logo=dict(w=lw, h=lh, tex_w=ltw, tex_h=lth), faces={f['name']: dict(rows_used=f['rows']) for f in faces})
    json.dump(report, open(os.path.join(OUT, 'ui-pak.json'), 'w'), indent=1)

    with open(HDR, 'w', newline='\n') as h:
        h.write('/* GENERATED by tools/ui_assets/bake.py -- do not edit.\n *\n'
                ' * The ids of the baked pieces in ui.pak (psp/ui_bake.inc.c) and its header\'s\n'
                ' * layout.  The geometry itself is in the file, so a re-baked piece needs no\n'
                ' * rebuild; a new or renamed one does. */\n#ifndef UI_PAK_H\n#define UI_PAK_H\n\n')
        h.write('#define UIPK_MAGIC   0x%08Xu\n#define UIPK_BYTES   %du   /* this bake */\n' % (MAGIC, len(blob)))
        h.write('#define UIPK_FIRST   %d\n#define UIPK_LAST    %d\n\n' % (FIRST, LAST))
        h.write('enum {\n')
        for i, p in enumerate(masks):
            h.write('   %-18s = %d,   /* %dx%d%s */\n' % (c_name(p['name']), i, p['w'], p['h'],
                                                       ', 9-slice' if p['slice'] else ''))
        h.write('   UIP_COUNT          = %d\n};\n\n' % len(masks))
        h.write('/* Glyph bytes past the button glyphs (VID_GLYPH_*), in both faces. */\n'
                '#define UI_GLYPH_DOT   "\\x89"   /* middle dot */\n'
                '#define UI_GLYPH_EACUTE "\\x8A"\n#define UI_GLYPH_NEXT  "\\x8B"   /* single guillemet */\n\n#endif\n')

    for k, (o, n) in parts.items():
        print('%-28s @%6d  %6d B' % (k, o, n))
    print('ui.pak %d B; body rows %d/128, title rows %d/128' % (len(blob), faces[0]['rows'], faces[1]['rows']))


if __name__ == '__main__':
    main()
