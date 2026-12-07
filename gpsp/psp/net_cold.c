/* net_cold.c -- the network's cold EBOOT code (claude/release-next): which
 * transport a process may use, the exit watchdog, Open rooms' relaunch and
 * the Settings > Wireless Network row's value.  Menu and bring-up code only,
 * run a handful of times a session; none of it is per-frame.
 *
 * WHERE IT LIVES (docs/LAYOUT-PINNING.md section 10: each flavour spends the
 * gap it has room in).  The object is linked LAST in the fe_head group
 * (psp/Makefile), so its plain .text sits in the gap before `pin fe_common`
 * and nothing after it moves.  A rig build (lab, harness) puts all of it
 * there.  A player build has 732 B there, and spreads it over three gaps:
 * NC_HEAD there (the watchdog, the guard's firing, the stall check), NC_TAIL
 * in the frontend tail's cold section (.fe_tail_cold, before `pin core`: the
 * transport gate), NC_CODE after the syscall stubs (.text.fe_cold2, before
 * `pin ro`: the rest).  No .data, .bss or .rodata. */
#ifdef GBADHOC_ONLINE

#include <pspkernel.h>
#include <pspthreadman.h>
#include <psppower.h>
#include <pspctrl.h>
#include <stdio.h>
#include <string.h>
#include <systemctrl.h>

#include "online_psp.h"
#include "online/online_link.h"
#include "mgift_net.h"
#include "config_psp.h"
#include "fe_evt.h"
#ifdef ROOMS_STALL_TEST
#include <stdlib.h>
#endif

#define NC_HEAD    __attribute__((noinline, optimize("Os")))
#define NC_HEAD_RO __attribute__((section(".text.net_cold_ro")))
#ifdef GPSP_PERF_RIG
#define NC_CODE NC_HEAD
#define NC_RO   NC_HEAD_RO
#define NC_TAIL NC_HEAD
#else
#define NC_CODE __attribute__((section(".text.fe_cold2"), noinline, optimize("Os")))
#define NC_RO   __attribute__((section(".text.fe_cold2_ro")))
#define NC_TAIL __attribute__((section(".fe_tail_cold"), noinline, optimize("Os")))
#endif

extern char g_dir_base[128];

/* ---- one transport per process -----------------------------------------------
 * gbadhoc_net_touched (netdrv/transport_adhoc.c) says this process used the
 * network, so Quit Game relaunches the EBOOT instead of returning in-process
 * (docs/INPROC-RETURN.md): the LoadExec puts the kernel back as it was.  Every
 * Wi-Fi bring-up sets it to 1; USB (via PC) sets it to 2 here, the moment its
 * module is chosen.  A USB attempt never set it before, so a Wi-Fi bring-up
 * after a failed USB one ran in the same process, over whatever the USB stack
 * had left (the PSP Go's "Connecting" hang, rc.next1).  Now the other
 * transport is refused in a process that used one: Open rooms relaunches
 * itself for it (rooms_psp.c), in a game Quit Game does.  Bit NC_WATCH: the
 * exit watchdog runs (below); every comparison masks it. */
extern volatile int gbadhoc_net_touched;
#define NC_WIFI  1
#define NC_USB   2
#define NC_WATCH 0x100
#define NC_USED() (gbadhoc_net_touched & 0xFF)
/* Open rooms' bring-up guard (below): in progress, and its heartbeat counter */
#define NC_INPROG 0x200
#define NC_BEAT   0x10000u

static const char s_quit_wifi[] NC_RO = "USB was used, Quit Game first";
static const char s_quit_usb[] NC_RO = "Wi-Fi was used, Quit Game first";

