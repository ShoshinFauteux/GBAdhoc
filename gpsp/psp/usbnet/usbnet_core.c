/* usbnet_core.c -- see usbnet_core.h. */
#include "usbnet_core.h"

#include <string.h>

#define TX_RING  8192u
#define RX_RING 16384u

/* ---- records out --------------------------------------------------------- */
static int send_rec(un_core *c, uint8_t type, uint8_t sock, const uint8_t ip[4], uint16_t port,
                    uint16_t aux, const void *payload, uint16_t plen)
{
   uint8_t hdr[GLW_REC_HDR];
   glw_rec_write(hdr, type, sock, ip, port, aux, NULL, 0);
   glw_put16(hdr + 2, plen);                 /* the payload follows in the same item */
   if (gl_ring_put2(&c->L->tx, c->L, hdr, GLW_REC_HDR, payload, plen) != 0)
   {
      c->tx_full++;
      return -1;
   }
   c->tx_rec++;
   if (c->h.kick)
      c->h.kick(c->h.u);
   return 0;
}

static void send_hello(un_core *c)
{
   uint8_t p[4 + sizeof(c->build)];
   size_t n = strlen(c->build);
   glw_put32(p, c->nonce);
   memcpy(p + 4, c->build, n);
   send_rec(c, GLW_HELLO, 0, NULL, 0, GLW_PROTO, p, (uint16_t)(4 + n));
}

static void send_open(un_core *c, int id, uint16_t port)
{
   c->s[id].state = 1;
   send_rec(c, GLW_OPEN, (uint8_t)id, NULL, port,
            (uint16_t)((c->s[id].flags & GLW_OPEN_BROADCAST) ? GLW_OPEN_BROADCAST : 0), NULL, 0);
}

/* ---- setup ----------------------------------------------------------------- */
void un_init(un_core *c, gl_link *L, uint32_t block_size, const un_hooks *h,
             uint32_t nonce, const char *build)
{
   uint32_t o, q, i;
   memset(c, 0, sizeof(*c));
   c->L = L;
   c->h = *h;
   c->nonce = nonce;
   if (build)
   {
      size_t n = strlen(build);
      if (n >= sizeof(c->build))
         n = sizeof(c->build) - 1;
      memcpy(c->build, build, n);
   }
   o = gl_link_layout(L, block_size, TX_RING, RX_RING);
   q = ((block_size - o) / GLW_SOCKS) & ~63u;
   for (i = 0; i < GLW_SOCKS; i++)
   {
      c->s[i].q.off = o + i * q;
      c->s[i].q.size = q;
   }
}

/* ---- records in ------------------------------------------------------------ */
static void reopen_all(un_core *c)
{
   unsigned i;
   for (i = 0; i < GLW_SOCKS; i++)
      if (c->s[i].used && c->s[i].state == 2)
      {
         /* a new helper: the same port again, so the relay sees the same
          * address where the PC's NAT allows */
         send_open(c, (int)i, c->s[i].port);
         c->reopens++;
      }
}

static void on_record(un_core *c, const glw_rec *r, uint32_t t_arrive)
{
   un_sock *s = r->sock < GLW_SOCKS ? &c->s[r->sock] : NULL;
   switch (r->type)
   {
   case GLW_DGRAM:
   {
      uint8_t meta[8];
      if (!s || !s->used)
         return;
      memcpy(meta, r->ip, 4);
      glw_put16(meta + 4, r->port);
      meta[6] = meta[7] = 0;
      if (gl_ring_put2(&s->q, c->L, meta, 8, r->payload, r->plen) != 0)
         c->q_drop++;
      return;
   }
   case GLW_OPENED:
      if (!s || !s->used)
         return;
      s->err = (uint8_t)r->aux;
      s->state = r->aux == GLW_E_OK ? 2 : -1;
      if (r->aux == GLW_E_OK)
         s->port = r->port;
      if (r->ip[0] | r->ip[1] | r->ip[2] | r->ip[3])
         memcpy(c->pc_ip, r->ip, 4);
      return;
   case GLW_RESOLVED:
      if (r->aux != c->res_id || c->res_state != 0)
         return;
      memcpy(&c->res_ip, r->ip, 4);
      c->res_state = c->res_ip && r->port == GLW_E_OK ? 1 : -1;
      return;
   case GLW_LOCALA:
      if (r->aux != c->lq_id || c->lq_ans >= 0)
         return;
      c->lq_ans = (int8_t)(r->port <= GLW_LOCAL_FREE ? r->port : GLW_LOCAL_UNKNOWN);
      return;
   case GLW_HELLO_ACK:
   {
      uint32_t hn = r->plen >= 4 ? glw_get32(r->payload) : 0;
      if (r->aux != GLW_PROTO)
      {
         c->proto_bad = 1;
         return;
      }
      c->proto_bad = 0;
      memcpy(c->pc_ip, r->ip, 4);
      if (r->plen > 4)
      {
         size_t n = (size_t)r->plen - 4;
         if (n >= sizeof(c->helper_ver))
            n = sizeof(c->helper_ver) - 1;
         memcpy(c->helper_ver, r->payload + 4, n);
         c->helper_ver[n] = 0;
      }
      c->helper_caps = r->port;
      if (c->helper_nonce && hn != c->helper_nonce)
         reopen_all(c);
      c->helper_nonce = hn;
      c->hello_ok = 1;
      c->next_ping_us = 0;
      return;
   }
   case GLW_PONG:
      if (r->plen >= 16)
      {
         uint32_t sent = glw_get32(r->payload + 4), hn = glw_get32(r->payload + 12);
         if (hn != c->helper_nonce)
         {
            c->hello_ok = 0;                   /* another helper: HELLO again */
            c->next_hello_us = 0;
            return;
         }
         c->rtt_us = t_arrive - sent;
         if (!c->rtt_min_us || c->rtt_us < c->rtt_min_us)
            c->rtt_min_us = c->rtt_us;
         c->pongs++;
      }
      return;
   case GLW_BYE:
      c->hello_ok = 0;
      c->next_hello_us = 0;
      return;
   default:
      return;
   }
}

