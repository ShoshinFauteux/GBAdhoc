/* online_psp.c -- EXPERIMENTAL online play, the EBOOT's half.  See
 * online_psp.h and docs/ONLINE-TUNNEL.md section 8.
 *
 * The session code lives in gbadhoc_online.prx (psp/online/), loaded only
 * when a session goes online and unloaded when it ends; online_link.h says
 * why (boot heap) and how (two tables, a magic and a version).  What stays
 * here is small on purpose: the configuration, the loader, the host table
 * (memory, formatting, the event log, mgift_net.c's Wi-Fi) and forwarders.
 *
 * Failure is graceful: a module that is missing, does not fit in memory or
 * is another version is unloaded, the reason goes to online_psp_why() for
 * the Online page, and Wi-Fi has not been touched yet.
 */
#ifdef GBADHOC_ONLINE

#include "online_psp.h"
#include "online/online_link.h"
#include "rom_paths.h"
#include "config_psp.h"
#include "mgift_net.h"
#include "osd_psp.h"
#include "../netdrv/relay_proto.h"
#include "../rfu_sched_api.h"
#include "../frontend-common/fe_evt.h"
#include "../frontend-common/fe_util.h"
#include "../frontend-common/fe_host.h"
#include "../netdrv/transport_adhoc.h"
#include "video_psp.h"
#include "ui_psp.h"
#include "libretro.h"

#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* online_psp.h's copy of the side lane's limit must be the transport's */
typedef char online_side_max_check[ONLINE_SIDE_MAX == RL_MAX_DGRAM - RL_HDR ? 1 : -1];

/* online_psp_configure() reads each of these keys from the harness ini
 * first, then config.ini (get_str/get_int on `h`, below):
 *   online_relay, online_room             (strings)
 *   online_direct, online_wifi            (integers)
 *   online_drop_direct_ms, online_prx_cycles
 * The Lab validates harness keys against the generated table
 * tools/refactor/generated/harness_keys.tsv (harness_keys.py finds these
 * reads through `h`), not by grepping this comment, which used to hold
 * the old call form for that grep.
 */

#ifdef GPSP_PERF_RIG
void gpsp_net_wait_beat(void);
#define HOST_BEAT gpsp_net_wait_beat
#else
#define HOST_BEAT NULL
#endif

extern char g_dir_base[128];

static struct
{
   int enabled;
   online_cfg cfg;
   char why[64];
   SceUID mod;
   online_api api;
   int loaded;                  /* module started and api checked */
} O = { .mod = -1, .cfg = { .direct = 1, .wifi = 1 } };

/* MATCHMAKING'S STATE IS .bss, AND O AND g_host KEEP THEIR v6 SIZE.  The
 * frontend's .data ends 48 B before instance B's .data, which the layout
 * holds (docs/LAYOUT-PINNING.md, "Data"); a bigger O moved B's whole data
 * 128 B onto other D-cache sets.  The tables v7 adds (online_link.h) live
 * here, filled at run time. */
static online_ui g_ui;           /* the EBOOT's drawing, for the module's screens */
static online_mm_api g_mm;      /* filled by the module */
static online_mm_cfg g_mmc;     /* who, the gateway's port, what to announce */
static int g_mm_open;           /* Wi-Fi and the module stay up for the screens */
static uint32_t g_rom_key;      /* the path g_mmc.who.rom_id was hashed from */

static char g_cfg_relay[64];    /* config.ini online_relay, for menu sessions */
static unsigned g_side_rate_max; /* harness gblink_bulk_rate_max (rig builds; 0 = ONLINE_SIDE_RATE) */

/* ---- the host table ------------------------------------------------------ */
static void h_evt(const char *line) { fe_evt("%s", line); FE_EVT_ONLY(line); }
static int h_vsnprintf(char *o, size_t c, const char *f, va_list ap) { return vsnprintf(o, c, f, ap); }
static void h_free(void *p) { free(p); }
/* Not const, and the texts below are char arrays, on purpose: .rodata is
 * the section whose growth moves the pinned .data a whole 8 KiB step
 * (docs/LAYOUT-PINNING.md), .data has room before its next boundary.
 * Online's few EBOOT strings live there so the image stays an ONLINE=0
 * build's (boot heap equal).  ui_psp.c and main_psp.c use them too. */
