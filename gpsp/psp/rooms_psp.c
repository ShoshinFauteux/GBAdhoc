/* rooms_psp.c -- OPEN ROOMS, the EBOOT's part (docs/OPEN-ROOMS.md): R in the
 * game list.
 *
 * Going online is the player's choice.  R brings Wi-Fi up once, the online
 * module and the room list's socket (online_psp_mm_open), then the list's
 * own module, gbadhoc_rooms.prx (online_link.h online_rooms_link; psp/rooms/
 * says why it is a module of its own), which draws every frame of the list,
 * and its no-Wi-Fi screens too (loaded alone, before any network).  Leaving
 * goes offline again, said once.  A picked room boots its game: the online
 * module keeps the room, draws the loading screen's chip and covers, and its
 * first menu frame after the boot joins the room (ui_psp.c rooms_arm,
 * screen_mm), as a room picked in the in-game list is.
 *
 * Only Going online is drawn here: while Wi-Fi associates no module can be
 * loaded (the online one imports the net libraries, and another in the
 * partition could starve the association of its memory).
 *
 * WHERE IT LIVES.  This object is the frontend tail's last (psp/Makefile), so
 * its code sits in the gap before `pin core` and moves nothing: no per-frame
 * function, no pin, no anchor.  It has no .data, .bss or .rodata: its texts
 * are in its own text (RS_RO), its state on the stack.  What it needs of the
 * game list (its pad, its harness script, its frame) is ui_psp.c's (ui_rooms_*). */
#ifdef GBADHOC_ONLINE

#include <pspkernel.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include <stdio.h>
#include <string.h>

#include "online_psp.h"
#include "online/online_link.h"
#include "ui_psp.h"
#include "video_psp.h"
#include "osd_psp.h"
#include "config_psp.h"
#include "mgift_net.h"
#include "rom_paths.h"
#include "ui_pak.h"

#define RS_RO __attribute__((section(".text.rooms_ro")))
/* menu code, once a frame at most: size, not speed (as the online module's mm.c) */
#pragma GCC optimize ("Os")
/* WHERE "GOING ONLINE" GOES: each flavour spends the gap it has room in.  A
 * player build's cold tail (the ro pin's gap) has room, its core pin's gap
 * little; a rig build the other way round.  Cold code either way: no
 * per-frame byte differs between them. */
#ifdef GPSP_PERF_RIG
#define RS_DRAW
#else
#define RS_DRAW __attribute__((section(".text.fe_cold2")))
#endif

extern char g_dir_base[];
void pwr_hold(const char *why);
void pwr_release(void);

/* tokens.json colour.night / colour.day: bg, card, line, line2, panel, ink,
 * ink3, wait, wait_text */
static const uint16_t RS_INK[2][9] RS_RO = {
   { 0x0862, 0x18E4, 0x2946, 0x39E9, 0x10A3, 0xEF5C, 0x8C52, 0xE5AB, 0xE5AB },
   { 0xEF19, 0xF79C, 0xD634, 0xB530, 0xF79C, 0x2107, 0x62EE, 0xD4C3, 0x7A60 } };
enum { RK_BG, RK_CARD, RK_LINE, RK_LINE2, RK_PANEL, RK_INK, RK_INK3, RK_WAIT, RK_WAIT_T };

static const char s_title[] RS_RO = "Open rooms";
static const char s_going[] RS_RO = "Going online";
static const char s_conn[] RS_RO = "Connecting";
static const char s_conn_to[] RS_RO = "Connecting to %s";
static const char s_only1[] RS_RO = "Only this list goes online.";
static const char s_only2[] RS_RO = "Leaving it goes offline again.";
static const char s_o[] RS_RO = VID_GLYPH_O;
static const char s_stay[] RS_RO = "Stay offline";
static const char s_offline[] RS_RO = "Offline";
static const char s_slept[] RS_RO = "Sleep closed the connection";
static const char s_hostmsg[] RS_RO = "To host: start a game, then Wireless, Online, Create room";
static const char s_cancelled[] RS_RO = "cancelled";
static const char s_empty[] RS_RO = "";
static const char s_net[] RS_RO = "net";
static const char s_prx[] RS_RO = "%s/gbadhoc_rooms.prx";
static const char s_nomod[] RS_RO = "Open rooms: gbadhoc_rooms.prx missing or wrong version";
static const char s_fmt[] RS_RO = "Open rooms: %s";

