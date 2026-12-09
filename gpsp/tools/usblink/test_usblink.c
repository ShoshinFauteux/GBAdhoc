/* test_usblink.c -- USB connection mode's host tests (docs/USB-LINK.md):
 *   wire    records and batches round-trip; the PAD rule; malformed input
 *   ring    the SPSC ring against a model, 200k random steps
 *   batch   the module's two jobs (tx -> transfer, transfer -> rx)
 *   sockets two PSP sockets through the fake cable and the real helper core
 *           to two local UDP echo sockets: demux, ports, broadcast flag,
 *           a lookup of "localhost", a helper restart (sockets re-opened)
 *   server  the server check (GLW_LOCALQ, un_server_pick): the PC's answers;
 *           "this PC, nothing listening" moves the relay and the room list
 *           (relay port + MM_PORT_OFFSET) together to the fallback, a local
 *           stub here, and the join reuses that answer; a held port or
 *           another host keeps the setting; a helper without the check is
 *           never asked (no delay); records a peer does not know are skipped
 *           both ways
 * Exit 0 = all PASS.  The relay session over the cable is run_e2e.sh. */
#define _DEFAULT_SOURCE
#include "usbfake.h"
#include "../../psp/online/mm_wire.h"           /* MM_PORT_OFFSET */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d ", __FILE__, __LINE__); \
   printf(__VA_ARGS__); printf("\n"); g_fail++; } } while (0)

static uint32_t rnd_state = 12345;
static uint32_t rnd(void)
{
   rnd_state ^= rnd_state << 13;
   rnd_state ^= rnd_state >> 17;
   rnd_state ^= rnd_state << 5;
   return rnd_state;
}

/* ---- wire ------------------------------------------------------------------- */
static void test_wire(void)
{
   uint8_t b[GLW_XFER_MAX], pay[GLW_PLEN_MAX];
   uint32_t len, pos, i, k, plen[64], nrec;
   glw_rec r;
   int iter, bad = 0, pads = 0;
   for (iter = 0; iter < 20000; iter++)
   {
      len = GLW_BATCH_HDR;
      nrec = 0;
      for (;;)
      {
         uint32_t p = rnd() % 5 == 0 ? rnd() % (GLW_PLEN_MAX + 1) : rnd() % 80;
         if (len + glw_rec_size(p) > GLW_FILL_MAX || nrec == 64)
            break;
         for (i = 0; i < p; i++)
            pay[i] = (uint8_t)(i * 7 + nrec);
         len += glw_rec_write(b + len, GLW_DGRAM, (uint8_t)(nrec & 3), (const uint8_t *)"\x7f\0\0\1",
                              (uint16_t)(1000 + nrec), (uint16_t)nrec, pay, (uint16_t)p);
         plen[nrec++] = p;
      }
      glw_batch_begin(b, (uint16_t)iter);
      k = glw_batch_end(b, len);
      if ((k & 63u) == 0 || k > GLW_XFER_MAX)
         bad++;
      if (k != len)
         pads++;
      CHECK(glw_batch_check(b, k) == k, "batch_check %u", k);
      pos = GLW_BATCH_HDR;
      for (i = 0; i < nrec; i++)
      {
         if (glw_next(b, k, &pos, &r) != 1 || r.type != GLW_DGRAM || r.plen != plen[i] ||
             r.port != 1000 + i || r.aux != i || r.sock != (i & 3) || memcmp(r.ip, "\x7f\0\0\1", 4))
         {
            bad++;
            break;
         }
         for (len = 0; len < r.plen; len++)
            if (r.payload[len] != (uint8_t)(len * 7 + i))
            {
               bad++;
               break;
            }
      }
      if (k != pos)                              /* the PAD record is last */
      {
         if (glw_next(b, k, &pos, &r) != 1 || r.type != GLW_PAD)
            bad++;
      }
      if (glw_next(b, k, &pos, &r) != 0)
         bad++;
   }
   CHECK(bad == 0, "wire: %d bad batches", bad);
   CHECK(pads > 0, "wire: the PAD rule never fired");
   /* malformed input never reads out of bounds (ASan watches) and is refused */
   for (iter = 0; iter < 50000; iter++)
   {
      uint32_t n = rnd() % (GLW_XFER_MAX + 8), m;
      uint8_t *g = malloc(n ? n : 1);
      for (i = 0; i < n; i++)
         g[i] = (uint8_t)rnd();
      if (n >= 8 && rnd() % 2)
      {
         glw_put32(g, GLW_MAGIC);
         glw_put16(g + 4, (uint16_t)(n & ~3u));
      }
      m = glw_batch_check(g, n);
      pos = GLW_BATCH_HDR;
      while (m && glw_next(g, m, &pos, &r) == 1)
         CHECK(r.payload + r.plen <= g + m, "record past the batch");
      free(g);
   }
   printf("%s wire\n", g_fail ? "FAIL" : "PASS");
}

