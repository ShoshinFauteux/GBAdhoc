"""specs.py -- AUTHORS the screen specs: ../screens/harmony/*.json and ../screens/matchmaking/*.json.

    python -I src/specs.py

This is the only place a layout is decided.  Each screen is written with the same helpers (header, chip, band, pill,
hints), which measure text with the PSP's own font metrics and emit plain elements with absolute positions:

    image     a picture the PSP already has at run time (the paused game, a plate, a cover, hero art);
              with "tile": true and w, h it is repeated 1:1 to fill that box (the paper grain)
    fill      a flat rectangle        gradient  a vertical alpha ramp
    piece     a baked piece, 1:1      slice     a 9-slice piece stretched to w x h
    text      a string in a face (body / title), x y = the pen origin the PSP's vid_text takes

Every tint is a token name from tokens.json.  render.py draws a screen from its JSON alone, so the JSON is what the
mockup pictures are made of.  "bind" marks what the PSP fills in at run time; the strings here are examples.
"""
import os, sys, json
sys.path.append(r'C:\Users\DrSto\AppData\Roaming\Python\Python314\site-packages'); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit as U
from kit import text_w, clip_title, band_y, TRI, O, X, SQ, STAR, LEFT, RIGHT, UP, DOWN
import tokens as TK

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, '..', 'screens'))
DOT = '\u00b7'
BTN = dict(cross='btn-cross', circle='btn-circle', triangle='btn-triangle', square='btn-square')
GAME_TITLE = 'Pokemon - Emerald Version (USA, Europe)'


class Spec:
    def __init__(self, sid, area, name, where, over_game, note=None):
        self.doc = dict(id=sid, area=area, name=name, where=where, size=[480, 272],
                        palette=dict(night='night', day='night' if over_game and area != 'matchmaking' else 'day'))   # owner 12-06: matchmaking follows the theme
        if note: self.doc['note'] = note
        self.el = []
        self.H = TK.HEADER
        self.used = set()

    def _a(self, e, alpha, kw):
        if alpha != 255: e['alpha'] = alpha
        e.update({k: v for k, v in kw.items() if v is not None})
        self.el.append(e)

    def image(self, source, x, y, alpha=255, **kw):
        self._a(dict(type='image', source=source, x=x, y=y), alpha, kw)

    def fill(self, x, y, w, h, tint, alpha=255, **kw):
        self._a(dict(type='fill', x=x, y=y, w=w, h=h, tint=tint), alpha, kw)

    def grad(self, x, y, w, h, tint, a0, a1):
        self.el.append(dict(type='gradient', x=x, y=y, w=w, h=h, tint=tint, alpha=[a0, a1]))

    def piece(self, name, x, y, tint=None, alpha=255, **kw):
        self.used.add(name)
        e = dict(type='piece', piece=name, x=x, y=y)
        if tint: e['tint'] = tint
        self._a(e, alpha, kw)

    def slice(self, name, x, y, w, h, tint, alpha=255, **kw):
        self.used.add(name)
        self._a(dict(type='slice', piece=name, x=x, y=y, w=w, h=h, tint=tint), alpha, kw)

    def text(self, x, y, s, tint, face='body', anchor='left', clip=None, **kw):
        """anchor left: x is the pen origin; right: x is the right edge; center: x is the centre.  Returns the end x."""
        w = text_w(s, face)
        x0 = x if anchor == 'left' else x - w if anchor == 'right' else x - w // 2
        e = dict(type='text', face=face, x=x0, y=y, text=s, tint=tint)
        if anchor != 'left': e['anchor'] = anchor; e['anchor_x'] = x
        if clip: e['clip'] = clip
        e.update({k: v for k, v in kw.items() if v is not None})
        self.el.append(e)
        return x0 + w

    def save(self, folder=None):
        self.doc['pieces'] = sorted(self.used)
        self.doc['elements'] = self.el
        d = folder or os.path.join(OUT, self.doc['area'])
        os.makedirs(d, exist_ok=True)
        head = {k: v for k, v in self.doc.items() if k != 'elements'}
        body = json.dumps(head, indent=1, ensure_ascii=False)[:-2] + ',\n "elements": [\n' + ',\n'.join('  ' + json.dumps(e, ensure_ascii=False) for e in self.el) + '\n ]\n}\n'
        with open(os.path.join(d, self.doc['id'] + '.json'), 'w', encoding='utf-8', newline='\n') as f:
            f.write(body)
        return self