static online_host g_host = {
   OL_MAGIC_HOST, OL_VERSION, sizeof(online_host),
   calloc, h_free, h_vsnprintf, h_evt,
   mgnet_wifi_is_up, mgnet_local_ip,
   HOST_BEAT,
   osd_chip_session, osd_toast,
   NULL                         /* cancel: online_psp_cancel_hook */
};
static const online_ui2 *ol_ui2(void); static char s_cancelled[] = "cancelled";
static char s_prx_fmt[] = "%s/gbadhoc_online.prx";
static char s_missing[] = "online module missing";
static char s_nomem[] = "online module: no memory";
static char s_version[] = "online module: wrong version";
static char s_wifi_fmt[] = "Wi-Fi: %s 0x%08X m%uK";
static char s_nowifi[] = "Wi-Fi: no saved connection";
static char s_relay_key[] = "online_relay";
static char s_mm_port_key[] = "online_mm_port";
static char s_relay_default[] = ONLINE_RELAY_DEFAULT;

/* ---- the module ---------------------------------------------------------- */
static void mem_evt(const char *at, unsigned ms)
{
   fe_evt("online_prx at=%s ms=%u free=%d max_block=%d", at, ms,
          sceKernelTotalFreeMemSize(), sceKernelMaxFreeMemSize());
   FE_EVT_ONLY(at); FE_EVT_ONLY(ms);
}

/* module_start/module_stop thread stack.  The firmware default is 256 KiB, but
 * with Wi-Fi up on hardware only ~140 KiB is free (largest block ~80 KiB): a
 * NULL option failed with 0x80020190 NO_MEMORY on the 3000 (PPSSPP had room).
 * Both entry points only check the ABI / call down(), on a small stack. */
static SceKernelSMOption *sm_opt(void)
{
   static SceKernelSMOption so;
   memset(&so, 0, sizeof(so));
   so.size = sizeof(so);
   so.mpidstack = 2;                  /* user partition */
   so.stacksize = 16 * 1024;
   so.priority = 0x20;
   return &so;
}

static int prx_load(void)
{
   char path[192];
   online_link link;
   void *arg[1];
   int st = 0, rc;
   unsigned t0 = sceKernelGetSystemTimeLow();
   if (O.loaded)
      return 0;
   mem_evt("load_begin", 0);
   /* the module file: the USB build for USB (via PC) (online_usb.c) */
   online_prx_path(path, s_prx_fmt, O.cfg.wifi);
   O.mod = sceKernelLoadModule(path, 0, NULL);
   if (O.mod < 0)
   {
      unsigned e = (unsigned)O.mod;
      snprintf(O.why, sizeof(O.why), "%s",
               e == 0x80010002u || e == 0x8002012Fu ? s_missing : s_nomem);
      fe_evt("online_prx at=load_failed rc=0x%08X", e);
      O.mod = -1;
      return -1;
   }
   memset(&O.api, 0, sizeof(O.api));
   memset(&g_mm, 0, sizeof(g_mm));
   /* v7: the menu's drawing calls, for the matchmaking screens (filled
    * here, not in an initializer: .bss, see g_ui) */
   g_ui.rect = vid_rect;
   g_ui.text = vid_text;
   g_ui.text_hd = vid_text_hd;
   g_ui.text_w = vid_text_w;
   g_ui.text_hd_w = vid_text_hd_w;
#ifdef REWIND
   g_ui.disc = vid_disc;
#endif
   g_ui.band_y = vid_band_y;
#ifdef GPSP_PERF_RIG
   g_ui.seen_band = vid_seen_band;
#endif
   link.host = &g_host;
   link.api = &O.api;
   link.ui = &g_ui; link.ui2 = ol_ui2();   /* v8: the baked UI (end of file) */
   link.mm = &g_mm;
   link.dir = g_dir_base;                  /* v9: gbadhoc_usb.prx lives there */
   arg[0] = &link;
   rc = sceKernelStartModule(O.mod, sizeof(arg), arg, &st, sm_opt());
   if (rc < 0 || st < 0 || O.api.magic != OL_MAGIC_API ||
       O.api.version != OL_VERSION || O.api.size != sizeof(online_api))
   {
      snprintf(O.why, sizeof(O.why), "%s", rc < 0 ? s_nomem : s_version);
      fe_evt("online_prx at=start_failed rc=0x%08X st=%d api=%08X/%u", (unsigned)rc, st,
             (unsigned)O.api.magic, (unsigned)O.api.version);
      if (rc >= 0 && st >= 0)
         sceKernelStopModule(O.mod, 0, NULL, &st, sm_opt());
      sceKernelUnloadModule(O.mod);
      O.mod = -1;
      return -1;
   }
   O.loaded = 1;
   mem_evt("loaded", ((unsigned)sceKernelGetSystemTimeLow() - t0) / 1000u);
   return 0;
}

