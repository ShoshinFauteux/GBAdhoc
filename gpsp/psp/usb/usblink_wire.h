/* usblink_wire.h -- the bytes on the USB cable between the PSP and GBAdhoc
 * Link, the PC helper (USB connection mode; docs/USB-LINK.md).
 *
 * Shared, header only, by gbadhoc_usb.prx (kernel: batch header only), the
 * online PRX's socket shim (psp/online/usbnet_core.c), the PC helper
 * (tools/usblink/) and the host tests.  Plain C99, no PSP headers.
 *
 * A BATCH is one USB bulk transfer of at most GLW_XFER_MAX bytes:
 *    0  u32 magic GLW_MAGIC        4  u16 len (header included)
 *    6  u16 seq (per direction)    8  records ...
 * A RECORD is 4-byte aligned:
 *    0  u8 type   1  u8 sock   2  u16 plen (payload bytes after the header)
 *    4  u8 ip[4]  (network order)  8  u16 port  10  u16 aux   12  payload
 * Integers are little-endian (both ends are).  A batch whose length is a
 * multiple of 64 gets a PAD record, so every transfer ends with a short
 * packet at full (64) and high (512) speed: no zero-length packets.
 */
#ifndef USBLINK_WIRE_H
#define USBLINK_WIRE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define GLW_MAGIC      0x31424C47u   /* "GLB1" */
/* HELLO's aux.  Each end refuses another value, so it changes only for a
 * change an old peer cannot ignore.  A new record type needs no change: both
 * ends skip types they do not know, and HELLO_ACK's port says which of the
 * optional ones the helper answers (GLW_CAP_*). */
#define GLW_PROTO      1u
#define GLW_XFER_MAX   2048u         /* one transfer; both ends read this much */
#define GLW_BATCH_HDR  8u
#define GLW_REC_HDR    12u
#define GLW_PLEN_MAX   1472u         /* one UDP payload on a 1500-byte MTU */
#define GLW_SOCKS      4u            /* socket ids 0..3 */
#define GLW_NAME_MAX   63u           /* RESOLVE's host name */
/* the content a sender may fill: the rest is for the PAD record */
#define GLW_FILL_MAX   (GLW_XFER_MAX - GLW_REC_HDR)

enum
{
   GLW_PAD = 0,        /* ignored; plen bytes of zeros follow */
   GLW_DGRAM = 1,      /* PSP->PC: send to ip:port from sock; PC->PSP: from ip:port on sock */
   GLW_OPEN = 2,       /* PSP->PC: a UDP socket `sock`, bound to `port` (0 any); aux GLW_OPEN_* */
   GLW_OPENED = 3,     /* PC->PSP: port = bound port, ip = the PC's LAN address, aux = GLW_E_* */
   GLW_CLOSE = 4,      /* PSP->PC */
   GLW_RESOLVE = 5,    /* PSP->PC: aux = request id, payload = host name */
   GLW_RESOLVED = 6,   /* PC->PSP: aux = request id, ip = the address (0 = not found), port = GLW_E_* */
   GLW_HELLO = 7,      /* PSP->PC: aux = GLW_PROTO, payload = u32 session nonce + build text */
   GLW_HELLO_ACK = 8,  /* PC->PSP: aux = GLW_PROTO, ip = LAN address, port = GLW_CAP_* (0 from a
                          helper without them), payload = u32 helper nonce + version text */
   GLW_PING = 9,       /* PSP->PC: payload = u32 id, u32 PSP time (us), u32 last rtt (us) */
   GLW_PONG = 10,      /* PC->PSP: PING's payload echoed, + u32 helper nonce */
   GLW_BYE = 11,       /* either way: the session ends; close everything */
   GLW_CTRL = 12,      /* RESERVED: control traffic beside the datagrams (a later PC could
                          ask the PSP to "join room X"); aux = a command id, payload its
                          data.  Not sent today; both ends ignore it */
   GLW_LOCALQ = 13,    /* PSP->PC, only to a helper with GLW_CAP_LOCALQ: is ip this PC, and
                          does something receive on ip:port?  aux = query id */
   GLW_LOCALA = 14,    /* PC->PSP: aux = query id, ip = the address asked, port = GLW_LOCAL_* */
   GLW_TYPES
};

#define GLW_OPEN_BROADCAST 1u
#define GLW_CAP_LOCALQ     1u    /* HELLO_ACK's port: the helper answers GLW_LOCALQ */

