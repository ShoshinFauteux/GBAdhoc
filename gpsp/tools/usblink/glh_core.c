/* glh_core.c -- see glh_core.h. */
#include "glh_core.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void say(glh *g, const char *fmt, ...)
{
   char b[256];
   va_list ap;
   if (!g->log)
      return;
   va_start(ap, fmt);
   vsnprintf(b, sizeof(b), fmt, ap);
   va_end(ap);
   g->log(g->u, b);
}

/* ---- the batch going to the PSP (call with mu held) ----------------------- */
static void flush_locked(glh *g)
{
   uint32_t n;
   if (g->out_len <= GLW_BATCH_HDR)
      return;
   glw_batch_begin(g->out, g->seq++);
   n = glw_batch_end(g->out, g->out_len);
   g->out_len = GLW_BATCH_HDR;
   if (g->usb_write && g->usb_write(g->u, g->out, n) == 0)
   {
      g->st.out_batches++;
      g->st.out_bytes += n;
   }
}

static void add_locked(glh *g, uint8_t type, uint8_t sock, const uint8_t ip[4], uint16_t port,
                       uint16_t aux, const void *payload, uint16_t plen)
{
   if (g->out_len + glw_rec_size(plen) > GLW_FILL_MAX)
      flush_locked(g);
   g->out_len += glw_rec_write(g->out + g->out_len, type, sock, ip, port, aux, payload, plen);
}

uint32_t glh_lan_ip(void)
{
   /* the connect-and-read trick: a UDP connect sends nothing; the OS only
    * picks the route.  192.0.2.1 is a documentation address (RFC 5737). */
   struct sockaddr_in a, l;
   socklen_t ll = sizeof(l);
   uint32_t ip = 0;
   glh_sock s = socket(AF_INET, SOCK_DGRAM, 0);
   if (s == GLH_BADSOCK)
      return 0;
   memset(&a, 0, sizeof(a));
   a.sin_family = AF_INET;
   a.sin_port = htons(9);
   a.sin_addr.s_addr = inet_addr("192.0.2.1");
   memset(&l, 0, sizeof(l));
   if (connect(s, (struct sockaddr *)&a, sizeof(a)) == 0 &&
       getsockname(s, (struct sockaddr *)&l, &ll) == 0)
      ip = l.sin_addr.s_addr;
   glh_closesock(s);
   return ip;
}

/* ---- "is this server address this PC?" (GLW_LOCALQ) --------------------------- */
static int bind_probe(uint32_t ip_be, uint16_t port, int *err)
{
   struct sockaddr_in a;
   int rc;
   glh_sock s = socket(AF_INET, SOCK_DGRAM, 0);   /* no SO_REUSEADDR: a holder makes it fail */
   *err = 0;
   if (s == GLH_BADSOCK)
      return -1;
   memset(&a, 0, sizeof(a));
   a.sin_family = AF_INET;
   a.sin_port = htons(port);
   a.sin_addr.s_addr = ip_be;
   rc = bind(s, (struct sockaddr *)&a, sizeof(a));
   if (rc != 0)
      *err = glh_sockerr();
   glh_closesock(s);
   return rc == 0 ? 0 : -1;
}

#ifdef _WIN32
/* GetExtendedUdpTable's UDP_TABLE_BASIC rows (udpmib.h), declared here so
 * nothing more is linked: iphlpapi.dll is loaded when asked. */
typedef struct { DWORD addr, port; } glh_udp4_row;
typedef struct { DWORD n; glh_udp4_row row[1]; } glh_udp4_table;
typedef struct { uint8_t addr[16]; DWORD scope, port; } glh_udp6_row;
typedef struct { DWORD n; glh_udp6_row row[1]; } glh_udp6_table;
typedef DWORD (WINAPI *glh_get_udp_fn)(PVOID, PDWORD, BOOL, ULONG, int, ULONG);