/* ---- the rooms module -------------------------------------------------------- */
/* Loaded and started over the open list's socket (list 1), or alone with no
 * network (its no-Wi-Fi screens; list 0); then, with the list, opened.  Its
 * uid, or < 0 (said in a toast); *br is its table. */
static int rooms_mod_open(online_br_api *br, int list)
{
   char path[192], why[64];
   online_rooms_link l;
   SceKernelSMOption so;
   void *arg[1];
   int st = 0, rc;
   SceUID m;
   memset(br, 0, sizeof(*br));
   if (online_psp_rooms_link(&l, list) != 0)
      return -1;
   l.br = br;
   snprintf(path, sizeof(path), s_prx, g_dir_base);
   m = sceKernelLoadModule(path, 0, NULL);
   if (m < 0)
   {
      osd_toast(s_nomod);
      return -1;
   }
   /* the start thread's stack: small, as the online module's (online_psp.c
    * sm_opt; the partition may be short of the firmware's 256 KiB) */
   memset(&so, 0, sizeof(so));
   so.size = sizeof(so);
   so.mpidstack = 2;
   so.stacksize = 16 * 1024;
   so.priority = 0x20;
   arg[0] = &l;
   rc = sceKernelStartModule(m, sizeof(arg), arg, &st, &so);
   if (rc < 0 || st < 0 || !br->open)
   {
      if (rc >= 0 && st >= 0)
         sceKernelStopModule(m, 0, NULL, &st, &so);
      sceKernelUnloadModule(m);
      memset(br, 0, sizeof(*br));
      osd_toast(s_nomod);
      return -1;
   }
   if (list && br->open(g_dir_base, why, sizeof(why)) != 0)
   {
      sceKernelStopModule(m, 0, NULL, &st, &so);
      sceKernelUnloadModule(m);
      memset(br, 0, sizeof(*br));
      osd_toast(s_fmt, why);
      return -1;
   }
   return m;
}

/* Stopped (its module_stop closes the list and gives its memory back) and
 * unloaded; the online module, the socket and Wi-Fi stay. */
static void rooms_mod_close(int uid, online_br_api *br)
{
   SceKernelSMOption so;
   int st = 0;
   if (uid < 0)
      return;
   memset(&so, 0, sizeof(so));
   so.size = sizeof(so);
   so.mpidstack = 2;
   so.stacksize = 16 * 1024;
   so.priority = 0x20;
   sceKernelStopModule(uid, 0, NULL, &st, &so);
   sceKernelUnloadModule(uid);
   memset(br, 0, sizeof(*br));
}

/* One transport per process (net_cold.c): a process that used USB (via PC)
 * does not bring Wi-Fi up, nor the other way round; Open rooms relaunches
 * itself into Open rooms first (rooms_relaunch, the Network choice saved). */

/* ---- Going online ------------------------------------------------------------- */
/* GOING ONLINE (browser/enter): drawn while Wi-Fi associates, from the
 * bring-up's cancel poll, so the dots move.  The game list's header with this
 * list's name and the chip, the line, the dots, the moon, the hint. */
