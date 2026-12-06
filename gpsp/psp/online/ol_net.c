/* ol_net.c -- see ol_net.h.  NOT force-included with ol_net.h: the calls
 * below are the real sceNetInet. */
#include <pspkernel.h>
#include <pspsysmem.h>
#include <pspnet_inet.h>
#include <kubridge.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include "online_link.h"
#include "usbnet_core.h"

int oln_usb(void);
int oln_usb_up(const char *dir, const char *build, unsigned timeout_ms, char *why,
               unsigned why_cap);
void oln_usb_down(void);
int oln_usb_ok(void);
uint32_t oln_usb_rtt_us(void);
const char *oln_usb_ip(void);
int oln_usb_resolve(const char *name, uint32_t *ip_be);
void oln_usb_stats(char *out, unsigned cap);

extern const online_host *g_ol_host;

/* 48 KiB from the user partition, only while USB mode is up (usblink.h):
 * tx 8 KiB, rx 16 KiB, four socket queues of ~6 KiB.  Never the heap. */
#define BLOCK_SIZE (48u * 1024u)

static struct
{
   int on;
   SceUID mod, blk, evf;
   gl_link *L;
   un_core c;
   char ip[16];
} U = { .mod = -1, .blk = -1, .evf = -1 };

/* ---- the sockets: real on Wi-Fi, records on USB --------------------------- */
int oln_socket(int d, int t, int p)
{
   return U.on ? un_socket(&U.c) : sceNetInetSocket(d, t, p);
}

int oln_bind(int s, const struct sockaddr *a, socklen_t l)
{
   if (!U.on)
      return sceNetInetBind(s, a, l);
   return un_bind(&U.c, s, ntohs(((const struct sockaddr_in *)a)->sin_port));
}

int oln_setsockopt(int s, int level, int opt, const void *v, socklen_t l)
{
   if (!U.on)
      return sceNetInetSetsockopt(s, level, opt, v, l);
   if (level == SOL_SOCKET && opt == SO_BROADCAST)
      return un_set_broadcast(&U.c, s, v && *(const int *)v);
   return 0;                                /* NONBLOCK, REUSEADDR: always so on USB */
}

size_t oln_sendto(int s, const void *b, size_t n, int f, const struct sockaddr *to, socklen_t tl)
{
   const struct sockaddr_in *a = (const struct sockaddr_in *)to;
   if (!U.on)
      return sceNetInetSendto(s, b, n, f, to, tl);
   return (size_t)un_sendto(&U.c, s, a->sin_addr.s_addr, ntohs(a->sin_port), b, n);
}

size_t oln_recvfrom(int s, void *b, size_t n, int f, struct sockaddr *from, socklen_t *fl)
{
   struct sockaddr_in *a = (struct sockaddr_in *)from;
   uint32_t ip = 0;
   uint16_t port = 0;
   int r;
   if (!U.on)
      return sceNetInetRecvfrom(s, b, n, f, from, fl);
   r = un_recvfrom(&U.c, s, &ip, &port, b, n);
   if (r >= 0 && a && fl && *fl >= (socklen_t)sizeof(*a))
   {
      memset(a, 0, sizeof(*a));
      a->sin_family = AF_INET;
      a->sin_addr.s_addr = ip;
      a->sin_port = htons(port);
      *fl = sizeof(*a);
   }
   return (size_t)r;
}

int oln_close(int s)
{
   return U.on ? un_close(&U.c, s) : sceNetInetClose(s);
}

int oln_getsockname(int s, struct sockaddr *name, socklen_t *l)
{
   struct sockaddr_in *a = (struct sockaddr_in *)name;
   if (!U.on)
      return sceNetInetGetsockname(s, name, l);
   if (!l || *l < (socklen_t)sizeof(*a) || !un_is_fd(s))
      return -1;
   memset(a, 0, sizeof(*a));
   a->sin_family = AF_INET;
   a->sin_addr.s_addr = un_pc_ip(&U.c);
   a->sin_port = htons(un_port(&U.c, s));
   *l = sizeof(*a);
   return 0;
}

int oln_errno(void)
{
   return U.on ? U.c.err : sceNetInetGetErrno();
}

/* ---- the link -------------------------------------------------------------- */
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

int oln_usb(void) { return U.on; }

