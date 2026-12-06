"""prep.py -- gathers the example pictures the screens are rendered over into src/assets/ (run once).

    python -I src/prep.py

These are RUNTIME pictures (the paused game, the plates, covers, hero art): the PSP already has them; they are not
baked pieces.  Everything is an existing GBAdhoc asset or a real capture, placed and never redrawn:
  plate-*.png     the shipped woodblock plates (gpsp/assets/woodblock/*.565), converted 1:1
  hero-emerald    the owner's hero picture, as the Marquee list holds it
  box-<game>-<n>  the owner's box art, scaled DOWN only (128 Shelf, 64 loading, 36 the pair, 28 a room)
  moon-*.png      the 112 px woodblock moon, one per theme (builds/woodblock-loading-out/mockup/src/plates)
  strip-*.png     the bottom 88 rows of the loading plate; grain-*.png: a 64 px tile of its plain sheet (paused-game screens)
  game-emerald    a clean game frame: two real 5.1 captures of the same paused frame, the top of one and the bottom
                  of the other
"""
import os, sys
sys.path.append(r'C:\Users\DrSto\AppData\Roaming\Python\Python314\site-packages')
import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
A = os.path.join(HERE, 'assets')
B = os.path.normpath(os.path.join(HERE, '..', '..'))
ROOT = os.path.dirname(B)
WB = os.path.join(B, 'mm-integ-worktree', 'gpsp', 'assets', 'woodblock')
R51 = os.path.join(B, 'ui-shots-5.1')
BOX = (('Pokemon - Emerald Version (USA, Europe)', 'emerald', (128, 64, 36, 28)), ('Pokemon - FireRed Version (USA)', 'firered', (64, 36, 28)),
       ('Pokemon - LeafGreen Version (USA)', 'leafgreen', (28,)), ('Advance Wars 2 - Black Hole Rising (USA)', 'aw2', (64, 28)))


def plate565(name):
    raw = open(os.path.join(WB, name + '.565'), 'rb').read()
    px = np.frombuffer(raw[len(raw) - 480 * 272 * 2:], '<u2').reshape(272, 480)
    b, g, r = (px >> 11) & 31, (px >> 5) & 63, px & 31                # the PSP's 5650 is B G R from the top bit
    rgb = np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], -1).astype(np.uint8)
    Image.fromarray(rgb).save(os.path.join(A, 'plate-%s.png' % name), optimize=True)


if __name__ == '__main__':
    os.makedirs(A, exist_ok=True)
    for n in ('night', 'day', 'list-night', 'list-day'):
        plate565(n)
    Image.open(os.path.join(ROOT, 'hero', 'Pokemon - Emerald Version (USA, Europe).png')).convert('RGB').save(os.path.join(A, 'hero-emerald.png'), optimize=True)
    for name, key, sizes in BOX:
        box = Image.open(os.path.join(ROOT, 'boxart', name + '.png')).convert('RGB')
        for s in sizes:
            im = box.copy(); im.thumbnail((s, s), Image.LANCZOS); im.save(os.path.join(A, 'box-%s-%d.png' % (key, s)), optimize=True)
    top = np.asarray(Image.open(os.path.join(R51, 'hosting-chip-ingame-dark.png')).convert('RGB'))
    bot = np.asarray(Image.open(os.path.join(R51, 'toast-quicksave-dark.png')).convert('RGB'))
    out = top.copy(); out[136:] = bot[136:]
    Image.fromarray(out).save(os.path.join(A, 'game-emerald.png'), optimize=True)
    WL = os.path.join(B, 'woodblock-loading-out', 'mockup', 'src', 'plates')
    for t in ('night', 'day'):
        Image.open(os.path.join(WL, 'moon-%s-112.png' % t)).save(os.path.join(A, 'moon-%s.png' % t))
    # for the screens shown while a game is paused, where a full plate does not fit in VRAM:
    #   strip-<theme>.png  the loading plate's rows 184-271 as they are (mountains and clouds; its first rows are plain sheet)
    #   grain-<theme>.png  64 x 64 of the same plate's plain sheet (its fine grain about the sheet's mean colour), edges cross-faded so it tiles
    for t in ('night', 'day'):
        a = np.asarray(Image.open(os.path.join(A, 'plate-%s.png' % t)).convert('RGB'), np.float32)
        Image.fromarray(a[184:272].astype(np.uint8)).save(os.path.join(A, 'strip-%s.png' % t))
        g = a[8:72, 20:84]
        n, f = 64, 12
        w = np.ones(n, np.float32); w[:f] = np.linspace(0, 1, f); w[-f:] = np.linspace(1, 0, f)
        m = g.mean((0, 1))
        low = np.asarray(Image.fromarray(g.astype(np.uint8)).filter(ImageFilter.GaussianBlur(5)), np.float32)
        d = g - low                                                  # the fine grain only: broad mottling would show as a 64 px pattern
        d = d * w[None, :, None] + np.roll(d, n // 2, 1) * (1 - w[None, :, None])
        d = d * w[:, None, None] + np.roll(d, n // 2, 0) * (1 - w[:, None, None])
        Image.fromarray(np.clip(m + d + 0.5, 0, 255).astype(np.uint8)).save(os.path.join(A, 'grain-%s.png' % t))
    print('ok', len(os.listdir(A)), 'files')
