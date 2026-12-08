/* mm_wire.h -- the matchmaking messages between a PSP and the lobby gateway
 * (docs/ONLINE-MATCHMAKING.md; wire contract v1, "GBMM").
 *
 * One UDP datagram per message, every integer little-endian, every string
 * fixed-size and NUL-padded (not necessarily NUL-terminated).  A request is
 * always padded with zeros to MM_REQ_LEN bytes: the gateway never answers
 * with more bytes than it was sent, so it cannot be used to amplify.
 *
 * Header-only and pure C: gbadhoc_online.prx builds its datagrams with it,
 * and tools/test_mm_wire.c tests exactly this code on the PC. */
#ifndef MM_WIRE_H
#define MM_WIRE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define MM_MAGIC0 'G'
#define MM_MAGIC1 'B'
#define MM_MAGIC2 'M'
#define MM_MAGIC3 'M'
#define MM_VER        1u
#define MM_HDR        12u
#define MM_REQ_LEN    512u
#define MM_IDENT_LEN  48u
#define MM_ROW_LEN    48u
#define MM_ROWS_MAX   6u
#define MM_ROOMS_HDR  (MM_HDR + 10u)     /* page pages total looking n rsv[3] */
#define MM_QSTATE_LEN (MM_HDR + 11u)
#define MM_ACK_LEN    (MM_HDR + 1u)

enum
{
   MM_LIST = 1, MM_ROOMS, MM_ANNOUNCE, MM_WITHDRAW,
   MM_QUEUE, MM_QSTATE, MM_CANCEL, MM_ACK
};
/* QSTATE.state */
enum { MM_Q_WAIT = 0, MM_Q_HOST = 1, MM_Q_JOIN = 2, MM_Q_GONE = 3 };
/* ACK.status */
enum { MM_ACK_OK = 0, MM_ACK_REFUSED = 1, MM_ACK_RATE = 2, MM_ACK_NOTFOUND = 3 };
/* row.compat */
enum { MM_COMPAT_UNKNOWN = 0, MM_COMPAT_YES = 1, MM_COMPAT_VERSION = 2,
       MM_COMPAT_GAME = 3 };          /* same build, the game does not link with mine */
/* The gateway sits beside the relay: the relay's port + 2 (+ 1 is the relay's
 * PROBE socket).  config.ini online_mm_port overrides it. */
#define MM_PORT_OFFSET 2u

/* Who is asking, as the wire's 48-byte ident block carries it. */
typedef struct mm_ident
{
   char    build[16];        /* the build stamp, as relay CREATE/JOIN sends it */
   char    game[4];          /* GBA header code (0xAC); a GB title's first 4 */
   uint8_t rom_id[4];        /* first 4 bytes of the cartridge's SHA-1 */
   uint8_t mode;             /* 0 Link Cable, 1 Wireless Adapter */
   uint8_t kind;             /* 0 none (v1 PSPs) */
   char    region[2];        /* "--" from a PSP */
   char    nick[20];         /* UTF-8, cut on a character boundary */
} mm_ident;

/* One ROOMS row, decoded: every string NUL-terminated. */
typedef struct mm_row
{
   char     code[5];
   char     game[5];
   char     host[21];
   char     region[3];
   uint8_t  mode, kind, source, compat, seats;
   uint16_t wait_s;
} mm_row;

typedef struct mm_rooms
{
   uint8_t  page, pages, n;
   uint16_t total, looking;
   mm_row   row[MM_ROWS_MAX];
} mm_rooms;

typedef struct mm_qstate
{
   uint32_t ticket;
   uint8_t  state;
   uint16_t looking;
   char     code[5];
} mm_qstate;

/* ---- little-endian fields ------------------------------------------------ */
static inline void mm_put16(uint8_t *p, uint16_t v)
{
   p[0] = (uint8_t)v;
   p[1] = (uint8_t)(v >> 8);
}
static inline void mm_put32(uint8_t *p, uint32_t v)
{
   p[0] = (uint8_t)v;
   p[1] = (uint8_t)(v >> 8);
   p[2] = (uint8_t)(v >> 16);
   p[3] = (uint8_t)(v >> 24);
}
static inline uint16_t mm_get16(const uint8_t *p)
{
   return (uint16_t)(p[0] | (p[1] << 8));
}
static inline uint32_t mm_get32(const uint8_t *p)
{
   return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
          ((uint32_t)p[3] << 24);
}

