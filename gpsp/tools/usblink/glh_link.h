/* glh_link.h -- GBAdhoc Link as a library: the PC end of GBAdhoc's USB
 * connection mode (docs/USB-LINK.md), for embedding in a host program (the
 * GBAdhoc-XMB desktop app) or the `gbadhoc-link` command line (glh_main.c).
 *
 *   glh_link *l = glh_link_start(&cfg);   threads of its own: the USB loop and
 *                                         the UDP loop; returns at once
 *   ... cfg.status(user, &st) every cfg.status_ms, cfg.log(user, line) ...
 *   glh_link_status_get(l, &st);          any thread, any time
 *   glh_link_stop(l);                     joins the threads, closes every
 *                                         socket and the device, frees l
 *
 * No globals: several links (one per PSP, each its own --pid) can live in one
 * process.  The callbacks run on the link's own threads and must not block;
 * a UI marshals them to its own thread (never call back into WebView from them).
 * Windows: the library does its own WSAStartup / WSACleanup. */
#ifndef GLH_LINK_H
#define GLH_LINK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GLH_LINK_VERSION "GBAdhoc Link 1.0"

typedef struct glh_link glh_link;

enum
{
   GLH_LINK_WAITING = 0,   /* no PSP in USB mode on the cable */
   GLH_LINK_NODRIVER,      /* a PSP, but no usable driver (Windows: WinUSB via Zadig) */
   GLH_LINK_CABLE,         /* device open, no online session from the PSP yet */
   GLH_LINK_LINKED         /* the PSP's session is running through this PC */
};

typedef struct glh_link_status
{
   int state;                       /* GLH_LINK_* */
   int speed;                       /* 2 full speed, 3 high speed (libusb_speed) */
   uint32_t usb_rtt_us;             /* the PSP's last measured cable round trip */
   uint32_t lan_ip;                 /* this PC's address (network order) */
   int sockets;                     /* UDP sockets open for the PSP */
   uint64_t in_bytes, out_bytes;    /* USB, PSP -> PC and PC -> PSP */
   uint64_t dg_up, dg_down;         /* datagrams sent for the PSP / received for it */
   uint64_t dg_fail, bad;           /* sends that failed; malformed transfers */
   char psp_build[24];              /* the PSP's build stamp, from its HELLO */
   char why[96];                    /* GLH_LINK_NODRIVER: for the player */
} glh_link_status;

typedef struct glh_link_cfg
{
   uint16_t vid, pid;               /* 0 = 054C:01CF */
   unsigned status_ms;              /* status callback period; 0 = 1000 */
   void (*log)(void *user, const char *line);              /* optional */
   void (*status)(void *user, const glh_link_status *st);  /* optional */
   void *user;
} glh_link_cfg;

glh_link *glh_link_start(const glh_link_cfg *cfg);   /* NULL = could not start (libusb, threads) */
void glh_link_status_get(glh_link *l, glh_link_status *out);
void glh_link_stop(glh_link *l);

#ifdef __cplusplus
}
#endif

#endif /* GLH_LINK_H */
