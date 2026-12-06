/* usblink.h -- the ONE shared contract between the online PRX (user mode)
 * and gbadhoc_usb.prx (kernel mode) for USB connection mode
 * (docs/USB-LINK.md).
 *
 * THE BLOCK.  The online PRX allocates one block from the user partition
 * (sceKernelAllocPartitionMemory, only while USB mode is up; never the heap),
 * fills the header, creates the event flag, and starts the kernel module
 * with the block's address as its one argument.  Both sides run on the main
 * CPU, so plain volatile access is coherent; only the module's DMA bounce
 * buffers (in its own .bss) need D-cache maintenance.
 *
 * TWO RINGS, each single-producer single-consumer:
 *   tx  user -> module: whole wire records (usblink_wire.h), one per item;
 *       the module packs as many as fit into one transfer.
 *   rx  module -> user: one item per received transfer: u32 arrival time
 *       (sceKernelGetSystemTimeLow) then the batch bytes.
 * After writing tx, the user side sets GLE_KICK on the event flag.
 *
 * The module never parses records: it moves bytes.  Everything here except
 * the struct is portable (the host tests run the same ring and batch code).
 */
#ifndef USBLINK_H
#define USBLINK_H

#include <stdint.h>
#include <string.h>

#include "usblink_wire.h"

#define GL_LINK_MAGIC   0x4B4E4C47u   /* "GLNK" */
#define GL_LINK_VERSION 3u   /* 2: bus_rc, drv_rc.  3: leak (bounded teardown) */
#define GL_USB_PID      0x01CFu       /* 054C:01CF "GBAdhoc Link" (docs/USB-LINK.md) */
#define GL_DRIVER_NAME  "GBAdhocLink"

/* event flag bits */
#define GLE_KICK    0x01u   /* user: tx has records */
#define GLE_RX      0x02u   /* callback: the OUT transfer completed */
#define GLE_TX      0x04u   /* callback: the IN transfer completed */
#define GLE_ATTACH  0x08u   /* callback: the host configured us */
#define GLE_DETACH  0x10u   /* callback: unplugged / deconfigured */
#define GLE_STOP    0x20u   /* module_stop */
#define GLE_ALL     0x3Fu

/* module state */
enum
{
   GLS_DOWN = 0,       /* not started */
   GLS_WAITING = 1,    /* active, no host has configured the device */
   GLS_LINKED = 2,     /* configured by a host: transfers run */
   GLS_FAILED = 3      /* see err_stage / err_rc */
};

/* err_stage: which start step failed */
enum
{
   GLF_NONE = 0, GLF_BLOCK, GLF_REGISTER, GLF_THREAD, GLF_BUS, GLF_DRIVER, GLF_ACTIVATE
};

typedef struct gl_ring
{
   volatile uint32_t head;   /* producer's offset */
   volatile uint32_t tail;   /* consumer's offset */
   uint32_t off;             /* buffer: block base + off */
   uint32_t size;            /* bytes, a multiple of 4 */
} gl_ring;

typedef struct gl_link
{
   /* --- written by the user side before start ---------------------------- */
   uint32_t magic, version, size;  /* size = the whole block */
   int32_t  evf;                   /* the event flag (user-created UID) */
   uint32_t pid;                   /* USB product id to activate */
   volatile uint32_t stop;         /* 1 = module_stop asked */
   /* --- written by the module ---------------------------------------------- */
   volatile uint32_t mod_version;  /* GL_LINK_VERSION once its thread runs */
   volatile uint32_t state;        /* GLS_* */
   volatile uint32_t kbeat;        /* ++ every wake: the module is alive */
   volatile uint32_t err_stage;    /* GLF_* */
   volatile int32_t  err_rc;
   volatile uint32_t speed;        /* attach: 1 full speed, 2 high speed */
   volatile uint32_t attach_n, detach_n;
   volatile uint32_t rx_n, rx_bytes, rx_drop, rx_err;
   volatile uint32_t tx_n, tx_bytes, tx_err;
   volatile uint32_t bus_was_up;   /* the bus was started by someone else */
   volatile uint32_t kfree0, kfree1, kmax1;   /* kernel partition before / after start */
   volatile int32_t  bus_rc, drv_rc;          /* sceUsbStart: the bus, our driver */
   volatile uint32_t leak;         /* v3: 1 = module_stop kept a USB request (and the module) */
   uint32_t pad_[6];
   gl_ring tx, rx;
} gl_link;

#define GL_BARRIER() __asm__ __volatile__("" ::: "memory")

/* ---- the ring ----------------------------------------------------------------
 * Items: u32 length, then the bytes padded to 4.  0xFFFFFFFF = "wrapped: the
 * next item is at offset 0".  head == tail is empty, so a writer never fills
 * the last word. */
#define GL_WRAP 0xFFFFFFFFu