static void prx_unload(void)
{
   int st = 0;
   unsigned t0 = sceKernelGetSystemTimeLow();
   if (O.mod < 0)
      return;
   if (O.loaded)
      sceKernelStopModule(O.mod, 0, NULL, &st, sm_opt());   /* module_stop: down() */
   sceKernelUnloadModule(O.mod);
   O.mod = -1;
   O.loaded = 0;
   g_mm_open = 0;
   memset(&O.api, 0, sizeof(O.api));
   memset(&g_mm, 0, sizeof(g_mm));
   mem_evt("unloaded", ((unsigned)sceKernelGetSystemTimeLow() - t0) / 1000u);
}

/* ---- configuration --------------------------------------------------------- */
#ifdef GPSP_PERF_RIG
static int get_str(const char *h, const char *c, const char *k, char *o, size_t n)
{
   return fe_ini_get(h, k, o, n) || (c && fe_ini_get(c, k, o, n));
}

static long get_int(const char *h, const char *c, const char *k, long def)
{
   char b[16];
   if (fe_ini_get(h, k, b, sizeof(b)))
      return fe_ini_get_int(h, k, def);
   return c ? fe_ini_get_int(c, k, def) : def;
}
#endif

/* the text as given; the module keeps only its first four letters, upper-cased */
static void set_room(const char *s)
{
   snprintf(O.cfg.room, sizeof(O.cfg.room), "%s", s ? s : "");
}

#ifdef GPSP_PERF_RIG
static void cycle_test(int n);
#endif

int online_psp_configure(const char *h, const char *c)
{
#ifdef GPSP_PERF_RIG
   char s[64] = "";
   int cycles;
#endif
   O.enabled = 0;
   g_cfg_relay[0] = 0;
   if (c)
   {
      fe_ini_get(c, s_relay_key, g_cfg_relay, sizeof(g_cfg_relay));
      g_mmc.port = (unsigned)fe_ini_get_int(c, s_mm_port_key, 0);
   }
#ifndef GPSP_PERF_RIG
   (void)h;
   return 0;      /* a player's build: online only per session, from the menu */
#else
   cycles = (int)fe_ini_get_int(h, "online_prx_cycles", 0);
   /* A/B arm (rig builds only): 0 keeps the adapter's D through librfu NI
    * handshakes and a link's start window instead of dropping to 1
    * (rfu_sched.h, rfu_sched_cur_d).  Read here, not in boot, so the player
    * build and the per-frame layout do not change. */
   rfu_sched_ni_on = fe_ini_get_int(h, "rfu_sched_ni", 1) != 0;
   /* A/B arm: the online side lane's pace cap (online_psp_bulk_lane) */
   g_side_rate_max = (unsigned)fe_ini_get_int(h, "gblink_bulk_rate_max", 0);
   if (g_side_rate_max)
      fe_evt("online_side rate_max=%u", g_side_rate_max);
   if (!rfu_sched_ni_on)
      fe_evt("rfu_sched_ni on=0");
   /* every-session online: only the harness ini turns it on (a player turns
    * it on per session from the menu) */
   if (!fe_ini_get(h, "online_relay", s, sizeof(s)) || !s[0])
   {
      if (cycles > 0)
         cycle_test(cycles);
      return 0;
   }
   snprintf(O.cfg.relay, sizeof(O.cfg.relay), "%s", s);
   O.cfg.room[0] = 0;
   if (get_str(h, c, "online_room", s, sizeof(s)))
      set_room(s);
   O.cfg.direct = (int)get_int(h, c, "online_direct", 1) ? 1 : 0;
   O.cfg.wifi = (int)get_int(h, c, "online_wifi", 1);
   O.cfg.drop_direct_ms = (unsigned)get_int(h, c, "online_drop_direct_ms", 0);
   O.cfg.mode = RL_MODE_ANY;
   O.enabled = 1;
   fe_evt("online_config relay=%s room=%s direct=%d wifi=%d drop_direct_ms=%u",
          O.cfg.relay, O.cfg.room[0] ? O.cfg.room : "-", O.cfg.direct, O.cfg.wifi,
          O.cfg.drop_direct_ms);
   if (cycles > 0)
      cycle_test(cycles);
   return 1;
#endif
}

