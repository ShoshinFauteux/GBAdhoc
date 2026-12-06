/* glh_main.c -- `gbadhoc-link`, the command line over GBAdhoc Link's library
 * (glh_link.h): for testing, and for Linux and macOS.  Run it, plug the PSP
 * in, and choose Network: USB (via PC) on the PSP's Online screen; the PSP's
 * online datagrams then use this PC's network instead of its Wi-Fi.
 *
 *   gbadhoc-link [--pid 0x01CF] [--log FILE] [--quiet]
 *
 * One status line, rewritten once a second.  Ctrl+C quits. */
#include "glh_link.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#  include <windows.h>
#  define sleep_ms(n) Sleep(n)
#else
#  include <unistd.h>
#  define sleep_ms(n) usleep((n) * 1000u)
#endif

typedef struct cli
{
   FILE *log;
   int quiet;
   glh_link_status last;
   int have_last;
} cli;

static volatile sig_atomic_t g_quit;      /* the signal handler's flag: CLI only */

static void on_signal(int s)
{
   (void)s;
   g_quit = 1;
}

static void on_log(void *u, const char *line)
{
   cli *c = (cli *)u;
   if (!c->quiet)
   {
      printf("\r%-110s\r%s\n", "", line);
      fflush(stdout);
   }
   if (c->log)
   {
      fprintf(c->log, "%s\n", line);
      fflush(c->log);
   }
}

static void on_status(void *u, const glh_link_status *st)
{
   cli *c = (cli *)u;
   char line[200];
   double up = c->have_last ? (double)(st->in_bytes - c->last.in_bytes) / 1024.0 : 0;
   double down = c->have_last ? (double)(st->out_bytes - c->last.out_bytes) / 1024.0 : 0;
   switch (st->state)
   {
   case GLH_LINK_WAITING:
      snprintf(line, sizeof(line), "%s  waiting for the PSP (plug it in, Online > Network: USB (via PC))",
               GLH_LINK_VERSION);
      break;
   case GLH_LINK_NODRIVER:
      snprintf(line, sizeof(line), "%s  PSP found, not usable: %s", GLH_LINK_VERSION, st->why);
      break;
   case GLH_LINK_CABLE:
      snprintf(line, sizeof(line), "%s  PSP on the cable, waiting for its online session",
               GLH_LINK_VERSION);
      break;
   default:
      snprintf(line, sizeof(line),
               "%s  PSP linked  usb %.1f ms  up %.1f kB/s  down %.1f kB/s  sockets %d  dgrams %llu/%llu",
               GLH_LINK_VERSION, st->usb_rtt_us / 1000.0, up, down, st->sockets,
               (unsigned long long)st->dg_up, (unsigned long long)st->dg_down);
      if (c->log)
      {
         fprintf(c->log, "status usb_rtt_us=%u in_bytes=%llu out_bytes=%llu dg_up=%llu dg_down=%llu "
                 "fail=%llu bad=%llu\n", st->usb_rtt_us, (unsigned long long)st->in_bytes,
                 (unsigned long long)st->out_bytes, (unsigned long long)st->dg_up,
                 (unsigned long long)st->dg_down, (unsigned long long)st->dg_fail,
                 (unsigned long long)st->bad);
         fflush(c->log);
      }
      break;
   }
   if (!c->quiet)
   {
      printf("\r%-110s", line);
      fflush(stdout);
   }
   c->last = *st;
   c->have_last = 1;
}

int main(int argc, char **argv)
{
   glh_link_cfg cfg;
   glh_link *l;
   cli c;
   int i;
   memset(&cfg, 0, sizeof(cfg));
   memset(&c, 0, sizeof(c));
   for (i = 1; i < argc; i++)
   {
      if (!strcmp(argv[i], "--pid") && i + 1 < argc)
         cfg.pid = (uint16_t)strtoul(argv[++i], NULL, 0);
      else if (!strcmp(argv[i], "--log") && i + 1 < argc)
         c.log = fopen(argv[++i], "a");
      else if (!strcmp(argv[i], "--quiet"))
         c.quiet = 1;
      else
      {
         fprintf(stderr, "usage: gbadhoc-link [--pid 0x01CF] [--log FILE] [--quiet]\n");
         return 2;
      }
   }
   cfg.log = on_log;
   cfg.status = on_status;
   cfg.user = &c;
   cfg.status_ms = 1000;
   signal(SIGINT, on_signal);
   l = glh_link_start(&cfg);
   if (!l)
   {
      fprintf(stderr, "GBAdhoc Link could not start (libusb or threads)\n");
      return 1;
   }
   while (!g_quit)
      sleep_ms(100);
   glh_link_stop(l);
   if (!c.quiet)
      printf("\n");
   if (c.log)
      fclose(c.log);
   return 0;
}
