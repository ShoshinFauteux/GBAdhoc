/* glh_core.h -- GBAdhoc Link's core: wire records from the PSP
 * (psp/usb/usblink_wire.h) become real UDP sockets on the PC, and what the
 * sockets receive goes back to the PSP in batches.  No USB code here: the
 * caller gives a write function (libusb in glh_usb.c, a fake pipe in the
 * host tests).  Two threads may call in: one with what the USB read
 * (glh_on_usb), one waiting on the sockets (glh_udp_poll). */
#ifndef GLH_CORE_H
#define GLH_CORE_H

#include <stdint.h>

#include "glh_compat.h"
#include "../../psp/usb/usblink_wire.h"

#define GLH_KEEP_US 30000000u      /* sockets outlive a pulled cable this long */

typedef struct glh_stats
{
   uint64_t in_batches, in_bytes, out_batches, out_bytes;
   uint64_t dg_up, dg_down, dg_up_fail, bad, resolves, hellos, pings;
} glh_stats;

typedef struct glh
{
   int  (*usb_write)(void *u, const uint8_t *buf, uint32_t n);
   void (*log)(void *u, const char *line);
   void *u;
   const char *version;
   uint32_t nonce;                 /* this helper instance */
   uint16_t caps;                  /* GLW_CAP_* it answers (HELLO_ACK's port) */
   uint32_t psp_nonce;
   int have_psp;
   char psp_build[24];
   uint32_t psp_rtt_us;            /* the PSP's last measured USB round trip */
   uint32_t lan_ip;                /* network order */
   glh_sock s[GLW_SOCKS];
   uint16_t port[GLW_SOCKS];
   uint64_t gone_us;               /* the PSP went quiet (cable) at; 0 = here */
   glh_mutex mu;
   int mu_ready;                   /* glh_init ran */
   uint8_t out[GLW_XFER_MAX];
   uint32_t out_len;
   uint16_t seq;
   glh_stats st;
} glh;

void glh_init(glh *g, int (*usb_write)(void *, const uint8_t *, uint32_t),
              void (*log)(void *, const char *), void *u, const char *version);
void glh_on_usb(glh *g, const uint8_t *buf, uint32_t n);
/* wait up to timeout_ms for datagrams on the PSP's sockets; forward them */
void glh_udp_poll(glh *g, unsigned timeout_ms);
void glh_usb_gone(glh *g);         /* the device went away (unplug, sleep) */
void glh_tick(glh *g);             /* once a second: sockets of a PSP gone too long */
int  glh_sockets(glh *g);          /* how many are open */
void glh_close_all(glh *g);
uint32_t glh_lan_ip(void);         /* the PC's address on its default route */
/* GLW_LOCAL_*: is ip (network order) this PC, and can a socket receive on
 * ip:port?  Read-only on Windows (the UDP table); a bind probe elsewhere. */
int  glh_local_check(uint32_t ip_be, uint16_t port);

#endif /* GLH_CORE_H */
