/* usbnet.c -- USB connection mode's user-mode half (docs/USB-LINK.md): the
 * online session's socket calls as wire records (usbnet_core.c) through the
 * shared block to gbadhoc_usb.prx, the kernel module loaded here.  Linked
 * only into the USB build of the online module, gbadhoc_usbnet.prx (the
 * online sources with -DOL_USB, psp/usbnet/Makefile), which the EBOOT loads
 * instead of gbadhoc_online.prx when the Network choice is USB (via PC): a
 * Wi-Fi session carries none of it.  No libc of its own (prx_libc.h), and
 * the shared block comes from the user partition, never the heap. */
#include <pspkernel.h>
#include <pspsysmem.h>
#include <kubridge.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <stdarg.h>
#include <string.h>

#include "../online/online_link.h"
#include "usbnet_link.h"
#include "usbnet_core.h"

extern const online_host *g_ol_host;      /* the online module's (main.c) */

/* 48 KiB: tx 8 KiB, rx 16 KiB, four socket queues of ~6 KiB (usbnet_core.c) */
#define BLOCK_SIZE (48u * 1024u)

static struct
{
   int on;
   int stuck;                    /* the kernel module would not stop: its block, event
                                  * flag and itself stay until the relaunch */
   SceUID mod, blk, evf;
   gl_link *L;
   un_core c;
   const char *dir, *build;
} U = { .mod = -1, .blk = -1, .evf = -1 };

static uint64_t h_now(void) { return (uint64_t)sceKernelGetSystemTimeWide(); }
static void h_kick(void *u) { (void)u; sceKernelSetEventFlag(U.evf, GLE_KICK); }
static void h_idle(void *u)
{
   (void)u;
   if (g_ol_host->beat)
      g_ol_host->beat();
   sceKernelDelayThread(2000);
}
static int h_cancel(void *u)
{
   (void)u;
   return g_ol_host->cancel && g_ol_host->cancel();
}

static const char *stage_name(unsigned s)
{
   static const char *const n[] = { "start", "block", "register", "thread", "bus", "driver",
                                    "activate" };
   return s < sizeof(n) / sizeof(n[0]) ? n[s] : "start";
}

static void u_stats_evt(const char *at);
static void evt(const char *fmt, ...);

static void u_down(void)
{
   int st = 0;
   if (U.on)
   {
      u_stats_evt("down");
      unsigned i;
      un_bye(&U.c);
      for (i = 0; i < GLW_SOCKS; i++)
         if (U.c.s[i].used)
            un_close(&U.c, UN_FD_BASE + (int)i);
      sceKernelDelayThread(20000);          /* let the BYE leave */
   }
   U.on = 0;
   if (U.mod >= 0)
   {
      /* The kernel module's thread and the USB stack use the block and the
       * event flag until its module_stop has returned 0.  If it did not
       * (a USB request it could not get back, gbadhoc_usb.prx teardown),
       * everything stays as it is: a leak until the relaunch (this process
       * used USB, so Quit Game relaunches), never a free under them. */
      int rc = sceKernelStopModule(U.mod, 0, NULL, &st, NULL);
      if (rc < 0 || st < 0)
      {
         evt("online_usb at=stop_failed rc=0x%08X st=%d leak=%u", (unsigned)rc, st,
             U.L ? (unsigned)U.L->leak : 0u);
         U.stuck = 1;
         U.mod = -1;
         U.evf = -1;
         U.blk = -1;
         U.L = NULL;
         return;
      }
      rc = sceKernelUnloadModule(U.mod);
      if (rc < 0)
         evt("online_usb at=unload_failed rc=0x%08X", (unsigned)rc);   /* stopped: safe */
      U.mod = -1;
   }
   if (U.evf >= 0)
   {
      sceKernelDeleteEventFlag(U.evf);
      U.evf = -1;
   }
   if (U.blk >= 0)
   {
      sceKernelFreePartitionMemory(U.blk);
      U.blk = -1;
   }
   U.L = NULL;
}

static int u_wait_up(unsigned timeout_ms, char *why, unsigned why_cap);
static void u_stats_evt(const char *at);
static void evt(const char *fmt, ...);

/* 20 s: time to plug the cable in and start GBAdhoc Link */
static int u_up(char *why, unsigned why_cap)
{
   if (u_wait_up(20000u, why, why_cap) != 0)
   {
      evt("online_error stage=usb why=\"%s\"", why);
      return -1;
   }
   u_stats_evt("up");
   return 0;
}

