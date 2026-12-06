/* ol_net.h -- force-included (-include, online/Makefile) into main.o and
 * mm.o: the socket seam of USB connection mode (docs/USB-LINK.md).
 *
 * Every sceNetInet call the session and matchmaking make goes to ol_net.c,
 * which passes it to the real sceNetInet on Wi-Fi and turns it into wire
 * records for gbadhoc_usb.prx in USB mode.  Renamed before pspnet_inet.h is
 * read, so the SDK's own prototypes declare the oln_* names: the signatures
 * are the SDK's.  relay_core / transport_relay / mm.c source: unchanged. */
#ifndef OL_NET_H
#define OL_NET_H

#define sceNetInetSocket      oln_socket
#define sceNetInetBind        oln_bind
#define sceNetInetSetsockopt  oln_setsockopt
#define sceNetInetSendto      oln_sendto
#define sceNetInetRecvfrom    oln_recvfrom
#define sceNetInetClose       oln_close
#define sceNetInetGetsockname oln_getsockname
#define sceNetInetGetErrno    oln_errno

#include <stdint.h>

/* USB mode (ol_net.c): only main.c calls these */
int  oln_usb(void);                 /* 1 while a USB link is up */
/* load the module, find the helper; 0 = up, else why[] */
int  oln_usb_up(const char *dir, const char *build, unsigned timeout_ms, char *why,
                unsigned why_cap);
void oln_usb_down(void);
int  oln_usb_ok(void);              /* the helper answers */
uint32_t oln_usb_rtt_us(void);
const char *oln_usb_ip(void);       /* the PC's LAN address, "a.b.c.d" */
int  oln_usb_resolve(const char *name, uint32_t *ip_be);
void oln_usb_stats(char *out, unsigned cap);

#endif