void online_psp_set(const char *relay, const char *room, int wifi, int mode)
{
   snprintf(O.cfg.relay, sizeof(O.cfg.relay), "%s",
            relay && relay[0] ? relay : g_cfg_relay[0] ? g_cfg_relay
                                                      : s_relay_default);
   set_room(room);
   O.cfg.wifi = wifi;                       /* 0 = none saved: up refuses */
   O.cfg.mode = mode;
   O.cfg.direct = 1;
   O.cfg.drop_direct_ms = 0;
   g_mmc.announce = 1;          /* a menu room is listed (online_psp.h) */
   O.enabled = 1;
   fe_evt("online_set relay=%s room=%s wifi=%d mode=%d", O.cfg.relay,
          O.cfg.room[0] ? O.cfg.room : "-", O.cfg.wifi, O.cfg.mode);
}

void online_psp_clear(void)
{
   if (!online_psp_is_up())
   {
      O.enabled = 0;
      g_mmc.ticket = 0;
   }
}

int online_psp_enabled(void) { return O.enabled; }
const char *online_psp_why(void) { return O.why; }

/* ---- the session ----------------------------------------------------------- */
#ifdef GPSP_PERF_RIG
static void list_wifi(void)
{
   /* every choice the picker offers, from Automatic round to Automatic */
   int s = mgnet_pick(0, 0), n = 0;
   char nm[64];
   fe_evt("online_wifi chosen=%d", O.cfg.wifi);
   do
   {
      mgnet_config_label(s, nm, sizeof(nm));
      fe_evt("online_wifi profile=%d name=\"%s\"", s, nm);
      s = mgnet_pick(s, 1);
   } while (s != 0 && ++n < 12);
}
#else
#define list_wifi() ((void)0)
#endif

/* the picker's USB choice is the module's (mgift_net.h, online_link.h) */
typedef char online_usb_check[MGNET_USB == OL_NET_USB ? 1 : -1];

/* Wi-Fi first (the net modules the module imports from), then the module,
 * then its session; every failure undoes exactly what was done. */