static int u_wait_up(unsigned timeout_ms, char *why, unsigned why_cap)
{
   char path[192];
   void *arg[1];
   un_hooks h;
   int st = 0, rc;
   if (U.on)
      return 0;
   why[0] = 0;
   if (U.stuck)
   {
      snprintf(why, why_cap, "USB: restart GBAdhoc (the last link did not stop)");
      return -1;
   }
   U.blk = sceKernelAllocPartitionMemory(2, "gbadhoc_usb", PSP_SMEM_Low, BLOCK_SIZE + 64, NULL);
   if (U.blk < 0)
   {
      snprintf(why, why_cap, "USB: no memory 0x%08X", (unsigned)U.blk);
      U.blk = -1;
      return -1;
   }
   U.L = (gl_link *)(((uint32_t)sceKernelGetBlockHeadAddr(U.blk) + 63u) & ~63u);
   U.evf = sceKernelCreateEventFlag("gbadhoc_usb", 0, 0, NULL);
   if (U.evf < 0)
   {
      snprintf(why, why_cap, "USB: event 0x%08X", (unsigned)U.evf);
      u_down();
      return -1;
   }
   memset(&h, 0, sizeof(h));
   h.now_us = h_now;
   h.kick = h_kick;
   h.idle = h_idle;
   h.cancel = h_cancel;
   un_init(&U.c, U.L, BLOCK_SIZE, &h, (uint32_t)h_now() | 1u, U.build);
   U.L->evf = U.evf;
   snprintf(path, sizeof(path), "%s/gbadhoc_usb.prx", U.dir);
   U.mod = kuKernelLoadModule(path, 0, NULL);
   if (U.mod < 0)
   {
      unsigned e = (unsigned)U.mod;
      if (e == 0x80010002u || e == 0x8002012Fu)
         snprintf(why, why_cap, "USB module missing");
      else
         snprintf(why, why_cap, "USB: load 0x%08X", e);
      U.mod = -1;
      u_down();
      return -1;
   }
   arg[0] = U.L;
   rc = sceKernelStartModule(U.mod, sizeof(arg), arg, &st, NULL);
   if (rc < 0 || st < 0)
   {
      if (U.L->state == GLS_FAILED &&
          (U.L->err_stage == GLF_BUS || U.L->err_stage == GLF_DRIVER))
         /* both codes, so one photo of the screen says which call and why */
         snprintf(why, why_cap, "USB: bus %08X drv %08X", (unsigned)U.L->bus_rc,
                  (unsigned)U.L->drv_rc);
      else if (U.L->state == GLS_FAILED)
         snprintf(why, why_cap, "USB: %s 0x%08X", stage_name(U.L->err_stage),
                  (unsigned)U.L->err_rc);
      else
         snprintf(why, why_cap, "USB: start 0x%08X", (unsigned)(rc < 0 ? rc : st));
      if (rc >= 0)
         sceKernelStopModule(U.mod, 0, NULL, &st, NULL);
      sceKernelUnloadModule(U.mod);
      U.mod = -1;
      u_down();
      return -1;
   }
   U.on = 1;
   if (un_wait_up(&U.c, timeout_ms, why, why_cap) != 0)
   {
      u_down();
      return -1;
   }
   return 0;
}

static int u_ok(void)
{
   if (!U.on)
      return 0;
   un_service(&U.c);
   return un_state(&U.c) == UN_UP;
}