/* A fixed field from a C string: copied up to n bytes, the rest zeros. */
static inline void mm_put_str(uint8_t *p, size_t n, const char *s)
{
   size_t i = 0;
   for (; s && s[i] && i < n; i++)
      p[i] = (uint8_t)s[i];
   for (; i < n; i++)
      p[i] = 0;
}

/* A fixed field to a C string (out holds n + 1).  Only printable ASCII is
 * kept: the text comes from strangers, and the PSP's font draws its button
 * glyphs at 0x7F and up.  Anything else becomes '?'. */
static inline void mm_get_str(char *out, const uint8_t *p, size_t n)
{
   size_t i;
   for (i = 0; i < n && p[i]; i++)
      out[i] = p[i] >= 0x20 && p[i] < 0x7F ? (char)p[i] : '?';
   out[i] = 0;
}

/* The nickname as the ident carries it: at most 20 bytes, never ending
 * inside a UTF-8 character. */
static inline void mm_nick_fit(char out[20], const char *s)
{
   size_t n = 0, cut = 0;
   memset(out, 0, 20);
   if (!s)
      return;
   while (s[n] && n < 20)
   {
      unsigned char c = (unsigned char)s[n];
      size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3
                 : (c & 0xF8) == 0xF0 ? 4 : 1;
      size_t k;
      if (n + len > 20)
         break;
      for (k = 1; k < len; k++)
         if (((unsigned char)s[n + k] & 0xC0) != 0x80)
            break;
      if (k < len)                /* a broken sequence: keep what came before */
         break;
      n += len;
      cut = n;
   }
   memcpy(out, s, cut);
}

/* ---- requests (each MM_REQ_LEN bytes, the length returned) --------------- */
static inline size_t mm_hdr(uint8_t *b, uint8_t type, uint32_t nonce)
{
   memset(b, 0, MM_REQ_LEN);
   b[0] = MM_MAGIC0;
   b[1] = MM_MAGIC1;
   b[2] = MM_MAGIC2;
   b[3] = MM_MAGIC3;
   b[4] = (uint8_t)MM_VER;
   b[5] = type;
   mm_put16(b + 6, 0);
   mm_put32(b + 8, nonce);
   return MM_REQ_LEN;
}

static inline void mm_put_ident(uint8_t *p, const mm_ident *id)
{
   memcpy(p, id->build, 16);
   memcpy(p + 16, id->game, 4);
   memcpy(p + 20, id->rom_id, 4);
   p[24] = id->mode;
   p[25] = id->kind;
   memcpy(p + 26, id->region, 2);
   memcpy(p + 28, id->nick, 20);
}

static inline size_t mm_req_list(uint8_t *b, uint32_t nonce, const mm_ident *id,
                                 uint8_t page, uint8_t scope)
{
   size_t n = mm_hdr(b, MM_LIST, nonce);
   mm_put_ident(b + MM_HDR, id);
   b[MM_HDR + 48] = page;
   b[MM_HDR + 49] = scope;
   return n;
}

/* The link type a host's ANNOUNCE carries (mm_ident.mode): the room's, as
 * the relay made it (relay_mode: netdrv/relay_proto.h RL_MODE_CABLE 1,
 * RL_MODE_ADAPTER 2), the mode every joiner of the room is put into; the
 * ident's own only when the relay named none (RL_MODE_ANY 0).  A host Open
 * rooms booted picked its link type on the sheet; the ident is the Online
 * page's. */
static inline uint8_t mm_room_mode(uint8_t ident_mode, int relay_mode)
{
   return relay_mode == 1 ? 0 : relay_mode == 2 ? 1 : ident_mode;
}

static inline size_t mm_req_announce(uint8_t *b, uint32_t nonce, const mm_ident *id,
                                     const char code[4], uint32_t ticket)
{
   size_t n = mm_hdr(b, MM_ANNOUNCE, nonce);
   mm_put_ident(b + MM_HDR, id);
   memcpy(b + MM_HDR + 48, code, 4);
   mm_put32(b + MM_HDR + 52, ticket);
   return n;
}

static inline size_t mm_req_withdraw(uint8_t *b, uint32_t nonce, const char code[4])
{
   size_t n = mm_hdr(b, MM_WITHDRAW, nonce);
   memcpy(b + MM_HDR, code, 4);
   return n;
}

