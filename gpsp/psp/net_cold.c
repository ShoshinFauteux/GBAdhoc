/* net_cold.c -- the network's cold EBOOT code (claude/release-next): which
 * transport a process may use, the exit watchdog, Open rooms' relaunch and
 * the Settings > Wireless Network row's value.  Menu and bring-up code only,
 * run a handful of times a session; none of it is per-frame.
 *
 * WHERE IT LIVES (docs/LAYOUT-PINNING.md section 10: each flavour spends the
 * gap it has room in).  A player build puts every function and constant after
 * the syscall stubs (.text.fe_cold2 / .text.fe_cold2_ro, the gap before
 * `pin ro`); the object is linked in the frontend tail with nothing in its
 * own .text, so no function moves.  A rig build (lab, harness) has little
 * room there and before `pin core`, and kilobytes before `pin fe_common`: the
 * object is linked LAST in the fe_head group (psp/Makefile) and its code is
 * plain .text, so again nothing after it moves.  No .data, .bss or .rodata. */
#ifdef GBADHOC_ONLINE

#include <pspkernel.h>
#include <pspthreadman.h>
#include <psppower.h>
#include <stdio.h>
#include <string.h>
#include <systemctrl.h>

#include "online_psp.h"
#include "online/online_link.h"
#include "mgift_net.h"
#include "config_psp.h"

#ifdef GPSP_PERF_RIG
#define NC_CODE __attribute__((noinline, optimize("Os")))
#define NC_RO   __attribute__((section(".text.net_cold_ro")))
#else
#define NC_CODE __attribute__((section(".text.fe_cold2"), noinline, optimize("Os")))
#define NC_RO   __attribute__((section(".text.fe_cold2_ro")))
#endif
/* the transport gate (online_net_*, online_prx_path): a player build's goes in
 * the tail's own text, before pin core, not after the stubs: its ro gap does
 * not hold all of this file (measured, release: 252 B short; core 544 B free) */
#define NC_TAIL __attribute__((noinline, optimize("Os")))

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
static const char s_watch[] NC_RO = "gbadhoc_exit_watch";

NC_CODE static int exit_watch(SceSize args, void *argp)
{
   unsigned seen = 0;
   (void)args; (void)argp;
   for (;;)
   {
      sceKernelDelayThread(250000);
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
   int rc, watch;
   exit_watch_arm();
   if (online_net_other_used(wifi))
   {
      mgnet_note_refusal(wifi == OL_NET_USB ? s_quit_usb : s_quit_wifi);
      return MGNET_ERR_BUSY;
   }
   if (wifi == OL_NET_USB)
   {
      gbadhoc_net_touched = NC_USB | (gbadhoc_net_touched & NC_WATCH);
      return MGNET_OK;
   }
   watch = gbadhoc_net_touched & NC_WATCH;
   rc = mgnet_wifi_up(wifi, 30000000u);
   gbadhoc_net_touched |= watch;           /* mgnet_wifi_up writes 1 */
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
      gbadhoc_net_touched = NC_USB | (gbadhoc_net_touched & NC_WATCH);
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

/* Returns only if the LoadExec did not happen. */
NC_CODE void rooms_relaunch(void)
{
   char eboot[160 + sizeof(s_relaunch_arg)];
   struct SceKernelLoadExecVSHParam param;
   size_t n;
   pcfg_save();
   rooms_mark();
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