/* ---- the exit watchdog ---------------------------------------------------------
 * HOME's exit is the main thread's to carry out (exit_cb only sets
 * g_exit_req), and a main thread stuck inside a firmware call (a Wi-Fi or USB
 * bring-up that never returns) left the XMB on "Please wait" for ever.  Armed
 * by the first online bring-up of the process: a thread above the game's
 * priority that sleeps 250 ms at a time and, 15 s after HOME was confirmed,
 * calls sceKernelExitGame itself.  A normal exit is over long before (its SRAM
 * flush included); in the stuck case that flush is lost, as a hard power-off
 * would lose it; the kernel's power locks are dropped first.  Its only state
 * is the NC_WATCH bit.  (ci_greps R1 knows this exit: ci_greps.known.) */
/* exit_cb's flag, static in the main TU: its address, kept in the cold text
 * (fe/power.a.inc.c g_exit_req_at), so no data symbol moved for it */
extern volatile int *const g_exit_req_at;
static const char s_watch[] NC_HEAD_RO = "gbadhoc_exit_watch";

static void guard_fire(int why);

NC_HEAD static int exit_watch(SceSize args, void *argp)
{
   unsigned seen = 0, beat = 0, still = 0;
   (void)args; (void)argp;
   for (;;)
   {
      unsigned st;
      sceKernelDelayThread(250000);
      /* THE BRING-UP GUARD (Open rooms only, NC_INPROG): the main thread beats
       * from every poll of the bring-up (rooms_guard_beat: between the rungs
       * and while the association is awaited, every 50 ms).  Twenty seconds
       * with no beat is a firmware call that does not return; two with no
       * beat and O held, the player asking out of one.  Either way the only
       * clean way out is a fresh process: Open rooms is relaunched and says
       * why (guard_fire).  A slow association that keeps polling never stops
       * the beat, so it never fires: its own 30 s limit says so instead. */
      st = (unsigned)gbadhoc_net_touched;
      if (!(st & NC_INPROG))
         still = 0;
      else if ((st >> 16) != beat)
      {
         beat = st >> 16;
         still = 0;
      }
      else if (++still >= 80)
         guard_fire('t');
      else if (still >= 8)
      {
         SceCtrlData pad;
         if (sceCtrlPeekBufferPositive(&pad, 1) > 0 && (pad.Buttons & PSP_CTRL_CIRCLE))
            guard_fire('o');
      }
      if (*g_exit_req_at && ++seen >= 60)  /* 60 x 250 ms after HOME */
      {
         /* main is wedged: drop what the kernel holds for us (the gameplay
          * lock, a hold's scePowerLock) before leaving, as the harness stall
          * exit does (FE_EXIT_GAME_STALL; main's own counts are main's),
          * so the switch is not left held */
         int i;
         for (i = 0; i < 8 && scePowerUnlock(0) >= 0; i++)
            ;
         sceKernelExitGame();
      }
   }
   return 0;
}

NC_CODE static void exit_watch_arm(void)
{
   SceUID t;
   if (gbadhoc_net_touched & NC_WATCH)
      return;
   t = sceKernelCreateThread(s_watch, exit_watch, 0x10, 0x1000, 0, NULL);
   if (t >= 0 && sceKernelStartThread(t, 0, NULL) >= 0)
      gbadhoc_net_touched |= NC_WATCH;
}

/* 1 = this process already used the OTHER transport than `wifi` asks */
NC_TAIL int online_net_other_used(int wifi)
{
   return NC_USED() && NC_USED() != (wifi == OL_NET_USB ? NC_USB : NC_WIFI);
}

/* The bring-up: USB (via PC) has no radio (the module brings the cable up). */
NC_TAIL int online_net_up(int wifi)
{
   int rc;
   exit_watch_arm();
   if (online_net_other_used(wifi))
   {
      mgnet_note_refusal(wifi == OL_NET_USB ? s_quit_usb : s_quit_wifi);
      return MGNET_ERR_BUSY;
   }
   if (wifi == OL_NET_USB)
   {
      gbadhoc_net_touched |= NC_USB;
      return MGNET_OK;
   }
   rc = mgnet_wifi_up(wifi, 30000000u);    /* sets bit 1 (|=) */
   return rc;
}

