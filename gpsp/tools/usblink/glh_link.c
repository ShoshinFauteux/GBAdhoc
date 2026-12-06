/* glh_link.c -- see glh_link.h. */
#include "glh_link.h"
#include "glh_core.h"
#include "glh_usb.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct glh_link
{
   glh_link_cfg cfg;
   glh core;
   glh_usb usb;
   glh_thread th_usb, th_udp;
   int have_usb_th, have_udp_th;
   volatile int quit;
   volatile int state;
   char why[96];
};

static void logf_(glh_link *l, const char *fmt, ...)
{
   char b[256];
   va_list ap;
   if (!l->cfg.log)
      return;
   va_start(ap, fmt);
   vsnprintf(b, sizeof(b), fmt, ap);
   va_end(ap);
   l->cfg.log(l->cfg.user, b);
}

static void core_log(void *u, const char *line)
{
   glh_link *l = (glh_link *)u;
   if (l->cfg.log)
      l->cfg.log(l->cfg.user, line);
}

static int core_write(void *u, const uint8_t *buf, uint32_t n)
{
   return glh_usb_write(&((glh_link *)u)->usb, buf, n);
}

void glh_link_status_get(glh_link *l, glh_link_status *o)
{
   memset(o, 0, sizeof(*o));
   glh_lock(&l->core.mu);
   o->state = l->state == GLH_LINK_CABLE && l->core.have_psp && !l->core.gone_us
                 ? GLH_LINK_LINKED : l->state;
   o->speed = l->usb.speed;
   o->usb_rtt_us = l->core.psp_rtt_us;
   o->lan_ip = l->core.lan_ip;
   o->sockets = glh_sockets(&l->core);
   o->in_bytes = l->core.st.in_bytes;
   o->out_bytes = l->core.st.out_bytes;
   o->dg_up = l->core.st.dg_up;
   o->dg_down = l->core.st.dg_down;
   o->dg_fail = l->core.st.dg_up_fail;
   o->bad = l->core.st.bad;
   memcpy(o->psp_build, l->core.psp_build, sizeof(o->psp_build));
   glh_unlock(&l->core.mu);
   memcpy(o->why, l->why, sizeof(o->why));
}

static void tick(glh_link *l, uint64_t *next)
{
   uint64_t now = glh_now_us();
   if (now < *next)
      return;
   *next = now + (uint64_t)(l->cfg.status_ms ? l->cfg.status_ms : 1000u) * 1000u;
   glh_tick(&l->core);
   if (l->cfg.status)
   {
      glh_link_status st;
      glh_link_status_get(l, &st);
      l->cfg.status(l->cfg.user, &st);
   }
}

static GLH_THREAD_FN(udp_thread)
{
   glh_link *l = (glh_link *)arg;
   while (!l->quit)
      glh_udp_poll(&l->core, 50);
   return GLH_THREAD_RET;
}

static GLH_THREAD_FN(usb_thread)
{
   glh_link *l = (glh_link *)arg;
   uint64_t next = 0;
   int said = 0;
   while (!l->quit)
   {
      int rc = glh_usb_open(&l->usb);
      if (rc != GLH_USB_OK)
      {
         l->state = rc == GLH_USB_ABSENT ? GLH_LINK_WAITING : GLH_LINK_NODRIVER;
         snprintf(l->why, sizeof(l->why), "%s", rc == GLH_USB_ABSENT ? "" : l->usb.why);
         if (rc != GLH_USB_ABSENT && said != rc)
            logf_(l, "PSP found but not usable: %s", l->usb.why);
         said = rc;
         tick(l, &next);
         glh_sleep_ms(250);
         continue;
      }
      said = 0;
      l->why[0] = 0;
      l->state = GLH_LINK_CABLE;
      logf_(l, "PSP connected (%s speed)",
            l->usb.speed >= 3 ? "high" : l->usb.speed == 2 ? "full" : "low");
      while (!l->quit)
      {
         uint8_t buf[GLW_XFER_MAX];
         int n = glh_usb_read(&l->usb, buf, sizeof(buf), 100);
         if (n < 0)
            break;
         if (n > 0)
            glh_on_usb(&l->core, buf, (uint32_t)n);
         tick(l, &next);
      }
      glh_usb_gone(&l->core);
      glh_usb_close(&l->usb);
      l->state = GLH_LINK_WAITING;
      if (!l->quit)
         logf_(l, "PSP disconnected (its sockets are kept %u s)",
               (unsigned)(GLH_KEEP_US / 1000000u));
   }
   return GLH_THREAD_RET;
}

glh_link *glh_link_start(const glh_link_cfg *cfg)
{
   glh_link *l = (glh_link *)calloc(1, sizeof(*l));
   uint8_t *ip;
   if (!l)
      return NULL;
   l->cfg = *cfg;
   if (!l->cfg.vid)
      l->cfg.vid = 0x054C;
   if (!l->cfg.pid)
      l->cfg.pid = 0x01CF;
#ifdef _WIN32
   {
      WSADATA w;
      if (WSAStartup(MAKEWORD(2, 2), &w) != 0)
      {
         free(l);
         return NULL;
      }
   }
#endif
   if (glh_usb_init(&l->usb, l->cfg.vid, l->cfg.pid) != 0)
   {
      glh_link_stop(l);
      return NULL;
   }
   glh_init(&l->core, core_write, core_log, l, GLH_LINK_VERSION);
   ip = (uint8_t *)&l->core.lan_ip;
   logf_(l, "%s, PSP USB id %04X:%04X, this PC's network address %u.%u.%u.%u", GLH_LINK_VERSION,
         l->cfg.vid, l->cfg.pid, ip[0], ip[1], ip[2], ip[3]);
   l->have_udp_th = glh_thread_start(&l->th_udp, udp_thread, l) == 0;
   l->have_usb_th = l->have_udp_th && glh_thread_start(&l->th_usb, usb_thread, l) == 0;
   if (!l->have_usb_th)
   {
      glh_link_stop(l);
      return NULL;
   }
   return l;
}

void glh_link_stop(glh_link *l)
{
   if (!l)
      return;
   l->quit = 1;
   if (l->have_usb_th)
      glh_thread_join(l->th_usb);
   if (l->have_udp_th)
      glh_thread_join(l->th_udp);
   if (l->core.mu_ready)
      glh_close_all(&l->core);
   glh_usb_exit(&l->usb);
#ifdef _WIN32
   WSACleanup();
#endif
   free(l);
}
