/* The matchmaking datagrams (psp/online/mm_wire.h) against the wire contract
 * (docs/ONLINE-MATCHMAKING.md): every offset, the 512-byte padding that keeps
 * the gateway from amplifying, and the decoder's refusals.  Each check is
 * paired with the broken input it must catch. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../psp/online/mm_wire.h"
#include "../netdrv/relay_proto.h"      /* RL_MODE_*: mm_room_mode's input */

static mm_ident ident(void)
{
   mm_ident id;
   memset(&id, 0, sizeof(id));
   memcpy(id.build, "v1.1.0-5362aa2", 14);
   memcpy(id.game, "BPEE", 4);
   id.rom_id[0] = 0xDE; id.rom_id[1] = 0xAD; id.rom_id[2] = 0xBE; id.rom_id[3] = 0xEF;
   id.mode = 1;
   id.region[0] = id.region[1] = '-';
   mm_nick_fit(id.nick, "Mika");
   return id;
}

static void check_hdr(const uint8_t *b, uint8_t type, uint32_t nonce)
{
   assert(!memcmp(b, "GBMM", 4));
   assert(b[4] == 1 && b[5] == type && b[6] == 0 && b[7] == 0);
   assert(mm_get32(b + 8) == nonce);
}

static void check_ident(const uint8_t *p)
{
   assert(!memcmp(p, "v1.1.0-5362aa2\0\0", 16));
   assert(!memcmp(p + 16, "BPEE", 4));
   assert(p[20] == 0xDE && p[23] == 0xEF);
   assert(p[24] == 1 && p[25] == 0);
   assert(p[26] == '-' && p[27] == '-');
   assert(!memcmp(p + 28, "Mika", 4) && p[32] == 0 && p[47] == 0);
}

static int all_zero(const uint8_t *p, size_t n)
{
   size_t i;
   for (i = 0; i < n; i++)
      if (p[i])
         return 0;
   return 1;
}

static size_t rooms_reply(uint8_t *b, unsigned n)
{
   unsigned i;
   memset(b, 0, MM_REQ_LEN);
   memcpy(b, "GBMM", 4);
   b[4] = 1; b[5] = MM_ROOMS;
   mm_put32(b + 8, 0x11223344u);
   b[12] = 1; b[13] = 3;                 /* page 2 of 3 */
   mm_put16(b + 14, 14);
   mm_put16(b + 16, 2);
   b[18] = (uint8_t)n;
   for (i = 0; i < n; i++)
   {
      uint8_t *r = b + 22 + i * 48;
      memcpy(r, i == 1 ? "kod4" : "MEWS", 4);   /* row 1: not a code */
      memcpy(r + 4, "BPRE", 4);
      memcpy(r + 8, "Mika\x81\xff", 6);          /* a glyph byte and junk */
      memcpy(r + 28, "NA", 2);
      r[30] = 1; r[31] = 1;
      mm_put16(r + 32, 125);
      r[34] = 1; r[35] = 2; r[36] = 1;
   }
   return 22 + n * 48;
}

