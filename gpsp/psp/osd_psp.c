/* osd_psp.c — toast queue + status chips (see osd_psp.h). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "osd_psp.h"
#include "video_psp.h"
#include "font_8x16.h"
#include "ui_pak.h"

#define TOAST_MAX     4
#define TOAST_FRAMES  150   /* ~2.5 s per toast */
#define TOAST_LEN     72   /* "Hosting Room 7 by Link Cable. Waiting for the other PSP." */

#define COL_TEXT   0xFFFF   /* white          */
#define COL_PANEL  0x0000   /* black          */
#define COL_FF     0xFEA0   /* warm yellow    */
/* The paper slip (the design's chip and toast, night palette in play and in
 * menus alike): round3 in panel at 240, its round3-line hairline in line2,
 * ink text; the chip's 7 px status dot after a 7 px pad, 5 px before the
 * words; 20 px tall.  Top right for the chip, top centre for a toast. */
#define SLIP_PANEL 0x10A3   /* #16161d        */
#define SLIP_LINE  0x39E9   /* #3d3c4c        */
#define SLIP_INK   0xEF5C   /* #ecebe4        */
#define SLIP_OK    0x9DE1   /* #9bbc0f        */
#define SLIP_BAD   0xEAE8   /* #ea5c44        */
#define SLIP_WAIT  0xE5AB   /* #e3b55a        */
#define SLIP_H     20

static char     toast_q[TOAST_MAX][TOAST_LEN];
static unsigned toast_head, toast_count;
static int      toast_timer;

static char chip_session_txt[32];
static char chip_ff_txt[24];   /* "<ff> Unlimited Smooth" + NUL */
/* Wide enough for the full diagnostic line, e.g.
 * "24.0 fps (24)  s1700 f1% x48000 r0" (34 chars).  This was 24 and silently
 * truncated the profiler fields mid-string — the chip looked like it simply
 * had no x/r counters.  480px / 8px per glyph = 60 chars fit on screen. */
static char chip_fps_txt[64];
static const char *chip_wait_txt;   /* a constant, never copied */

void osd_toast(const char *fmt, ...)
{
   va_list ap;
   unsigned slot;

   if (toast_count == TOAST_MAX)   /* full: drop the oldest */
   {
      toast_head = (toast_head + 1) % TOAST_MAX;
      toast_count--;
      toast_timer = TOAST_FRAMES;
   }
   slot = (toast_head + toast_count) % TOAST_MAX;
   va_start(ap, fmt);
   vsnprintf(toast_q[slot], TOAST_LEN, fmt, ap);
   va_end(ap);
   if (toast_count == 0)
      toast_timer = TOAST_FRAMES;
   toast_count++;
}

void osd_reset(void)
{
   toast_head = toast_count = 0;
   toast_timer = 0;
   chip_session_txt[0] = '\0';
   chip_ff_txt[0] = '\0';
   chip_fps_txt[0] = '\0';
   chip_wait_txt = NULL;
}

void osd_chip_session(const char *text)
{
   if (text && text[0])
      snprintf(chip_session_txt, sizeof(chip_session_txt), "%s", text);
   else
      chip_session_txt[0] = '\0';
}

void osd_chip_ff(const char *text)
{
   if (text && text[0])
      snprintf(chip_ff_txt, sizeof(chip_ff_txt), "%s", text);
   else
      chip_ff_txt[0] = '\0';
}

void osd_chip_fps(const char *text)
{
   if (text && text[0])
      snprintf(chip_fps_txt, sizeof(chip_fps_txt), "%s", text);
   else
      chip_fps_txt[0] = '\0';
}

void osd_chip_wait(const char *text)
{
   chip_wait_txt = text && text[0] ? text : NULL;
}

/* A slip w wide at x, y; with a dot of `dot` colour when dot != 0.
 * Returns the text's x. */
static int osd_slip(int x, int y, int w, uint16_t dot)
{
   ui_box(UIP_ROUND3, x, y, w, SLIP_H, SLIP_PANEL, 240);
   ui_box(UIP_ROUND3_LINE, x, y, w, SLIP_H, SLIP_LINE, 255);
   if (!dot)
      return x + 8;
   ui_piece(UIP_DOT7, x + 7, y + (SLIP_H - 7) / 2, dot, 255);
   return x + 7 + 7 + 5;
}

/* The drawing, out of the hot order: it runs only while something is shown. */
/* Cut `s` in place to `max` px (the slip's own width rule): toasts 320
 * (Open rooms' "Next: go upstairs in any Pokemon Center" is 290 px of text),
 * the chip 300 (as toasts; the owner, 2026-12-06), padding included. */