NC_TAIL int online_net_is_up(int wifi)
{
   return mgnet_wifi_is_up() || (wifi == OL_NET_USB && NC_USED() != NC_WIFI);
}

/* the module file: the USB build for USB (via PC) */
static const char s_usb_prx[] NC_RO = "%s/gbadhoc_usbnet.prx";
NC_TAIL void online_prx_path(char *path, const char *wifi_fmt, int wifi)
{
   if (wifi == OL_NET_USB)
   {
      exit_watch_arm();
      gbadhoc_net_touched |= NC_USB;      /* the USB build: this process used USB */
   }
   snprintf(path, 192, wifi == OL_NET_USB ? s_usb_prx : wifi_fmt, g_dir_base);
}

/* ---- Open rooms' relaunch ------------------------------------------------------
 * The game list's own relaunch (fe/link.d.inc.c relaunch_eboot: argv[1]
 * "gamelist") with the .rooms-return marker, so the new process opens Open
 * rooms again (ui_psp.c rooms_return_check); the Network choice saved first.
 * rooms_mark is also the marker a booted room writes. */
static const char s_ret[] NC_RO = "%s/.rooms-return";
static const char s_relaunch_arg[] NC_RO = "gamelist";
static const char s_eboot[] NC_RO = "%s/EBOOT.PBP";
static const char s_game[] NC_RO = "game";

NC_CODE void rooms_mark(void)
{
   char path[160];
   SceUID f;
   snprintf(path, sizeof(path), s_ret, g_dir_base);
   f = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
   if (f >= 0)
      sceIoClose(f);
}

/* The game list's relaunch (argv[1] "gamelist"); returns only if the
 * LoadExec did not happen (PPSSPP cannot relaunch). */
NC_CODE static void nc_relaunch(void)
{
   char eboot[160 + sizeof(s_relaunch_arg)];
   struct SceKernelLoadExecVSHParam param;
   size_t n;
   pcfg_save();
   snprintf(eboot, 160, s_eboot, g_dir_base);
   n = strlen(eboot) + 1;
   memcpy(eboot + n, s_relaunch_arg, sizeof(s_relaunch_arg));
   n += sizeof(s_relaunch_arg);
   memset(&param, 0, sizeof(param));
   param.size = sizeof(param);
   param.args = (SceSize)n;
   param.argp = eboot;
   param.key  = s_game;
   sctrlKernelLoadExecVSHMs2(eboot, &param);
}

/* Into Open rooms again (the marker). */
NC_CODE void rooms_relaunch(void)
{
   fe_evt("rooms_relaunch into=rooms");
   rooms_mark();
   nc_relaunch();
}

/* LEAVING OPEN ROOMS after it used the network: back to the game list in a
 * fresh process, as Quit Game after a session does.  The PSP's net stack is
 * not brought up twice in one process (docs/INPROC-RETURN.md, "wireless"):
 * a second Open rooms after Back or Host hung on "Connecting" (rc.next2,
 * PSP Go).  Returns only if the LoadExec did not happen. */
NC_CODE void rooms_leave(void)
{
   if (NC_USED())
   {
      fe_evt("rooms_relaunch into=list");
      nc_relaunch();
   }
}

/* 1 = this process used the network (Open rooms then relaunches first) */
NC_CODE int rooms_net_used(void)
{
   return NC_USED() != 0;
}

/* ---- the bring-up guard's two ends (the watchdog is above) --------------------- */
static const char s_stall[] NC_HEAD_RO = "%s/.rooms-stall";
static const char s_stall_why[] NC_HEAD_RO = "Wi-Fi did not answer, GBAdhoc restarted";
NC_CODE void rooms_guard_begin(void)
{
   exit_watch_arm();
   gbadhoc_net_touched = (int)(((unsigned)gbadhoc_net_touched + NC_BEAT) | NC_INPROG);
}
NC_CODE void rooms_guard_end(void)
{
   gbadhoc_net_touched &= ~NC_INPROG;
}
#ifdef ROOMS_STALL_TEST
/* TEST BUILDS ONLY (FE_EXTRA=-DROOMS_STALL_TEST, never a shipped build):
 * <app>/stall.txt holds N > 0 = the Nth beat never returns (a firmware call
 * that blocks at that rung), or N < 0 = every beat takes -N ms (a slow but
 * progressing bring-up). */
