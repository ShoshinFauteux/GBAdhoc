/* usbfake.c -- see usbfake.h.  POSIX only (the host tests run in WSL). */
#define _DEFAULT_SOURCE
#include "usbfake.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

usbfake_knobs g_usbfake;

static union { gl_link L; uint8_t b[48 * 1024]; } __attribute__((aligned(64))) F_block;
static un_core F_core;
static glh F_helper;
static int F_ready;
static uint16_t F_seq;
static unsigned F_n_out, F_n_in;
static unsigned F_dropped;

static uint64_t f_now(void) { return glh_now_us(); }

/* the helper's bulk OUT: the module's RX completion stores it in rx */
static int f_usb_write(void *u, const uint8_t *buf, uint32_t n)
{
   (void)u;
   if (g_usbfake.unplugged)
      return -1;
   if (g_usbfake.drop_every && ++F_n_in % g_usbfake.drop_every == 0)
   {
      F_dropped++;
      return 0;
   }
   gl_rx_store(&F_block.L, &F_block.L, buf, n, (uint32_t)f_now());
   return 0;
}

static void f_log(void *u, const char *line)
{
   (void)u;
   if (getenv("USBFAKE_LOG"))
      fprintf(stderr, "helper: %s\n", line);
}

void usbfake_pump(void)
{
   uint8_t buf[GLW_XFER_MAX];
   uint32_t n;
   F_block.L.state = g_usbfake.unplugged ? GLS_WAITING : GLS_LINKED;
   if (g_usbfake.unplugged)
   {
      glh_usb_gone(&F_helper);
      glh_tick(&F_helper);
      return;
   }
   /* the module's TX side: whole records into transfers */
   while ((n = gl_batch_from_tx(&F_block.L, &F_block.L, buf, F_seq++)) != 0)
   {
      F_block.L.tx_n++;
      if (g_usbfake.drop_every && ++F_n_out % g_usbfake.drop_every == 0)
      {
         F_dropped++;
         continue;
      }
      glh_on_usb(&F_helper, buf, n);
   }
   glh_udp_poll(&F_helper, 0);
   glh_tick(&F_helper);
}

static void f_idle(void *u)
{
   struct timespec ts = { 0, 1000000 };
   (void)u;
   usbfake_pump();
   nanosleep(&ts, NULL);
}

static void f_init(void)
{
   un_hooks h;
   if (F_ready)
      return;
   memset(&h, 0, sizeof(h));
   h.now_us = f_now;
   h.idle = f_idle;
   un_init(&F_core, &F_block.L, sizeof(F_block), &h, (uint32_t)f_now() | 1u, "usbfake-test");
   F_block.L.state = GLS_LINKED;
   glh_init(&F_helper, f_usb_write, f_log, NULL, "usbfake-helper");
   if (getenv("USBFAKE_DROP"))
      g_usbfake.drop_every = (unsigned)atoi(getenv("USBFAKE_DROP"));
   F_ready = 1;
}

un_core *usbfake_core(void) { f_init(); return &F_core; }
glh *usbfake_helper(void) { f_init(); return &F_helper; }

int usbfake_up(unsigned timeout_ms)
{
   char why[96];
   f_init();
   if (un_state(&F_core) == UN_UP)
      return 0;
   if (un_wait_up(&F_core, timeout_ms, why, sizeof(why)) != 0)
   {
      fprintf(stderr, "usbfake: link not up: %s\n", why);
      return -1;
   }
   return 0;
}

void usbfake_stats(char *out, unsigned cap)
{
   snprintf(out, cap,
            "usb tx_rec=%u tx_full=%u rx_batch=%u rx_bad=%u rx_drop=%u q_drop=%u dropped=%u rtt_us=%u "
            "helper in=%llu out=%llu up=%llu down=%llu fail=%llu bad=%llu",
            F_core.tx_rec, F_core.tx_full, F_core.rx_batch, F_core.rx_bad, F_block.L.rx_drop, F_core.q_drop,
            F_dropped, F_core.rtt_us, (unsigned long long)F_helper.st.in_batches,
            (unsigned long long)F_helper.st.out_batches, (unsigned long long)F_helper.st.dg_up,
            (unsigned long long)F_helper.st.dg_down, (unsigned long long)F_helper.st.dg_up_fail,
            (unsigned long long)F_helper.st.bad);
}

