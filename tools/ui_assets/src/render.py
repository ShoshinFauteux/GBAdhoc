"""render.py -- draws a screen FROM ITS JSON SPEC, and nothing else.

    python -I src/render.py                 -> src/out/<area>/<screen>-<night|day>.png for every spec in ../screens (harmony, matchmaking, browser)
    python -I src/render.py path/to/a.json  -> the same for one spec (written beside src/out/<area>/)

It reads only: the spec, ../tokens.json (colours), ../pieces/*.png (the baked masks and the logo) and the font glyphs
(kit.py).  The layout code in specs.py is not imported.  This is the proof that a spec is complete: the mockup's
pictures are these files.  A PSP port needs the same six element types and nothing more.

Run-time pictures (the paused game, plates, covers, hero art) are examples from src/assets.  The result is passed
through RGB565, as the PSP's frame buffer is.
"""
import os, sys, json, glob
sys.path.append(r'C:\Users\DrSto\AppData\Roaming\Python\Python314\site-packages'); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image
import kit as U

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..'))
A = os.path.join(HERE, 'assets')
TOK = json.load(open(os.path.join(ROOT, 'tokens.json'), encoding='utf-8'))
PIECES = {p['name']: p for p in json.load(open(os.path.join(ROOT, 'pieces', 'pieces.json'), encoding='utf-8'))['pieces']}
_cache = {}


def mask(name):
    if name not in _cache:
        _cache[name] = np.asarray(Image.open(os.path.join(ROOT, 'pieces', PIECES[name]['file'])).convert('RGBA'))[..., 3].copy()
    return _cache[name]


def picture(source, pal):
    """An example of a picture the PSP has at run time."""
    if source == 'game_frame': return Image.open(os.path.join(A, 'game-emerald.png')).convert('RGB')
    if source == 'plate_list': return Image.open(os.path.join(A, 'plate-list-%s.png' % pal)).convert('RGB')
    if source == 'plate_load': return Image.open(os.path.join(A, 'plate-%s.png' % pal)).convert('RGB')
    if source == 'moon': return Image.open(os.path.join(A, 'moon-%s.png' % pal)).convert('RGBA')   # has its own alpha
    if source in ('strip', 'grain'): return Image.open(os.path.join(A, '%s-%s.png' % (source, pal))).convert('RGB')
    if source == 'hero': f = 'hero-emerald.png'
    elif source.startswith('cover:'):
        _, game, size = source.split(':'); f = 'box-%s-%s.png' % (game, size)
    else: raise KeyError(source)
    im = Image.open(os.path.join(A, f)).convert('RGB')
    return Image.fromarray(U.to565(np.asarray(im), True))             # art is stored as dithered 565


def render(spec, theme):
    pal = spec['palette'][theme]
    col = {k: U.hq(v) for k, v in TOK['colour'][pal].items()}
    S = U.Scr(col['bg'])
    for e in spec['elements']:
        a = e.get('alpha', 255)
        if isinstance(a, dict): a = a[pal]
        t = e['type']
        if t == 'image':
            im = picture(e['source'], pal)
            if e.get('tile'):                                        # the picture repeated to fill w x h (nearest, 1:1)
                big = Image.new(im.mode, (e['w'], e['h']))
                for ty in range(0, e['h'], im.height):
                    for tx in range(0, e['w'], im.width):
                        big.paste(im, (tx, ty))
                im = big
            S.image(e['x'], e['y'], im, a)
        elif t == 'fill':
            S.rect(e['x'], e['y'], e['w'], e['h'], col[e['tint']], a)
        elif t == 'gradient':
            S.grad_a(e['x'], e['y'], e['w'], e['h'], col[e['tint']], a[0], a[1])
        elif t == 'piece':
            p = PIECES[e['piece']]
            if p['kind'] == 'colour':
                S.image(e['x'], e['y'], Image.open(os.path.join(ROOT, 'pieces', p['file'][pal])), a)
            else:
                S.cov(e['x'], e['y'], mask(e['piece']), col[e['tint']], a)
        elif t == 'slice':
            s = PIECES[e['piece']]['slice']
            S.nine(e['x'], e['y'], e['w'], e['h'], mask(e['piece']), (s['l'], s['t'], s['r'], s['b']), col[e['tint']], a)
        elif t == 'text':
            if 'clip' in e: S.set_clip(*e['clip'])
            S.text(e['x'], e['y'], e['text'], col[e['tint']], e['face'])
            S.set_clip()
        else:
            raise KeyError(t)
    return Image.fromarray(U.to565(np.asarray(S.png()), False))


def render_file(path, out_dir=None):
    spec = json.load(open(path, encoding='utf-8'))
    d = out_dir or os.path.join(HERE, 'out', spec['area'])
    os.makedirs(d, exist_ok=True)
    for theme in ('night', 'day'):
        render(spec, theme).save(os.path.join(d, '%s-%s.png' % (spec['id'], theme)))
    return spec['id']


if __name__ == '__main__':
    files = sys.argv[1:] or sorted(glob.glob(os.path.join(ROOT, 'screens', '*', '*.json')))
    done = []
    for f in files:
        try:
            done.append(render_file(f))
        except Exception as ex:                                      # another agent's spec may use a piece that is not baked yet
            print('NOT rendered: %s (%s: %s)' % (os.path.relpath(f, ROOT), type(ex).__name__, ex))
    print('rendered', len(done), 'screens from their specs')