__attribute__((section(".text.fe_cold"), noinline))
static int osd_fit(char *s, int max)
{
   size_t n = strlen(s), cut = 0;
   while (n > 1 && vid_text_w(s) > max)
      s[--n] = '\0', cut = 1;
   while (cut && n > 1 && s[n - 1] != ' ')   /* a whole word, not half */
      s[--n] = '\0';
   while (n > 1 && s[n - 1] == ' ')
      s[--n] = '\0';
   return vid_text_w(s);
}

__attribute__((section(".text.fe_cold"), noinline))
int osd_toast_up(void)
{
   return toast_count != 0;
}

/* Every toast queued goes (Open rooms' card over the game says it all:
 * online_link.h online_ui2.toast_drop). */
__attribute__((section(".text.fe_cold2"), noinline))
void osd_toast_drop(void)
{
   toast_count = 0;
   toast_timer = TOAST_FRAMES;
}

__attribute__((section(".text.fe_cold"), noinline))
static void osd_draw_body(int list)
{
   vid_overlay_begin(0);

   if (toast_count)
   {
      char *msg = toast_q[toast_head];
      int tw = osd_fit(msg, 320 - 16);
      int y = list ? 12 : chip_session_txt[0] ? 32 : 8;
      vid_text(osd_slip(list ? 146 : (VID_SCR_W - tw - 16) / 2, y, tw + 16, 0),
               vid_text_y_in(y, SLIP_H), msg, SLIP_INK);

      if (--toast_timer <= 0)
      {
         toast_head = (toast_head + 1) % TOAST_MAX;
         toast_count--;
         toast_timer = TOAST_FRAMES;
      }
   }

   if (chip_fps_txt[0])
   {
      /* Top-left, mirroring the FF chip's top-right — the two are designed
       * to be on screen together (FPS is most interesting DURING FF). */
      int tw = vid_text_w(chip_fps_txt);
      vid_rect(10, 6, tw + 12, FE_FONT_H + 4, COL_PANEL, 180);
      vid_text(16, 8, chip_fps_txt, COL_TEXT);
   }

   if (chip_ff_txt[0])
   {
      int tw = vid_text_w(chip_ff_txt);
      int px = VID_SCR_W - tw - 14, py = chip_session_txt[0] ? 32 : 6;
      vid_rect(px - 4, py, tw + 12, FE_FONT_H + 4, COL_PANEL, 180);
      vid_text(px + 2, py + 2, chip_ff_txt, COL_FF);
   }

   if (chip_session_txt[0])
   {
      int w = 7 + 7 + 5 + osd_fit(chip_session_txt, 300 - 20) + 8;
      /* the dot: red for the radio off, green once linked (or a room
       * joined, an adapter session), amber while it waits or joins */
      const char *t = chip_session_txt;
      vid_text(osd_slip(470 - w, 8, w,
                        strstr(t, "OFF") ? SLIP_BAD :
                        (t[0] == 'L' || (t[0] == 'W' && t[1] == 'i') ||
                         (t[0] == 'J' && t[4] == 'e')) ? SLIP_OK : SLIP_WAIT),
               vid_text_y_in(8, SLIP_H), chip_session_txt, SLIP_INK);
   }

   if (chip_wait_txt)
   {
      /* Bottom-left, mirroring the session chip: the same panel, white
       * text -- it is news, the session chip is a label. */
      int tw = vid_text_w(chip_wait_txt);
      int py = VID_SCR_H - FE_FONT_H - 8;
      vid_rect(10, py - 2, tw + 12, FE_FONT_H + 4, COL_PANEL, 180);
      vid_text(16, py, chip_wait_txt, COL_TEXT);
   }

   vid_overlay_end();
}

/* PER FRAME (psp/layout/hot.ord): every presented frame calls this, so it
 * keeps its place and its size in the hot order -- the early-out, then the
 * drawing, which is cold (osd_draw_body), then OSD_PAD_WORDS words that are
 * branched over, so the functions after it stay on their I-cache sets.  The
 * pad is never executed: nothing shown costs what it always did. */
#define OSD_PAD_WORDS 157
void osd_draw(void)
{
   int any = toast_count || chip_session_txt[0] || chip_ff_txt[0] ||
             chip_fps_txt[0] || chip_wait_txt;
   if (!any)
      return;
   osd_draw_body(0);
   __asm__ __volatile__(".set push\n.set noreorder\nb 1f\nnop\n"
                        ".rept %0\nnop\n.endr\n1:\n.set pop"
                        : : "i"(OSD_PAD_WORDS));
}

__attribute__((section(".text.fe_cold"), noinline))
void osd_draw_list(void)
{
   if (toast_count)
      osd_draw_body(1);
}