/* ---- ring ------------------------------------------------------------------- */
static void test_ring(void)
{
   static union { gl_link L; uint8_t b[16384]; } blk;
   uint8_t data[700], *p;
   /* the model: a FIFO of (len, first byte) */
   static uint32_t mlen[100000];
   static uint8_t mfirst[100000];
   uint32_t mh = 0, mt = 0, i, step, puts = 0, fulls = 0;
   int f0 = g_fail;
   gl_link_layout(&blk.L, sizeof(blk.b), 1024, 4096 + 1020);
   for (step = 0; step < 200000; step++)
   {
      if (rnd() % 2)
      {
         uint32_t n = rnd() % (rnd() % 8 == 0 ? 600 : 40), a = n ? rnd() % (n + 1) : 0;
         memset(data, (int)(step & 0xFF), n);
         if (gl_ring_put2(&blk.L.rx, &blk.L, data, a, data + a, n - a) == 0)
         {
            mlen[mh % 100000] = n;
            mfirst[mh % 100000] = (uint8_t)step;
            mh++;
            puts++;
         }
         else
            fulls++;
      }
      else
      {
         int32_t n = gl_ring_peek(&blk.L.rx, &blk.L, &p);
         if (mh == mt)
            CHECK(n < 0, "ring: item in an empty ring");
         else
         {
            CHECK(n == (int32_t)mlen[mt % 100000], "ring: len %d vs %u", n, mlen[mt % 100000]);
            for (i = 0; n > 0 && i < (uint32_t)n; i++)
               if (p[i] != mfirst[mt % 100000])
               {
                  CHECK(0, "ring: byte");
                  break;
               }
            if (n >= 0)
               gl_ring_pop(&blk.L.rx, (uint32_t)n);
            mt++;
         }
      }
      if (g_fail > f0 + 3)
         break;
   }
   CHECK(fulls > 100 && puts > 50000, "ring: not exercised (puts %u fulls %u)", puts, fulls);
   printf("%s ring puts=%u fulls=%u\n", g_fail > f0 ? "FAIL" : "PASS", puts, fulls);
}

