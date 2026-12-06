"""pixcheck.py -- a built screen against its design spec, pixel by pixel.

    python -I tools/ui_assets/pixcheck.py DESIGN OUT SPEC=CAPTURE[@THEME] ...

DESIGN is the shared design folder (its src/render.py draws a spec from its JSON alone: the mockup's pictures are
those renders).  Each SPEC (screens/<area>/<id>.json) is rendered for THEME (night by default) and compared with
CAPTURE, a 480x272 PPSSPP GE dump of the same screen from a harness EBOOT.

Two numbers per screen:
  all      % of the 130,560 pixels that differ (any channel by more than TOL = 12: past RGB565 rounding and the
           4-bit coverage of the baked faces and pieces, worst 8.5 / 255)
  chrome   the same over the CHROME only: the pixels the spec's pieces, text and fills change, found by rendering
           the spec a second time with only its run-time pictures (the paused game, plates, covers, hero art),
           scrims and ramps.  The run-time pictures are examples in the spec and differ from a capture by nature
           (another game frame, another cover), so `chrome` is the number that says whether the UI matches.  A pixel
           is chrome when the chrome changes it by more than CHROME = 24, so a translucent band or scrim over a
           different picture does not count as a UI difference.
OUT/<id>-<theme>.png: spec | capture | diff (red = chrome differs, grey = picture differs), 3 x 480 wide.
"""
import importlib.util
import json
import os
import site
import sys

sys.path.append(site.getusersitepackages())
import numpy as np
from PIL import Image

TOL = 12
CHROME = 24
BACKDROP = ('image', 'gradient')


def load_render(design):
    sys.path.insert(0, os.path.join(design, 'src'))
    spec = importlib.util.spec_from_file_location('render', os.path.join(design, 'src', 'render.py'))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def main():
    design, out = sys.argv[1], sys.argv[2]
    R = load_render(design)
    os.makedirs(out, exist_ok=True)
    rows = []
    for arg in sys.argv[3:]:
        spec_path, cap = arg.split('=', 1)
        theme = 'night'
        if '@' in cap:
            cap, theme = cap.rsplit('@', 1)
        spec = json.load(open(spec_path, encoding='utf-8'))
        full = np.asarray(R.render(spec, theme).convert('RGB')).astype(int)
        back = dict(spec, elements=[e for e in spec['elements']
                                    if e['type'] in BACKDROP or e.get('role') == 'scrim'])
        base = np.asarray(R.render(back, theme).convert('RGB')).astype(int)
        got = np.asarray(Image.open(cap).convert('RGB')).astype(int)
        chrome = (np.abs(full - base).max(-1) > CHROME)
        diff = np.abs(full - got).max(-1) > TOL
        n_all = diff.mean() * 100
        n_chr = (diff & chrome).sum() / max(1, chrome.sum()) * 100
        vis = np.zeros_like(got)
        vis[diff & ~chrome] = (90, 90, 90)
        vis[diff & chrome] = (255, 40, 40)
        sheet = np.concatenate([full, got, vis], 1).clip(0, 255).astype(np.uint8)
        name = '%s-%s-%s' % (spec['id'], theme, os.path.splitext(os.path.basename(cap))[0])
        Image.fromarray(sheet).save(os.path.join(out, name + '.png'))
        rows.append((name, n_all, n_chr, int(chrome.sum()), os.path.basename(cap)))
    print('%-28s %7s %8s %8s  %s' % ('screen', 'all %', 'chrome %', 'chrome px', 'capture'))
    for r in rows:
        print('%-28s %7.2f %8.2f %8d  %s' % r)
    json.dump([dict(screen=r[0], all_pct=round(r[1], 2), chrome_pct=round(r[2], 2), chrome_px=r[3], capture=r[4])
               for r in rows], open(os.path.join(out, 'pixcheck.json'), 'w'), indent=1)


if __name__ == '__main__':
    main()