static inline uint8_t *gl_ring_buf(const gl_ring *r, void *base)
{
   return (uint8_t *)base + r->off;
}

/* Write an item made of two parts (a then b).  0 = written, -1 = full. */
static inline int gl_ring_put2(gl_ring *r, void *base, const void *a, uint32_t alen,
                               const void *b, uint32_t blen)
{
   uint8_t *buf = gl_ring_buf(r, base);
   uint32_t h = r->head, t = r->tail, n = alen + blen, need = 4u + glw_align4(n), at;
   if (need > r->size - 4u)
      return -1;
   if (h >= t)
   {
      if (need <= r->size - h && !(h + need == r->size && t == 0))
         at = h;
      else if (need < t)
      {
         *(volatile uint32_t *)(buf + h) = GL_WRAP;
         at = 0;
      }
      else
         return -1;
   }
   else if (need < t - h)
      at = h;
   else
      return -1;
   *(uint32_t *)(buf + at) = n;
   if (alen)
      memcpy(buf + at + 4, a, alen);
   if (blen)
      memcpy(buf + at + 4 + alen, b, blen);
   if (glw_align4(n) > n)                 /* zero the padding: no stale bytes on the wire */
      memset(buf + at + 4 + n, 0, glw_align4(n) - n);
   GL_BARRIER();
   at += need;
   r->head = at == r->size ? 0 : at;
   return 0;
}

/* The oldest item: its length, and *p its bytes; -1 = empty. */
static inline int32_t gl_ring_peek(gl_ring *r, void *base, uint8_t **p)
{
   uint8_t *buf = gl_ring_buf(r, base);
   uint32_t t = r->tail, n;
   GL_BARRIER();
   if (t == r->head)
      return -1;
   n = *(volatile uint32_t *)(buf + t);
   if (n == GL_WRAP)
   {
      t = 0;
      r->tail = 0;
      if (t == r->head)
         return -1;
      n = *(volatile uint32_t *)(buf);
   }
   *p = buf + t + 4;
   return (int32_t)n;
}

static inline void gl_ring_pop(gl_ring *r, uint32_t n)
{
   uint32_t t = r->tail + 4u + glw_align4(n);
   GL_BARRIER();
   r->tail = t == r->size ? 0 : t;
}

static inline int gl_ring_empty(const gl_ring *r) { return r->head == r->tail; }

/* ---- the module's two jobs, portable so the host tests run them ------------- */

/* Pack whole records from tx into out (GLW_XFER_MAX bytes).  Returns the
 * transfer length, 0 if tx is empty. */
static inline uint32_t gl_batch_from_tx(gl_link *L, void *base, uint8_t *out, uint16_t seq)
{
   uint32_t len = GLW_BATCH_HDR;
   uint8_t *p;
   int32_t n;
   while ((n = gl_ring_peek(&L->tx, base, &p)) >= 0)
   {
      uint32_t sz = glw_align4((uint32_t)n);   /* a record: its padding is in the ring */
      if (len + sz > GLW_FILL_MAX)
      {
         if (len == GLW_BATCH_HDR)
            gl_ring_pop(&L->tx, (uint32_t)n);   /* can never fit: drop it */
         break;
      }
      memcpy(out + len, p, sz);
      len += sz;
      gl_ring_pop(&L->tx, (uint32_t)n);
   }
   if (len == GLW_BATCH_HDR)
      return 0;
   glw_batch_begin(out, seq);
   return glw_batch_end(out, len);
}

/* Store one received transfer in rx with its arrival time.  0, or -1 = full
 * (dropped and counted). */
static inline int gl_rx_store(gl_link *L, void *base, const uint8_t *b, uint32_t n, uint32_t t)
{
   uint8_t tb[4];
   glw_put32(tb, t);
   if (gl_ring_put2(&L->rx, base, tb, 4, b, n) != 0)
   {
      L->rx_drop++;
      return -1;
   }
   L->rx_n++;
   L->rx_bytes += n;
   return 0;
}

/* Lay out a block of `size` bytes at L: the header, tx_size bytes of tx, then
 * rx_size bytes of rx; returns the offset of the first byte after rx (the
 * user side's own space). */
static inline uint32_t gl_link_layout(gl_link *L, uint32_t size, uint32_t tx_size, uint32_t rx_size)
{
   uint32_t o = (uint32_t)((sizeof(gl_link) + 63u) & ~63u);
   memset(L, 0, sizeof(*L));
   L->magic = GL_LINK_MAGIC;
   L->version = GL_LINK_VERSION;
   L->size = size;
   L->pid = GL_USB_PID;
   L->evf = -1;
   L->tx.off = o;
   L->tx.size = tx_size;
   o += tx_size;
   L->rx.off = o;
   L->rx.size = rx_size;
   o += rx_size;
   return o;
}

#endif /* USBLINK_H */