/* ---- the module's jobs ------------------------------------------------------ */
static void test_batch(void)
{
   static union { gl_link L; uint8_t b[32768]; } blk;
   uint8_t rec[GLW_REC_HDR + GLW_PLEN_MAX], out[GLW_XFER_MAX], pay[GLW_PLEN_MAX];
   uint32_t sent = 0, got = 0, n, xfers = 0, maxlen = 0;
   int f0 = g_fail;
   int round;
   gl_link_layout(&blk.L, sizeof(blk.b), 8192, 16384);
   for (round = 0; round < 2000; round++)
   {
      int k = (int)(rnd() % 12);
      while (k-- > 0)
      {
         uint16_t p = (uint16_t)(rnd() % 3 == 0 ? 584 : rnd() % 90);
         uint32_t sz = glw_rec_write(rec, GLW_DGRAM, 1, NULL, 9, (uint16_t)sent, pay, p);
         (void)sz;
         if (gl_ring_put2(&blk.L.tx, &blk.L, rec, GLW_REC_HDR, pay, p) != 0)
            break;
         sent++;
      }
      while ((n = gl_batch_from_tx(&blk.L, &blk.L, out, (uint16_t)xfers)) != 0)
      {
         uint32_t pos = GLW_BATCH_HDR;
         glw_rec r;
         xfers++;
         CHECK((n & 63u) != 0 && n <= GLW_XFER_MAX, "transfer length %u", n);
         if (n > maxlen)
            maxlen = n;
         CHECK(glw_batch_check(out, n) == n, "batch from tx");
         while (glw_next(out, n, &pos, &r) == 1)
            if (r.type == GLW_DGRAM)
            {
               CHECK(r.aux == (uint16_t)got, "order: %u vs %u", r.aux, got);
               got++;
            }
         CHECK(gl_rx_store(&blk.L, &blk.L, out, n, 7) == 0, "rx store");
         {
            uint8_t *p;
            int32_t m = gl_ring_peek(&blk.L.rx, &blk.L, &p);
            CHECK(m == (int32_t)(n + 4) && glw_get32(p) == 7 && !memcmp(p + 4, out, n), "rx item");
            gl_ring_pop(&blk.L.rx, (uint32_t)m);
         }
      }
   }
   CHECK(got == sent && sent > 5000, "batch: sent %u got %u", sent, got);
   printf("%s batch records=%u transfers=%u largest=%u\n", g_fail > f0 ? "FAIL" : "PASS", sent,
          xfers, maxlen);
}

/* ---- sockets through the fake cable and the real helper -------------------------- */
static glh_sock echo_open(uint16_t *port)
{
   struct sockaddr_in a;
   socklen_t al = sizeof(a);
   glh_sock s = socket(AF_INET, SOCK_DGRAM, 0);
   memset(&a, 0, sizeof(a));
   a.sin_family = AF_INET;
   a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
   bind(s, (struct sockaddr *)&a, sizeof(a));
   getsockname(s, (struct sockaddr *)&a, &al);
   *port = ntohs(a.sin_port);
   glh_set_nonblock(s);
   return s;
}

/* answer every datagram with "<tag>" + the datagram */
static void echo_serve(glh_sock s, char tag)
{
   uint8_t b[1600];
   struct sockaddr_in a;
   socklen_t al = sizeof(a);
   int n;
   while ((n = (int)recvfrom(s, b + 1, sizeof(b) - 1, 0, (struct sockaddr *)&a, &al)) > 0)
   {
      b[0] = (uint8_t)tag;
      sendto(s, b, (size_t)n + 1, 0, (struct sockaddr *)&a, al);
      al = sizeof(a);
   }
}

