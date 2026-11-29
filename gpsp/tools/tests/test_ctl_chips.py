#!/usr/bin/env python3
"""Every chip row of Settings > Controls fits beside its label (psp/ui_psp.c
ctl_chips_right / ctl_act_chips; docs/CONTROL-REMAP.md).

psp/ui_psp.c's chip drawing, as written, with the real Inter metrics
(psp/font_ui.h) and the real binding table (psp/ctl_map.c, the shipped REWIND
table), against stubs that record what each row draws:

  1. Button mapping, both columns, every binding a row can hold: a game
     button on any one or two inputs, a shortcut on any chord of one to four,
     Video preset on AUTO lending each Rewind binding with its "auto" tag, and
     a capture showing any chord of up to four held buttons.  Nothing a row
     draws starts left of its label's end plus 4 px, or ends right of the
     column's edge.
  2. A row that fits with the full words draws the full words; one that does
     not and fits with its tag keeps the tag (the reported row: AUTO lending
     Rewind's SELECT+LEFT keeps "auto").
  3. The Turbo buttons page's button cells, the same way.

Then a mutant that ignores the room the label leaves, which must fail.
"""
from pathlib import Path
import itertools
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
UI = (ROOT / "psp/ui_psp.c").read_text(encoding="utf-8")

TOKENS = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|'
                    r"'(?:\\.|[^'\\])*'|[{}]", re.S)


def braced(source, start):
    depth = 0
    for token in TOKENS.finditer(source, start):
        if token.group() == "{":
            depth += 1
        elif token.group() == "}":
            depth -= 1
            if depth == 0:
                return source[start:token.end()]
    raise AssertionError("unclosed block")


def fn(source, signature):
    i = source.find(signature)
    assert i >= 0, signature + " not found"
    return braced(source, i)


def decl(source, start, end=";\n"):
    i = source.find(start)
    assert i >= 0, start + " not found"
    return source[i:source.index(end, i) + len(end)]


def production(src):
    parts = [
        decl(src, "enum { CHIP_BOUND"), decl(src, "#define CHIP_H", "\n"),
        decl(src, "static const char *const CTL_UI_NAMES[CTL_NBUTTONS] = {", "};\n"),
        decl(src, "static struct { int on, act, phase, timer, add; unsigned got; } g_cap"),
        decl(src, "enum { CR_ACT"), decl(src, "typedef struct\n{\n   unsigned char kind;", "} ctl_row;\n"),
        decl(src, "static const ctl_row CTL_ROWS[] = {", "};\n"),
        decl(src, "#define CTL_ROWS_N", "\n"),
        decl(src, "static const struct { int x, w; const char *title; } CTL_COLS[2] = {", "};\n"),
        decl(src, "static const struct { int xr; const char *head; } TP_CELLS[3] = {", "};\n"),
        fn(src, "static void ov_text_right(int xr, int y, const char *s, uint16_t c)\n{"),
        fn(src, "static int chip_w(const char *label)\n{"),
        fn(src, "static void ov_outline(int x, int y, int w, int h, uint16_t c, int a)\n{"),
        fn(src, "static int chip(int x, int y, const char *label, int kind, int alpha)\n{"),
        fn(src, "static int combo_w(const char *const *parts, int n)\n{"),
        fn(src, "static int combo_right(int xr, int y, const char *const *parts, int n,"),
        fn(src, "static const char *ctl_short_name(unsigned bit, const char *full)\n{"),
        decl(src, "#define CTL_ROW_GAP", "\n"),
        fn(src, "static int ctl_chips_right(int xr, int y, unsigned mask, unsigned alt,"),
        "static int ctl_pulse(void) { return 255; }\n",
        fn(src, "static void ctl_act_chips(int a, int lx, int xr, int y)\n{"),
    ]
    return "\n".join(parts)