# ---- shared chrome -----------------------------------------------------------------------------------------------
def badge(S, x, y):
    bw = 16 + text_w('GBA')
    S.slice('round3', x, y, bw, 20, 'ink', {'night': 26, 'day': 20})
    for k in range(3):
        S.fill(x + 2 + (k * (bw - 4)) // 3, y + 18, ((k + 1) * (bw - 4)) // 3 - (k * (bw - 4)) // 3, 2, 'gba%d' % k)
    S.text(x + 8, y + 2, 'GBA', 'ink2', bind='console.id')


def battery(S, xr, y):
    tw = text_w('100%'); x0 = xr - tw - 4 - 16; yt = y + 7
    S.text(xr, y + 2, '100%', 'ink', anchor='right', bind='battery.percent')
    S.piece('battery', x0, yt, 'ink')
    S.fill(x0 + 2, yt + 2, 10, 6, 'ok', bind='battery.charge', note='width = percent of 10; ink when not charging, bad when low')


def chip(S, right, y, status, s):
    """The paper slip: panel, hairline, status dot, words.  Returns its left edge."""
    w = 7 + 7 + 5 + text_w(s) + 8; x = right - w
    S.slice('round3', x, y, w, 20, 'panel', 240, role='chip')
    S.slice('round3-line', x, y, w, 20, 'line2')
    S.piece('dot7', x + 7, y + 7, status)
    S.text(x + 19, y + 1, s, 'ink', bind='session.status')
    return x


def toast(S, y, status, s):
    w = 7 + 7 + 5 + text_w(s) + 8; x = 240 - w // 2
    S.slice('round3', x, y, w, 20, 'panel', 240, role='toast')
    S.slice('round3-line', x, y, w, 20, 'line2')
    S.piece('dot7', x + 7, y + 7, status)
    S.text(x + 19, y + 1, s, 'ink', bind='toast.text')


def list_toast(S, status, s):
    """A toast on a game-list shell (tokens toast.place.list): on the header row, from x 146.  Draw the header with
    count=None while it shows."""
    w = 7 + 7 + 5 + text_w(s) + 8; x, y = 146, TK.HEADER['list']['badge_y']
    S.slice('round3', x, y, w, 20, 'panel', 240, role='toast')
    S.slice('round3-line', x, y, w, 20, 'line2')
    S.piece('dot7', x + 7, y + 7, status)
    S.text(x + 19, y + 1, s, 'ink', bind='toast.text')


def menu_head(S, title, sub=None, chip_=None):
    """Logo, the screen's name on the logo's baseline, badge and battery; line 2: the game's name left, the chip right."""
    m = S.H['menu']
    S.piece('logo', m['logo_x'], m['logo_y'])
    if title:
        S.text(m['title_x'], m['title_y'], title, 'ink', 'title', role='screen name')
    bw = 16 + text_w('GBA')
    battery(S, 460, m['cluster_y'])
    badge(S, 460 - text_w('Room 7') - 12 - bw, m['cluster_y'])
    right = 460
    if chip_:
        right = chip(S, 460, m['chip_y'], *chip_) - 12
    if sub:
        S.text(22, m['line2_y'], clip_title(sub, right - 22), 'ink3', bind='game.name')


def over_game(S, scrim):
    S.image('game_frame', 0, 0, note='the paused game, as the build draws it today')
    S.fill(0, 0, 480, 272, 'bg', scrim, role='scrim')
    S.grad(0, 152, 480, 120, 'bg', 0, 165)


def solid(S):
    """A solid ground in the page colour: nothing of the game shows (owner, 2026-12-06: readability first)."""
    S.fill(0, 0, 480, 272, 'bg', role='ground')


def plate_ground(S):
    """The woodblock ground of the approved matchmaking mockup: the moon top centre, the mountain and cloud strip
    standing on the footer.  Two pictures on a flat ground, not a full-screen plate (tokens.json pictures.vram)."""
    solid(S)
    S.image('grain', 0, 0, w=480, h=164, tile=True, role='paper sky', note='the 64 px paper tile repeated over the sky')
    S.image('moon', 184, 40, role='moon')
    S.image('strip', 0, 164, role='mountain strip', note='the loading plate\'s rows 184-271; ends on the footer\'s top edge')


def band(S, text_y, w, h):
    by = band_y(text_y, h)
    S.slice('band', 0, by, w, h, 'ink', 40, role='selection')
    S.fill(0, by, 4, h, 'ink')


def _hint_w(icon, label):
    kind, v = icon
    iw = 15 if kind == 'btn' else text_w(v)
    return iw + 5 + text_w(label), iw


def _hint(S, x, ty, iy, icon, label, tint='ink2'):
    kind, v = icon
    w, iw = _hint_w(icon, label)
    if kind == 'btn':
        S.piece(BTN[v], x, iy, 'ink')
    else:                                                            # a d-pad arrow or a key's name, from the font
        S.text(x, ty, v, 'ink')
    S.text(x + iw + 5, ty, label, tint)
    return w


def footer(S, items, strip=True):
    """The menu footer: a hairline, a quiet strip, the hints centred."""
    if strip:
        S.fill(0, 252, 480, 1, 'line'); S.fill(0, 253, 480, 19, 'bg', 220)
    total = sum(_hint_w(i, l)[0] for i, l in items) + 14 * (len(items) - 1)
    x = (480 - total) // 2
    for icon, label in items:
        x += _hint(S, x, 254, 255, icon, label) + 14


def list_footer(S, items, end=None):
    """The game list's hints: left-aligned from x 14; a lit hint says the highlighted game has what it opens.
    `end` = (text, tint): a figure right-aligned at x 466 (a count), which the hints must stop short of."""
    total = sum(_hint_w(i, l)[0] for i, l, _ in items)
    room = 452 - (text_w(end[0]) + 14 if end else 0)
    gap = 14 if len(items) < 2 else min(14, (room - total) // (len(items) - 1))
    assert gap >= 7 and total <= room, 'list hints do not fit: gap %d' % gap
    if end:
        S.text(466, 252, end[0], end[1], anchor='right')
    x = 14
    for icon, label, lit in items:
        x += _hint(S, x, 252, 253, icon, label, 'ink' if lit else 'ink3') + gap


def pill(S, x, y, label, icon=None, primary=False, focus=False):
    w = 12 + (20 if icon else 0) + text_w(label) + 12
    if focus:
        S.slice('focus13', x - 3, y - 3, w + 6, 26, 'ink', role='focus')
    if primary:
        S.slice('round10', x, y, w, 20, 'btn')
    else:
        S.slice('round10', x, y, w, 20, 'panel'); S.slice('round10-line', x, y, w, 20, 'line2')
    tx = x + 12
    if icon:
        S.piece(BTN[icon], x + 9, y + 3, 'on_btn' if primary else 'ink'); tx = x + 9 + 15 + 5
    S.text(tx, y + 1, label, 'on_btn' if primary else 'ink')
    return w


def pill_w(label, icon=None):
    return 12 + (20 if icon else 0) + text_w(label) + 12


def status_chip(S, x, y, status, label):
    w = 9 + 7 + 5 + text_w(label) + 10
    S.slice('round10', x, y, w, 20, status, 34); S.slice('round10-line', x, y, w, 20, status, 120)
    S.piece('dot7', x + 9, y + 7, status); S.text(x + 21, y + 1, label, status + '_text')
    return w


def plain_chip(S, x, y, label):
    w = 10 + text_w(label) + 10
    S.slice('round10', x, y, w, 20, 'panel', 220); S.slice('round10-line', x, y, w, 20, 'line2')
    S.text(x + 10, y + 1, label, 'ink2')
    return w


def cover(S, game, size, x, y, alpha=255):
    S.image('cover:%s:%d' % (game, size), x, y, alpha, bind='room.cover')
    S.slice('round2-line', x - 1, y - 1, size + 2, size + 2, 'shadow', alpha)


CODE_W, CODE_P = 17, 18                   # a code tile and the pitch: Inter's W is 15 px of ink, so 1 px each side
CODE_SPAN = 3 * CODE_P + CODE_W           # four tiles, 71 px


def ink(ch, face='body'):
    """A glyph's ink box across: (left edge from the pen, width), from the coverage the PSP draws (the bake's
    16 levels: a texel shows from 9/255).  tools/ui_assets/bake.py writes the same numbers for the PRX."""
    g, xo, _yo, adv = U._glyph(face, ch)
    cols = [i for i in range(g.shape[1]) if (g[:, i] >= 9).any()] if g.size else []
    return (xo + cols[0], cols[-1] - cols[0] + 1) if cols else (0, adv)


def code(S, x, y, letters, linkable):
    """The four letters in tiles 17 x 19 at an 18 px pitch, each centred on its ink (not its advance); the 11 px caps
    sit 4 px from the tile's top and bottom (pen y = the tile's y)."""
    for k, ch in enumerate(letters):
        tx = x + CODE_P * k
        lx, iw = ink(ch)
        px = tx + (CODE_W - iw) // 2 - lx
        if linkable:
            S.slice('round3', tx, y, CODE_W, 19, 'btn'); S.text(px, y, ch, 'on_btn')
        else:
            S.slice('round3-line', tx, y, CODE_W, 19, 'line2'); S.text(px, y, ch, 'ink3')


def dialog(S, x, y, w, h):
    S.fill(0, 0, 480, 252, 'scrim', 168, role='dialog scrim')
    S.slice('shadow', x - 7, y - 3, w + 14, h + 14, 'black', 200)
    S.slice('round10', x, y, w, h, 'panel'); S.slice('round10-line', x, y, w, h, 'line2')


# ---- harmony: the game list shells -----------------------------------------------------------------------------------
ROWS = (('Kirby & The Amazing Mirror', 0, 0), ('The Legend of Zelda - The Minish Cap', 0, 0), ('Mario Kart - Super Circuit', 0, 0),
        ('Pokemon - Emerald Version', 0, 1), ('Advance Wars 2 - Black Hole Rising', 1, 0), ('Castlevania - Aria of Sorrow', 0, 0),
        ('Final Fantasy Tactics Advance', 0, 0), ('Fire Emblem - The Sacred Stones', 0, 0))
LIST_HINTS = ((('btn', 'cross'), 'Play', 0), (('glyph', LEFT), 'States', 1), (('glyph', RIGHT), 'Cheats', 1), (('btn', 'square'), 'Star', 0),
              (('glyph', 'R'), 'Online', 0), (('glyph', 'START'), 'Settings', 0))


def list_header(S, count='9 games'):
    L = S.H['list']
    S.piece('logo', L['logo_x'], L['logo_y'])
    ty, by = L['text_y'], L['badge_y']
    bw = 16 + text_w('GBA'); x = 460 - bw
    badge(S, x, by)
    x -= 4 + text_w(TRI); S.text(x, ty, TRI, 'ink3', note='TRIANGLE switches console')
    pw = 8 + text_w(STAR) + 4 + text_w('1') + 8; x -= 14 + pw
    S.slice('round3', x, by, pw, 20, 'bg', 140)
    S.text(x + 8, ty, STAR, 'ink3'); S.text(x + 8 + text_w(STAR) + 4, ty, '1', 'ink3', bind='list.favourites')
    x -= 6 + text_w('SELECT'); S.text(x, ty, 'SELECT', 'ink3')
    if count:
        S.text(x - 16, ty, count, 'ink3', anchor='right', bind='list.count')
    return 460 - bw


def shelf(count='9 games'):
    S = Spec('shelf', 'harmony', 'Game list, Shelf', 'The first screen a player sees. Single player, offline; R opens Open rooms.', False)
    dy = S.H['list']['content_dy']
    S.image('plate_list', 0, 0, note='the woodblock list plate the Shelf already draws')
    list_header(S, count)
    by = band_y(48 + dy + 3 * 25, 25)
    S.slice('band', 0, by, 300, 25, 'card', role='selection'); S.fill(0, by, 3, 25, 'ink')
    clip = [0, 42 + dy, 300, 204 - dy]
    for i, (name, fav, sav) in enumerate(ROWS):
        y = 48 + dy + i * 25; d = abs(i - 3)
        S.text(20, y, clip_title(name, 208), 'ink' if d == 0 else 'ink2' if d == 1 else 'ink3', clip=clip, bind='list.row.name')
        if fav: S.text(234, y, STAR, 'ink' if d == 0 else 'ink_far', clip=clip)
        if sav: S.text(288, y, 'SAVE', 'ink' if d == 0 else 'ink3', anchor='right', clip=clip)
    S.fill(304, 44 + dy, 2, 198 - dy, 'card'); S.fill(304, 44 + dy + 44, 2, 154 - dy, 'ink3', role='list position')
    S.fill(332 + 3, 40 + dy + 4, 128, 128, 'shadow', 90)
    S.image('cover:emerald:128', 332, 40 + dy, bind='list.cover')
    S.text(332, 178 + dy, '16 MB', 'ink3'); S.text(332, 196 + dy, 'save present', 'ink')
    S.fill(0, 247, 480, 25, 'bg', 205); S.fill(0, 246, 480, 1, 'line')
    list_footer(S, LIST_HINTS)
    return S


def marquee():
    S = Spec('marquee', 'harmony', 'Game list, Marquee', 'A game with hero art.', False)
    S.image('hero', 0, 0, note='hero art, full bleed')
    S.fill(0, 0, 480, 272, 'bg', {'night': 85, 'day': 140}, role='scrim')
    S.grad(0, 232, 480, 40, 'bg', 0, 190)
    list_header(S, count=None)
    S.text(20, 74, 'Pokemon - Emerald Version', 'ink', 'title', clip=[20, 68, 244, 30], bind='game.name', note='scrolls when wider than the clip, as today')
    xe = S.text(20, 102, '16 MB', 'ink2'); S.text(xe + 14, 102, 'save present', 'ink')
    for i, (name, fav) in enumerate((('The Legend of Zelda - The Minish Cap', 0), ('Mario Kart - Super Circuit', 0), ('Pokemon - Emerald Version', 0),
                                     ('Advance Wars 2 - Black Hole Rising', 1), ('Castlevania - Aria of Sorrow', 0))):
        y = 128 + i * 24; d = abs(i - 2)
        S.text(32, y, clip_title(name, 232), 'ink' if d == 0 else 'ink2' if d == 1 else 'ink3', bind='list.row.name')
        if fav: S.text(270, y, STAR, 'ink' if d == 0 else 'ink_far')
    S.fill(20, band_y(176, 21), 3, 21, 'ink', role='selection')
    S.fill(10, 128, 2, 116, 'card'); S.fill(10, 164, 2, 44, 'ink3', role='list position')
    list_footer(S, LIST_HINTS)
    return S


def loading():
    S = Spec('loading', 'harmony', 'Loading', 'From the Shelf list: the woodblock plate, the cover on the moon.', False)
    L = S.H['list']
    S.image('plate_load', 0, 0, note='the woodblock loading plate, with its moon')
    S.piece('logo', L['logo_x'], L['logo_y'])
    bw = 16 + text_w('GBA'); x = 460 - bw
    badge(S, x, L['badge_y'])
    cy = L['badge_y'] + 10
    for i, (dx, dyy) in enumerate(((0, -7), (5, -5), (7, 0), (5, 5), (0, 7), (-5, 5), (-7, 0), (-5, -5))):
        S.fill(x - 13 + dx - 1, cy + dyy - 1, 3, 3, 'ink', 50 + 25 * ((i + 5) % 8), role='busy ring' if i == 0 else None)
    S.fill(240 - 32 + 2, 90 - 32 + 3, 64, 64, 'shadow', 110)
    S.image('cover:emerald:64', 208, 58, bind='game.cover')
    S.text(240, 130, clip_title(GAME_TITLE, 440, 'title'), 'ink', 'title', anchor='center', bind='game.name')
    S.text(20, 156, 'Reading ROM', 'ink2', bind='load.step'); S.text(460, 156, '7168 / 16384 KiB', 'ink3', anchor='right', bind='load.amount')
    S.slice('round2', 20, 180, 440, 4, 'ink3', 160, role='bar track')
    S.slice('round2', 20, 180, 7168 * 440 // 16384, 4, 'ink', role='bar fill')
    return S


# ---- harmony: Settings as shipped in 5.0.x (six categories, one page each, L/R slides between them) ----------------
# Every row is where the shipped build has it (src/capture/measure.py): rows at y 80 + 21 i, the category on line 2
# with its six pips, the info line at y 234.  Opened from the game list it sits on the list's plate and follows the
# theme; opened in a game it is the same page over the paused game with the night palette.
TOP = (('Display', 'Fit, Nearest, Native'), ('System', 'Volume 100, 333 MHz, dark'), ('Features', 'Rewind off, fast-forward 3x'),
       ('Captures', 'PNG, As displayed'), ('Controls', 'Default, stick off'), ('Wireless', 'Room 7, online on'))
# id, label, note after the label, rows (label, value, kind), info line.  kind: '' a value, 'link' opens a page, 'off' greyed
CATS = (
    ('display', 'DISPLAY', '(GBA)', (('Video scale', 'Fit', ''), ('Smoothing', 'Nearest', ''), ('Screen effect', 'None', ''), ('Colour', 'Native', ''), ('Ambient bars', 'None', '')),
     None),                                                          # the shipped page has no info line for this row
    ('system', 'SYSTEM', None, (('Volume', '100', ''), ('FPS counter', 'Off', ''), ('CPU clock', '333 MHz', ''), ('Theme', 'Dark', ''), ('Menu style', 'Shelf', '')),
     'Sound at full volume, as the game plays it.'),
    ('features', 'FEATURES', None, (('Rewind', 'Off', ''), ('Rewind length', 'Medium', 'off'), ('Fast-forward speed', '3x', ''), ('Fast-forward button', 'Hold', '')),
     'Hold Rewind: the game runs backwards.'),
    ('captures', 'CAPTURES', None, (('Capture source', 'As displayed', ''), ('File format', 'PNG', ''), ('Save folder', 'PICTURE/GBAdhoc', '')),
     'As displayed: the whole screen as you see it, no menus.'),
    ('controls', 'CONTROLS', None, (('Button mapping', 'Default', 'link'), ('Thumbstick', 'Off', ''), ('Turbo buttons', 'None', 'link'), ('Confirm quick load', 'On', ''), ('Confirm quick save', 'Off', '')),
     'Game buttons and shortcuts.'),
    ('wireless', 'WIRELESS', None, (('Online play', 'On', ''), ('Default host link', 'Auto: ask', ''), ('Ad hoc channel', 'Automatic', ''), ('Room', 'Room 7', ''),
                                    ('Share game data', 'Saves and states', ''), ('Join: scan for rooms', '', 'link'), ('Session overlay', 'On', ''), ('Fast link', 'Off', '')),
     'Then Wireless > Online.'),
)
# Row pitch and band height.  Every category uses the shipped Settings pitch (21) except Wireless, which has eight rows
# since the owner's decision of 2026-12-06 (Share game data and Join: scan for rooms came from the game list's Wireless
# page).  At 21 the eighth row runs into the info line; at 18, the pitch of the shipped in-game Wireless screen and its
# eight rows, all eight end at y 225, clear of it.
PITCH = {'wireless': (18, 19)}


def settings_ground(S):
    S.image('plate_list', 0, 0, note='the list plate the Shelf already holds; from Marquee with hero art, the hero bake as today')
    S.fill(0, 0, 480, 272, 'bg', 96, role='scrim'); S.grad(0, 152, 480, 120, 'bg', 0, 165)


def info_line(S, s, dx=0):
    if s: S.text(22 + dx, 234, s, 'ink3', role='info line')


def settings_top():
    S = Spec('settings-top', 'harmony', 'Settings', 'START on the game list: the six categories.', False)
    settings_ground(S)
    menu_head(S, 'Settings', 'GBAdhoc 5.0.1-beta.1 (4a8443b)')
    for i, (a, b) in enumerate(TOP):
        y = 80 + 21 * i; on = i == 0
        if on: band(S, y, 460, 20)
        S.text(30, y, a, 'ink' if on else 'ink2')
        S.text(428, y, b, 'ink' if on else 'ink3', anchor='right', bind='settings.summary')
        S.text(432, y, RIGHT, 'ink' if on else 'ink3')
    info_line(S, 'The picture, per console.')
    footer(S, ((('glyph', UP + DOWN), 'Move'), (('btn', 'cross'), 'Open'), (('btn', 'circle'), 'Back')))
    return S


def category_body(S, k, on=0, dx=0):
    """One category's page body (line 2, pips, rows, info line), shifted dx: the L/R slide moves exactly this."""
    cid, label, note, rows, info = CATS[k]
    xe = S.text(22 + dx, 48, label, 'ink', role='category')
    if note: xe = S.text(xe + 6, 48, note, 'ink3')
    S.fill(xe + 8, 56, 372 + dx - xe - 8, 1, 'ink3', 110)
    for j in range(6):
        S.fill(384 + 10 * j + dx, 54, 6, 6, 'ink' if j == k else 'ink3', 255 if j == k else 150, role='category pips' if j == 0 else None)
    pitch, bh = PITCH.get(cid, (21, 20))
    for i, (a, b, kind) in enumerate(rows):
        y = 80 + pitch * i; sel = i == on
        if sel:
            by = band_y(y, bh)
            S.slice('band', dx, by, 460, bh, 'ink', 40, role='selection'); S.fill(dx, by, 4, bh, 'ink')
        S.text(30 + dx, y, a, 'ink3' if kind == 'off' else 'ink' if sel else 'ink2')
        if kind == 'link' or sel:
            if b: S.text(428 + dx, y, b, 'ink' if sel else 'ink3', anchor='right')
            S.text(432 + dx, y, RIGHT, 'ink' if sel else 'ink3')
            if sel and kind != 'link':
                S.text(428 + dx - text_w(b) - 14, y, LEFT, 'ink')
        else:
            S.text(440 + dx, y, b, 'ink3', anchor='right')
    info_line(S, info, dx)


def category_footer(S, k):
    link = CATS[k][3][0][2] == 'link'
    footer(S, ((('glyph', UP + DOWN), 'Move'), (('btn', 'cross'), 'Open') if link else (('glyph', LEFT + RIGHT), 'Change'),
               (('glyph', 'L/R'), 'Category'), (('btn', 'circle'), 'Back')))


def settings_cat(k):
    def make():
        cid = CATS[k][0]
        S = Spec('settings-' + cid, 'harmony', 'Settings: ' + CATS[k][1].capitalize(), 'Category %d of 6. L / R step between categories.' % (k + 1), False,
                 note='Eight rows: the six shipped ones plus Share game data and Join: scan for rooms, after Room (they were on the game list\'s Wireless page, which R no longer opens). This page alone uses an 18 px row pitch, the in-game Wireless screen\'s, so all eight clear the info line; at the Settings pitch of 21 the eighth row would overlap it.' if cid == 'wireless' else None)
        settings_ground(S)
        menu_head(S, 'Settings')
        category_body(S, k)
        category_footer(S, k)
        return S
    return make


def settings_slide():
    S = Spec('settings-slide', 'harmony', 'Settings: the L/R slide', 'R on Display, a few frames in: Display leaves to the left, System arrives from the right.', False,
             note='The same two page bodies with an x offset (vid_shift_x): -196 and +284 here; 480 px over 12 frames, easing out. Header and footer stand still. Pieces and text move together, which is why screens are not baked whole.')
    settings_ground(S)
    menu_head(S, 'Settings')
    category_body(S, 0, dx=-196)
    category_body(S, 1, dx=284)
    category_footer(S, 1)
    return S


# Controls (#39: a game button can have two PSP buttons; SELECT adds the second)
GAME_BTN = (('A', (O,)), ('B', (X,)), ('L', ('L',)), ('R', ('R',)), ('Start', ('START',)), ('Select', ('SELECT',)), ('Up', ('UP',)), ('Down', ('DOWN',)),
            ('Left', ('LEFT',)), ('Right', ('RIGHT',)))
SHORTCUT = (('Fast-forward', None, (SQ,), 0), ('Video preset', 'auto', (TRI,), 2), ('Quick save', None, ('SELECT', 'L'), 0), ('Quick load', None, ('SELECT', 'R'), 0),
            ('Screenshot', None, ('SELECT', 'L', 'R'), 0), ('Pause screen', None, ('SELECT', TRI), 0), ('Mystery Gift', None, ('SELECT', 'DOWN'), 0),
            ('Rewind', None, (TRI,), 2), ('Menu', 'hold', ('START+SELECT',), 1), ('Home', 'fixed', ('HOME',), 3))


def key_chip(S, xr, y, parts, kind=0):
    """Chips right-aligned at xr, joined by '+'.  kind 0 bound, 1 locked, 2 unassigned-looking (dim), 3 fixed (dim row)."""
    w = sum(text_w(p) + 12 for p in parts) + (len(parts) - 1) * (text_w('+') + 8)
    x = xr - w; by = band_y(y, 16)
    for i, pt in enumerate(parts):
        if i:
            S.text(x + 4, y, '+', 'ink3'); x += text_w('+') + 8
        cw = text_w(pt) + 12
        if kind == 0:
            S.slice('round3', x, by, cw, 16, 'ink', {'night': 40, 'day': 28}); S.text(x + 6, y, pt, 'ink')
        else:
            S.slice('round3', x, by, cw, 16, 'card'); S.text(x + 6, y, pt, 'ink3' if kind != 1 else 'ink2')
        x += cw
    return xr - w


def controls():
    S = Spec('controls', 'harmony', 'Controls', 'Settings > Controls > Button mapping.', False,
             note='As shipped in 5.0.x (#39): SELECT on a game button adds a second PSP button; the two chips then stand side by side joined by +.')
    settings_ground(S)
    menu_head(S, 'Controls')
    xe = S.text(20, 48, 'GAME BUTTONS', 'ink'); S.fill(xe + 8, 56, 180 - xe - 8, 1, 'ink3', 110)
    xe = S.text(206, 48, 'SHORTCUTS', 'ink'); S.fill(xe + 8, 56, 450 - xe - 8, 1, 'ink3', 110)
    for i, (a, parts) in enumerate(GAME_BTN):
        y = 68 + 16 * i
        if i == 0:
            by = band_y(y, 16)
            S.slice('band', 12, by, 176, 16, 'ink', 40, role='selection'); S.fill(12, by, 3, 16, 'ink')
        S.text(24, y, a, 'ink' if i == 0 else 'ink2')
        key_chip(S, 180, y, parts)
    S.text(24, 228, 'Turbo buttons', 'ink2')
    by = band_y(228, 16); S.slice('round3-line', 132, by, 48, 16, 'ink3', 160); S.text(138, 228, 'none', 'ink3')
    for i, (a, note, parts, kind) in enumerate(SHORTCUT):
        y = 68 + 16 * i
        S.text(210, y, a, 'ink3' if kind == 3 else 'ink2')
        x = key_chip(S, 450, y, parts, kind)
        if note: S.text(x - 14, y, note, 'ink3', anchor='right')
    S.text(210, 228, 'Reset to defaults', 'ink2')
    footer(S, ((('btn', 'cross'), 'Rebind'), (('glyph', 'SELECT'), 'Add 2nd'), (('btn', 'square'), 'None'), (('btn', 'triangle'), 'Default'), (('btn', 'circle'), 'Back')))
    return S


# ---- harmony: the in-game menu and Wireless, as shipped in 5.0.x ------------------------------------------------------
MENU = (('Resume', ''), ('Save states', '3 of 5 used'), ('Wireless', ''), ('Settings', ''), ('Cheats', '1 on'),
        ('Reset game', ''), ('Quit Game', ''), ('Exit', ''))


def ingame():
    S = Spec('ingame', 'harmony', 'In-game menu', 'START + SELECT over the paused game. Dark in both themes.', True)
    over_game(S, 200)
    menu_head(S, None, GAME_TITLE)
    for i, (a, b) in enumerate(MENU):
        y = 76 + 19 * i
        if i == 0: band(S, y, text_w(a) + 44, 21)
        S.text(18, y, a, 'ink' if i == 0 else 'ink2')
        if b: S.text(18 + text_w(a) + 12, y, b, 'ink3')
    info_line(S, 'Back to the game.')
    footer(S, ((('glyph', UP + DOWN), 'Move'), (('btn', 'cross'), 'Select'), (('btn', 'circle'), 'Resume')))
    return S


WL = (('Room', 'Room 7'), ('Host', 'Link Cable / Wireless Adapter'), ('Join: scan for rooms', ''), ('Join room', 'Room 7'), ('Ad hoc channel', 'Automatic'),
      ('Fast link', 'Off'), ('Mystery Gift', 'Phone hotspot'), ('Online', 'Experimental'))


def wireless():
    S = Spec('wireless', 'harmony', 'Wireless', 'In-game menu > Wireless, the Online row selected: the last screen before the matchmaking screens.', True)
    over_game(S, 200)
    menu_head(S, 'Wireless', None, ('ink3', 'Room 7'))
    for i, (a, b) in enumerate(WL):
        y = 72 + 18 * i; on = i == 7
        if on: band(S, y, 304, 19)
        S.text(18, y, a, 'ink' if on else 'ink2')
        if b: S.text(300, y, b, 'ink' if on else 'ink3', anchor='right')
    info_line(S, 'Link over the internet with a room code.')
    footer(S, ((('glyph', UP + DOWN), 'Move'), (('btn', 'cross'), 'Select'), (('btn', 'circle'), 'Back')))
    return S


def notes():
    S = Spec('notes', 'harmony', 'In play: toast and status chip', 'A toast at the top centre, the status chip in the top-right corner.', True,
             note='The chip honours Settings > Session overlay. Only these two things are drawn over a running game.')
    S.image('game_frame', 0, 0, note='the running game')
    toast(S, 8, 'ok', 'State saved')
    chip(S, 470, 8, 'wait', 'Room 7 %s waiting' % DOT)
    return S


# ---- matchmaking: the in-game Online screens -------------------------------------------------------------------------
NET = ('ok', 'Home Wi-Fi')


def online():
    S = Spec('online', 'matchmaking', 'Online', 'Wireless > Online: the first matchmaking screen.', True)
    m = S.H['menu']
    solid(S)
    menu_head(S, 'Online', None, NET)
    S.text(18, m['line2_y'], 'Pok\u00e9mon Emerald', 'ink', 'title', bind='game.short_name')
    S.text(18, 76, 'Links with Emerald, FireRed and LeafGreen.', 'ink3', bind='game.links_with')
    rows = (('Find a match', None), ('Create room', 'with a random code'), ('Join with code', 'four letters from a friend'), ('Link type', None), ('Network', None))
    for i, (a, b) in enumerate(rows):
        y = 102 + 22 * i; on = i == 0
        if on: band(S, y, 304, 22)
        S.text(18, y, a, 'ink' if on else 'ink2')
        if b: S.text(18 + text_w(a) + 12, y, b, 'ink3')
    xr = S.text(296, 102, '3 rooms open', 'ok_text', anchor='right', bind='rooms.linkable')
    S.piece('dot7', 296 - text_w('3 rooms open') - 12, 108, 'ok')
    S.text(296, 168, 'Wireless Adapter', 'ink3', anchor='right'); S.text(296, 190, 'Home Wi-Fi', 'ink3', anchor='right')
    # the count, on the moon (the approved mockup's disc)
    S.image('moon', 342, 73, role='moon')
    S.text(398, 100, '5', 'ink', 'title', anchor='center', bind='players.around')
    S.text(398, 126, 'players around', 'ink', anchor='center'); S.text(398, 142, 'for your game', 'ink', anchor='center')
    S.text(398, 190, '3 hosting', 'ink3', anchor='center'); S.text(398, 206, '2 in quick match', 'ink3', anchor='center')
    S.text(18, 229, 'Online play is experimental', 'ink3')
    footer(S, ((('glyph', UP + DOWN), 'Move'), (('btn', 'cross'), 'Select'), (('btn', 'circle'), 'Back')))
    return S


ROOMS = (('firered', 'Pok\u00e9mon FireRed', ('Mika', 'Trade', 'USA'), '2 min', 'MEWS'), ('emerald', 'Pok\u00e9mon Emerald', ('RedFan91', 'Battle', 'Europe'), '6 min', 'KODA'),
         ('leafgreen', 'Pok\u00e9mon LeafGreen', ('juniper', 'Trade', 'USA'), '14 min', 'LUMA'))
OTHER = ('aw2', 'Advance Wars 2', ('Sami_04', 'Versus', 'USA'), 'Different game', 'TANK')


def room_list(S, on, y0):
    xe = S.text(18, S.H['menu']['line2_y'], '3 rooms', 'ink', bind='rooms.linkable'); S.text(xe + 4, S.H['menu']['line2_y'], 'can link with your Emerald', 'ink3')
    sep = ' %s ' % DOT
    for i, (box, game, who, wait, letters) in enumerate(ROOMS):
        y = y0 + 32 * i
        if i == on: band(S, y + 6, 470, 32)
        cover(S, box, 28, 18, y + 2)
        S.text(54, y, game, 'ink' if i == on else 'ink2', bind='room.game')
        S.text(54, y + 15, sep.join(who), 'ink3', bind='room.host')
        xw = S.text(384, y + 7, wait, 'ink3', anchor='right', bind='room.waited')
        S.piece('dot7', 384 - text_w(wait) - 12, y + 13, 'ok')
        code(S, 392, y + 6, letters, True)
    y = y0 + 96
    lab = "OTHER GAMES %s 4 ROOMS %s CAN'T LINK WITH EMERALD" % (DOT, DOT)
    xe = S.text(18, y + 2, lab, 'ink3'); S.fill(xe + 8, y + 10, 454 - xe - 8, 1, 'line2')
    box, game, who, why, letters = OTHER
    y += 21
    cover(S, box, 28, 18, y + 2, 120)
    S.text(54, y, game, 'ink3'); S.text(54, y + 15, sep.join(who), 'ink3')
    S.text(384, y + 7, why, 'ink3', anchor='right')
    code(S, 392, y + 6, letters, False)


def rooms_base(sid, name, where, on):
    S = Spec(sid, 'matchmaking', name, where, True)
    solid(S)
    menu_head(S, 'Find a match', None, NET)
    room_list(S, on, 68)
    S.text(18, 229, '2 looking now', 'ink3', bind='quick.looking')
    w = pill_w('Quick match', 'triangle')
    pill(S, 462 - w, 228, 'Quick match', 'triangle')
    return S


def rooms():
    S = rooms_base('rooms', 'Find a match', 'Online > Find a match: the room list.', 0)
    footer(S, ((('btn', 'cross'), 'Join'), (('btn', 'triangle'), 'Quick match'), (('btn', 'square'), 'Refresh'), (('btn', 'circle'), 'Back')))
    return S


def centred(sid, name, where, title, head, lines):
    S = Spec(sid, 'matchmaking', name, where, True)
    plate_ground(S)
    menu_head(S, title, None, NET)
    return S


def two_pills(S, y, a, b, icon='cross'):
    wa, wb = pill_w(a, icon), pill_w(b)
    x = (480 - wa - 12 - wb) // 2
    pill(S, x, y, a, icon, primary=True, focus=True); pill(S, x + wa + 12, y, b)


def empty():
    S = centred('empty', 'No rooms open', 'Find a match when nobody is hosting.', 'Find a match', None, None)
    S.text(240, 84, 'No rooms open right now', 'ink', 'title', anchor='center')
    S.text(240, 112, 'Nobody is hosting Emerald, FireRed or LeafGreen', 'ink2', anchor='center')
    S.text(240, 129, 'at the moment.', 'ink2', anchor='center')
    two_pills(S, 158, 'Quick match', 'Create a room')
    footer(S, ((('btn', 'cross'), 'Select'), (('btn', 'square'), 'Refresh'), (('btn', 'circle'), 'Back')))
    return S


def nolist():
    S = centred('nolist', 'No room list', 'Find a match on a server that has no room list.', 'Find a match', None, None)
    S.text(240, 84, 'No room list on this server', 'ink', 'title', anchor='center')
    S.text(240, 112, 'Join with code still works: ask a friend for the four', 'ink2', anchor='center')
    S.text(240, 129, 'letters their PSP shows.', 'ink2', anchor='center')
    footer(S, ((('btn', 'square'), 'Try again'), (('btn', 'circle'), 'Back')))
    return S


def search():
    S = centred('search', 'Looking for a partner', 'Quick match, in the queue.', 'Quick match', None, None)
    x = 240 - (36 + 9 + 20 + 9 + 36) // 2
    cover(S, 'emerald', 36, x, 50)
    for k in range(3):
        S.piece('dot4', x + 36 + 9 + 8 * k, 66, 'wait', (255, 165, 90)[k], role='searching dots' if k == 0 else None)
    xs = x + 36 + 9 + 20 + 9
    S.slice('round3-line', xs, 50, 36, 36, 'ink3', role='empty partner slot')
    S.text(xs + 18, 54, '?', 'ink2', 'title', anchor='center')
    S.text(240, 92, 'Looking for a partner', 'ink', 'title', anchor='center')
    S.text(240, 120, 'The first player with Emerald, FireRed or', 'ink2', anchor='center')
    S.text(240, 137, 'LeafGreen links with you.', 'ink2', anchor='center')
    a = 'Searching %s 0:42' % DOT; wa = 9 + 7 + 5 + text_w(a) + 10; wb = 20 + text_w('Nothing to press')
    x = (480 - wa - 8 - wb) // 2
    status_chip(S, x, 162, 'wait', a); plain_chip(S, x + wa + 8, 162, 'Nothing to press')
    footer(S, ((('btn', 'circle'), 'Cancel'), (('btn', 'triangle'), 'See open rooms')))
    return S


def found():
    S = centred('found', 'Partner found', 'Quick match, linking the two PSPs.', 'Quick match', None, None)
    x = 240 - (36 + 44 + 36) // 2
    cover(S, 'emerald', 36, x, 50)
    S.piece('dot7', x + 36 + 3, 65, 'ok'); S.fill(x + 36 + 10, 67, 24, 2, 'ok'); S.piece('dot7', x + 36 + 34, 65, 'ok')
    cover(S, 'firered', 36, x + 80, 50)
    S.text(240, 92, 'Partner found', 'ink', 'title', anchor='center')
    S.text(240, 120, 'Mika %s Pok\u00e9mon FireRed %s USA' % (DOT, DOT), 'ink', anchor='center', bind='partner')
    a = 'Linking the two PSPs'; wa = 9 + 7 + 5 + text_w(a) + 10
    x = (480 - wa - 10 - 96) // 2
    status_chip(S, x, 148, 'ok', a)
    S.slice('round2', x + wa + 10, 156, 96, 4, 'line2', role='bar track'); S.slice('round2', x + wa + 10, 156, 60, 4, 'ink', role='bar fill')
    S.text(240, 173, 'Your game comes back by itself.', 'ink3', anchor='center')
    footer(S, ((('btn', 'circle'), 'Cancel'),))
    return S


def dialog_screen(sid, name, where, status, head, lines, a, b):
    S = rooms_base(sid, name, where, -1)
    x, y, w, h = 56, 60, 368, 166
    dialog(S, x, y, w, h)
    S.piece('dot7', x + 16, y + 21, status)
    S.text(x + 30, y + 12, head, 'ink', 'title')
    ty = y + 44
    for s, tint, gap in lines:
        S.text(x + 16, ty, s, tint); ty += gap
    wa, wb = pill_w(a, 'cross'), pill_w(b)
    bx = x + w - 16 - wb
    pill(S, bx, y + h - 34, b); pill(S, bx - 12 - wa, y + h - 34, a, 'cross', primary=True, focus=True)
    footer(S, ((('btn', 'cross'), 'Select'), (('btn', 'circle'), 'Back to your game')))
    return S


def left():
    return dialog_screen('left', 'Your partner left', 'The partner closed the room before the link finished.', 'wait', 'Your partner left',
                         (('Mika closed the room before the two PSPs', 'ink2', 17), ('finished linking.', 'ink2', 22),
                          ('Nothing was sent or received. Your game is', 'ink3', 17), ('exactly as you left it.', 'ink3', 17)),
                         'Find another partner', 'Open rooms')


def version():
    return dialog_screen('version', 'This PSP needs an update', 'The two PSPs run different GBAdhoc versions.', 'bad', 'This PSP needs an update to link',
                         (('You have GBAdhoc 5.1.0. Mika has 5.2.0.', 'ink2', 22),
                          ('Both PSPs must run the same version to link.', 'ink3', 17), ('Update this PSP, then try again.', 'ink3', 17)),
                         'Open rooms', 'How to update')


HARMONY = (shelf, marquee, loading, settings_top) + tuple(settings_cat(k) for k in range(6)) + (settings_slide, controls, ingame, wireless, notes)
MATCH = (online, rooms, empty, nolist, search, found, left, version)

if __name__ == '__main__':
    used = {}
    for fn in HARMONY + MATCH:
        S = fn().save()
        wide = [e for e in S.el if e['type'] == 'text' and (e['x'] < 0 or e['x'] + text_w(e['text'], e['face']) > 480) and 'clip' not in e]
        print('%-12s %-9s %3d elements, pieces: %s%s' % (S.doc['area'], S.doc['id'], len(S.el), ', '.join(sorted(S.used)), '   TEXT OFF SCREEN: %r' % [e['text'] for e in wide] if wide else ''))
        for p in S.used:
            used.setdefault(p, []).append('%s/%s' % (S.doc['area'], S.doc['id']))
    # which screens use which piece -> pieces.json (the browser agent's screens are counted too)
    pj = os.path.join(OUT, '..', 'pieces', 'pieces.json')
    doc = json.load(open(pj, encoding='utf-8'))
    bdir = os.path.join(OUT, 'browser')
    if os.path.isdir(bdir):
        for f in sorted(os.listdir(bdir)):
            if f.endswith('.json'):
                try:
                    for p in json.load(open(os.path.join(bdir, f), encoding='utf-8')).get('pieces', []):
                        used.setdefault(p, []).append('browser/' + f[:-5])
                except Exception as ex:
                    print('browser spec not read:', f, ex)
    for p in doc['pieces']:
        p['used_by'] = used.get(p['name'], [])
    json.dump(doc, open(pj, 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
    print('unused pieces:', [p['name'] for p in doc['pieces'] if not p['used_by']])