static void test_sockets(void)
{
   un_core *c = usbfake_core();
   uint16_t pa, pb;
   glh_sock ea = echo_open(&pa), eb = echo_open(&pb);
   int fa, fb, i, got_a = 0, got_b = 0, wrong = 0, f0 = g_fail;
   uint32_t lo = htonl(INADDR_LOOPBACK), ip;
   uint8_t buf[1600];
   uint64_t t0;
   char st[400];
   CHECK(usbfake_up(3000) == 0, "link up");
   fa = un_socket(c);
   fb = un_socket(c);
   CHECK(un_set_broadcast(c, fa, 1) == 0, "broadcast flag");
   CHECK(un_bind(c, fa, 0) == 0 && un_port(c, fa) != 0, "bind a");
   CHECK(un_bind(c, fb, 0) == 0 && un_port(c, fb) != 0, "bind b");
   {
      /* a port the PC already uses is refused with EADDRINUSE */
      int fc = un_socket(c);
      CHECK(un_bind(c, fc, pa) != 0 && c->err == UN_EADDRINUSE, "bind in use: err %d", c->err);
      un_close(c, fc);
   }
   /* ten datagrams per socket per "frame", drained every frame: a busy
    * session is ~2 per frame */
   t0 = glh_now_us();
   i = 0;
   while ((got_a < 300 || got_b < 300) && glh_now_us() - t0 < 3000000u)
   {
      uint16_t port;
      int n, k;
      for (k = 0; k < 10 && i < 300; k++, i++)
      {
         uint8_t m[64];
         memset(m, i & 0xFF, sizeof(m));
         CHECK(un_sendto(c, fa, lo, pa, m, 20 + (size_t)(i % 40)) > 0, "send a");
         CHECK(un_sendto(c, fb, lo, pb, m, 1 + (size_t)(i % 7)) > 0, "send b");
      }
      usbfake_pump();
      echo_serve(ea, 'A');
      echo_serve(eb, 'B');
      usbfake_pump();
      while ((n = un_recvfrom(c, fa, &ip, &port, buf, sizeof(buf))) > 0)
      {
         got_a++;
         wrong += buf[0] != 'A' || port != pa || ip != lo;
      }
      while ((n = un_recvfrom(c, fb, &ip, &port, buf, sizeof(buf))) > 0)
      {
         got_b++;
         wrong += buf[0] != 'B' || port != pb || ip != lo;
      }
   }
   CHECK(got_a == 300 && got_b == 300 && !wrong, "echo a=%d b=%d wrong=%d", got_a, got_b, wrong);
   CHECK(un_resolve(c, "localhost", &ip, 3000) == 0 && ip == lo, "resolve localhost");
   CHECK(un_resolve(c, "no-such-host.invalid", &ip, 5000) != 0, "resolve .invalid");
   /* the PING/PONG round trip was measured */
   t0 = glh_now_us();
   while (!c->pongs && glh_now_us() - t0 < 2500000u)
   {
      usbfake_pump();
      un_service(c);
   }
   CHECK(c->pongs > 0, "no PONG");
   /* a new helper instance: the PSP side opens its sockets again */
   {
      uint32_t r0 = c->reopens;
      glh *g = usbfake_helper();
      glh_close_all(g);
      g->nonce ^= 0x5A5A5A5Au;
      g->have_psp = 0;
      t0 = glh_now_us();
      while (c->reopens == r0 && glh_now_us() - t0 < 4000000u)
      {
         usbfake_pump();
         un_service(c);
      }
      for (i = 0; i < 20; i++)
         usbfake_pump();
      CHECK(c->reopens > r0 && glh_sockets(g) == 2, "helper restart: reopens %u sockets %d",
            c->reopens - r0, glh_sockets(g));
   }
   /* unplugged: the state says so within UN_LOST_US */
   g_usbfake.unplugged = 1;
   usbfake_pump();
   CHECK(un_state(c) == UN_NO_CABLE, "unplugged state %d", un_state(c));
   g_usbfake.unplugged = 0;
   usbfake_pump();
   un_close(c, fa);
   un_close(c, fb);
   for (i = 0; i < 5; i++)
      usbfake_pump();
   CHECK(glh_sockets(usbfake_helper()) == 0, "close: helper sockets %d",
         glh_sockets(usbfake_helper()));
   usbfake_stats(st, sizeof(st));
   printf("%s sockets rtt_us=%u (%s)\n", g_fail > f0 ? "FAIL" : "PASS", c->rtt_us, st);
   glh_closesock(ea);
   glh_closesock(eb);
}

/* ---- the server check ---------------------------------------------------------- */
static glh_sock udp_on(uint32_t ip_be, uint16_t port)
{
   struct sockaddr_in a;
   glh_sock s = socket(AF_INET, SOCK_DGRAM, 0);
   memset(&a, 0, sizeof(a));
   a.sin_family = AF_INET;
   a.sin_addr.s_addr = ip_be;
   a.sin_port = htons(port);
   if (s != GLH_BADSOCK && bind(s, (struct sockaddr *)&a, sizeof(a)) != 0)
   {
      glh_closesock(s);
      return GLH_BADSOCK;
   }
   if (s != GLH_BADSOCK)
      glh_set_nonblock(s);
   return s;
}