int online_psp_up(int is_host, const char *build, unsigned timeout_ms)
{
   int rc;
   O.why[0] = 0;
   if (online_psp_is_up())
      return 0;
   if (g_mm_open && O.loaded && online_net_is_up(O.cfg.wifi))
   {
      /* matchmaking brought Wi-Fi and the module up already, and keeps
       * them on a failure: its screen says what happened */
      fe_evt("online_up_from mm=1 ticket=%08X", (unsigned)g_mmc.ticket);
      g_mm.config(&g_mmc);
      if (O.api.up(&O.cfg, is_host, build, timeout_ms, O.why, sizeof(O.why)) != 0)
      {
         g_mm.failed(O.why);
         ui_online_back();
         return -1;
      }
      return !is_host && O.api.slot() == 0;
   }
   /* A saved connection only: wifi <= 0 would be mgnet_wifi_up's Automatic,
    * which writes the open "GBAdhoc Mystery Gift" profile into the console's
    * network settings (the Online picker never offers it, mgnet_pick_saved;
    * 0 there means none is saved). */
   if (O.cfg.wifi <= 0)
   {
      snprintf(O.why, sizeof(O.why), "%s", s_nowifi);
      fe_evt("online_error stage=wifi at=no_saved_connection wifi=%d",
             O.cfg.wifi);
      return -1;
   }
   rc = online_net_up(O.cfg.wifi);
   if (rc == MGNET_ERR_CANCELLED)
   {
      snprintf(O.why, sizeof(O.why), "%s", s_cancelled);
      fe_evt("online_error stage=cancel at=wifi");
      return -1;
   }
   if (rc != MGNET_OK)
   {
      /* The SCE code goes on screen: a release build has no log, and
       * "apctl_connect" alone cannot tell a missing slot from a bad one. */
      snprintf(O.why, sizeof(O.why), s_wifi_fmt, mgnet_stage(),
               mgnet_last_sce(), (unsigned)(sceKernelTotalFreeMemSize() >> 10));
      fe_evt("online_error stage=wifi rc=%d at=%s sce=0x%08X", rc, mgnet_stage(),
             mgnet_last_sce());
      list_wifi();
      return -1;
   }
   list_wifi();
   fe_evt("online_wifi_up ip=%s", mgnet_local_ip());
   if (prx_load() != 0)
   {
      mgnet_wifi_down();                  /* why[] says why */
      return -1;
   }
   g_mm.config(&g_mmc);                   /* what a host's room announces */
   if (O.api.up(&O.cfg, is_host, build, timeout_ms, O.why, sizeof(O.why)) != 0)
   {
      prx_unload();                       /* the module took its part down */
      mgnet_wifi_down();
      return -1;
   }
   /* 1: a joiner that was told slot 0 (the first PSP into a desktop host's
    * room) hosts the session.  A return value, not an accessor: ONLINE's
    * EBOOT text has almost no room left (ui_psp.c, screen_online). */
   return !is_host && O.api.slot() == 0;
}

void online_psp_cancel_hook(int (*cancel)(void))
{
   g_host.cancel = cancel;
   mgnet_set_cancel(cancel);
}

int online_psp_is_up(void) { return O.loaded && O.api.is_up(); }
const char *online_psp_room(void) { return O.loaded ? O.api.room() : ""; }
int online_psp_room_mode(void) { return O.loaded ? O.api.room_mode() : 0; }
void online_psp_iface(nd_transport *out) { if (O.loaded) O.api.iface(out); }
int online_psp_connected(void) { return O.loaded && O.api.connected(); }

void online_psp_down(void)
{
   if (!O.loaded)
      return;
   O.api.down();
   prx_unload();
   mgnet_wifi_down();
}

/* ---- matchmaking (v7; docs/ONLINE-MATCHMAKING.md) ----------------------------
 * Wi-Fi and the module come up for the Online screens and stay up while the
 * player is in them; a Create / Join from there reuses both (online_psp_up),
 * and the session's end takes both down as before. */

/* The cartridge's identity for the room list: the SHA-1 the GBA cable
 * session compares (fe_gblink.c: a cartridge over 256 KiB by its size and 64
 * slices of 4 KiB spread over it, else the whole file), first four bytes.
 * Hashed once per game, with sceIo, while the Connecting screen is up. */