enum                   /* LOCALA's answer */
{
   GLW_LOCAL_UNKNOWN = 0,   /* the PC cannot tell */
   GLW_LOCAL_NOT = 1,       /* ip is not this PC */
   GLW_LOCAL_BUSY = 2,      /* this PC, and a socket can receive on ip:port */
   GLW_LOCAL_FREE = 3       /* this PC, and nothing receives on ip:port */
};

enum                   /* OPENED / RESOLVED error codes */
{
   GLW_E_OK = 0,
   GLW_E_INUSE = 1,    /* the port is taken on the PC */
   GLW_E_SOCKET = 2,   /* the PC could not make a socket */
   GLW_E_NOTFOUND = 3, /* name not found */
   GLW_E_PROTO = 4     /* HELLO_ACK: a different wire version */
};

typedef struct glw_rec
{
   uint8_t type, sock;
   uint16_t plen;
   uint8_t ip[4];
   uint16_t port, aux;
   const uint8_t *payload;
} glw_rec;

static inline uint32_t glw_align4(uint32_t n) { return (n + 3u) & ~3u; }

static inline void glw_put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void glw_put32(uint8_t *p, uint32_t v)
{
   p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static inline uint16_t glw_get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t glw_get32(const uint8_t *p)
{
   return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* The size of a record with plen payload bytes, padding included. */
static inline uint32_t glw_rec_size(uint32_t plen) { return GLW_REC_HDR + glw_align4(plen); }

/* Write one record at out (room for glw_rec_size(plen) bytes); ip may be NULL. */
static inline uint32_t glw_rec_write(uint8_t *out, uint8_t type, uint8_t sock, const uint8_t ip[4],
                                     uint16_t port, uint16_t aux, const void *payload, uint16_t plen)
{
   uint32_t sz = glw_rec_size(plen);
   out[0] = type;
   out[1] = sock;
   glw_put16(out + 2, plen);
   if (ip)
      memcpy(out + 4, ip, 4);
   else
      memset(out + 4, 0, 4);
   glw_put16(out + 8, port);
   glw_put16(out + 10, aux);
   if (plen)
      memcpy(out + GLW_REC_HDR, payload, plen);
   if (sz > GLW_REC_HDR + plen)
      memset(out + GLW_REC_HDR + plen, 0, sz - GLW_REC_HDR - plen);
   return sz;
}

/* Start a batch in out (GLW_XFER_MAX bytes); records go at out + GLW_BATCH_HDR. */
static inline void glw_batch_begin(uint8_t *out, uint16_t seq)
{
   glw_put32(out, GLW_MAGIC);
   glw_put16(out + 4, 0);
   glw_put16(out + 6, seq);
}

/* Close a batch of `len` bytes (header + records): the PAD rule, then the
 * length.  len <= GLW_FILL_MAX.  Returns the length to transfer. */
static inline uint32_t glw_batch_end(uint8_t *out, uint32_t len)
{
   if ((len & 63u) == 0)
      len += glw_rec_write(out + len, GLW_PAD, 0, NULL, 0, 0, NULL, 0);
   glw_put16(out + 4, (uint16_t)len);
   return len;
}

/* Check a received batch; returns its length (<= n) or 0 if it is not one. */
static inline uint32_t glw_batch_check(const uint8_t *b, uint32_t n)
{
   uint32_t len;
   if (n < GLW_BATCH_HDR || n > GLW_XFER_MAX || glw_get32(b) != GLW_MAGIC)
      return 0;
   len = glw_get16(b + 4);
   if (len < GLW_BATCH_HDR || len > n || (len & 3u))
      return 0;
   return len;
}

/* Iterate: *pos starts at GLW_BATCH_HDR.  1 = a record in r, 0 = end,
 * -1 = malformed (stop reading this batch). */
static inline int glw_next(const uint8_t *b, uint32_t len, uint32_t *pos, glw_rec *r)
{
   uint32_t p = *pos, sz;
   if (p >= len)
      return 0;
   if (len - p < GLW_REC_HDR)
      return -1;
   r->type = b[p];
   r->sock = b[p + 1];
   r->plen = glw_get16(b + p + 2);
   memcpy(r->ip, b + p + 4, 4);
   r->port = glw_get16(b + p + 8);
   r->aux = glw_get16(b + p + 10);
   sz = glw_rec_size(r->plen);
   if (r->plen > GLW_PLEN_MAX || sz > len - p)
      return -1;
   r->payload = b + p + GLW_REC_HDR;
   *pos = p + sz;
   return 1;
}

#endif /* USBLINK_WIRE_H */