static void drain(un_core *c)
{
   uint8_t *p;
   int32_t n;
   while ((n = gl_ring_peek(&c->L->rx, c->L, &p)) >= 0)
   {
      uint32_t t = n >= 4 ? glw_get32(p) : 0, len, pos = GLW_BATCH_HDR;
      glw_rec r;
      int k;
      len = n >= 4 ? glw_batch_check(p + 4, (uint32_t)n - 4) : 0;
      if (!len)
         c->rx_bad++;
      else
      {
         c->rx_batch++;
         c->last_rx_us = c->h.now_us();
         while ((k = glw_next(p + 4, len, &pos, &r)) > 0)
            on_record(c, &r, t);
         if (k < 0)
            c->rx_bad++;
      }
      gl_ring_pop(&c->L->rx, (uint32_t)n);
   }
}

void un_service(un_core *c)
{
   uint64_t now;
   drain(c);
   if (c->L->state != GLS_LINKED)
      return;
   now = c->h.now_us();
   if (!c->hello_ok)
   {
      if (now >= c->next_hello_us)
      {
         c->next_hello_us = now + UN_HELLO_US;
         send_hello(c);
      }
      return;
   }
   if (now >= c->next_ping_us)
   {
      uint8_t p[12];
      c->next_ping_us = now + UN_PING_US;
      glw_put32(p, ++c->ping_id);
      glw_put32(p + 4, (uint32_t)now);         /* the module stamps arrivals with the same clock */
      glw_put32(p + 8, c->rtt_us);
      send_rec(c, GLW_PING, 0, NULL, 0, 0, p, sizeof(p));
   }
}

int un_state(un_core *c)
{
   if (c->L->state == GLS_FAILED)
      return UN_FAILED;
   if (c->L->state != GLS_LINKED)
      return UN_NO_CABLE;
   if (c->proto_bad)
      return UN_BAD_VERSION;
   if (!c->hello_ok)
      return UN_NO_HELPER;
   if (c->h.now_us() - c->last_rx_us > UN_LOST_US)
      return UN_LOST;
   return UN_UP;
}

/* The state for a call that is about to use the link.  UN_LOST is measured
 * from the last batch DRAINED, and only un_service drains and pings: a link
 * nobody called for UN_LOST_US (Open rooms' list, then the game's boot, then
 * the session's first socket) reads UN_LOST with the helper still there.  So
 * ask (a PING now) and wait for the answer up to two pings (2 x UN_PING_US);
 * a helper that is really gone stays UN_LOST. */
static int un_state_now(un_core *c)
{
   uint64_t t0;
   un_service(c);
   if (un_state(c) != UN_LOST)
      return un_state(c);
   c->next_ping_us = 0;
   un_service(c);
   t0 = c->h.now_us();
   while (un_state(c) == UN_LOST && c->h.now_us() - t0 < 2u * UN_PING_US)
   {
      c->h.idle(c->h.u);
      un_service(c);
   }
   return un_state(c);
}