static inline size_t mm_req_queue(uint8_t *b, uint32_t nonce, const mm_ident *id,
                                  uint32_t ticket)
{
   size_t n = mm_hdr(b, MM_QUEUE, nonce);
   mm_put_ident(b + MM_HDR, id);
   mm_put32(b + MM_HDR + 48, ticket);
   return n;
}

static inline size_t mm_req_cancel(uint8_t *b, uint32_t nonce, uint32_t ticket)
{
   size_t n = mm_hdr(b, MM_CANCEL, nonce);
   mm_put32(b + MM_HDR, ticket);
   return n;
}

/* ---- replies --------------------------------------------------------------
 * mm_reply: the type of a well-formed reply (and its nonce), 0 for anything
 * else: short, another magic or version, a type no client receives. */
static inline int mm_reply(const uint8_t *b, size_t len, uint32_t *nonce)
{
   int t;
   if (len < MM_HDR || b[0] != MM_MAGIC0 || b[1] != MM_MAGIC1 ||
       b[2] != MM_MAGIC2 || b[3] != MM_MAGIC3 || b[4] != MM_VER)
      return 0;
   t = b[5];
   if (t != MM_ROOMS && t != MM_QSTATE && t != MM_ACK)
      return 0;
   if (nonce)
      *nonce = mm_get32(b + 8);
   return t;
}

static inline void mm_get_row(mm_row *r, const uint8_t *p)
{
   mm_get_str(r->code, p, 4);
   mm_get_str(r->game, p + 4, 4);
   mm_get_str(r->host, p + 8, 20);
   mm_get_str(r->region, p + 28, 2);
   r->mode = p[30];
   r->kind = p[31];
   r->wait_s = mm_get16(p + 32);
   r->source = p[34];
   r->compat = p[35];
   r->seats = p[36];
}

/* 0 = a ROOMS reply decoded into *out; -1 = malformed (n > 6 or short).
 * A row whose code is not four letters is dropped: it could not be joined. */
static inline int mm_parse_rooms(const uint8_t *b, size_t len, mm_rooms *out)
{
   unsigned i, n, k = 0;
   uint32_t nonce;
   if (mm_reply(b, len, &nonce) != MM_ROOMS || len < MM_ROOMS_HDR)
      return -1;
   n = b[MM_HDR + 6];
   if (n > MM_ROWS_MAX || len < MM_ROOMS_HDR + n * MM_ROW_LEN)
      return -1;
   memset(out, 0, sizeof(*out));
   out->page = b[MM_HDR];
   out->pages = b[MM_HDR + 1];
   out->total = mm_get16(b + MM_HDR + 2);
   out->looking = mm_get16(b + MM_HDR + 4);
   for (i = 0; i < n; i++)
   {
      mm_row *r = &out->row[k];
      int j, ok = 1;
      mm_get_row(r, b + MM_ROOMS_HDR + i * MM_ROW_LEN);
      for (j = 0; j < 4; j++)
         ok &= r->code[j] >= 'A' && r->code[j] <= 'Z';
      if (ok)
         k++;
   }
   out->n = (uint8_t)k;
   return 0;
}

static inline int mm_parse_qstate(const uint8_t *b, size_t len, mm_qstate *out)
{
   uint32_t nonce;
   if (mm_reply(b, len, &nonce) != MM_QSTATE || len < MM_QSTATE_LEN)
      return -1;
   out->ticket = mm_get32(b + MM_HDR);
   out->state = b[MM_HDR + 4];
   out->looking = mm_get16(b + MM_HDR + 5);
   mm_get_str(out->code, b + MM_HDR + 7, 4);
   if (out->state > MM_Q_GONE)
      return -1;
   if (out->state == MM_Q_JOIN)
   {
      int j;
      for (j = 0; j < 4; j++)
         if (out->code[j] < 'A' || out->code[j] > 'Z')
            return -1;
   }
   return 0;
}

static inline int mm_parse_ack(const uint8_t *b, size_t len, uint8_t *status)
{
   uint32_t nonce;
   if (mm_reply(b, len, &nonce) != MM_ACK || len < MM_ACK_LEN)
      return -1;
   *status = b[MM_HDR];
   return 0;
}

#endif
