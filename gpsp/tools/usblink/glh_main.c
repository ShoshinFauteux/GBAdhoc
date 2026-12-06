/* glh_main.c -- GBAdhoc Link: the PC end of GBAdhoc's USB connection mode
 * (docs/USB-LINK.md).  Run it, plug the PSP in, and choose Network: USB (via
 * PC) on the PSP's Online screen.  The PSP's online datagrams then use this
 * PC's network instead of the PSP's Wi-Fi.
 *
 *   gbadhoc-link [--pid 0x01CF] [--log FILE] [--quiet]
 *
 * One status line, rewritten once a second.  Ctrl+C quits (the PSP then
 * says "GBAdhoc Link is not running on the PC"). */
#include "glh_core.h"
#include "glh_usb.h"

#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GLH_VERSION "GBAdhoc Link 1.0"
#define PSP_VID 0x054C

static glh G;
static glh_usb U;
static FILE *g_log;
static int g_quiet;
static volatile int g_quit;

static void stamp(char *b, size_t n)
{
   uint64_t t = glh_now_us() / 1000u;
   snprintf(b, n, "%6u.%03u", (unsigned)(t / 1000u), (unsigned)(t % 1000u));
}

static void note(void *u, const char *line)
{
   char ts[24];
   (void)u;
   stamp(ts, sizeof(ts));
   if (!g_quiet)
      printf("\r%-110s\r[%s] %s\n", "", ts, line);
   if (g_log)
   {
      fprintf(g_log, "[%s] %s\n", ts, line);
      fflush(g_log);
   }
}

static void notef(const char *fmt, ...)
{
   char b[256];
   va_list ap;
   va_start(ap, fmt);
   vsnprintf(b, sizeof(b), fmt, ap);
   va_end(ap);
   note(NULL, b);
}

static GLH_THREAD_FN(udp_thread)
{
   (void)arg;
   while (!g_quit)
      glh_udp_poll(&G, 50);
   return GLH_THREAD_RET;
}

static void on_signal(int s)
{
   (void)s;
   g_quit = 1;
}

/* the status line: rates over the last second */
static void status(int linked)
{
   static glh_stats last;
   static uint64_t last_us;
   uint64_t now = glh_now_us();
   double dt = last_us ? (double)(now - last_us) / 1e6 : 1.0;
   char line[200];
   if (dt <= 0)
      dt = 1;
   if (!linked)
      snprintf(line, sizeof(line), "%s  waiting for the PSP (plug it in, Online > Network: USB (via PC))",
               GLH_VERSION);
   else if (!G.have_psp)
      snprintf(line, sizeof(line), "%s  PSP on the cable, waiting for its online session",
               GLH_VERSION);
   else
      snprintf(line, sizeof(line),
               "%s  PSP linked  usb %.1f ms  up %.1f kB/s  down %.1f kB/s  sockets %d  dgrams %llu/%llu",
               GLH_VERSION, G.psp_rtt_us / 1000.0, (double)(G.st.in_bytes - last.in_bytes) / 1024.0 / dt,
               (double)(G.st.out_bytes - last.out_bytes) / 1024.0 / dt, glh_sockets(&G),
               (unsigned long long)G.st.dg_up, (unsigned long long)G.st.dg_down);
   if (!g_quiet)
   {
      printf("\r%-110s", line);
      fflush(stdout);
   }
   if (g_log && linked && G.have_psp)
   {
      char ts[24];
      stamp(ts, sizeof(ts));
      fprintf(g_log, "[%s] status usb_rtt_us=%u in_bytes=%llu out_bytes=%llu dg_up=%llu dg_down=%llu "
              "fail=%llu bad=%llu\n", ts, G.psp_rtt_us, (unsigned long long)G.st.in_bytes,
              (unsigned long long)G.st.out_bytes, (unsigned long long)G.st.dg_up,
              (unsigned long long)G.st.dg_down, (unsigned long long)G.st.dg_up_fail,
              (unsigned long long)G.st.bad);
      fflush(g_log);
   }
   last = G.st;
   last_us = now;
}

int main(int argc, char **argv)
{
   unsigned pid = 0x01CF;
   int i, said = 0;
   glh_thread th;
   uint64_t next_status = 0;
   for (i = 1; i < argc; i++)
   {
      if (!strcmp(argv[i], "--pid") && i + 1 < argc)
         pid = (unsigned)strtoul(argv[++i], NULL, 0);
      else if (!strcmp(argv[i], "--log") && i + 1 < argc)
         g_log = fopen(argv[++i], "a");
      else if (!strcmp(argv[i], "--quiet"))
         g_quiet = 1;
      else
      {
         fprintf(stderr, "usage: gbadhoc-link [--pid 0x01CF] [--log FILE] [--quiet]\n");
         return 2;
      }
   }
#ifdef _WIN32
   {
      WSADATA w;
      if (WSAStartup(MAKEWORD(2, 2), &w) != 0)
      {
         fprintf(stderr, "no network (WSAStartup)\n");
         return 1;
      }
   }
#endif
   signal(SIGINT, on_signal);
   if (glh_usb_init(&U, PSP_VID, (uint16_t)pid) != 0)
   {
      fprintf(stderr, "libusb could not start\n");
      return 1;
   }
   glh_init(&G, glh_usb_write, note, &U, GLH_VERSION);
   G.u = &U;
   {
      uint8_t *ip = (uint8_t *)&G.lan_ip;
      notef("%s, PSP USB id %04X:%04X, this PC's network address %u.%u.%u.%u", GLH_VERSION, PSP_VID,
            pid, ip[0], ip[1], ip[2], ip[3]);
   }
   if (glh_thread_start(&th, udp_thread, NULL) != 0)
   {
      fprintf(stderr, "cannot start a thread\n");
      return 1;
   }
   while (!g_quit)
   {
      int rc = glh_usb_open(&U);
      if (rc != GLH_USB_OK)
      {
         if (rc != GLH_USB_ABSENT && said != rc)
            notef("PSP found but not usable: %s", U.why);
         said = rc;
         if (glh_now_us() >= next_status)
         {
            status(0);
            glh_tick(&G);
            next_status = glh_now_us() + 1000000u;
         }
         glh_sleep_ms(500);
         continue;
      }
      said = 0;
      notef("PSP connected (%s speed)", U.speed >= 3 ? "high" : U.speed == 2 ? "full" : "low");
      while (!g_quit)
      {
         uint8_t buf[GLW_XFER_MAX];
         int n = glh_usb_read(&U, buf, sizeof(buf), 100);
         if (n < 0)
            break;
         if (n > 0)
            glh_on_usb(&G, buf, (uint32_t)n);
         if (glh_now_us() >= next_status)
         {
            status(1);
            glh_tick(&G);
            next_status = glh_now_us() + 1000000u;
         }
      }
      glh_usb_gone(&G);
      glh_usb_close(&U);
      if (!g_quit)
         notef("PSP disconnected (sockets kept %u s)", (unsigned)(GLH_KEEP_US / 1000000u));
   }
   glh_close_all(&G);
   glh_usb_exit(&U);
   if (!g_quiet)
      printf("\n");
   return 0;
}