STUB = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ctl_map.h"
#include "font_ui.h"
#define VID_GLYPH_TRI "\x7F"
#define VID_GLYPH_O   "\x80"
#define VID_GLYPH_X   "\x81"
#define VID_GLYPH_SQ  "\x82"
enum { C_SEL, C_DIM, C_ACCENT, C_CARD, C_CON };
void fe_evt(const char *fmt, ...) { (void)fmt; }
void fe_log(const char *fmt, ...) { (void)fmt; }
static struct { int theme; ctl_map controls; } g_pcfg;
static int lo, hi, drew_full, drew_tag, fails;
static char texts[512];
/* psp/video_psp.c fu_measure on face 0 (every UI string here is single-byte) */
static int vid_text_w(const char *s)
{
   int w = 0;
   for (; *s; s++)
   {
      unsigned c = (unsigned char)*s;
      if (c < FU_FIRST || c > FU_LAST)
         c = '?';
      w += fu_ui_g[c - FU_FIRST].xadv;
   }
   return w;
}
static int vid_band_y(int y, int h) { (void)h; return y; }
static void span(int x, int w) { if (x < lo) lo = x; if (x + w > hi) hi = x + w; }
static void vid_rect(int x, int y, int w, int h, int c, int a)
{ (void)y; (void)h; (void)c; (void)a; span(x, w); }
static void vid_text(int x, int y, const char *s, int c)
{
   (void)y; (void)c;
   span(x, vid_text_w(s));
   strncat(texts, s, sizeof(texts) - strlen(texts) - 2);
   strcat(texts, "|");
}
'''

DRIVER = r'''
static int cur_label_end, cur_xr;
static void judge(const char *what, int a, unsigned mask, unsigned alt)
{
   if (lo < cur_label_end + 4 || hi > cur_xr)
   {
      if (fails++ < 8)
         fprintf(stderr, "OVERLAP %s %s mask=0x%04x alt=0x%04x: drew %d..%d, "
                 "label ends %d, edge %d: %s\n", what, ctl_info(a)->label, mask,
                 alt, lo, hi, cur_label_end, cur_xr, texts);
   }
}
static int legal_chord(unsigned m) { return (m & CTL_MENU_CHORD) != CTL_MENU_CHORD; }

