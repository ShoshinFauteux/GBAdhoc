"""tokens.py -- writes ../tokens.json and ../fonts.json.

    python -I src/tokens.py

Colours are the brand's (builds/xmb-brand/SPEC.md 3.1) under the names the screens use.  HEADER holds the geometry of
the two shells for the logo the owner chose (size C, 114 x 33); specs.py reads it from here, so a change of logo
size is a change to this file and a re-run.
"""
import os, sys, json
sys.path.append(r'C:\Users\DrSto\AppData\Roaming\Python\Python314\site-packages'); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit as U

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, '..'))

NIGHT = dict(bg='#0e0e13', panel='#16161d', card='#1c1c25', line='#2a2a35', line2='#3d3c4c', ink='#ecebe4', ink2='#c2c1c9', ink3='#8a8996',
             shadow='#05050a', btn='#efe6cf', on_btn='#1a1730', ok='#9bbc0f', ok_text='#bcd84a', wait='#e3b55a', wait_text='#e3b55a',
             bad='#ea5c44', bad_text='#f08a76', scrim='#050509', label='#1fb8b0', panel2='#1c1c25')
DAY = dict(bg='#ebe2cb', panel='#f6f0e0', card='#f6f0e0', line='#d3c7a7', line2='#b5a782', ink='#25213b', ink2='#453f5e', ink3='#625d74',
           shadow='#b5a782', btn='#2b2649', on_btn='#f8f3e4', ok='#6f9414', ok_text='#47620a', wait='#d29a1c', wait_text='#7a4f06',
           bad='#b93a26', bad_text='#a8321f', scrim='#25213b', label='#07635e', panel2='#ece3cc')
FIXED = dict(gba0='#2e2472', gba1='#5b4bc4', gba2='#8f80ff', black='#000000', white='#ffffff')


def mixhex(a, b, t):
    a, b = U.hexc(a), U.hexc(b)
    return '#%02x%02x%02x' % tuple(int(a[i] + (b[i] - a[i]) * t / 256) for i in range(3))


for P in (NIGHT, DAY):
    P['ink_far'] = mixhex(P['ink'], P['bg'], 115)                    # a favourite star on a row that is not selected
    P.update(FIXED)

# The header for logo size C (114 x 33), the owner's choice.  Rows are screen y; the letters stand on `baseline_row`.
HEADER = dict(
    logo=dict(piece='logo', w=114, h=33, baseline_row=29),
    list=dict(logo_x=20, logo_y=3, title_x=146, title_y=13, text_y=14, badge_y=12, content_dy=0,
              note='Game-list shells and loading. Logo rows 3-35 (letters 14-31, rule 34-35); today that wordmark is rows 7-30. The right-hand cluster is centred on the letters, 3 px lower than today (text y 14, badge y 12). The list and the cover do not move. A list shell with a screen name (Open rooms) puts it at title_x, title_y: on the baseline of the letters.'),
    menu=dict(logo_x=20, logo_y=6, title_x=146, title_y=16, cluster_y=19, line2_y=48, chip_y=44,
              note='In-game and Settings screens. Logo rows 6-38 (letters 17-34, rule 37-38); today the wordmark is rows 17-40. The screen name stands on the baseline of the letters at x 146 (today 185). Badge, battery and line 2 are where they are today. The chip sits under the battery, right-aligned. Only the room list moves (+3).'))