static uint16_t port_of(glh_sock s)
{
   struct sockaddr_in a;
   socklen_t al = sizeof(a);
   getsockname(s, (struct sockaddr *)&a, &al);
   return ntohs(a.sin_port);
}

/* a loopback port nothing holds right now */
static uint16_t free_port(void)
{
   glh_sock s = udp_on(htonl(INADDR_LOOPBACK), 0);
   uint16_t p = port_of(s);
   glh_closesock(s);
   return p;
}

/* one datagram waiting on s? */
static int got_one(glh_sock s)
{
   uint8_t b[64];
   uint64_t t0 = glh_now_us();
   while (glh_now_us() - t0 < 1000000u)
   {
      usbfake_pump();
      if (recvfrom(s, (char *)b, sizeof(b), 0, NULL, NULL) > 0)
         return 1;
   }
   return 0;
}

/* a new helper instance with these caps: the PSP's next HELLO reads them */
static void helper_restart(uint16_t caps)
{
   un_core *c = usbfake_core();
   glh *g = usbfake_helper();
   uint64_t t0 = glh_now_us();
   g->caps = caps;
   g->nonce ^= 0x5A5A5A5Au;
   g->have_psp = 0;
   while ((c->helper_caps != caps || un_state(c) != UN_UP) && glh_now_us() - t0 < 4000000u)
   {
      usbfake_pump();
      un_service(c);
   }
   CHECK(c->helper_caps == caps && un_state(c) == UN_UP, "helper restart: caps %u state %d",
         c->helper_caps, un_state(c));
}

/* records of types the receiver does not know, then one it does */
static uint32_t odd_batch(uint8_t *b, uint8_t known, uint8_t sock, const uint8_t ip[4],
                          uint16_t port, const char *pay)
{
   static const uint8_t odd[] = { GLW_TYPES, GLW_TYPES + 7, 200, 255 };
   uint32_t len = GLW_BATCH_HDR, i;
   for (i = 0; i < sizeof(odd); i++)
      len += glw_rec_write(b + len, odd[i], (uint8_t)i, ip, port, 7, "junk", 4);
   len += glw_rec_write(b + len, known, sock, ip, port, 0, pay, (uint16_t)strlen(pay));
   glw_batch_begin(b, 0x7777);
   return glw_batch_end(b, len);
}