uint32_t un_rtt_us(const un_core *c) { return c->rtt_us; }
uint32_t un_pc_ip(const un_core *c)
{
   uint32_t ip;
   memcpy(&ip, c->pc_ip, 4);
   return ip;
}

static void copy_why(char *why, unsigned cap, const char *s)
{
   size_t n = strlen(s);
   if (!cap)
      return;
   if (n >= cap)
      n = cap - 1;
   memcpy(why, s, n);
   why[n] = 0;
}

int un_wait_up(un_core *c, unsigned timeout_ms, char *why, unsigned why_cap)
{
   uint64_t t0 = c->h.now_us(), lim = (uint64_t)timeout_ms * 1000u;
   for (;;)
   {
      int st;
      un_service(c);
      st = un_state(c);
      if (st == UN_UP)
         return 0;
      if (st == UN_FAILED)
      {
         copy_why(why, why_cap, "USB could not start");
         return -1;
      }
      if (st == UN_BAD_VERSION)
      {
         copy_why(why, why_cap, "GBAdhoc Link is a different version");
         return -1;
      }
      if (c->h.cancel && c->h.cancel(c->h.u))
      {
         copy_why(why, why_cap, "cancelled");
         return -1;
      }
      if (c->h.now_us() - t0 > lim)
      {
         copy_why(why, why_cap, st == UN_NO_CABLE
                                   ? "Plug the PSP into a PC running GBAdhoc Link"
                                   : "GBAdhoc Link is not running on the PC");
         return -1;
      }
      c->h.idle(c->h.u);
   }
}

/* ---- sockets --------------------------------------------------------------- */
int un_is_fd(int fd) { return fd >= UN_FD_BASE && fd < UN_FD_BASE + (int)GLW_SOCKS; }

static un_sock *sock_of(un_core *c, int fd)
{
   if (!un_is_fd(fd) || !c->s[fd - UN_FD_BASE].used)
   {
      c->err = UN_EBADF;
      return NULL;
   }
   return &c->s[fd - UN_FD_BASE];
}

int un_socket(un_core *c)
{
   unsigned i;
   for (i = 0; i < GLW_SOCKS; i++)
      if (!c->s[i].used)
      {
         un_sock *s = &c->s[i];
         s->used = 1;
         s->flags = 0;
         s->state = 0;
         s->err = 0;
         s->port = 0;
         s->q.head = s->q.tail = 0;
         return UN_FD_BASE + (int)i;
      }
   c->err = UN_ENOBUFS;
   return -1;
}

int un_set_broadcast(un_core *c, int fd, int on)
{
   un_sock *s = sock_of(c, fd);
   if (!s)
      return -1;
   s->flags = (uint8_t)(on ? s->flags | GLW_OPEN_BROADCAST : s->flags & ~GLW_OPEN_BROADCAST);
   return 0;
}

int un_bind(un_core *c, int fd, uint16_t port)
{
   un_sock *s = sock_of(c, fd);
   uint64_t t0;
   if (!s)
      return -1;
   if (un_state_now(c) != UN_UP)
   {
      c->err = UN_ENETDOWN;
      return -1;
   }
   send_open(c, fd - UN_FD_BASE, port);
   t0 = c->h.now_us();
   while (s->state == 1)
   {
      if (c->h.now_us() - t0 > 2000000u)
      {
         s->state = 0;
         c->err = UN_ENETDOWN;
         return -1;
      }
      c->h.idle(c->h.u);
      un_service(c);
   }
   if (s->state != 2)
   {
      c->err = s->err == GLW_E_INUSE ? UN_EADDRINUSE : UN_ENETDOWN;
      return -1;
   }
   return 0;
}

uint16_t un_port(un_core *c, int fd)
{
   un_sock *s = sock_of(c, fd);
   return s ? s->port : 0;
}

int un_sendto(un_core *c, int fd, uint32_t ip_be, uint16_t port, const void *buf, size_t len)
{
   un_sock *s = sock_of(c, fd);
   uint8_t ip[4];
   if (!s)
      return -1;
   if (len > GLW_PLEN_MAX)
   {
      c->err = UN_ENOBUFS;
      return -1;
   }
   memcpy(ip, &ip_be, 4);
   if (send_rec(c, GLW_DGRAM, (uint8_t)(fd - UN_FD_BASE), ip, port, 0, buf, (uint16_t)len) != 0)
   {
      c->err = UN_ENOBUFS;                   /* as a full Wi-Fi send buffer */
      return -1;
   }
   return (int)len;
}