int main(void)
{
   uint8_t b[MM_REQ_LEN];
   mm_ident id = ident();
   mm_rooms rooms;
   mm_qstate q;
   uint8_t st;
   uint32_t nonce;
   char nick[20];

   /* every request is exactly 512 bytes, zero past its body */
   assert(mm_req_list(b, 7, &id, 2, 1) == MM_REQ_LEN);
   check_hdr(b, MM_LIST, 7);
   check_ident(b + 12);
   assert(b[60] == 2 && b[61] == 1);
   assert(all_zero(b + 62, MM_REQ_LEN - 62));

   assert(mm_req_announce(b, 8, &id, "ABCD", 0xCAFEF00Du) == MM_REQ_LEN);
   check_hdr(b, MM_ANNOUNCE, 8);
   check_ident(b + 12);
   assert(!memcmp(b + 60, "ABCD", 4) && mm_get32(b + 64) == 0xCAFEF00Du);
   assert(b[64] == 0x0D && b[67] == 0xCA);           /* little-endian */
   assert(all_zero(b + 68, MM_REQ_LEN - 68));

   /* a host's ANNOUNCE carries the room's link type (mm_room_mode), not the
    * ident's: an Adapter room hosted from Open rooms while the Online page
    * says Link Cable is listed as Adapter, and the other way round */
   assert(RL_MODE_ANY == 0 && RL_MODE_CABLE == 1 && RL_MODE_ADAPTER == 2);
   assert(mm_room_mode(0, RL_MODE_ADAPTER) == 1);
   assert(mm_room_mode(1, RL_MODE_CABLE) == 0);
   assert(mm_room_mode(0, RL_MODE_CABLE) == 0 && mm_room_mode(1, RL_MODE_ADAPTER) == 1);
   assert(mm_room_mode(0, RL_MODE_ANY) == 0 && mm_room_mode(1, RL_MODE_ANY) == 1);
   assert(mm_room_mode(1, 3) == 1);                  /* no such mode: the ident's */
   id.mode = mm_room_mode(0, RL_MODE_ADAPTER);
   mm_req_announce(b, 8, &id, "ABCD", 0);
   assert(b[12 + 24] == 1);
   id.mode = mm_room_mode(id.mode, RL_MODE_CABLE);
   mm_req_announce(b, 8, &id, "ABCD", 0);
   assert(b[12 + 24] == 0);
   id = ident();

   assert(mm_req_withdraw(b, 9, "ABCD") == MM_REQ_LEN);
   check_hdr(b, MM_WITHDRAW, 9);
   assert(!memcmp(b + 12, "ABCD", 4) && all_zero(b + 16, MM_REQ_LEN - 16));

   assert(mm_req_queue(b, 10, &id, 0x01020304u) == MM_REQ_LEN);
   check_hdr(b, MM_QUEUE, 10);
   check_ident(b + 12);
   assert(b[60] == 4 && b[63] == 1 && all_zero(b + 64, MM_REQ_LEN - 64));

   assert(mm_req_cancel(b, 11, 0x01020304u) == MM_REQ_LEN);
   check_hdr(b, MM_CANCEL, 11);
   assert(mm_get32(b + 12) == 0x01020304u && all_zero(b + 16, MM_REQ_LEN - 16));

   /* ROOMS: offsets, text cleaned, a row that is no code dropped */
   assert(mm_parse_rooms(b, rooms_reply(b, 3), &rooms) == 0);
   assert(mm_reply(b, 22 + 3 * 48, &nonce) == MM_ROOMS && nonce == 0x11223344u);
   assert(rooms.page == 1 && rooms.pages == 3 && rooms.total == 14 && rooms.looking == 2);
   assert(rooms.n == 2);
   assert(!strcmp(rooms.row[0].code, "MEWS") && !strcmp(rooms.row[0].game, "BPRE"));
   assert(!strcmp(rooms.row[0].host, "Mika??"));
   assert(!strcmp(rooms.row[0].region, "NA"));
   assert(rooms.row[0].mode == 1 && rooms.row[0].kind == 1 && rooms.row[0].wait_s == 125);
   assert(rooms.row[0].source == 1 && rooms.row[0].compat == 2 && rooms.row[0].seats == 1);
   /* ... and the broken ones: short, n > 6, too short for n, another version */
   assert(mm_parse_rooms(b, rooms_reply(b, 3) - 1, &rooms) == -1);
   rooms_reply(b, 6);
   b[18] = 7;
   assert(mm_parse_rooms(b, MM_REQ_LEN, &rooms) == -1);
   assert(mm_parse_rooms(b, rooms_reply(b, 6), &rooms) == 0 && rooms.n == 5);
   assert(mm_parse_rooms(b, 21, &rooms) == -1);
   rooms_reply(b, 0);
   assert(mm_parse_rooms(b, 22, &rooms) == 0 && rooms.n == 0);
   b[4] = 2;
   assert(mm_parse_rooms(b, 22, &rooms) == -1 && mm_reply(b, 22, NULL) == 0);
   /* a request type is never a reply */
   mm_req_list(b, 1, &id, 0, 0);
   assert(mm_reply(b, MM_REQ_LEN, NULL) == 0);

   /* QSTATE */
   memset(b, 0, sizeof(b));
   memcpy(b, "GBMM", 4); b[4] = 1; b[5] = MM_QSTATE;
   mm_put32(b + 12, 0xAABBCCDDu);
   b[16] = MM_Q_JOIN;
   mm_put16(b + 17, 5);
   memcpy(b + 19, "LUMA", 4);
   assert(mm_parse_qstate(b, 23, &q) == 0);
   assert(q.ticket == 0xAABBCCDDu && q.state == MM_Q_JOIN && q.looking == 5);
   assert(!strcmp(q.code, "LUMA"));
   assert(mm_parse_qstate(b, 22, &q) == -1);         /* short */
   memcpy(b + 19, "LU\0A", 4);
   assert(mm_parse_qstate(b, 23, &q) == -1);         /* a join without a code */
   b[16] = MM_Q_WAIT;
   assert(mm_parse_qstate(b, 23, &q) == 0);          /* waiting: no code needed */
   b[16] = 4;
   assert(mm_parse_qstate(b, 23, &q) == -1);         /* no such state */

   /* ACK */
   memset(b, 0, sizeof(b));
   memcpy(b, "GBMM", 4); b[4] = 1; b[5] = MM_ACK; b[12] = MM_ACK_RATE;
   assert(mm_parse_ack(b, 13, &st) == 0 && st == MM_ACK_RATE);
   assert(mm_parse_ack(b, 12, &st) == -1);

   /* the nickname: 20 bytes, never inside a UTF-8 character */
   mm_nick_fit(nick, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
   assert(!memcmp(nick, "ABCDEFGHIJKLMNOPQRST", 20));
   mm_nick_fit(nick, "ABCDEFGHIJKLMNOPQR\xc3\xa9X");     /* e-acute ends at 20 */
   assert(!memcmp(nick, "ABCDEFGHIJKLMNOPQR\xc3\xa9", 20));
   mm_nick_fit(nick, "ABCDEFGHIJKLMNOPQRS\xc3\xa9");     /* would split it */
   assert(!memcmp(nick, "ABCDEFGHIJKLMNOPQRS", 19) && nick[19] == 0);
   mm_nick_fit(nick, "\xe3\x83\x9f\xe3\x82\xab");        /* Japanese, whole */
   assert(!memcmp(nick, "\xe3\x83\x9f\xe3\x82\xab", 6) && all_zero((uint8_t *)nick + 6, 14));
   mm_nick_fit(nick, "AB\xe3\x83");                       /* broken sequence */
   assert(!memcmp(nick, "AB", 2) && all_zero((uint8_t *)nick + 2, 18));

   printf("test_mm_wire: all checks passed\n");
   return 0;
}