static void rom_id_take(const char *path, int gba, uint8_t out[4])
{
   uint8_t blk[4096], d[20];
   fe_sha1_ctx c;
   uint32_t key = 2166136261u, size, k;
   const char *p;
   SceUID fd;
   int n;
   for (p = path; *p; p++)
      key = (key ^ (uint8_t)*p) * 16777619u;
   if (key == g_rom_key)
      return;
   memset(out, 0, 4);
   fd = sceIoOpen(path, PSP_O_RDONLY, 0);
   if (fd < 0)
      return;
   size = (uint32_t)sceIoLseek(fd, 0, PSP_SEEK_END);
   sceIoLseek(fd, 0, PSP_SEEK_SET);
   fe_sha1_init(&c);
   if (gba && size > 64u * 4096u)
   {
      uint8_t sz[4] = { (uint8_t)size, (uint8_t)(size >> 8), (uint8_t)(size >> 16),
                        (uint8_t)(size >> 24) };
      fe_sha1_update(&c, sz, 4);
      for (k = 0; k < 64u; k++)
      {
         sceIoLseek(fd, (SceOff)((uint32_t)((uint64_t)(size - 4096u) * k / 63u) & ~3u),
                    PSP_SEEK_SET);
         if (sceIoRead(fd, blk, 4096) != 4096)
            break;
         fe_sha1_update(&c, blk, 4096);
      }
   }
   else
      while ((n = sceIoRead(fd, blk, sizeof(blk))) > 0)
         fe_sha1_update(&c, blk, (size_t)n);
   sceIoClose(fd);
   fe_sha1_final(&c, d);
   memcpy(out, d, 4);
   g_rom_key = key;
   fe_evt("online_rom_id %02X%02X%02X%02X size=%u", d[0], d[1], d[2], d[3],
          (unsigned)size);
}

void online_psp_ident(const char *rom_key, const char *game, const char *title,
                      int gba, int adapter)
{
   online_who *w = &g_mmc.who;
   struct retro_system_info si;
   char dir[160], rom_path[PSP_FILE_PATH_CAP];
   memset(&si, 0, sizeof(si));
   retro_get_system_info(&si);
   memset(w->build, 0, sizeof(w->build));
   if (si.library_version)
      memcpy(w->build, si.library_version,
             strlen(si.library_version) < 16 ? strlen(si.library_version) : 16);
   memset(w->game, 0, sizeof(w->game));
   memcpy(w->game, game, strnlen(game, 4));
   w->gba = (uint8_t)gba;
   w->mode = (uint8_t)(adapter != 0);
   snprintf(w->title, sizeof(w->title), "%s", title ? title : "");
   /* the module prefers the PSP's own nickname (System Settings) */
   memset(w->nick, 0, sizeof(w->nick));
   memcpy(w->nick, g_pcfg.nick, strnlen(g_pcfg.nick, sizeof(w->nick)));
   /* the paths' own literals: no new .rodata (online_psp.h) */
   snprintf(dir, sizeof(dir), "%s/roms", g_dir_base);
   if (rom_key && rom_key[0] &&
       psp_rom_path_join(rom_path, sizeof(rom_path), dir, rom_key) == 0)
      rom_id_take(rom_path, gba, w->rom_id);
}

void online_psp_mm_ticket(uint32_t ticket) { g_mmc.ticket = ticket; }
int  online_psp_mm_is_open(void) { return g_mm_open && O.loaded; }

int online_psp_mm_open(int wifi, int adapter)
{
   int rc;
   /* LAYOUT: USB mode's online_net_up() made this function 4 B shorter (and
    * online_psp_up 4 B shorter, prx_load 4 B longer), which moved every
    * function after it, per-frame ones among them (online_psp_stats_evt,
    * fe_gbadual_*, the Lab's lab_frame ..).  One nop, run once per list
    * open, gives the 4 B back so they keep their addresses. */
   __asm__ __volatile__("nop");
   O.why[0] = 0;
   if (g_mm_open && O.loaded)
      return 0;
   if (!O.loaded && mgnet_wifi_is_up())
   {
      /* Mystery Gift has it (the literal ui_net_action's toast uses) */
      snprintf(O.why, sizeof(O.why), "%s", "Stop Mystery Gift first");
      return -1;
   }
   snprintf(O.cfg.relay, sizeof(O.cfg.relay), "%s",
            g_cfg_relay[0] ? g_cfg_relay : s_relay_default);
   O.cfg.wifi = wifi;
   O.cfg.mode = adapter ? RL_MODE_ADAPTER : RL_MODE_CABLE;
   if (wifi <= 0)
   {
      snprintf(O.why, sizeof(O.why), "%s", s_nowifi);
      return -1;
   }
   if (!online_net_is_up(wifi))
   {
      rc = online_net_up(wifi);
      if (rc != MGNET_OK)
      {
         if (rc == MGNET_ERR_CANCELLED)
            snprintf(O.why, sizeof(O.why), "%s", s_cancelled);
         else
            snprintf(O.why, sizeof(O.why), s_wifi_fmt, mgnet_stage(),
                     mgnet_last_sce(), (unsigned)(sceKernelTotalFreeMemSize() >> 10));
         fe_evt("mm_error stage=wifi rc=%d", rc);
         return -1;
      }
   }
   if (prx_load() != 0)
   {
      mgnet_wifi_down();
      return -1;
   }
   g_mm.config(&g_mmc);
   if (g_mm.open(&O.cfg, 0, O.why, sizeof(O.why)) != 0)
   {
      prx_unload();
      mgnet_wifi_down();
      return -1;
   }
   g_mm_open = 1;
   return 0;
}