/* the table of one family, malloc'd; NULL = not read */
static void *udp_table(glh_get_udp_fn fn, ULONG af)
{
   int tries;
   for (tries = 0; tries < 4; tries++)
   {
      DWORD n = 0;
      void *t;
      if (fn(NULL, &n, FALSE, af, 0 /* UDP_TABLE_BASIC */, 0) != ERROR_INSUFFICIENT_BUFFER || !n)
         return NULL;
      n += 64 * sizeof(glh_udp6_row);       /* room for sockets opened meanwhile */
      if (!(t = malloc(n)))
         return NULL;
      if (fn(t, &n, FALSE, af, 0, 0) == NO_ERROR)
         return t;
      free(t);
   }
   return NULL;
}

/* 1 = a socket can receive on ip:port, 0 = none, -1 = the table is not readable */
static int port_held(uint32_t ip_be, uint16_t port)
{
   static const uint8_t any6[16], v4m[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF };
   HMODULE m = LoadLibraryA("iphlpapi.dll");
   glh_get_udp_fn fn = m ? (glh_get_udp_fn)(void (*)(void))GetProcAddress(m, "GetExtendedUdpTable")
                         : NULL;
   glh_udp4_table *t4;
   glh_udp6_table *t6;
   int held = 0;
   DWORD i;
   if (!fn || !(t4 = (glh_udp4_table *)udp_table(fn, AF_INET)))
   {
      if (m)
         FreeLibrary(m);
      return -1;
   }
   for (i = 0; i < t4->n && !held; i++)
      held = ntohs((u_short)t4->row[i].port) == port &&
             (t4->row[i].addr == ip_be || t4->row[i].addr == 0);
   free(t4);
   /* a dual-stack socket on [::] (or on ::ffff:ip) receives IPv4 too */
   if (!held && (t6 = (glh_udp6_table *)udp_table(fn, AF_INET6)) != NULL)
   {
      for (i = 0; i < t6->n && !held; i++)
         held = ntohs((u_short)t6->row[i].port) == port &&
                (!memcmp(t6->row[i].addr, any6, 16) ||
                 (!memcmp(t6->row[i].addr, v4m, 12) && !memcmp(t6->row[i].addr + 12, &ip_be, 4)));
      free(t6);
   }
   FreeLibrary(m);
   return held;
}
#else
static int port_held(uint32_t ip_be, uint16_t port)
{
   int err;
   if (bind_probe(ip_be, port, &err) == 0)
      return 0;
   return err == GLH_EADDRINUSE ? 1 : -1;
}
#endif

int glh_local_check(uint32_t ip_be, uint16_t port)
{
   const uint8_t *b = (const uint8_t *)&ip_be;
   int err, held;
   if (b[0] != 127)                           /* loopback is always this PC */
   {
      if (ip_be == 0 || b[0] >= 224)
         return GLW_LOCAL_NOT;                /* any, multicast, broadcast, reserved */
      if (bind_probe(ip_be, 0, &err) != 0)    /* an ephemeral port: binds only on our own address */
         return err == GLH_EADDRNOTAVAIL ? GLW_LOCAL_NOT : GLW_LOCAL_UNKNOWN;
   }
   if (!port)
      return GLW_LOCAL_UNKNOWN;
   held = port_held(ip_be, port);
   return held < 0 ? GLW_LOCAL_UNKNOWN : held ? GLW_LOCAL_BUSY : GLW_LOCAL_FREE;
}

void glh_init(glh *g, int (*usb_write)(void *, const uint8_t *, uint32_t),
              void (*log)(void *, const char *), void *u, const char *version)
{
   unsigned i;
   memset(g, 0, sizeof(*g));
   g->usb_write = usb_write;
   g->log = log;
   g->u = u;
   g->version = version;
   g->nonce = (uint32_t)glh_now_us() * 2654435761u | 1u;
   g->caps = GLW_CAP_LOCALQ;
   for (i = 0; i < GLW_SOCKS; i++)
      g->s[i] = GLH_BADSOCK;
   g->out_len = GLW_BATCH_HDR;
   g->lan_ip = glh_lan_ip();
   glh_mutex_init(&g->mu);
   g->mu_ready = 1;
}