RS_DRAW static void rooms_draw_enter(void)
{
   const uint16_t *k = RS_INK[g_pcfg.theme == 1];
   char net[48], line[80];
   int xe, i, w, light = g_pcfg.theme == 1,
       ph = (int)((sceKernelGetSystemTimeLow() / 300000u) % 3u);
   mgnet_config_label(g_pcfg.online_wifi, net, sizeof(net));
   vid_overlay_begin(1);
   ui_rooms_picture(3, light, 0, 0, VID_SCR_W, VID_SCR_H, 255);
   vid_logo(20, 3, k[RK_INK], 255);
   vid_text_hd(146, 13, s_title, k[RK_INK]);
   w = 7 + 7 + 5 + vid_text_w(s_conn) + 8;              /* specs.chip */
   ui_box(UIP_ROUND3, 460 - w, 12, w, 20, k[RK_PANEL], 240);
   ui_box(UIP_ROUND3_LINE, 460 - w, 12, w, 20, k[RK_LINE2], 255);
   ui_piece(UIP_DOT7, 460 - w + 7, 19, k[RK_WAIT], 255);
   vid_text(460 - w + 19, 13, s_conn, k[RK_INK]);
   vid_text_hd(20, 64, s_going, k[RK_INK]);
   ui_piece(UIP_DOT7, 20, 101, k[RK_WAIT], 255);
   snprintf(line, sizeof(line), s_conn_to, net);
   vid_text(33, 95, line, k[RK_WAIT_T]);
   xe = 33 + vid_text_w(line);
   for (i = 0; i < 3; i++)
      ui_piece(UIP_DOT4, xe + 8 + 8 * i, 103, k[RK_WAIT],
               i == ph ? 255 : i == (ph + 2) % 3 ? 165 : 90);
   vid_text(20, 126, s_only1, k[RK_INK3]);
   vid_text(20, 143, s_only2, k[RK_INK3]);
   vid_rect(304, 44, 2, 198, k[RK_CARD], 255);
   ui_picture(0, light, 340, 42, 0, 0, 255);
   vid_rect(0, 247, 480, 25, k[RK_BG], 205);              /* the list's footer */
   vid_rect(0, 246, 480, 1, k[RK_LINE], 255);
   vid_text(14, 252, s_o, k[RK_INK]);
   vid_text(14 + 15 + 5, 252, s_stay, k[RK_INK]);
   ui_rooms_flip();
}

/* The bring-up's cancel poll (online_psp_cancel_hook): a frame, and O. */
static int rooms_cancel_poll(void)
{
   unsigned edges;
   rooms_guard_beat();                 /* the main thread is alive (net_cold.c) */
   edges = ui_rooms_pad(0);
   rooms_draw_enter();
   return (edges & (PSP_CTRL_CIRCLE | 0x80000000u)) != 0 || ui_rooms_quit();
}

/* ---- the module's frames ------------------------------------------------------- */
/* The list (list 1), or the no-Wi-Fi screen `which` (list 0, the module
 * alone), until it answers.  Its act; a sleep ends it with OL_BR_NONE.
 * usb: the Network is USB (via PC) (online_br_in.usb). */
static int rooms_loop(int list, int which, const char *why, const char *net,
                      int usb, online_br_out *o)
{
   online_br_api br;
   online_br_in in;
   int uid = rooms_mod_open(&br, list);
   memset(o, 0, sizeof(*o));
   if (uid < 0)
      return OL_BR_OFFLINE;
   ui_rooms_pad(1);
   while (!o->act && !ui_rooms_quit())
   {
      unsigned edges;
      if (ui_rooms_park())
         break;                        /* the console slept */
      edges = ui_rooms_pad(0);
      if (edges & 0x80000000u)
         o->act = OL_BR_OFFLINE;       /* the harness script ends here */
      in.edges = edges & 0xFFFFu;
      in.light = g_pcfg.theme == 1;
      in.net = net;
      in.usb = usb;
      vid_overlay_begin(1);
      if (list)
         br.frame(&in, o);
      else
         br.screen(&in, which, why, o);
      ui_rooms_flip();
   }
   rooms_mod_close(uid, &br);
   ui_rooms_pad(1);
   return o->act;
}

/* Open rooms, from the game list.  1 = a room was picked: `out` is its game
 * (the list's rom_dir path) and the boot follows, as the list's own X; 0 =
 * back in the game list. */