void online_psp_mm_close(void)
{
   if (!g_mm_open)
      return;
   g_mm_open = 0;
   if (!O.loaded)
      return;
   g_mm.close();
   if (O.api.is_up())
      return;                   /* a session runs: its end takes them down */
   prx_unload();
   mgnet_wifi_down();
}

void online_psp_mm_frame(const online_mm_in *in, online_mm_out *out)
{
   memset(out, 0, sizeof(*out));
   if (g_mm_open && O.loaded)
      g_mm.frame(in, out);
   else
      out->act = OL_MM_BACK;
}

const char *online_psp_mm_panel(const online_mm_in *in)
{
   return g_mm_open && O.loaded ? g_mm.panel(in) : NULL;
}


int online_psp_bulk_lane(struct fe_bulk_lane *lane, const char magic[4])
{
   if (!lane)
   {
      if (O.loaded)
         O.api.side_close();
      return 0;
   }
   if (!O.loaded || O.api.side_open(ONLINE_SIDE_SLOTS, magic) != 0)
      return -1;
   if (lane->max > ONLINE_SIDE_MAX)
      lane->max = ONLINE_SIDE_MAX;
   lane->rate_max = g_side_rate_max ? g_side_rate_max : ONLINE_SIDE_RATE;
   return 0;
}
int online_psp_bulk_send(const uint8_t mac[6], const void *buf, size_t len)
{
   return O.enabled ? (O.loaded ? O.api.side_send(mac, buf, len) : -1)
                    : adhoc_transport_bulk_send(mac, buf, len);
}
int online_psp_bulk_recv(void *buf, size_t cap)
{
   return O.enabled ? (O.loaded ? O.api.side_recv(buf, cap) : 0)
                    : adhoc_transport_bulk_recv(buf, cap);
}

void online_psp_stats_evt(const char *at)
{
   if (O.loaded)
      O.api.stats_evt(at);
}

#ifdef GPSP_PERF_RIG
/* Harness: online_prx_cycles = N loads, starts, stops and unloads the module
 * N times (with online_relay set, each cycle also creates a room and leaves
 * it, or tries a join), logging the partition's free memory at every step:
 * the leak test.  Never in a player's run (the key is the harness ini's). */
static void cycle_test(int n)
{
   int i, f0 = sceKernelTotalFreeMemSize(), m0 = sceKernelMaxFreeMemSize();
   fe_evt("online_prx_cycles n=%d free=%d max_block=%d", n, f0, m0);
   FE_EVT_ONLY(m0);
   FE_EVT_ONLY(f0);
   for (i = 0; i < n; i++)
   {
      int rc = 0;
      if (O.enabled)
      {
         char room[8];
         snprintf(room, sizeof(room), "CY%c%c", 'A' + (i / 26) % 26, 'A' + i % 26);
         if (i % 2 == 0)
            set_room(room);
         rc = online_psp_up(i % 2 == 0, "cycle-test", i % 2 == 0 ? 8000u : 3000u);
         online_psp_down();
      }
      else if ((rc = prx_load()) == 0)
         prx_unload();                    /* (no Wi-Fi: imports unresolved, never called) */
      fe_evt("online_prx_cycle i=%d rc=%d free=%d delta=%d max_block=%d", i, rc,
             sceKernelTotalFreeMemSize(), sceKernelTotalFreeMemSize() - f0,
             sceKernelMaxFreeMemSize());
      FE_EVT_ONLY(rc);
   }
   fe_evt("online_prx_cycles done n=%d free=%d delta=%d", n, sceKernelTotalFreeMemSize(),
          sceKernelTotalFreeMemSize() - f0);
   O.why[0] = 0;
}
#endif