int oln_usb_up(const char *dir, const char *build, unsigned timeout_ms, char *why,
               unsigned why_cap)
{
   char path[192];
   void *arg[1];
   un_hooks h;
   int st = 0, rc;
   if (U.on)
      return 0;
   why[0] = 0;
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
      oln_usb_down();
      return -1;
   }
   memset(&h, 0, sizeof(h));
   h.now_us = h_now;
   h.kick = h_kick;
   h.idle = h_idle;
   h.cancel = h_cancel;
   un_init(&U.c, U.L, BLOCK_SIZE, &h, (uint32_t)h_now() | 1u, build);
   U.L->evf = U.evf;
   snprintf(path, sizeof(path), "%s/gbadhoc_usb.prx", dir);
   U.mod = kuKernelLoadModule(path, 0, NULL);
   if (U.mod < 0)
   {
      unsigned e = (unsigned)U.mod;
      if (e == 0x80010002u || e == 0x8002012Fu)
         snprintf(why, why_cap, "USB module missing");
      else
         snprintf(why, why_cap, "USB: load 0x%08X", e);
      U.mod = -1;
      oln_usb_down();
      return -1;
   }
   arg[0] = U.L;
   rc = sceKernelStartModule(U.mod, sizeof(arg), arg, &st, NULL);
   if (rc < 0 || st < 0)
   {
      if (U.L->state == GLS_FAILED)
         snprintf(why, why_cap, "USB: %s 0x%08X", stage_name(U.L->err_stage),
                  (unsigned)U.L->err_rc);
      else
         snprintf(why, why_cap, "USB: start 0x%08X", (unsigned)(rc < 0 ? rc : st));
      if (rc >= 0)
         sceKernelStopModule(U.mod, 0, NULL, &st, NULL);
      sceKernelUnloadModule(U.mod);
      U.mod = -1;
      oln_usb_down();
      return -1;
   }
   U.on = 1;
   if (un_wait_up(&U.c, timeout_ms, why, why_cap) != 0)
   {
      oln_usb_down();
      return -1;
   }
   return 0;
}

void oln_usb_down(void)
{
   int st = 0;
   if (U.on)
   {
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
      sceKernelStopModule(U.mod, 0, NULL, &st, NULL);
      sceKernelUnloadModule(U.mod);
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

int oln_usb_ok(void)
{
   if (!U.on)
      return 0;
   un_service(&U.c);
   return un_state(&U.c) == UN_UP;
}

uint32_t oln_usb_rtt_us(void) { return U.on ? un_rtt_us(&U.c) : 0; }

const char *oln_usb_ip(void)
{
   uint32_t ip = U.on ? un_pc_ip(&U.c) : 0;
   const uint8_t *p = (const uint8_t *)&ip;
   snprintf(U.ip, sizeof(U.ip), "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
   return U.ip;
}

int oln_usb_resolve(const char *name, uint32_t *ip_be)
{
   return U.on ? un_resolve(&U.c, name, ip_be, 8000) : -1;
}

void oln_usb_stats(char *out, unsigned cap)
{
   if (!U.on || !U.L)
   {
      if (cap)
         out[0] = 0;
      return;
   }
   snprintf(out, cap,
            "usb_state=%u speed=%u attach=%u detach=%u rtt_us=%u rtt_min_us=%u pongs=%u "
            "tx_rec=%u tx_full=%u tx_n=%u tx_err=%u rx_n=%u rx_drop=%u rx_err=%u rx_bad=%u "
            "q_drop=%u reopens=%u kfree0=%u kfree1=%u kmax1=%u bus_was_up=0x%08X",
            (unsigned)U.L->state, (unsigned)U.L->speed, (unsigned)U.L->attach_n,
            (unsigned)U.L->detach_n, U.c.rtt_us, U.c.rtt_min_us, U.c.pongs, U.c.tx_rec,
            U.c.tx_full, (unsigned)U.L->tx_n, (unsigned)U.L->tx_err, (unsigned)U.L->rx_n,
            (unsigned)U.L->rx_drop, (unsigned)U.L->rx_err, U.c.rx_bad, U.c.q_drop, U.c.reopens,
            (unsigned)U.L->kfree0, (unsigned)U.L->kfree1, (unsigned)U.L->kmax1,
            (unsigned)U.L->bus_was_up);
}