static void test_server(void)
{
   un_core *c = usbfake_core();
   const uint32_t lo = htonl(INADDR_LOOPBACK);
   uint32_t ip, test_net;                 /* 192.0.2.1: RFC 5737, never this PC */
   uint16_t port, def_port = 0, stale_port, held_port;
   glh_sock def_relay = GLH_BADSOCK, def_gw = GLH_BADSOCK, held, wild;
   uint32_t sent0;
   uint64_t t0, dt;
   int f0 = g_fail, i, fd;
   uint8_t b[GLW_XFER_MAX];
   CHECK(usbfake_up(3000) == 0, "link up");
   CHECK(c->helper_caps & GLW_CAP_LOCALQ, "the helper offers the check: caps %u", c->helper_caps);
   test_net = inet_addr("192.0.2.1");
   /* "the default server": a local relay stub and its gateway at port + MM_PORT_OFFSET */
   for (i = 0; i < 50 && def_gw == GLH_BADSOCK; i++)
   {
      if (def_relay != GLH_BADSOCK)
         glh_closesock(def_relay);
      def_relay = udp_on(lo, 0);
      def_port = port_of(def_relay);
      def_gw = udp_on(lo, (uint16_t)(def_port + MM_PORT_OFFSET));
   }
   CHECK(def_gw != GLH_BADSOCK, "stub gateway port");
   held = udp_on(lo, 0);
   held_port = port_of(held);
   wild = udp_on(htonl(INADDR_ANY), 0);
   stale_port = free_port();

   /* the PC's answers, direct and over the cable */
   CHECK(glh_local_check(test_net, 40000) == GLW_LOCAL_NOT, "192.0.2.1: not this PC");
   CHECK(glh_local_check(0xFFFFFFFFu, 40000) == GLW_LOCAL_NOT, "broadcast: not this PC");
   CHECK(glh_local_check(lo, stale_port) == GLW_LOCAL_FREE, "free port: %d",
         glh_local_check(lo, stale_port));
   CHECK(glh_local_check(lo, held_port) == GLW_LOCAL_BUSY, "held port");
   CHECK(glh_local_check(lo, port_of(wild)) == GLW_LOCAL_BUSY, "port held on 0.0.0.0");
   CHECK(un_localq(c, test_net, 40000, 2000) == GLW_LOCAL_NOT, "cable: not this PC");
   CHECK(un_localq(c, lo, held_port, 2000) == GLW_LOCAL_BUSY, "cable: busy");
   CHECK(un_localq(c, lo, stale_port, 2000) == GLW_LOCAL_FREE, "cable: free");

   /* "this PC, nothing listening": the room list and the relay both go to the
    * fallback, and the join (a second pick of the same setting) asks nothing */
   ip = lo;
   port = stale_port;
   sent0 = c->lq_sent;
   CHECK(un_server_pick(c, &ip, &port, "localhost", def_port, 2000, 3000) == 1 &&
         ip == lo && port == def_port && c->pk_ans == GLW_LOCAL_FREE, "free: fallback %u", port);
   fd = un_socket(c);
   CHECK(un_bind(c, fd, 0) == 0, "bind");
   un_sendto(c, fd, ip, (uint16_t)(port + MM_PORT_OFFSET), "list", 4);
   CHECK(got_one(def_gw), "the room list request reached the fallback's gateway");
   un_sendto(c, fd, ip, port, "join", 4);
   CHECK(got_one(def_relay), "the session reached the fallback's relay");
   ip = lo;
   port = stale_port;
   CHECK(un_server_pick(c, &ip, &port, "localhost", def_port, 2000, 3000) == 1 &&
         port == def_port && c->lq_sent == sent0 + 1, "join: the same server, asked once");
   un_close(c, fd);

   /* a held port, another host: the setting stays */
   ip = lo;
   port = held_port;
   CHECK(un_server_pick(c, &ip, &port, "localhost", def_port, 2000, 3000) == 0 && ip == lo &&
         port == held_port && c->pk_ans == GLW_LOCAL_BUSY, "busy: kept");
   ip = test_net;
   port = 40000;
   CHECK(un_server_pick(c, &ip, &port, "localhost", def_port, 2000, 3000) == 0 &&
         ip == test_net && port == 40000 && c->pk_ans == GLW_LOCAL_NOT, "not this PC: kept");

   /* a helper without the check (XMB 1.0.3's): caps 0, never asked, no wait */
   helper_restart(0);
   ip = lo;
   port = stale_port;
   c->pk_done = 0;
   sent0 = c->lq_sent;
   t0 = glh_now_us();
   CHECK(un_server_pick(c, &ip, &port, "localhost", def_port, 2000, 3000) == 0 && ip == lo &&
         port == stale_port, "old helper: kept");
   dt = glh_now_us() - t0;
   CHECK(c->lq_sent == sent0 && dt < 20000u, "old helper: asked %u, %llu us",
         c->lq_sent - sent0, (unsigned long long)dt);
   /* ... and a LOCALQ sent to it anyway is skipped as any unknown type: no
    * answer, and the records after it are served */
   {
      glh *g = usbfake_helper();
      uint64_t out0 = g->st.out_batches;
      uint32_t n = odd_batch(b, GLW_LOCALQ, 0, (const uint8_t *)"\x7f\0\0\1", stale_port, "");
      glh_on_usb(g, b, n);
      CHECK(g->st.out_batches == out0, "a helper without the check answered");
      CHECK(un_resolve(c, "localhost", &ip, 3000) == 0 && ip == lo, "old helper: still serves");
   }
   helper_restart(GLW_CAP_LOCALQ);

   /* the PSP side skips PC->PSP records it does not know (an older PSP has
    * no GLW_LOCALA case either; a new type reaches it as one of these) */
   {
      uint8_t pip[4];
      uint32_t n, r0 = c->rx_bad, got = 0;
      uint16_t pport;
      char rb[16];
      fd = un_socket(c);
      CHECK(un_bind(c, fd, 0) == 0, "bind");
      memcpy(pip, &lo, 4);
      n = odd_batch(b, GLW_DGRAM, (uint8_t)(fd - UN_FD_BASE), pip, 4242, "after");
      CHECK(gl_rx_store(c->L, c->L, b, n, 1) == 0, "rx store");
      {
         /* an answer nobody asked for is not taken either */
         uint32_t m = GLW_BATCH_HDR;
         m += glw_rec_write(b + m, GLW_LOCALA, 0, pip, GLW_LOCAL_FREE, (uint16_t)(c->lq_id + 9),
                            NULL, 0);
         glw_batch_begin(b, 0x7778);
         m = glw_batch_end(b, m);
         gl_rx_store(c->L, c->L, b, m, 1);
      }
      un_service(c);
      while (un_recvfrom(c, fd, &ip, &pport, rb, sizeof(rb)) == 5)
         got += !memcmp(rb, "after", 5) && pport == 4242;
      CHECK(got == 1 && c->rx_bad == r0 && un_state(c) == UN_UP,
            "PSP: unknown records: got %u bad %u state %d", got, c->rx_bad - r0, un_state(c));
      un_close(c, fd);
   }
   for (i = 0; i < 5; i++)
      usbfake_pump();
   glh_closesock(def_relay);
   glh_closesock(def_gw);
   glh_closesock(held);
   glh_closesock(wild);
   printf("%s server check\n", g_fail > f0 ? "FAIL" : "PASS");
}