#endif /* GBADHOC_ONLINE */

/* v8: the baked UI for the module's screens (online_link.h online_ui2).
 * Const, in the cold text: no .data or .rodata byte (see s_cancelled).  Here
 * at the end so the harness reads above keep their lines
 * (tools/refactor/generated/harness_keys.tsv).  v9: the logo, the game
 * list's plates (ui_rooms_picture) and a cover cache in RAM, for Open rooms. */
#define OL_RO   __attribute__((section(".text.fe_cold2_ro")))
#define OL_COLD __attribute__((section(".text.fe_cold2"), noinline, optimize("Os")))
static const online_ui2 s_ui2 OL_RO = {
   sizeof(online_ui2), ui_piece, ui_box, ui_rooms_picture, ui_cover, vid_logo,
   ui_cover_ram, osd_toast_drop
};

static const online_ui2 *ol_ui2(void)
{
   return &s_ui2;
}

#ifdef GBADHOC_ONLINE
/* ---- Open rooms (online_link.h, online_rooms_link) --------------------------
 * The list is a module of its own, gbadhoc_rooms.prx (psp/rooms/main.c says
 * why), loaded by rooms_psp.c over the online module and the room list's
 * socket (online_psp_mm_open) while the list is on screen.  This object keeps
 * no new variable, so no other data moves. */

/* The rooms module's link (online_link.h online_rooms_link), for the loader
 * (rooms_psp.c): this module's tables, and with `list` the open room list's
 * socket (online_psp_mm_open first); 0, or -1 when the list is not open. */
OL_COLD static const online_mm_ext *ol_ext(void)
{
   return g_mm_open && O.loaded && g_mm.panel ? (const online_mm_ext *)g_mm.panel(NULL) : NULL;
}

OL_COLD int online_psp_rooms_link(online_rooms_link *l, int list)
{
   const online_mm_ext *x = ol_ext();
   if (list && (!x || x->size != sizeof(*x) || !x->gw))
      return -1;
   g_ui.rect = vid_rect;           /* as prx_load: this module may come first */
   g_ui.text = vid_text;
   g_ui.text_hd = vid_text_hd;
   g_ui.text_w = vid_text_w;
   g_ui.text_hd_w = vid_text_hd_w;
#ifdef REWIND
   g_ui.disc = vid_disc;
#endif
   g_ui.band_y = vid_band_y;
#ifdef GPSP_PERF_RIG
   g_ui.seen_band = vid_seen_band;
#endif
   memset(l, 0, sizeof(*l));
   l->magic = OL_MAGIC_ROOMS;
   l->version = OL_VERSION;
   l->size = sizeof(*l);
   l->host = &g_host;
   l->ui = &g_ui;
   l->ui2 = &s_ui2;
   l->gw = list ? x->gw : NULL;
   return 0;
}

/* The loading screen (ui_loading_update) of a game Open rooms launched:
 * online_mm_api.loading. */
OL_COLD int online_psp_mm_loading(int light, int shown, int draw)
{
   const online_mm_ext *x = ol_ext();
   return x && x->loading ? x->loading(light, shown, draw) : 0;
}
#endif

/* LAYOUT PAD: the cold tail (.text.fe_cold, psp/cold_tail.ld) keeps its size,
 * and so the syscall stubs after it keep their addresses: the functions of
 * it Open rooms changed (ui_cover, uib_cover_make) and s_ui2, which moved to
 * the second cold section, are made up here.  Never called. */
#ifdef GPSP_PERF_RIG
#define OL_COLD_PAD 12
#else
#define OL_COLD_PAD 12
#endif
__attribute__((section(".text.fe_cold"), used, noinline)) static void ol_cold_pad(void)
{
   __asm__ __volatile__(".space %0" : : "i"(OL_COLD_PAD));
}
