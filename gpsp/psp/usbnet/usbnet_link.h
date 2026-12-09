/* usbnet_link.h -- USB connection mode inside the online module's USB build
 * (gbadhoc_usbnet.prx = the online sources with -DOL_USB, plus usbnet.c and
 * usbnet_core.c; psp/usbnet/Makefile, docs/USB-LINK.md).
 *
 * WHY A BUILD OF ITS OWN.  gbadhoc_online.prx is loaded for every online
 * session, Wi-Fi ones included, into the partition Wi-Fi leaves (the server
 * browser measured a 60 KiB largest block before a join).  The EBOOT loads
 * this build instead only when the Network choice is USB (via PC), so a
 * Wi-Fi session carries none of the USB code: its module is the Wi-Fi build,
 * unchanged.
 *
 * main.c (OL_USB) calls the table below; ol_net.h points the session's and
 * matchmaking's sceNetInet calls at its socket entries, which have
 * sceNetInet's exact shapes. */
#ifndef USBNET_LINK_H
#define USBNET_LINK_H

#include <stddef.h>
#include <stdint.h>

#include <sys/types.h>
#include <sys/socket.h>

typedef struct usbnet_api
{
   /* the kernel module, the helper; 0 = up, else why[] for the player */
   int  (*up)(char *why, unsigned why_cap);
   void (*down)(void);                /* BYE, sockets closed, kernel module unloaded */
   int  (*ok)(void);                  /* the helper answers */
   const char *(*ip)(void);           /* the PC's LAN address, "a.b.c.d" */
   int  (*resolve)(const char *name, uint32_t *ip_be);   /* 0 = found */
   /* the session chip's USB part: appended to out ("... \x89 USB 1 ms"), or
    * out replaced by "Online CODE  USB lost" and nonzero returned */
   int  (*chip)(char *out, unsigned cap, const char *code);
   void (*stats_evt)(const char *at);
   /* the sockets, as sceNetInet (pspnet_inet.h) */
   int    (*socket)(int domain, int type, int protocol);
   int    (*bind)(int s, const struct sockaddr *a, socklen_t l);
   int    (*setsockopt)(int s, int level, int opt, const void *v, socklen_t l);
   size_t (*sendto)(int s, const void *b, size_t n, int f, const struct sockaddr *to, socklen_t tl);
   size_t (*recvfrom)(int s, void *b, size_t n, int f, struct sockaddr *from, socklen_t *fl);
   int    (*close)(int s);
   int    (*getsockname)(int s, struct sockaddr *a, socklen_t *l);
   int    (*geterrno)(void);
   /* the configured server, checked by the PC (usbnet_core.h un_server_pick):
    * 1 = *ip_be:*port replaced by fb_name:fb_port, 0 = unchanged */
   int    (*server_pick)(uint32_t *ip_be, uint16_t *port, const char *fb_name, uint16_t fb_port);
} usbnet_api;

extern const usbnet_api g_usbnet_api;  /* usbnet.c */
extern const usbnet_api *g_oln;        /* &g_usbnet_api while the link is up, else NULL */
/* gbadhoc_usb.prx from dir, the helper; 0 = up, else why[] */
int  oln_usb_up(const char *dir, const char *build, char *why, unsigned why_cap);
void oln_usb_down(void);

#endif /* USBNET_LINK_H */