static char g_ip[16];
static const char *u_ip(void)
{
   uint32_t ip = U.on ? un_pc_ip(&U.c) : 0;
   const uint8_t *p = (const uint8_t *)&ip;
   snprintf(g_ip, sizeof(g_ip), "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
   return g_ip;
}

static void evt(const char *fmt, ...)
{
   char b[480];
   va_list ap;
   va_start(ap, fmt);
   g_ol_host->vsnprintf_(b, sizeof(b), fmt, ap);
   va_end(ap);
   g_ol_host->evt(b);
}

static int u_resolve(const char *name, uint32_t *ip_be)
{
   const uint8_t *p = (const uint8_t *)ip_be;
   if (!U.on || un_resolve(&U.c, name, ip_be, 8000) != 0)
   {
      evt("online_error stage=dns host=%s via=usb", name);
      return -1;
   }
   evt("online_dns host=%s ip=%u.%u.%u.%u via=usb", name, p[0], p[1], p[2], p[3]);
   return 0;
}

/* 500 ms for the PC's answer: a helper without the check costs nothing (not asked) */
static int u_server_pick(uint32_t *ip_be, uint16_t *port, const char *fb_name, uint16_t fb_port)
{
   static const char *const ans[] = { "unknown", "not_pc", "pc_busy", "pc_free" };
   uint8_t p[4];
   uint16_t was = *port;
   int r;
   memcpy(p, ip_be, 4);
   if (!U.on)
      return 0;
   r = un_server_pick(&U.c, ip_be, port, fb_name, fb_port, 500, 8000);
   evt("online_server_check ip=%u.%u.%u.%u port=%u answer=%s caps=%u%s", p[0], p[1], p[2], p[3],
       (unsigned)was, ans[U.c.pk_ans & 3], (unsigned)U.c.helper_caps,
       r ? " use=default" : "");
   return r;
}

static int u_chip(char *out, unsigned cap, const char *code)
{
   size_t n = strlen(out);
   if (!u_ok())
   {
      snprintf(out, cap, "Online %s  USB lost", code);
      return 1;
   }
   snprintf(out + n, cap - n, " \x89 USB %u ms", (unsigned)((un_rtt_us(&U.c) + 500u) / 1000u));
   return 0;
}

static void u_stats_evt(const char *at)
{
   if (!U.on || !U.L)
      return;
   evt("online_usb at=%s pc=%s usb_state=%u speed=%u attach=%u detach=%u rtt_us=%u "
       "rtt_min_us=%u pongs=%u tx_rec=%u tx_full=%u tx_n=%u tx_err=%u rx_n=%u rx_drop=%u "
       "rx_err=%u rx_bad=%u q_drop=%u reopens=%u kfree0=%u kfree1=%u kmax1=%u "
       "bus_was_up=%u bus_rc=0x%08X drv_rc=0x%08X", at, u_ip(),
       (unsigned)U.L->state, (unsigned)U.L->speed, (unsigned)U.L->attach_n,
       (unsigned)U.L->detach_n, U.c.rtt_us, U.c.rtt_min_us, U.c.pongs, U.c.tx_rec,
       U.c.tx_full, (unsigned)U.L->tx_n, (unsigned)U.L->tx_err, (unsigned)U.L->rx_n,
       (unsigned)U.L->rx_drop, (unsigned)U.L->rx_err, U.c.rx_bad, U.c.q_drop, U.c.reopens,
       (unsigned)U.L->kfree0, (unsigned)U.L->kfree1, (unsigned)U.L->kmax1,
       (unsigned)U.L->bus_was_up, (unsigned)U.L->bus_rc, (unsigned)U.L->drv_rc);
}

/* ---- sockets, in sceNetInet's shapes ------------------------------------------ */
static int u_socket(int d, int t, int p)
{
   (void)d; (void)t; (void)p;
   return un_socket(&U.c);
}
static int u_bind(int s, const struct sockaddr *a, socklen_t l)
{
   (void)l;
   return un_bind(&U.c, s, ntohs(((const struct sockaddr_in *)a)->sin_port));
}
static int u_setsockopt(int s, int level, int opt, const void *v, socklen_t l)
{
   (void)l;
   if (level == SOL_SOCKET && opt == SO_BROADCAST)
      return un_set_broadcast(&U.c, s, v && *(const int *)v);
   return 0;                            /* NONBLOCK, REUSEADDR: always so on USB */
}
static size_t u_sendto(int s, const void *b, size_t n, int f, const struct sockaddr *to,
                       socklen_t tl)
{
   (void)f; (void)tl;
   const struct sockaddr_in *a = (const struct sockaddr_in *)to;
   return (size_t)un_sendto(&U.c, s, a->sin_addr.s_addr, ntohs(a->sin_port), b, n);
}
static size_t u_recvfrom(int s, void *b, size_t n, int f, struct sockaddr *from, socklen_t *fl)
{
   struct sockaddr_in *a = (struct sockaddr_in *)from;
   uint32_t ip = 0;
   uint16_t port = 0;
   int r = un_recvfrom(&U.c, s, &ip, &port, b, n);
   (void)f;
   if (r >= 0 && a && fl && *fl >= sizeof(*a))
   {
      memset(a, 0, sizeof(*a));
      a->sin_family = AF_INET;
      a->sin_addr.s_addr = ip;
      a->sin_port = htons(port);
      *fl = sizeof(*a);
   }
   return (size_t)r;
}
static int u_close(int s) { return un_close(&U.c, s); }
static int u_getsockname(int s, struct sockaddr *name, socklen_t *l)
{
   struct sockaddr_in *a = (struct sockaddr_in *)name;
   if (!l || *l < sizeof(*a) || !un_is_fd(s))
      return -1;
   memset(a, 0, sizeof(*a));
   a->sin_family = AF_INET;
   a->sin_addr.s_addr = un_pc_ip(&U.c);
   a->sin_port = htons(un_port(&U.c, s));
   *l = sizeof(*a);
   return 0;
}
static int u_err(void) { return U.c.err; }

const usbnet_api g_usbnet_api = {
   u_up, u_down, u_ok, u_ip, u_resolve, u_chip, u_stats_evt,
   u_socket, u_bind, u_setsockopt, u_sendto, u_recvfrom, u_close, u_getsockname, u_err,
   u_server_pick
};
const usbnet_api *g_oln;                  /* ol_net.h: the table while USB is up */

int oln_usb_up(const char *dir, const char *build, char *why, unsigned why_cap)
{
   if (g_oln)
      return 0;
   U.dir = dir;
   U.build = build ? build : "";
   if (!dir)
   {
      snprintf(why, why_cap, "USB module missing");
      return -1;
   }
   if (u_up(why, why_cap) != 0)
      return -1;
   g_oln = &g_usbnet_api;
   return 0;
}

void oln_usb_down(void)
{
   u_down();
   g_oln = NULL;
}