static void close_locked(glh *g, unsigned i)
{
   if (g->s[i] != GLH_BADSOCK)
   {
      glh_closesock(g->s[i]);
      g->s[i] = GLH_BADSOCK;
      g->port[i] = 0;
   }
}

void glh_close_all(glh *g)
{
   unsigned i;
   glh_lock(&g->mu);
   for (i = 0; i < GLW_SOCKS; i++)
      close_locked(g, i);
   glh_unlock(&g->mu);
}

int glh_sockets(glh *g)
{
   unsigned i;
   int n = 0;
   for (i = 0; i < GLW_SOCKS; i++)
      n += g->s[i] != GLH_BADSOCK;
   return n;
}

/* ---- records from the PSP ---------------------------------------------------- */
static void do_open(glh *g, const glw_rec *r)
{
   struct sockaddr_in a;
   socklen_t al = sizeof(a);
   uint8_t ip[4];
   glh_sock s;
   int one = 1;
   uint16_t err = GLW_E_OK, port = 0;
   if (r->sock >= GLW_SOCKS)
      return;
   close_locked(g, r->sock);
   s = socket(AF_INET, SOCK_DGRAM, 0);
   if (s == GLH_BADSOCK)
      err = GLW_E_SOCKET;
   else
   {
      if (r->aux & GLW_OPEN_BROADCAST)
         setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof(one));
      memset(&a, 0, sizeof(a));
      a.sin_family = AF_INET;
      a.sin_port = htons(r->port);
      a.sin_addr.s_addr = htonl(INADDR_ANY);
      if (bind(s, (struct sockaddr *)&a, sizeof(a)) != 0)
      {
         err = glh_sockerr() == GLH_EADDRINUSE ? GLW_E_INUSE : GLW_E_SOCKET;
         glh_closesock(s);
      }
      else
      {
         glh_set_nonblock(s);
         memset(&a, 0, sizeof(a));
         if (getsockname(s, (struct sockaddr *)&a, &al) == 0)
            port = ntohs(a.sin_port);
         g->s[r->sock] = s;
         g->port[r->sock] = port;
      }
   }
   memcpy(ip, &g->lan_ip, 4);
   add_locked(g, GLW_OPENED, r->sock, ip, port, err, NULL, 0);
   say(g, "socket %u: %s port %u", r->sock, err ? "refused" : "open", err ? r->port : port);
}

static void do_resolve(glh *g, const glw_rec *r)
{
   char name[GLW_NAME_MAX + 1];
   struct addrinfo hints, *res = NULL;
   uint8_t ip[4] = { 0, 0, 0, 0 };
   uint16_t err = GLW_E_NOTFOUND;
   size_t n = r->plen > GLW_NAME_MAX ? GLW_NAME_MAX : r->plen;
   memcpy(name, r->payload, n);
   name[n] = 0;
   memset(&hints, 0, sizeof(hints));
   hints.ai_family = AF_INET;
   hints.ai_socktype = SOCK_DGRAM;
   /* unlocked: a lookup can take seconds and the sockets must keep flowing */
   glh_unlock(&g->mu);
   if (getaddrinfo(name, NULL, &hints, &res) == 0 && res)
   {
      memcpy(ip, &((struct sockaddr_in *)res->ai_addr)->sin_addr.s_addr, 4);
      err = GLW_E_OK;
   }
   if (res)
      freeaddrinfo(res);
   glh_lock(&g->mu);
   g->st.resolves++;
   add_locked(g, GLW_RESOLVED, 0, ip, err, r->aux, NULL, 0);
   say(g, "resolve %s -> %u.%u.%u.%u", name, ip[0], ip[1], ip[2], ip[3]);
}