static const char s_stall_txt[] NC_RO = "%s/stall.txt";
NC_CODE static int stall_n(void)
{
   char p[160], b[16];
   int n = 0;
   SceUID f;
   snprintf(p, sizeof(p), s_stall_txt, g_dir_base);
   if ((f = sceIoOpen(p, PSP_O_RDONLY, 0)) >= 0)
   {
      int r = sceIoRead(f, b, sizeof(b) - 1);
      sceIoClose(f);
      b[r > 0 ? r : 0] = 0;
      n = atoi(b);
   }
   return n;
}
#endif
NC_CODE void rooms_guard_beat(void)
{
#ifdef ROOMS_STALL_TEST
   static int beats, n = 0x7FFFFFFF;
   if (n == 0x7FFFFFFF)
      n = stall_n();
   ++beats;
   fe_evt("rooms_guard_beat n=%d", beats);
   if (n > 0 && beats == n)
      for (;;)
         sceKernelDelayThread(1000000);   /* blocked "in the firmware" */
   if (n < 0)
      sceKernelDelayThread((unsigned)-n * 1000u);
#endif
   gbadhoc_net_touched = (int)((unsigned)gbadhoc_net_touched + NC_BEAT);
}

/* The guard fired (exit_watch's thread; main is blocked): the power locks
 * main holds for the bring-up are the kernel's to drop (as the exit
 * watchdog does), the marker says it happened, and Open rooms opens again in
 * a fresh process, which says so (rooms_stall_why). */
NC_HEAD static void guard_fire(int why)
{
   char path[160];
   SceUID f;
   int i;
   gbadhoc_net_touched &= ~NC_INPROG;
   fe_evt("rooms_guard fired why=%c", why);
   FE_EVT_ONLY(why);
   snprintf(path, sizeof(path), s_stall, g_dir_base);
   if ((f = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777)) >= 0)
      sceIoClose(f);
   for (i = 0; i < 8 && scePowerUnlock(0) >= 0; i++)
      ;
   rooms_relaunch();
}

/* Open rooms' entry: the reason to show first when the last process's
 * bring-up was cut by the guard (the marker taken), else NULL. */
NC_HEAD const char *rooms_stall_why(void)
{
   char path[160];
   snprintf(path, sizeof(path), s_stall, g_dir_base);
   return sceIoRemove(path) >= 0 ? s_stall_why : NULL;
}

/* ---- the saved connections, and Settings > Wireless > Network ------------------
 * mgnet_pick knows the XMB's saved slots only after a visit's read
 * (mgnet_pick(sel, 0)); a pick before it sees none. */
NC_CODE int net_first_saved(void)
{
   mgnet_pick(0, 0);
   return mgnet_pick(0, 1);
}

/* The row's step: the Online page's picker after its visit read. */
NC_CODE int ui_network_step(int wifi, int dir)
{
   mgnet_pick_saved(wifi, 0);
   return mgnet_pick_saved(wifi, dir);
}

/* The row's value: the chosen saved connection (or USB (via PC)); with none
 * chosen, "first saved" (what Open rooms takes; read on a step, not every
 * frame: a read with none saved loads a net module). */
static const char s_first[] NC_RO = "first saved";
NC_CODE const char *ui_network_value(char *v, unsigned n)
{
   if (g_pcfg.online_wifi > 0)
      mgnet_config_label(g_pcfg.online_wifi, v, n);
   else
      snprintf(v, n, "%s", s_first);
   return v;
}

#endif /* GBADHOC_ONLINE */