int un_recvfrom(un_core *c, int fd, uint32_t *ip_be, uint16_t *port, void *buf, size_t cap)
{
   un_sock *s = sock_of(c, fd);
   uint8_t *p;
   int32_t n;
   size_t m;
   if (!s)
      return -1;
   un_service(c);
   n = gl_ring_peek(&s->q, c->L, &p);
   if (n < 8)
   {
      if (n >= 0)
         gl_ring_pop(&s->q, (uint32_t)n);
      c->err = UN_EAGAIN;
      return -1;
   }
   m = (size_t)n - 8;
   if (m > cap)
      m = cap;                               /* UDP: the rest is cut off */
   if (ip_be)
      memcpy(ip_be, p, 4);
   if (port)
      *port = glw_get16(p + 4);
   memcpy(buf, p + 8, m);
   gl_ring_pop(&s->q, (uint32_t)n);
   return (int)m;
}

int un_close(un_core *c, int fd)
{
   un_sock *s = sock_of(c, fd);
   if (!s)
      return -1;
   if (s->state != 0)
      send_rec(c, GLW_CLOSE, (uint8_t)(fd - UN_FD_BASE), NULL, 0, 0, NULL, 0);
   s->used = 0;
   s->state = 0;
   return 0;
}

int un_resolve(un_core *c, const char *name, uint32_t *ip_be, unsigned timeout_ms)
{
   size_t n = strlen(name);
   uint64_t t0;
   if (n > GLW_NAME_MAX || un_state_now(c) != UN_UP)
      return -1;
   c->res_id++;
   c->res_state = 0;
   if (send_rec(c, GLW_RESOLVE, 0, NULL, 0, c->res_id, name, (uint16_t)n) != 0)
      return -1;
   t0 = c->h.now_us();
   while (c->res_state == 0)
   {
      if (c->h.now_us() - t0 > (uint64_t)timeout_ms * 1000u ||
          (c->h.cancel && c->h.cancel(c->h.u)))
         return -1;
      c->h.idle(c->h.u);
      un_service(c);
   }
   if (c->res_state < 0)
      return -1;
   *ip_be = c->res_ip;
   return 0;
}

int un_localq(un_core *c, uint32_t ip_be, uint16_t port, unsigned timeout_ms)
{
   uint8_t ip[4];
   uint64_t t0;
   if (!(c->helper_caps & GLW_CAP_LOCALQ) || un_state_now(c) != UN_UP)
      return GLW_LOCAL_UNKNOWN;
   c->lq_id++;
   c->lq_ans = -1;
   memcpy(ip, &ip_be, 4);
   if (send_rec(c, GLW_LOCALQ, 0, ip, port, c->lq_id, NULL, 0) != 0)
      return GLW_LOCAL_UNKNOWN;
   c->lq_sent++;
   t0 = c->h.now_us();
   while (c->lq_ans < 0)
   {
      if (c->h.now_us() - t0 > (uint64_t)timeout_ms * 1000u ||
          (c->h.cancel && c->h.cancel(c->h.u)))
      {
         c->lq_ans = GLW_LOCAL_UNKNOWN;          /* a late answer is not taken */
         return GLW_LOCAL_UNKNOWN;
      }
      c->h.idle(c->h.u);
      un_service(c);
   }
   return c->lq_ans;
}

int un_server_pick(un_core *c, uint32_t *ip_be, uint16_t *port, const char *fb_name,
                   uint16_t fb_port, unsigned q_ms, unsigned dns_ms)
{
   uint32_t fb;
   int a;
   if (c->pk_done && c->pk_ip == *ip_be && c->pk_port == *port)
   {
      if (c->pk_done != 2)
         return 0;
      *ip_be = c->pk_to_ip;
      *port = c->pk_to_port;
      return 1;
   }
   a = un_localq(c, *ip_be, *port, q_ms);
   c->pk_ans = (uint8_t)a;
   if (a == GLW_LOCAL_UNKNOWN)
      return 0;                              /* asked again next time */
   c->pk_ip = *ip_be;
   c->pk_port = *port;
   c->pk_done = 1;
   if (a != GLW_LOCAL_FREE)
      return 0;
   if (un_resolve(c, fb_name, &fb, dns_ms) != 0)
   {
      c->pk_done = 0;                        /* the configured one, as before */
      return 0;
   }
   c->pk_done = 2;
   c->pk_to_ip = fb;
   c->pk_to_port = fb_port;
   *ip_be = fb;
   *port = fb_port;
   return 1;
}

void un_bye(un_core *c)
{
   if (c->L->state == GLS_LINKED && c->hello_ok)
      send_rec(c, GLW_BYE, 0, NULL, 0, 0, NULL, 0);
}