static void do_hello(glh *g, const glw_rec *r)
{
   uint8_t ip[4], p[4 + 32];
   uint32_t pn = r->plen >= 4 ? glw_get32(r->payload) : 0;
   size_t vn = strlen(g->version);
   if (vn > 32)
      vn = 32;
   if (!g->have_psp || pn != g->psp_nonce)
   {
      unsigned i;
      size_t bn = r->plen > 4 ? (size_t)r->plen - 4 : 0;
      for (i = 0; i < GLW_SOCKS; i++)          /* a new PSP session: nothing of the old one */
         close_locked(g, i);
      if (bn >= sizeof(g->psp_build))
         bn = sizeof(g->psp_build) - 1;
      memcpy(g->psp_build, r->payload + 4, bn);
      g->psp_build[bn] = 0;
      say(g, "PSP session %08X (%s), wire %u%s", pn, g->psp_build, r->aux,
          r->aux != GLW_PROTO ? " -- DIFFERENT VERSION" : "");
   }
   g->have_psp = 1;
   g->psp_nonce = pn;
   g->gone_us = 0;
   g->st.hellos++;
   memcpy(ip, &g->lan_ip, 4);
   glw_put32(p, g->nonce);
   memcpy(p + 4, g->version, vn);
   add_locked(g, GLW_HELLO_ACK, 0, ip, g->caps, GLW_PROTO, p, (uint16_t)(4 + vn));
}

static void do_localq(glh *g, const glw_rec *r)
{
   uint32_t ip;
   int a;
   memcpy(&ip, r->ip, 4);
   a = glh_local_check(ip, r->port);
   add_locked(g, GLW_LOCALA, 0, r->ip, (uint16_t)a, r->aux, NULL, 0);
   if (a == GLW_LOCAL_FREE)
      say(g, "Your PSP's server setting points at this PC (%u.%u.%u.%u:%u), but nothing is "
          "hosting there: it uses the public server.", r->ip[0], r->ip[1], r->ip[2], r->ip[3],
          r->port);
}

static void do_dgram(glh *g, const glw_rec *r)
{
   struct sockaddr_in a;
   if (r->sock >= GLW_SOCKS || g->s[r->sock] == GLH_BADSOCK)
   {
      g->st.dg_up_fail++;
      return;
   }
   memset(&a, 0, sizeof(a));
   a.sin_family = AF_INET;
   memcpy(&a.sin_addr.s_addr, r->ip, 4);
   a.sin_port = htons(r->port);
   if (sendto(g->s[r->sock], (const char *)r->payload, r->plen, 0, (struct sockaddr *)&a,
              sizeof(a)) < 0)
      g->st.dg_up_fail++;
   else
      g->st.dg_up++;
}

void glh_on_usb(glh *g, const uint8_t *buf, uint32_t n)
{
   uint32_t len = glw_batch_check(buf, n), pos = GLW_BATCH_HDR;
   glw_rec r;
   int k;
   glh_lock(&g->mu);
   if (!len)
   {
      g->st.bad++;
      glh_unlock(&g->mu);
      return;
   }
   g->st.in_batches++;
   g->st.in_bytes += len;
   g->gone_us = 0;                           /* the PSP is (back) on the cable */
   while ((k = glw_next(buf, len, &pos, &r)) > 0)
   {
      switch (r.type)
      {
      case GLW_DGRAM: do_dgram(g, &r); break;
      case GLW_OPEN: do_open(g, &r); break;
      case GLW_CLOSE:
         if (r.sock < GLW_SOCKS)
            close_locked(g, r.sock);
         break;
      case GLW_RESOLVE: do_resolve(g, &r); break;
      case GLW_HELLO: do_hello(g, &r); break;
      case GLW_LOCALQ:
         if (g->caps & GLW_CAP_LOCALQ)       /* else skipped, as any type not known */
            do_localq(g, &r);
         break;
      case GLW_PING:
         if (r.plen >= 12)
         {
            uint8_t p[16];
            memcpy(p, r.payload, 12);
            glw_put32(p + 12, g->nonce);
            g->psp_rtt_us = glw_get32(r.payload + 8);
            g->st.pings++;
            add_locked(g, GLW_PONG, 0, NULL, 0, 0, p, 16);
         }
         break;
      case GLW_BYE:
      {
         unsigned i;
         for (i = 0; i < GLW_SOCKS; i++)
            close_locked(g, i);
         g->have_psp = 0;
         say(g, "PSP ended the session");
         break;
      }
      default:
         break;
      }
   }
   if (k < 0)
      g->st.bad++;
   flush_locked(g);                          /* answers go out at once */
   glh_unlock(&g->mu);
}

