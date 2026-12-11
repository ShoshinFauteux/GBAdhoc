/* ui_clock.c -- the time in the menus' header (ui_psp.c ov_cluster_text).
 *
 * The console's local time on the header's line 2, right-aligned under the
 * battery, or left of whatever already holds line 2's right end (the room).
 * 12- or 24-hour as the PSP's own System Settings say.  Read like the
 * battery: with the firmware's calls, at most once a second, and only while
 * an overlay screen is up, so it never runs while a game is emulated.  A
 * read that fails draws nothing.
 *
 * Its own object, last in the gb layout group (psp/Makefile), so its code
 * takes bytes from the gap before pin fe_tail and moves nothing pinned.  It
 * builds the text without format strings: string literals would land in the
 * merged string table in front of pin ro. */
#include <pspkernel.h>
#include <psprtc.h>
#include <psputility_sysparam.h>
#include <stdint.h>

#include "video_psp.h"
#include "ui_clock.h"

static struct { unsigned t_us; int have, chip; char txt[12]; } g_clock;

static char *put2(char *p, int v)
{
   *p++ = (char)('0' + v / 10);
   *p++ = (char)('0' + v % 10);
   return p;
}

static void clock_poll(void)
{
   unsigned now = (unsigned)sceKernelGetSystemTimeLow();
   ScePspDateTime dt;
   int fmt = PSP_SYSTEMPARAM_TIME_FORMAT_24HR, h;
   char *p = g_clock.txt;
   if (g_clock.t_us && now - g_clock.t_us < 1000000u)
      return;
   g_clock.t_us = now ? now : 1;
   g_clock.have = sceRtcGetCurrentClockLocalTime(&dt) >= 0 &&
                  dt.hour < 24 && dt.minute < 60;
   if (!g_clock.have)
      return;
   if (sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_TIME_FORMAT,
                                   &fmt) < 0)
      fmt = PSP_SYSTEMPARAM_TIME_FORMAT_24HR;
   h = dt.hour;
   if (fmt == PSP_SYSTEMPARAM_TIME_FORMAT_12HR)
   {
      h %= 12;
      if (h == 0)
         h = 12;
      if (h >= 10)
         *p++ = '1';
      *p++ = (char)('0' + h % 10);
   }
   else
      p = put2(p, h);
   *p++ = ':';
   p = put2(p, dt.minute);
   if (fmt == PSP_SYSTEMPARAM_TIME_FORMAT_12HR)
   {
      *p++ = ' ';
      *p++ = dt.hour < 12 ? 'A' : 'P';
      *p++ = 'M';
   }
   *p = '\0';
}

/* The online module's network slip (online/mm.c net_chip): 7 + 7 + 5 +
 * the label + 8 px wide, right-aligned at 460 on line 2. */
void ui_clock_beside_chip(const char *label)
{
   g_clock.chip = 27 + vid_text_w(label);
}

void ui_clock_hide(void)
{
   g_clock.chip = -1;
}

int ui_clock_draw(int used, int y, uint16_t col)
{
   int w, xr;
   if (g_clock.chip < 0)
   {
      g_clock.chip = 0;
      return used;
   }
   if (g_clock.chip)
   {
      used = used ? used + 14 + g_clock.chip : g_clock.chip;
      g_clock.chip = 0;
   }
   clock_poll();
   if (!g_clock.have)
      return used;
   w = vid_text_w(g_clock.txt);
   xr = used ? 460 - used - 14 : 460;
   vid_text(xr - w, y, g_clock.txt, col);
   return used ? used + 14 + w : w;
}