TOKENS = dict(
    about='Design tokens for the GBAdhoc PSP UI (harmony, matchmaking, browser). Colours are 8-bit sRGB; the PSP shows them through RGB565.',
    screen=dict(w=480, h=272),
    colour=dict(night=NIGHT, day=DAY),
    palette_rule='Game list, loading and Settings opened from the game list follow the theme (Dark = night, Light = day). The in-game menu, Wireless, the toast and the chip, which are drawn over a game, use the NIGHT palette in both themes (coordinator default; the owner may change it). The matchmaking screens, which show no game, follow the theme: woodblock night in Dark, woodblock day in Light (owner, 2026-12-06).',
    backdrop_rule='Owner, 2026-12-06 (final): readability over translucency. The in-game menu and Wireless sit on the paused game under scrim.menu. The matchmaking screens show NO game: Online, the room list and the dialogs over it are on a solid colour.bg; empty, no-list, searching and found are on the paper sky (the grain tile), the moon and the mountain strip.',
    type=dict(title=dict(face='title', px=19, use='screen names (title case), game names, dialog titles, large counts'),
              body=dict(face='body', px=15, use='everything else'),
              line_height=dict(title=24, body=19), cap_height=dict(title=U.cap('title')[1], body=U.cap('body')[1]),
              cap_top_offset=dict(title=U.cap('title')[0], body=U.cap('body')[0])),
    header=HEADER,
    spacing=dict(margin_x=20, menu_text_x=18, row_pitch=dict(menu=20, settings=16, wireless=17, online=22, rooms=32, shelf=25, marquee=24),
                 footer=dict(y=252, h=20, text_y=254, icon_y=255, gap=14, icon_gap=5),
                 list_footer=dict(strip_y=247, line_y=246, text_y=252, icon_y=253, x=14)),
    radius=dict(bar=2, slip=3, tile=3, pill=10, card=10, focus=13, band_end=7),
    scrim=dict(menu=200, rooms=215,  # owner 12-06 (final): readability over translucency; the planned backdrops
                dialog=168, settings_over_plate=96, hero=dict(night=85, day=140),
               ramp=dict(y=152, h=120, alpha=[0, 165]), footer_strip=220, list_footer_strip=205),
    selection=dict(band=dict(piece='band', tint='ink', alpha=40, edge_w=4, edge_tint='ink'),
                   shelf=dict(piece='band', tint='card', alpha=255, edge_w=3, edge_tint='ink'),
                   note='The band bleeds off the left screen edge; its right end is rounded (radius 7).'),
    chip=dict(h=20, pad_l=7, dot=7, dot_gap=5, pad_r=8, fill=dict(piece='round3', tint='panel', alpha=240), line=dict(piece='round3-line', tint='line2'),
              text_tint='ink', separator='\u00b7',
              status=dict(ok='ok', waiting='wait', wrong='bad', idle='ink3'),
              place=dict(in_play=dict(right=470, y=8), menus=dict(right=460, y='header.menu.chip_y'),
                         list=dict(right=460, y='header.list.badge_y', note='a list shell with no console badge (Open rooms): the chip takes the badge\'s place'),
                         loading=dict(right=460, y=38, note='under the console badge: badge_y + 26')),
              rule='Top right everywhere. In play: the screen\'s top-right corner. On a menu: right-aligned under the badge and battery. Hidden when Settings > Session overlay is off (in play only; a menu always shows it). Never colour alone: the dot always has words beside it.',
              max_w=190),
    toast=dict(same_as='chip', max_w=300,
               place=dict(in_play=dict(center_x=240, y=8), menus=dict(center_x=240, y=8),
                          list=dict(x=146, y=12, note='a game-list shell: left edge where a screen name would stand, on the header row; the game count is not drawn while a toast shows')),
               rule='The same slip as the chip. Over a game or a menu: top centre. If it would touch the chip it drops one row (y 32). Up to 300 px wide; longer wording must be cut.'),
    pill=dict(h=20, pad=12, icon_gap=5, primary=dict(fill='btn', text='on_btn'), secondary=dict(fill='panel', line='line2', text='ink'),
              focus=dict(piece='focus13', tint='ink', outset=3)),
    status_chip=dict(h=20, fill_alpha=34, line_alpha=120, note='round10 in the status colour at fill_alpha, round10-line at line_alpha, dot7 and text in the status text colour'),
    code_tile=dict(w=15, h=19, pitch=16, linkable=dict(piece='round3', tint='btn', text='on_btn'), other=dict(piece='round3-line', tint='line2', text='ink3')),
    battery=dict(piece='battery', tint='ink', charge=dict(x=2, y=2, w_max=10, h=6), charging_tint='ok', low_tint='bad', low_percent=15),
    console_badge=dict(h=20, pad=8, fill=dict(piece='round3', tint='ink', alpha=dict(night=26, day=20)), text='ink2', stripe=dict(h=2, tints=['gba0', 'gba1', 'gba2'], note='the console\'s own palette; GB and GBC use theirs')),
    pictures=dict(about='Pictures the PSP has at run time, named by image.source in the specs. They are not baked pieces and cannot be tinted.',
                  game_frame='the paused or running game', plate_list='the woodblock list plate (480x272, per theme)', plate_load='the woodblock loading plate with its moon (480x272, per theme)',
                  hero='the selected game\'s hero art', cover='cover:<game>:<px> = a game\'s box art at that size',
                  strip=dict(what='the loading plate\'s bottom 88 rows as they are (mountains and clouds; its first rows are plain sheet); drawn at y 164 so it stands on the footer', size=[480, 88],
                             cost='T8, 512 x 88 = 45,056 B + 1,024 B palette'),
                  grain=dict(what='64 x 64 of the plain sheet of the loading plate (its fine grain about the mean colour of the sheet), made to tile; repeated over the sky (image with tile: true, w, h)', size=[64, 64],
                             cost='T8, 64 x 64 = 4,096 B, indexed with the strip\'s palette (same plate, same colours)'),
                  vram=dict(about='What the matchmaking screens need in VRAM while a game is paused, beside ui.pak. Measured on the shipped plates: 256 colours (T8) reproduce a plate with a mean error of 0.01 of 255 (worst 8); 16 colours (T4) do not (mean 2.5 to 3.9, worst 54 to 93).',
                            full_plate_565='512 x 272 x 2 = 278,528 B: does not fit', full_plate_T8='512 x 272 = 139,264 B + 1,024 B: does not fit',
                            chosen='moon (T8, 128 x 112 = 14,336 B + 1,024 B) + strip (T8, 512 x 88 = 45,056 B + 1,024 B) + grain tile (T8, 64 x 64 = 4,096 B, the strip\'s palette) = 65,536 B (64.0 KiB)',
                            used_by=dict(online='moon only: 15,360 B', rooms_and_dialogs='none', empty_nolist_search_found='moon + strip + grain: 65,536 B'),
                            lost='the broad mottling of the sheet in the sky: the tile carries the fine grain only (measured sd 3.1 to 4.1 against 3.5 to 4.8 on the plate), because broad mottling would show as a 64 px pattern',
                            themes='These screens follow the theme (owner, 2026-12-06): the night set in Dark, the day set in Light. Hold ONE set and swap it when the theme changes; never both (2 x 64 KiB does not fit).'),
                  moon=dict(what='the 112 px woodblock moon by itself, per theme, with its own alpha: the Open rooms panel, the Online count, the matchmaking empty states', size=[112, 112],
                            cost='T8, 128 x 112 = 14,336 B + 1,024 B palette per theme (50 KiB as 8888)',
                            source='builds/woodblock-loading-out/mockup/src/plate.py moon(112)')),
    sheet=dict(note='A bottom sheet reuses round10 / round10-line drawn larger than the screen (for example x -1, w 482), so only its top edge and top corners show. No separate piece.'),
    wording=dict(title_case='Screen names are title case in the title face: Settings, Wireless, Save states, Online, Find a match, Quick match.',
                 quit='"Quit to game list" is now "Quit Game".',
                 hints='Hint labels start with a capital: Select, Back, Move.'),
)