/* ---- datagrams from the network ----------------------------------------------- */
void glh_udp_poll(glh *g, unsigned timeout_ms)
{
   fd_set rd;
   struct timeval tv;
   glh_sock s[GLW_SOCKS];
   unsigned i;
   int any = 0, maxfd = 0;
   FD_ZERO(&rd);
   glh_lock(&g->mu);
   for (i = 0; i < GLW_SOCKS; i++)
   {
      s[i] = g->s[i];
      if (s[i] != GLH_BADSOCK)
      {
         FD_SET(s[i], &rd);
         if ((int)s[i] > maxfd)
            maxfd = (int)s[i];
         any = 1;
      }
   }
   glh_unlock(&g->mu);
   if (!any)
   {
      glh_sleep_ms(timeout_ms ? (timeout_ms < 20 ? timeout_ms : 20) : 0);
      return;
   }
   tv.tv_sec = (long)(timeout_ms / 1000u);
   tv.tv_usec = (long)(timeout_ms % 1000u) * 1000;
   if (select(maxfd + 1, &rd, NULL, NULL, &tv) <= 0)
      return;
   glh_lock(&g->mu);
   for (i = 0; i < GLW_SOCKS; i++)
   {
      uint8_t buf[GLW_PLEN_MAX + 64];
      if (s[i] == GLH_BADSOCK || g->s[i] != s[i] || !FD_ISSET(s[i], &rd))
         continue;
      for (;;)                                /* drain: one batch carries them all */
      {
         struct sockaddr_in a;
         socklen_t al = sizeof(a);
         int n = (int)recvfrom(s[i], (char *)buf, sizeof(buf), 0, (struct sockaddr *)&a, &al);
         uint8_t ip[4];
         if (n < 0)
            break;
         if (n > (int)GLW_PLEN_MAX)
            continue;
         memcpy(ip, &a.sin_addr.s_addr, 4);
         if (g->have_psp && !g->gone_us)
         {
            add_locked(g, GLW_DGRAM, (uint8_t)i, ip, ntohs(a.sin_port), 0, buf, (uint16_t)n);
            g->st.dg_down++;
         }
      }
   }
   flush_locked(g);
   glh_unlock(&g->mu);
}

void glh_usb_gone(glh *g)
{
   glh_lock(&g->mu);
   if (!g->gone_us)
      g->gone_us = glh_now_us() | 1u;
   g->out_len = GLW_BATCH_HDR;
   glh_unlock(&g->mu);
}

void glh_tick(glh *g)
{
   glh_lock(&g->mu);
   if (g->gone_us && glh_now_us() - g->gone_us > GLH_KEEP_US && glh_sockets(g))
   {
      unsigned i;
      for (i = 0; i < GLW_SOCKS; i++)
         close_locked(g, i);
      g->have_psp = 0;
      say(g, "PSP gone for %u s: sockets closed", (unsigned)(GLH_KEEP_US / 1000000u));
   }
   glh_unlock(&g->mu);
}
