/* usbnet_core.h -- the PSP side of USB connection mode above the kernel
 * module: UDP sockets as wire records (psp/usb/usblink_wire.h) through the
 * shared block's rings (psp/usb/usblink.h), and the helper handshake.
 *
 * Portable C: the online PRX wraps it (ol_net.c: the sceNetInet names), and
 * the host tests wrap it (tools/usblink/usbfake.c: the BSD names) against
 * the real PC helper core, so the code the PSP runs is the code the tests
 * run.  Single-threaded: every call from the thread that pumps the session.
 */
#ifndef USBNET_CORE_H
#define USBNET_CORE_H

#include <stddef.h>
#include <stdint.h>

#include "../usb/usblink.h"

#define UN_FD_BASE   0x4700         /* socket descriptors this layer hands out */
#define UN_ENOBUFS   105            /* the PSP's errno values (sceNetInetGetErrno) */
#define UN_EAGAIN    11
#define UN_EBADF     9
#define UN_EADDRINUSE 112
#define UN_ENETDOWN  50

/* the link as the session sees it */
enum
{
   UN_NO_CABLE = 0,    /* no host has configured the device */
   UN_NO_HELPER,       /* cable up, GBAdhoc Link has not answered */
   UN_UP,              /* the helper answers */
   UN_LOST,            /* it answered, then went quiet for UN_LOST_US */
   UN_FAILED,          /* the module failed to start */
   UN_BAD_VERSION      /* the helper speaks another wire version */
};
#define UN_LOST_US      3000000u
#define UN_HELLO_US      500000u
#define UN_PING_US      1000000u

typedef struct un_sock
{
   uint8_t used, flags;
   int8_t  state;                  /* 0 none, 1 opening, 2 open, -1 refused */
   uint8_t err;                    /* GLW_E_* of the last OPENED */
   uint16_t port;                  /* bound on the PC */
   gl_ring q;                      /* received datagrams: [ip4][port2][0 0] + payload */
} un_sock;

typedef struct un_hooks
{
   uint64_t (*now_us)(void);
   void (*kick)(void *u);          /* tx has records: wake the module */
   void (*idle)(void *u);          /* a blocking wait's step (sleep ~2 ms, beat) */
   int  (*cancel)(void *u);        /* nonzero = give up a blocking wait */
   void *u;
} un_hooks;

typedef struct un_core
{
   gl_link *L;
   un_hooks h;
   uint32_t nonce;                 /* this session; the helper keys its sockets by it */
   char build[24];
   int hello_ok, proto_bad;
   uint32_t helper_nonce;
   uint8_t pc_ip[4];
   char helper_ver[24];
   uint64_t next_hello_us, next_ping_us, last_rx_us;
   uint32_t ping_id, rtt_us, rtt_min_us, pongs;
   uint16_t res_id;
   int8_t res_state;               /* 0 waiting, 1 found, -1 not found */
   uint32_t res_ip;
   int err;                        /* errno of the last failed call */
   un_sock s[GLW_SOCKS];
   /* counters */
   uint32_t tx_rec, tx_full, rx_batch, rx_bad, q_drop, reopens;
} un_core;

/* Lay the block out (usblink.h) and the core over it: block_size bytes at L,
 * already zeroed or not.  The socket queues take what tx and rx leave. */
void un_init(un_core *c, gl_link *L, uint32_t block_size, const un_hooks *h,
             uint32_t nonce, const char *build);

void un_service(un_core *c);       /* drain rx, answer timers: call often */
int  un_state(un_core *c);         /* UN_* */
/* Wait until UN_UP (or a failure / timeout / cancel).  0 = up; else why[]
 * holds the player's text. */
int  un_wait_up(un_core *c, unsigned timeout_ms, char *why, unsigned why_cap);
uint32_t un_rtt_us(const un_core *c);      /* the last USB round trip, 0 = none */
uint32_t un_pc_ip(const un_core *c);       /* the PC's LAN address (network order) */

/* sockets: descriptors are UN_FD_BASE + id; -1 and c->err on failure */
int  un_socket(un_core *c);
int  un_set_broadcast(un_core *c, int fd, int on);
int  un_bind(un_core *c, int fd, uint16_t port);           /* blocks up to 2 s */
uint16_t un_port(un_core *c, int fd);
int  un_sendto(un_core *c, int fd, uint32_t ip_be, uint16_t port, const void *buf, size_t len);
int  un_recvfrom(un_core *c, int fd, uint32_t *ip_be, uint16_t *port, void *buf, size_t cap);
int  un_close(un_core *c, int fd);
int  un_is_fd(int fd);
/* the PC resolves: 0 = *ip_be set, -1 = not found / no answer */
int  un_resolve(un_core *c, const char *name, uint32_t *ip_be, unsigned timeout_ms);
void un_bye(un_core *c);           /* tell the helper the session ends */

#endif /* USBNET_CORE_H */