FONTS = dict(
    about='Two faces, both 8-bit coverage atlases drawn 1:1 and tinted live, as today. No new atlas: the title face REPLACES today\'s Inter SemiBold 19 headline atlas.',
    glyphs=dict(ascii='32-126', buttons='0x7F-0x88: triangle, circle, cross, square, star, outline star, left, right, up, down (the project\'s own glyphs, kept in both faces)',
                extra=[dict(char=ch, codepoint='U+%04X' % ord(ch), slot='0x%02X' % U.EXTRA_CODE[ch]) for ch in U.EXTRA],
                note='Strings in the screen specs are UTF-8. The extra glyphs take the three slots after the button glyphs (FU_LAST 136 becomes 139).'),
    faces=dict(
        body=dict(file='gpsp/assets/fonts/Inter-Regular.ttf', px=15, ascent=15, line_height=19, atlas='256x128 T8', bytes=32768, replaces='itself (fu_ui): unchanged but for three more glyphs',
                  fit='today\'s glyphs end at row %d of 128; the three extra glyphs need one row of %d px' % (U.ATLAS_ROWS['body_today'], U.ATLAS_ROWS['body_extra'])),
        title=dict(file='ShipporiMincho-ExtraBold.ttf (SIL OFL 1.1; the latin subset is in src/assets, 18 KB)', px=19, ascent=19, line_height=24, atlas='256x128 T8', bytes=32768,
                   replaces='fu_hd (Inter SemiBold 19), in place',
                   fit='all 108 glyphs pack into 256 x %d with a 1 px gutter (this folder\'s packer, not tools/bake_font.py)' % U.ATLAS_ROWS['title'])),
    memory=dict(today_bytes=65536, proposed_bytes=65536, net_new_bytes=0),
)

if __name__ == '__main__':
    json.dump(TOKENS, open(os.path.join(OUT, 'tokens.json'), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
    json.dump(FONTS, open(os.path.join(OUT, 'fonts.json'), 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
    print('tokens.json, fonts.json;', FONTS['faces']['body']['fit'], ';', FONTS['faces']['title']['fit'])