/* ---- the BSD names (usbfake_rename.h) ----------------------------------------- */
static void set_errno(void) { errno = F_core.err == UN_EAGAIN ? EAGAIN : F_core.err; }

int usbfake_socket(int domain, int type, int proto)
{
   int fd;
   (void)domain; (void)type; (void)proto;
   if (usbfake_up(5000) != 0)
   {
      errno = ENETDOWN;
      return -1;
   }
   fd = un_socket(&F_core);
   if (fd < 0)
      set_errno();
   return fd;
}

int usbfake_bind(int fd, const struct sockaddr *a, socklen_t al)
{
   const struct sockaddr_in *s = (const struct sockaddr_in *)a;
   (void)al;
   if (un_bind(&F_core, fd, ntohs(s->sin_port)) != 0)
   {
      set_errno();
      return -1;
   }
   return 0;
}

ssize_t usbfake_sendto(int fd, const void *buf, size_t n, int fl, const struct sockaddr *a,
                       socklen_t al)
{
   const struct sockaddr_in *s = (const struct sockaddr_in *)a;
   int r;
   (void)fl; (void)al;
   r = un_sendto(&F_core, fd, s->sin_addr.s_addr, ntohs(s->sin_port), buf, n);
   if (r < 0)
      set_errno();
   return r;
}

ssize_t usbfake_recvfrom(int fd, void *buf, size_t cap, int fl, struct sockaddr *a, socklen_t *al)
{
   struct sockaddr_in *s = (struct sockaddr_in *)a;
   uint32_t ip = 0;
   uint16_t port = 0;
   int r;
   (void)fl;
   usbfake_pump();
   r = un_recvfrom(&F_core, fd, &ip, &port, buf, cap);
   if (r < 0)
   {
      set_errno();
      return -1;
   }
   if (s && al && *al >= (socklen_t)sizeof(*s))
   {
      memset(s, 0, sizeof(*s));
      s->sin_family = AF_INET;
      s->sin_addr.s_addr = ip;
      s->sin_port = htons(port);
      *al = sizeof(*s);
   }
   return r;
}

int usbfake_setsockopt(int fd, int level, int opt, const void *v, socklen_t vl)
{
   (void)vl;
   if (level == SOL_SOCKET && opt == SO_BROADCAST)
      return un_set_broadcast(&F_core, fd, v && *(const int *)v);
   return 0;
}

int usbfake_getsockname(int fd, struct sockaddr *a, socklen_t *al)
{
   struct sockaddr_in *s = (struct sockaddr_in *)a;
   uint32_t ip = un_pc_ip(&F_core);
   if (!un_is_fd(fd) || !al || *al < (socklen_t)sizeof(*s))
   {
      errno = EBADF;
      return -1;
   }
   memset(s, 0, sizeof(*s));
   s->sin_family = AF_INET;
   s->sin_addr.s_addr = ip;
   s->sin_port = htons(un_port(&F_core, fd));
   *al = sizeof(*s);
   return 0;
}

int usbfake_connect(int fd, const struct sockaddr *a, socklen_t al)
{
   (void)a; (void)al;
   return un_is_fd(fd) ? 0 : -1;          /* only the route trick uses it: nothing to do */
}

int usbfake_close(int fd)
{
   if (un_is_fd(fd))
      return un_close(&F_core, fd);
   return close(fd);
}

int usbfake_fcntl(int fd, int cmd, ...)
{
   (void)fd; (void)cmd;
   return 0;                              /* every fake socket is non-blocking */
}

int usbfake_usleep(useconds_t us)
{
   usbfake_pump();
   return usleep(us);
}