int rooms_run(const char *rom_dir, char *out, size_t out_sz, int *console_out)
{
   online_br_out o;
   char net[48], why[64];
   const char *stalled = rooms_stall_why();
   int rc, wifi, act;
   /* a saved connection: the Online page's (USB (via PC) included: the same
    * room-list socket, in the online module's USB build), else the first
    * saved Wi-Fi one.  Never USB unasked: mgnet_pick, not the Online
    * picker's mgnet_pick_saved, which offers USB when nothing is saved.
    * With none saved, the No Wi-Fi screen offers USB (OL_BR_SWITCH).
    * net_first_saved reads the slots first (mgnet_pick knows them only
    * after a visit's read). */
   wifi = g_pcfg.online_wifi > 0 ? g_pcfg.online_wifi : net_first_saved();
   /* this console, with no game yet: the build stamp and the nickname */
   online_psp_ident(NULL, s_empty, s_empty, 1, 0);
   for (;;)
   {
      while (wifi <= 0)
      {
         act = rooms_loop(0, OL_BR_NOWIFI, NULL, NULL, 0, &o);
         if (act == OL_BR_SWITCH)
            wifi = OL_NET_USB;
         else if (act == OL_BR_RETRY)
            wifi = net_first_saved();
         else
         {
            if (!ui_rooms_quit())
               rooms_leave();
            return 0;
         }
      }
      ui_rooms_wifi(wifi);
      /* A bring-up runs only in a process that has not used the network
       * (net_cold.c): the PSP's net stack is not brought up twice in one, and
       * USB and Wi-Fi never share one.  Retry, a switch or a second visit
       * relaunch straight back here (the Network choice saved). */
      if (!stalled && rooms_net_used())
         rooms_relaunch();
      if (stalled)
      {
         /* the last process's bring-up never came back: say so first */
         snprintf(why, sizeof(why), "%s", stalled);
         stalled = NULL;
         rc = -1;
      }
      else
      {
         ui_rooms_pad(1);
         rooms_draw_enter();
         pwr_hold(s_net);
         online_psp_cancel_hook(rooms_cancel_poll);
         rooms_guard_begin();
         rc = online_psp_mm_open(wifi, 0);
         rooms_guard_end();
         online_psp_cancel_hook(NULL);
         pwr_release();
         if (rc == 0)
            break;
         snprintf(why, sizeof(why), "%s", online_psp_why());
      }
      act = !strcmp(why, s_cancelled) || ui_rooms_quit() ? OL_BR_OFFLINE
          : rooms_loop(0, OL_BR_WIFIFAIL, why, NULL, wifi == OL_NET_USB, &o);
      if (act == OL_BR_SWITCH)
      {
         /* Use Wi-Fi instead (the first saved; none: the No Wi-Fi screen,
          * which offers USB again) / Use USB instead */
         wifi = wifi == OL_NET_USB ? net_first_saved() : OL_NET_USB;
         continue;
      }
      if (act != OL_BR_RETRY)
      {
         ui_rooms_pad(1);
         if (!ui_rooms_quit())
            rooms_leave();             /* the network was tried: a fresh list */
         return 0;
      }
   }
   mgnet_config_label(wifi, net, sizeof(net));
   act = rooms_loop(1, 0, NULL, net, wifi == OL_NET_USB, &o);
   if (act != OL_BR_BOOT || ui_rooms_quit() ||
       psp_rom_path_join(out, out_sz, rom_dir, o.rom) != 0)
   {
      online_psp_mm_close();           /* offline again, said once */
      osd_toast(act == OL_BR_HOST ? s_hostmsg : act ? s_offline : s_slept);
      if (!ui_rooms_quit())
         rooms_leave();                /* and back in a fresh process */
      return 0;
   }
   /* the boot: Wi-Fi, the online module and the room stay up; the way back
    * here after the game is the marker (ui_psp.c rooms_return_check) */
   g_pcfg.console = o.console;
   if (console_out)
      *console_out = o.console;
   rooms_mark();
   ui_rooms_boot(out);
   return 1;
}

#endif /* GBADHOC_ONLINE */