int main(void)
{
   long rows = 0;
   int i, k, c;
   unsigned b[CTL_NBUTTONS];
   for (i = 0; i < CTL_NBUTTONS; i++)
      b[i] = ctl_button_order(i);
   for (i = 0; i < CTL_ROWS_N; i++)
   {
      const ctl_row *r = &CTL_ROWS[i];
      int a = r->act, cx, lx;
      if (r->kind != CR_ACT || !ctl_available(a))
         continue;
      cx = CTL_COLS[r->col].x;
      lx = cx + 4;
      cur_xr = cx + CTL_COLS[r->col].w - 10;
      cur_label_end = lx + vid_text_w(ctl_info(a)->label);
      /* bound rows */
      ctl_defaults(&g_pcfg.controls);
      g_cap.on = 0;
      if (a < CTL_GAME_COUNT)
      {
         for (k = 0; k < CTL_NBUTTONS; k++)
         {
            for (c = -1; c < CTL_NBUTTONS; c++)
            {
               if (c == k)
                  continue;
               g_pcfg.controls.bind[a] = (uint16_t)(b[k] | (c >= 0 ? b[c] : 0));
               g_pcfg.controls.alt[a] = (uint16_t)(c >= 0 ? b[c] : 0);
               begin();
               ctl_act_chips(a, lx, cur_xr, 100);
               judge("bound", a, b[k], c >= 0 ? b[c] : 0);
               rows++;
            }
         }
         g_pcfg.controls.alt[a] = 0;
      }
      else
      {
         unsigned m;
         for (m = 1; m <= 0xFFFFu; m++)
         {
            if (ctl_popcount(m) > CTL_COMBO_MAX || ctl_check(a, m) != CTL_OK)
               continue;
            g_pcfg.controls.bind[a] = (uint16_t)m;
            g_pcfg.controls.video_off = 0;
            begin();
            ctl_act_chips(a, lx, cur_xr, 100);
            judge("bound", a, m, 0);
            rows++;
         }
#ifdef REWIND
         if (a == CTL_SC_VIDEO)
            for (m = 0; m <= 0xFFFFu; m++)
            {
               if (ctl_popcount(m) > CTL_COMBO_MAX || ctl_check(CTL_SC_REWIND, m) != CTL_OK)
                  continue;
               g_pcfg.controls.bind[CTL_SC_VIDEO] = 0;
               g_pcfg.controls.video_off = 0;
               g_pcfg.controls.bind[CTL_SC_REWIND] = (uint16_t)m;
               begin();
               ctl_act_chips(a, lx, cur_xr, 100);
               judge("auto", a, m, 0);
               if (m == (CTL_SELECT | CTL_LEFT) && !strstr(texts, "auto|"))
               {
                  fprintf(stderr, "AUTO lending SELECT+LEFT lost its tag: %s\n", texts);
                  fails++;
               }
               if (m == CTL_TRIANGLE && (!strstr(texts, "auto|") || !strstr(texts, VID_GLYPH_TRI)))
               {
                  fprintf(stderr, "AUTO lending Triangle is not 'auto' + the glyph: %s\n", texts);
                  fails++;
               }
               rows++;
            }
#endif
         ctl_defaults(&g_pcfg.controls);
      }
      /* a capture showing what is held, up to four buttons */
      {
         unsigned m;
         g_cap.on = 1;
         g_cap.act = a;
         g_cap.phase = 2;
         for (m = 1; m <= 0xFFFFu; m++)
         {
            if (ctl_popcount(m) > CTL_COMBO_MAX || !legal_chord(m))
               continue;
            g_cap.got = m;
            begin();
            ctl_act_chips(a, lx, cur_xr, 100);
            judge("capture", a, m, 0);
            rows++;
         }
         g_cap.on = 0;
      }
   }
   /* full words whenever they fit: Fast-forward on Square, L on L */
   ctl_defaults(&g_pcfg.controls);
   begin();
   cur_xr = CTL_COLS[1].x + CTL_COLS[1].w - 10;
   ctl_act_chips(CTL_SC_SAVE, CTL_COLS[1].x + 4, cur_xr, 100);
   if (!strstr(texts, "SELECT|"))
   {
      fprintf(stderr, "Quick save SELECT+L was shortened: %s\n", texts);
      fails++;
   }
   printf("ctl_chips: %ld rows drawn, %d overlaps\n", rows, fails);
   return fails != 0;
}
'''

TURBO = r'''
static void begin(void) { lo = 1 << 20; hi = -(1 << 20); texts[0] = 0; }
/* the Turbo buttons page: label at 24, the button cell's right edge */
static int turbo_page(void)
{
   int i, f = 0;
   for (i = 0; i < CTL_TURBO_N; i++)
   {
      int a = CTL_TURBO_FIRST + i, xr = TP_CELLS[0].xr;
      int room = xr - (24 + vid_text_w(ctl_info(a)->label)) - CTL_ROW_GAP;
      unsigned m;
      for (m = 1; m <= 0xFFFFu; m++)
      {
         if (ctl_popcount(m) > CTL_COMBO_MAX || (m & CTL_MENU_CHORD) == CTL_MENU_CHORD)
            continue;
         begin();
         ctl_chips_right(xr, 100, m, 0, CHIP_CAPTURE, 255, room, NULL);
         if (lo < 24 + vid_text_w(ctl_info(a)->label) + 4 || hi > xr)
         {
            if (f++ < 4)
               fprintf(stderr, "TURBO OVERLAP %s 0x%04x: %d..%d %s\n", ctl_info(a)->label, m, lo, hi, texts);
         }
      }
   }
   return f;
}
'''


def run(src, label):
    with tempfile.TemporaryDirectory() as d:
        c = Path(d) / "t.c"
        drv = DRIVER.replace("   printf(\"ctl_chips:", "   fails += turbo_page();\n   printf(\"ctl_chips:")
        c.write_text(STUB + production(src) + TURBO + drv, encoding="utf-8")
        exe = Path(d) / "t"
        cc = subprocess.run(["gcc", "-std=gnu99", "-O1", "-Wall", "-Wno-unused-function",
                             "-Wno-unused-variable", "-DREWIND", "-DGBADHOC_MGIFT",
                             "-I" + str(ROOT / "psp"), "-I" + str(ROOT / "frontend-common"),
                             "-o", str(exe), str(c), str(ROOT / "psp/ctl_map.c"),
                             str(ROOT / "frontend-common/fe_util.c")],
                            capture_output=True, text=True)
        if cc.returncode:
            print(cc.stderr[-3000:])
            raise SystemExit("%s: does not compile" % label)
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr


rc, out = run(UI, "production")
print(out.strip())
if rc:
    raise SystemExit("FAIL: a Controls row draws over its label")

MUTANTS = [
    ("ignores the label's room", "if (w + (step < 2 ? tw : 0) <= room || step == 4 || (!n && step))",
     "if (1)"),
    ("never drops the tag", "if (tag && step < 2)", "if (tag)"),
]
for name, old, new in MUTANTS:
    assert UI.count(old) == 1, name
    rc, out = run(UI.replace(old, new), name)
    if rc == 0:
        raise SystemExit("FAIL: mutant '%s' was not caught" % name)
    print("mutant caught: %s" % name)
print("test_ctl_chips: OK")