/* A link nobody pumped for longer than UN_LOST_US: Open rooms' list, then the
 * game's boot (nothing calls the online module while a game loads), then the
 * session's first socket (main.c ol_up: the server answer cached, so bind is
 * the first call that reaches this core).  The helper never went away. */
static void test_idle(void)
{
   un_core *c = usbfake_core();
   glh *g = usbfake_helper();
   uint32_t ip = 0;
   uint64_t in0;
   int f0 = g_fail, fd, rc;
   struct timespec ts = { 3, 600000000 };     /* UN_LOST_US + 0.6 s, unpumped */
   CHECK(usbfake_up(3000) == 0, "link up");
   fd = un_socket(c);
   nanosleep(&ts, NULL);
   in0 = g->st.in_batches;
   rc = un_bind(c, fd, 0);
   CHECK(rc == 0, "bind after an idle link: rc %d err %d state %d", rc, c->err, un_state(c));
   CHECK(g->st.in_batches > in0, "the OPEN never left the PSP");
   un_close(c, fd);
   nanosleep(&ts, NULL);
   CHECK(un_resolve(c, "localhost", &ip, 3000) == 0, "resolve after an idle link");
   nanosleep(&ts, NULL);
   CHECK(un_localq(c, htonl(INADDR_LOOPBACK), free_port(), 2000) != GLW_LOCAL_UNKNOWN,
         "server check after an idle link");
   printf("%s idle link\n", g_fail > f0 ? "FAIL" : "PASS");
}

int main(void)
{
   test_wire();
   test_ring();
   test_batch();
   test_sockets();
   test_server();
   test_idle();
   printf("%s usblink (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
   return g_fail ? 1 : 0;
}
