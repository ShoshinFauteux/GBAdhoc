/* mm.c -- matchmaking in gbadhoc_online.prx (docs/ONLINE-MATCHMAKING.md):
 * the room list, quick match and the host's announcement, against the lobby
 * gateway (mm_wire.h), and the screens the Online menu shows for them.
 *
 * WHY HERE.  The EBOOT has no text to spare (online_link.h): every byte of
 * it is boot heap on a PSP-1000.  So the protocol, the list and the screens
 * live in the module, which is loaded only while the player is online, and
 * draw through the EBOOT's own overlay calls (host.ui).
 *
 * WHAT IT NEVER TOUCHES.  The relay and the link session.  A picked room or
 * a quick match ends in the EBOOT's ordinary Create / Join with a code
 * (OL_MM_JOIN / OL_MM_HOST), exactly as if the player had typed it.
 *
 * One UDP socket of its own, non-blocking, polled from the menu's frames
 * (mm_frame, mm_panel) and from the session's once-a-second display tick
 * (mm_host_tick); nothing waits.  No heap: everything is in M. */
#include <pspkernel.h>
#include <pspnet_inet.h>
#include <psputility.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include "online_link.h"
#include "mm_wire.h"
#include "mm.h"
#include "../../frontend-common/link_games.h"
#include "../ui_pak.h"
#include "ui_ink.h"          /* the capitals' ink, for the code tiles (GENERATED) */

extern const online_host *g_ol_host;
extern const online_ui *g_ol_ui;
extern const online_ui2 *g_ol_ui2;

/* Timers (PROTOCOL v1, client rules) */
#define MM_TRY_US      500000ull   /* a request is sent again after 500 ms ... */
#define MM_TRIES       3           /* ... 3 times: no answer in ~1.5 s = no list */
#define MM_QUEUE_US    2000000ull  /* QUEUE keep-alive */
#define MM_ANNOUNCE_US 10000000ull /* ANNOUNCE while the room waits */
#define MM_REFRESH_US  15000000ull /* the list on screen asks again */
#define MM_FOUND_FRAMES 45         /* "Partner found" before the Create / Join */

enum { S_LIST, S_SEARCH, S_FOUND, S_AUTO };    /* the screen; S_AUTO: Open rooms' pick */
enum { MOD_NONE, MOD_LEFT, MOD_VERSION, MOD_FAIL, MOD_FULL };  /* a card over it */
enum { L_WAIT, L_OK, L_NONE };                 /* the list: asking, have it, no server */

static struct
{
   int fd;
   uint32_t ip;                 /* the gateway, network order */
   uint16_t port;
   mm_ident me;
   online_who who;
   uint32_t nonce;
   uint8_t buf[MM_REQ_LEN];
   /* the room list: one request in flight (scope 0 for this game, then
    * scope 1 for the other games' count on the last page) */
   int lst;                     /* L_* */
   int req_type, req_tries;
   uint8_t req_page, req_scope;
   uint32_t req_nonce;
   uint64_t req_next_us, list_us, refresh_us;
   mm_rooms rooms, others;
   int have_others;
   uint8_t page;
   int sel;
   /* quick match */
   uint32_t ticket;
   int queueing, q_tries, q_answered;
   uint32_t q_nonce;
   uint64_t q_next_us, q_t0;
   mm_qstate qs;
   int found_k, found_host;
   char found_code[5];
   /* the screens */
   int scr, modal, msel;
   char note[96];               /* the failure card's line */
   char note_nick[21];
   /* the host's room: announced while it waits for its partner */
   int ann;                     /* 1 announced, 2 withdrawn */
   char ann_code[4];
   uint32_t ann_ticket;
   uint64_t ann_next_us;
   /* Open rooms (br.c): the room picked there, joined by the first menu
    * frame after the boot; rcard = its failure is a card over the game */
   int from_rooms, rcard;
   char r_code[5], r_host[21], r_game[5], r_word[64];
   int r_mode;
} M = { .fd = -1 };

static uint64_t now_us(void) { return (uint64_t)sceKernelGetSystemTimeWide(); }

static void evt(const char *fmt, ...)
{
   char b[200];
   va_list ap;
   va_start(ap, fmt);
   g_ol_host->vsnprintf_(b, sizeof(b), fmt, ap);
   va_end(ap);
   g_ol_host->evt(b);
}

/* ---- the socket ---------------------------------------------------------- */
static int sock_open(void)
{
   struct sockaddr_in a;
   int opt = 1;
   if (M.fd >= 0)
      return 0;
   M.fd = sceNetInetSocket(AF_INET, SOCK_DGRAM, 0);
   if (M.fd < 0)
   {
      evt("mm_error stage=socket rc=%d", M.fd);
      M.fd = -1;
      return -1;
   }
   sceNetInetSetsockopt(M.fd, SOL_SOCKET, SO_NONBLOCK, &opt, sizeof(opt));
   memset(&a, 0, sizeof(a));
   a.sin_family = AF_INET;
   a.sin_port = 0;                       /* any: replies come back to it */
   a.sin_addr.s_addr = htonl(INADDR_ANY);
   sceNetInetBind(M.fd, (struct sockaddr *)&a, sizeof(a));
   return 0;
}

static void sock_send_buf(const uint8_t *buf, size_t len)
{
   struct sockaddr_in a;
   int n;
   if (M.fd < 0 || !M.ip)
      return;
   memset(&a, 0, sizeof(a));
   a.sin_family = AF_INET;
   a.sin_addr.s_addr = M.ip;
   a.sin_port = htons(M.port);
   n = (int)sceNetInetSendto(M.fd, buf, len, 0, (struct sockaddr *)&a, sizeof(a));
   if (n < 0)
      evt("mm_error stage=sendto type=%u rc=0x%08X errno=%d", buf[5],
          (unsigned)n, sceNetInetGetErrno());
}

static void sock_send(size_t len)
{
   sock_send_buf(M.buf, len);
}

static uint32_t next_nonce(void)
{
   M.nonce = M.nonce * 1103515245u + 12345u + (uint32_t)now_us();
   return M.nonce ? M.nonce : 1u;
}

/* ---- Open rooms (br.c) shares this socket and this console's ident --------- */
int mm_gw_up(void) { return M.fd >= 0 && M.ip; }
uint32_t mm_gw_nonce(void) { return next_nonce(); }
void mm_gw_send(const uint8_t *buf, size_t len) { sock_send_buf(buf, len); }
const mm_ident *mm_gw_me(void) { return &M.me; }
const void *mm_gw_me_v(void) { return &M.me; }

/* One datagram from the gateway into buf; 0 = none waiting. */
int mm_gw_recv(uint8_t *buf, size_t cap)
{
   for (;;)
   {
      struct sockaddr_in a;
      socklen_t al = sizeof(a);
      int n;
      if (M.fd < 0)
         return 0;
      n = (int)sceNetInetRecvfrom(M.fd, buf, cap, MSG_DONTWAIT, (struct sockaddr *)&a, &al);
      if (n <= 0)
         return 0;
      if (a.sin_addr.s_addr == M.ip)
         return n;
   }
}

/* ---- requests ------------------------------------------------------------ */
static void list_send(void)
{
   M.req_nonce = next_nonce();
   sock_send(mm_req_list(M.buf, M.req_nonce, &M.me, M.req_page, M.req_scope));
   M.req_tries++;
   M.req_next_us = now_us() + MM_TRY_US;
}

static void list_ask(uint8_t page, uint8_t scope)
{
   M.req_type = MM_LIST;
   M.req_page = page;
   M.req_scope = scope;
   M.req_tries = 0;
   if (scope == 0)
      M.lst = M.lst == L_OK ? L_OK : L_WAIT;
   list_send();
}

static void queue_send(void)
{
   M.q_nonce = next_nonce();
   sock_send(mm_req_queue(M.buf, M.q_nonce, &M.me, M.ticket));
   M.q_tries++;
   M.q_next_us = now_us() + (M.q_answered ? MM_QUEUE_US : MM_TRY_US);
}

static void queue_start(void)
{
   uint32_t t;
   do
      t = next_nonce() ^ (uint32_t)(now_us() >> 7);
   while (!t);
   M.ticket = t;
   M.queueing = 1;
   M.q_tries = 0;
   M.q_answered = 0;
   memset(&M.qs, 0, sizeof(M.qs));
   M.q_t0 = now_us();
   M.scr = S_SEARCH;
   M.modal = MOD_NONE;
   evt("mm_queue ticket=%08X", (unsigned)M.ticket);
   queue_send();
}

static void queue_cancel(void)
{
   if (M.queueing && M.ticket)
   {
      sock_send(mm_req_cancel(M.buf, next_nonce(), M.ticket));
      evt("mm_cancel ticket=%08X", (unsigned)M.ticket);
   }
   M.queueing = 0;
}

static void announce_send(void)
{
   sock_send(mm_req_announce(M.buf, next_nonce(), &M.me, M.ann_code, M.ann_ticket));
   M.ann_next_us = now_us() + MM_ANNOUNCE_US;
}

static void withdraw(const char *why)
{
   if (M.ann != 1)
      return;
   sock_send(mm_req_withdraw(M.buf, next_nonce(), M.ann_code));
   M.ann = 2;
   evt("mm_withdraw code=%.4s why=%s", M.ann_code, why);
}

/* ---- replies --------------------------------------------------------------- */
static void on_rooms(const uint8_t *b, int n)
{
   mm_rooms r;
   if (mm_parse_rooms(b, (size_t)n, &r) != 0)
      return;
   M.req_type = 0;
   if (M.req_scope == 0)
   {
      M.rooms = r;
      M.page = r.page;
      M.lst = L_OK;
      M.list_us = now_us();
      M.refresh_us = M.list_us + MM_REFRESH_US;
      if (M.sel >= M.rooms.n)
         M.sel = M.rooms.n ? M.rooms.n - 1 : 0;
      evt("mm_rooms page=%u/%u total=%u looking=%u n=%u", r.page, r.pages,
          r.total, r.looking, r.n);
      /* the last page has room below its rows: the other games' count */
      if (r.n <= 3 && (r.pages == 0 || r.page + 1 >= r.pages))
         list_ask(0, 1);
      else
         M.have_others = 0;
   }
   else
   {
      M.others = r;
      M.have_others = 1;
   }
}

static void on_qstate(const uint8_t *b, int n)
{
   mm_qstate q;
   if (mm_parse_qstate(b, (size_t)n, &q) != 0 || !M.queueing || q.ticket != M.ticket)
      return;
   M.qs = q;
   if (!M.q_answered)
   {
      M.q_answered = 1;
      M.q_next_us = now_us() + MM_QUEUE_US;
   }
   M.q_tries = 0;
   if (q.state == MM_Q_GONE)
   {
      /* the gateway forgot the ticket (a long stall): queue again */
      evt("mm_qstate ticket=%08X state=gone", (unsigned)M.ticket);
      queue_start();
      return;
   }
   if (q.state == MM_Q_HOST || q.state == MM_Q_JOIN)
   {
      M.queueing = 0;
      M.scr = S_FOUND;
      M.found_k = 0;
      M.found_host = q.state == MM_Q_HOST;
      memcpy(M.found_code, q.code, 5);
      evt("mm_match ticket=%08X role=%s code=%s", (unsigned)M.ticket,
          M.found_host ? "host" : "join", M.found_host ? "-" : q.code);
   }
}

static void poll(void)
{
   uint64_t t = now_us();
   for (;;)
   {
      struct sockaddr_in a;
      socklen_t al = sizeof(a);
      uint32_t nonce;
      int n, ty;
      if (M.fd < 0)
         break;
      n = (int)sceNetInetRecvfrom(M.fd, M.buf, sizeof(M.buf), MSG_DONTWAIT,
                                  (struct sockaddr *)&a, &al);
      if (n <= 0)
         break;
      if (a.sin_addr.s_addr != M.ip)
         continue;
      ty = mm_reply(M.buf, (size_t)n, &nonce);
      if (ty == MM_ROOMS && M.req_type == MM_LIST && nonce == M.req_nonce)
         on_rooms(M.buf, n);
      else if (ty == MM_QSTATE && nonce == M.q_nonce)
         on_qstate(M.buf, n);
      else if (ty == MM_ACK)
      {
         uint8_t st = 0;
         if (mm_parse_ack(M.buf, (size_t)n, &st) == 0 && st != MM_ACK_OK)
            evt("mm_ack status=%u", st);
      }
   }
   /* the list request: again, or give up (no gateway: an old server) */
   if (M.req_type == MM_LIST && t >= M.req_next_us)
   {
      if (M.req_tries < MM_TRIES)
         list_send();
      else
      {
         M.req_type = 0;
         if (M.req_scope == 0)
         {
            M.lst = L_NONE;
            evt("mm_nolist tries=%d", M.req_tries);
         }
      }
   }
   if (M.lst == L_OK && M.scr == S_LIST && !M.modal && M.req_type == 0 &&
       t >= M.refresh_us)
      list_ask(M.page, 0);
   if (M.queueing && t >= M.q_next_us)
   {
      if (!M.q_answered && M.q_tries >= MM_TRIES)
      {
         M.queueing = 0;
         M.scr = S_LIST;
         M.lst = L_NONE;
         evt("mm_nolist at=queue");
      }
      else
         queue_send();
   }
}

/* ---- who this console is ---------------------------------------------------- */
static online_mm_cfg C;            /* api.config's copy */
#ifdef OL_USB
int mm_usb_fallback;
#endif

/* The ident block from C; the PSP's own nickname (the system setting) when
 * the firmware gives one, else the EBOOT's. */
static void me_take(uint32_t ip, uint16_t relay_port)
{
   char nick[128];
   M.who = C.who;
   memset(&M.me, 0, sizeof(M.me));
   memcpy(M.me.build, C.who.build, 16);
   memcpy(M.me.game, C.who.game, 4);
   memcpy(M.me.rom_id, C.who.rom_id, 4);
   M.me.mode = C.who.mode;
   M.me.region[0] = M.me.region[1] = '-';
   memcpy(M.me.nick, C.who.nick, 20);
   nick[0] = 0;
   if (sceUtilityGetSystemParamString(PSP_SYSTEMPARAM_ID_STRING_NICKNAME, nick,
                                      sizeof(nick)) >= 0 && nick[0])
      mm_nick_fit(M.me.nick, nick);
   memcpy(M.who.nick, M.me.nick, 20);
   M.ip = ip;
#ifdef OL_USB
   M.port = (uint16_t)(C.port && !mm_usb_fallback ? C.port : relay_port + MM_PORT_OFFSET);
#else
   M.port = (uint16_t)(C.port ? C.port : relay_port + MM_PORT_OFFSET);
#endif
}

void mm_config(const online_mm_cfg *mm)
{
   C = *mm;
}

int mm_announcing(void) { return C.announce; }

/* ---- the host's room ------------------------------------------------------- */
void mm_host_up(uint32_t ip, uint16_t relay_port, const char *code, int relay_mode)
{
   me_take(ip, relay_port);
   /* the room is listed with its own link type, not the ident's (mm_wire.h
    * mm_room_mode) */
   M.me.mode = mm_room_mode(M.me.mode, relay_mode);
   M.who.mode = M.me.mode;
   if (sock_open() != 0)
      return;
   memcpy(M.ann_code, code, 4);
   M.ann_ticket = C.ticket;
   M.ann = 1;
   announce_send();
   evt("mm_announce code=%.4s ticket=%08X port=%u mode=%u", code, (unsigned)M.ann_ticket,
       (unsigned)M.port, (unsigned)M.me.mode);
}

void mm_host_tick(int partner)
{
   if (M.ann != 1)
      return;
   if (partner)
      withdraw("partner");
   else if (now_us() >= M.ann_next_us)
      announce_send();
}

void mm_host_down(void)
{
   withdraw("down");
   M.ann = 0;
}

/* ---- opening and closing ---------------------------------------------------- */
int mm_open_at(uint32_t ip, uint16_t relay_port, int quick, char *why, unsigned why_cap)
{
   uint64_t keep = M.nonce;
   int fd = M.fd;
   memset(&M, 0, sizeof(M));
   M.fd = fd;
   M.nonce = keep ^ (uint32_t)now_us();
   me_take(ip, relay_port);
   if (sock_open() != 0)
   {
      snprintf(why, why_cap, "socket %d", M.fd);
      return -1;
   }
   evt("mm_open port=%u game=%.4s mode=%u quick=%d", (unsigned)M.port, M.me.game,
       M.me.mode, quick);
   M.scr = S_LIST;
   list_ask(0, 0);
   if (quick)
      queue_start();
   return 0;
}

void mm_close(void)
{
   queue_cancel();
   withdraw("close");
   if (M.fd >= 0)
   {
      sceNetInetClose(M.fd);
      M.fd = -1;
   }
   M.ann = 0;
   M.lst = L_WAIT;
   M.ip = 0;
}

/* Open rooms picked a room: kept for the boot; the first menu frame after it
 * (mm_frame, S_AUTO) joins it, as a picked row of the room list does. */
void mm_rooms_pick(const char *code, const char *host, const char *game, int mode,
                   const char *word)
{
   M.from_rooms = 1;
   M.rcard = 0;
   M.modal = MOD_NONE;
   M.scr = S_AUTO;
   M.req_type = 0;
   M.queueing = 0;
   M.lst = L_WAIT;
   snprintf(M.r_code, sizeof(M.r_code), "%.4s", code);
   snprintf(M.r_host, sizeof(M.r_host), "%s", host && host[0] ? host : "Someone");
   snprintf(M.r_game, sizeof(M.r_game), "%.4s", game ? game : "");
   M.r_mode = mode;
   snprintf(M.r_word, sizeof(M.r_word), "%s", word ? word : "");
   snprintf(M.note_nick, sizeof(M.note_nick), "%s", M.r_host);
   evt("mm_rooms_pick code=%s game=%s mode=%d", M.r_code, M.r_game, mode);
}

/* The host's name for the session chip, when this session came from Open
 * rooms (NULL otherwise: the chip keeps its own words). */
const char *mm_rooms_host(void)
{
   return M.from_rooms && M.r_code[0] ? M.r_host : NULL;   /* a host's: the plain chip */
}

static int gen3_group(const char *code);

/* What to do next in the game, once joined (linked 0) and once the two PSPs
 * are linked (1); NULL = nothing to say.  The words of the mockup for the
 * Pokemon games' link rooms. */
const char *mm_rooms_next(int linked)
{
   int poke = gen3_group(M.r_game) || !memcmp(M.r_game, "POKE", 4);
   if (!M.from_rooms)
      return NULL;
   if (!linked)
      return poke ? "Next: go upstairs in any Pokemon Center" : NULL;
   if (poke)
      return M.r_mode == 1 ? "Next: talk to the Direct Corner attendant"
                           : "Next: talk to the Cable Club attendant";
   return "Next: open the game's link mode";
}

void mm_failed(const char *why)
{
   M.scr = S_LIST;
   M.msel = 0;
   M.modal = MOD_NONE;
   if (why && !strcmp(why, "cancelled"))
      return;
   /* the relay's "no room"/"room not found": the host left before the
    * link formed.  Anything else is a plain failure card. */
   M.modal = why && strstr(why, "full") ? MOD_FULL
             : why && (strstr(why, "room") || strstr(why, "not found")) ? MOD_LEFT
                                                                     : MOD_FAIL;
   M.rcard = M.from_rooms;             /* over the game: Open rooms' session */
   snprintf(M.note, sizeof(M.note), "%s", why ? why : "");
   evt("mm_failed why=\"%s\" card=%d", M.note, M.modal);
   M.refresh_us = 0;               /* the list is stale: ask again */
}

/* ---- drawing: the design's pieces (online_link.h ui2, ui_pak.h) ------------
 * The screens follow tools/ui_assets/design (screens/matchmaking/<screen>.json):
 * the theme's woodblock inks (night in Dark, day in Light), the baked pieces
 * tinted live, the serif for names (ui.text_hd), Inter for the rest.  The
 * room list, the Online panel and the cards sit on the solid ground; the
 * empty, no-list, searching and found screens on the paper sky (the grain),
 * the moon and the mountain strip. */
#define UI  (*g_ol_ui)
#define UI2 (*g_ol_ui2)
#define BODY_Y  44
#define FOOT_Y  252
#define DOT     "\x89"              /* the middle dot (ui_pak.h UI_GLYPH_DOT) */

/* tokens.json colour.night / colour.day, RGB565 */
typedef struct { uint16_t bg, panel, card, line, line2, ink, ink2, ink3, shadow,
                 btn, on_btn, ok, ok_text, wait, wait_text, bad, bad_text,
                 scrim, black; } mm_ink;
static const mm_ink INK_NIGHT = {
   0x0862, 0x10A3, 0x18E4, 0x2946, 0x39E9, 0xEF5C, 0xC619, 0x8C52, 0x0021,
   0xEF39, 0x18A6, 0x9DE1, 0xBEC9, 0xE5AB, 0xE5AB, 0xEAE8, 0xF44E, 0x0021, 0x0000 };
static const mm_ink INK_DAY = {
   0xEF19, 0xF79C, 0xF79C, 0xD634, 0xB530, 0x2107, 0x41EB, 0x62EE, 0xB530,
   0x2929, 0xFF9C, 0x6CA2, 0x4301, 0xD4C3, 0x7A60, 0xB9C4, 0xA983, 0x2107, 0x0000 };
static const mm_ink *K = &INK_NIGHT;
static int g_light;

static void text_center(int cx, int y, const char *s, uint16_t c)
{
   UI.text(cx - UI.text_w(s) / 2, y, s, c);
}

static void hd_center(int cx, int y, const char *s, uint16_t c)
{
   UI.text_hd(cx - UI.text_hd_w(s) / 2, y, s, c);
}

static void text_right(int xr, int y, const char *s, uint16_t c)
{
   UI.text(xr - UI.text_w(s), y, s, c);
}

/* A 9-slice fill and its hairline. */
static void framed(int fill, int line, int x, int y, int w, int h, uint16_t f,
                   int fa, uint16_t l, int la)
{
   UI2.box(fill, x, y, w, h, f, fa);
   UI2.box(line, x, y, w, h, l, la);
}

/* A pill 20 px tall: primary (the button ink, a focus ring when selected) or
 * secondary (the panel and its hairline).  A label that starts with a button
 * glyph draws it as the round button piece (the body face's).  Returns its
 * width. */
static int button(int x, int y, const char *label, int primary, int focus)
{
   int g = (unsigned char)label[0] >= 0x7F, w = UI.text_w(label) + (g ? 21 : 24);
   if (focus)
      UI2.box(UIP_FOCUS13, x - 3, y - 3, w + 6, 26, K->ink, 255);
   if (primary)
      UI2.box(UIP_ROUND10, x, y, w, 20, K->btn, 255);
   else
      framed(UIP_ROUND10, UIP_ROUND10_LINE, x, y, w, 20, K->panel, 255,
             K->line2, 255);
   UI.text(x + (g ? 9 : 12), y + 1, label, primary ? K->on_btn : K->ink);
   return w;
}

static int button_w(const char *label)
{
   return UI.text_w(label) + ((unsigned char)label[0] >= 0x7F ? 21 : 24);
}

/* A status chip: the status colour at 34 under its hairline at 120, its dot,
 * the words in the status's text ink.  Returns its width. */
static int status(int x, int y, const char *s, uint16_t c, uint16_t tc)
{
   int w = 21 + UI.text_w(s) + 12;
   framed(UIP_ROUND10, UIP_ROUND10_LINE, x, y, w, 20, c, 34, c, 120);
   UI2.piece(UIP_DOT7, x + 9, y + 7, c, 255);
   UI.text(x + 21, y + 1, s, tc);
   return w;
}

/* The network slip under the battery, right-aligned at 460 (tokens chip). */
static void net_chip(const online_mm_in *in)
{
   const char *s = in->net && in->net[0] ? in->net : "Wi-Fi";
   int w = 7 + 7 + 5 + UI.text_w(s) + 8, x = 460 - w;
   framed(UIP_ROUND3, UIP_ROUND3_LINE, x, 44, w, 20, K->panel, 240, K->line2, 255);
   UI2.piece(UIP_DOT7, x + 7, 51, K->ok, 255);
   UI.text(x + 19, 45, s, K->ink);
}

/* The ground; with `sky`, the paper sky, the moon and the mountain strip. */
static void ground(int sky)
{
   UI.rect(0, 0, 480, 272, K->bg, 255);
   if (sky)
   {
      UI2.picture(2, g_light, 0, 0, 480, 164, 255);
      UI2.picture(0, g_light, 184, 40, 0, 0, 255);
      UI2.picture(1, g_light, 0, 164, 0, 0, 255);
   }
}

/* Up to `lines` lines of `s` wrapped to w px at x (centred when cx), from y,
 * 17 px apart; returns the y after the last. */
static int wrap(int x, int y, int w, const char *s, uint16_t c, int centre, int lines)
{
   char ln[96];
   while (*s && lines-- > 0)
   {
      int n = 0, cut = 0;
      while (s[n] && n < (int)sizeof(ln) - 1)
      {
         ln[n] = s[n];
         ln[n + 1] = 0;
         if (UI.text_w(ln) > w)
            break;
         n++;
         if (s[n] == ' ' || !s[n])
            cut = n;
      }
      if (!s[n])
         cut = n;
      if (!cut)
         cut = n ? n : 1;
      memcpy(ln, s, (size_t)cut);
      ln[cut] = 0;
      if (centre)
         text_center(x, y, ln, c);
      else
         UI.text(x, y, ln, c);
      s += cut;
      while (*s == ' ')
         s++;
      y += 17;
   }
   return y;
}

/* The game's short name: "Pokemon Emerald" -> "Emerald". */
static const char *short_title(const char *code, char *out, size_t cap)
{
   const char *t = link_game_title(code);
   char c4[5];
   if (!t)
   {
      if (code == M.who.game && M.who.title[0])
         t = M.who.title;
      else
      {
         memcpy(c4, code, 4);
         c4[4] = 0;
         snprintf(out, cap, "%s", c4[0] ? c4 : "this game");
         return out;
      }
   }
   if (!strncmp(t, "Pokemon ", 8))
      t += 8;
   snprintf(out, cap, "%s", t);
   return out;
}

/* "Pokemon Emerald" as "Pokémon Emerald" (0x8A: the baked faces' e-acute). */
static const char *long_title(const char *code, char *out, size_t cap)
{
   const char *t = link_game_title(code);
   char c4[5];
   if (!t && code == M.who.game && M.who.title[0])
      t = M.who.title;
   if (!t)
   {
      memcpy(c4, code, 4);
      c4[4] = 0;
      snprintf(out, cap, "Game %s", c4);
   }
   else if (!strncmp(t, "Pokemon ", 8))
      snprintf(out, cap, "Pok\x8Amon %s", t + 8);
   else
      snprintf(out, cap, "%s", t);
   return out;
}

static int gen3_group(const char *code)
{
   return !memcmp(code, "BPE", 3) || !memcmp(code, "BPR", 3) || !memcmp(code, "BPG", 3);
}

static const char *group_or(char *out, size_t cap)
{
   char s[48];
   if (M.who.mode == 1 && gen3_group(M.who.game))
      return "Emerald, FireRed or LeafGreen";
   snprintf(out, cap, "%s", short_title(M.who.game, s, sizeof(s)));
   return out;
}

/* A game's cover, s px, in its 1 px frame; an empty slot when the player has
 * no box art for it (the box art is the player's own, by the game's name). */
static void cover(int x, int y, int s, const char *code, int alpha)
{
   char g[48];
   if (!UI2.cover(short_title(code, g, sizeof(g)), s, x, y, alpha))
      UI2.box(UIP_ROUND3_LINE, x, y, s, s, K->ink3, alpha);
   UI2.box(UIP_ROUND2_LINE, x - 1, y - 1, s + 2, s + 2, K->shadow, alpha);
}

/* The room code as four tiles 17 x 19 from x (pitch 18): linkable ones in
 * the button ink, others as hairlines.  A letter is centred on its ink, not
 * its advance (ui_ink.h, from the bake), and its 11 px caps sit 4 px from the
 * tile's top and bottom (the pen at the tile's y).  Inter's W is 15 px of
 * ink: 1 px each side. */
#define CODE_W    17
#define CODE_P    18
#define CODE_SPAN (3 * CODE_P + CODE_W)

static void code_tiles(int x0, int y, const char *code, int dim)
{
   int i;
   for (i = 0; i < 4; i++)
   {
      char ch[2] = { code[i], 0 };
      int x = x0 + i * CODE_P, px;
      if (ch[0] >= 'A' && ch[0] <= 'Z')
         px = x + (CODE_W - ui_caps_ink[ch[0] - 'A'][1]) / 2 - ui_caps_ink[ch[0] - 'A'][0];
      else
         px = x + (CODE_W - UI.text_w(ch)) / 2;
      if (dim)
         UI2.box(UIP_ROUND3_LINE, x, y, CODE_W, 19, K->line2, 255);
      else
         UI2.box(UIP_ROUND3, x, y, CODE_W, 19, K->btn, 255);
      UI.text(px, y, ch, dim ? K->ink3 : K->on_btn);
   }
}

static const char *kind_name(uint8_t k)
{
   return k == 1 ? "Trade" : k == 2 ? "Battle" : k == 3 ? "Versus" : NULL;
}

static void wait_text(char *out, size_t cap, unsigned s)
{
   if (s < 60)
      snprintf(out, cap, "<1 min");
   else if (s < 3600)
      snprintf(out, cap, "%u min", s / 60);
   else
      snprintf(out, cap, "%u h", s / 3600);
}

/* "Mika · Trade · USA": the host, what for, where (each only if known). */
static void row_sub(char *out, size_t cap, const mm_row *r)
{
   const char *k = kind_name(r->kind);
   int n = snprintf(out, cap, "%s", r->host[0] ? r->host : "Someone");
   if (k && n < (int)cap)
      n += snprintf(out + n, cap - (size_t)n, " " DOT " %s", k);
   if (r->region[0] && strcmp(r->region, "--") && n < (int)cap)
      n += snprintf(out + n, cap - (size_t)n, " " DOT " %s", r->region);
   if (n < (int)cap)
      snprintf(out + n, cap - (size_t)n, " " DOT " %s", r->mode ? "Adapter" : "Cable");
}

/* One room row at y (pitch 32): the cover, the game, who, the wait (or why it
 * cannot link), the code. */
static void room_row(int y, const mm_row *r, int sel, int dim)
{
   char a[64], g[48];
   int ver = r->compat == MM_COMPAT_VERSION;
   if (sel)
   {
      UI2.box(UIP_BAND, 0, y, 470, 32, K->ink, 40);
      UI.rect(0, y, 4, 32, K->ink, 255);
      if (UI.seen_band)
         UI.seen_band(y, 32);
   }
   cover(18, y + 2, 28, r->game, dim ? 120 : 255);
   UI.text(54, y, long_title(r->game, g, sizeof(g)), dim ? K->ink3 : sel ? K->ink : K->ink2);
   row_sub(a, sizeof(a), r);
   UI.text(54, y + 15, a, K->ink3);
   if (ver)
      text_right(384, y + 7, "Other version", K->wait_text);
   else if (dim)
      text_right(384, y + 7, "Different game", K->ink3);
   else
   {
      unsigned w = r->wait_s + (unsigned)((now_us() - M.list_us) / 1000000ull);
      wait_text(a, sizeof(a), w > 65535u ? 65535u : w);
      text_right(384, y + 7, a, K->ink3);
      UI2.piece(UIP_DOT7, 384 - UI.text_w(a) - 12, y + 13, K->ok, 255);
   }
   code_tiles(392, y + 6, r->code, dim || ver);
}

static void spinner(int cx, int cy, uint16_t c)
{
   static const signed char ring[8][2] = {
      {0,-7}, {5,-5}, {7,0}, {5,5}, {0,7}, {-5,5}, {-7,0}, {-5,-5}
   };
   unsigned ph = (unsigned)(now_us() / 100000ull) % 8u;
   int i;
   for (i = 0; i < 8; i++)
      UI.rect(cx + ring[i][0] - 1, cy + ring[i][1] - 1, 3, 3, c,
              50 + 25 * (int)(((unsigned)i + 8u - ph) % 8u));
}

/* ---- the screens ------------------------------------------------------------ */
static const char *s_foot_list =
   "\x81 Join   \x7F Quick match   \x82 Refresh   \x80 Back";
static const char *s_foot_sel = "\x81 Select   \x82 Refresh   \x80 Back";
static const char *s_foot_none = "\x82 Try again   \x80 Back";
static const char *s_foot_search = "\x80 Cancel   \x7F See open rooms";
static const char *s_foot_found = "\x80 Cancel";
static const char *s_foot_card = "\x81 Select   \x80 Back to your game";
static const char *s_foot_back = "\x80 Back";

static void draw_list(const online_mm_in *in, online_mm_out *out)
{
   char a[96], b[64], g[48];
   int i, y = 68;
   const mm_rooms *R = &M.rooms;
   ground(0);
   net_chip(in);
   out->footer = s_foot_list;
   if (M.lst != L_OK)
   {
      spinner(240, 122, K->ink);
      text_center(240, 140, "Looking for open rooms...", K->ink3);
      out->footer = s_foot_back;
      return;
   }
   snprintf(a, sizeof(a), "%u room%s", R->total, R->total == 1 ? "" : "s");
   UI.text(18, 48, a, K->ink);
   snprintf(b, sizeof(b), " can link with your %s", short_title(M.who.game, g, sizeof(g)));
   UI.text(18 + UI.text_w(a), 48, b, K->ink3);
   for (i = 0; i < R->n; i++, y += 32)
   {
      const mm_row *r = &R->row[i];
      room_row(y, r, i == M.sel && !M.modal, r->compat == MM_COMPAT_GAME);
   }
   if (!R->n && R->total)
      text_center(240, 120, "This page is empty now.", K->ink3);
   /* the other games, greyed, on the last page */
   if (M.have_others && M.others.total > R->total && R->n <= 3)
   {
      unsigned more = (unsigned)M.others.total - R->total;
      int k;
      snprintf(a, sizeof(a), "OTHER GAMES " DOT " %u ROOM%s " DOT " CAN'T LINK WITH %s",
               more, more == 1 ? "" : "S", short_title(M.who.game, g, sizeof(g)));
      for (k = 0; a[k]; k++)
         if (a[k] >= 'a' && a[k] <= 'z')
            a[k] = (char)(a[k] - 32);
      UI.text(18, y + 2, a, K->ink3);
      k = 18 + UI.text_w(a) + 8;
      if (k < 452)
         UI.rect(k, y + 10, 454 - k, 1, K->line2, 255);
      y += 21;
      for (k = 0; k < M.others.n && y < FOOT_Y - 52; k++)
      {
         const mm_row *r = &M.others.row[k];
         int j, mine = 0;
         for (j = 0; j < R->n; j++)
            mine |= !memcmp(R->row[j].code, r->code, 4);
         if (mine || r->compat == MM_COMPAT_YES || r->compat == MM_COMPAT_VERSION)
            continue;
         room_row(y, r, 0, 1);
         y += 32;
      }
   }
   /* how many wait in quick match, and the Quick match pill */
   snprintf(a, sizeof(a), "%u looking now", R->looking);
   UI.text(18, 229, a, K->ink3);
   if (R->pages > 1)
   {
      snprintf(a, sizeof(a), "L/R Page %u/%u", R->page + 1u, R->pages);
      UI.text(150, 229, a, K->ink3);
   }
   button(462 - button_w("\x7F Quick match"), 228, "\x7F Quick match", 0, 0);
}

/* The sky screens' two lines and a heading. */
static void sky_text(const char *head, const char *line)
{
   hd_center(240, 84, head, K->ink);
   wrap(240, 112, 420, line, K->ink2, 1, 2);
}

static void draw_empty(const online_mm_in *in, online_mm_out *out)
{
   char a[120], g[48];
   int w1, w2, x;
   ground(1);
   net_chip(in);
   snprintf(a, sizeof(a), "Nobody is hosting %s at the moment.", group_or(g, sizeof(g)));
   sky_text("No rooms open right now", a);
   w1 = button_w("\x81 Quick match");
   w2 = button_w("Create a room");
   x = 240 - (w1 + w2 + 12) / 2;
   button(x, 158, "\x81 Quick match", M.msel == 0, M.msel == 0);
   button(x + w1 + 12, 158, "Create a room", M.msel == 1, M.msel == 1);
   out->footer = s_foot_sel;
}

static void draw_none(const online_mm_in *in, online_mm_out *out)
{
   ground(1);
   net_chip(in);
   sky_text("No room list on this server", "Join with code still works: ask a "
            "friend for the four letters their PSP shows.");
   if (M.ip)                  /* the address asked: a stale online_relay shows here */
   {
      const uint8_t *p = (const uint8_t *)&M.ip;
      char a[48];
      snprintf(a, sizeof(a), "Asked %u.%u.%u.%u:%u", p[0], p[1], p[2], p[3], (unsigned)M.port);
      text_center(240, 154, a, K->ink3);
   }
   out->footer = s_foot_none;
}

static void draw_search(const online_mm_in *in, online_mm_out *out)
{
   char a[120], g[48];
   unsigned s = (unsigned)((now_us() - M.q_t0) / 1000000ull);
   int k, x, ph = (int)((now_us() / 300000ull) % 3u);
   ground(1);
   net_chip(in);
   cover(185, 50, 36, M.who.game, 255);
   for (k = 0; k < 3; k++)            /* the three dots step along */
      UI2.piece(UIP_DOT4, 230 + k * 8, 66, K->wait, k == ph ? 255 : k == (ph + 2) % 3 ? 165 : 90);
   UI2.box(UIP_ROUND3_LINE, 259, 50, 36, 36, K->ink3, 255);
   hd_center(277, 54, "?", K->ink2);
   snprintf(a, sizeof(a), "The first player with %s links with you.", group_or(g, sizeof(g)));
   hd_center(240, 92, "Looking for a partner", K->ink);
   wrap(240, 120, 420, a, K->ink2, 1, 2);
   snprintf(a, sizeof(a), "Searching " DOT " %u:%02u", s / 60, s % 60);
   x = 240 - (33 + UI.text_w(a) + 12 + 20 + UI.text_w("Nothing to press")) / 2;
   x += status(x, 162, a, K->wait, K->wait_text) + 12;
   framed(UIP_ROUND10, UIP_ROUND10_LINE, x, 162, UI.text_w("Nothing to press") + 20, 20,
          K->panel, 220, K->line2, 255);
   UI.text(x + 10, 163, "Nothing to press", K->ink2);
   if (M.qs.looking > 1)
   {
      snprintf(a, sizeof(a), "%u players looking for this game", M.qs.looking);
      text_center(240, 190, a, K->ink3);
   }
   out->footer = s_foot_search;
}

/* The listed room with this code, for a found partner's name and game. */
static const mm_row *find_row(const char *code)
{
   int i;
   for (i = 0; i < M.rooms.n; i++)
      if (!memcmp(M.rooms.row[i].code, code, 4))
         return &M.rooms.row[i];
   return NULL;
}

static void draw_found(const online_mm_in *in, online_mm_out *out)
{
   char a[96], g[48];
   int k = M.found_k > MM_FOUND_FRAMES ? MM_FOUND_FRAMES : M.found_k, w;
   const mm_row *r = M.found_host ? NULL : find_row(M.found_code);
   ground(1);
   net_chip(in);
   cover(182, 50, 36, M.who.game, 255);
   UI2.piece(UIP_DOT7, 221, 65, K->ok, 255);
   UI.rect(228, 67, 24, 2, K->ok, 255);
   UI2.piece(UIP_DOT7, 252, 65, K->ok, 255);
   if (r)
      cover(262, 50, 36, r->game, 255);
   else
   {
      UI2.box(UIP_ROUND3_LINE, 262, 50, 36, 36, K->ink3, 255);
      hd_center(280, 54, "?", K->ink2);
   }
   hd_center(240, 92, "Partner found", K->ink);
   if (M.found_host)
      snprintf(a, sizeof(a), "This PSP opens the room");
   else if (r)
      snprintf(a, sizeof(a), "%s " DOT " %s", r->host[0] ? r->host : "Someone",
               long_title(r->game, g, sizeof(g)));
   else
      snprintf(a, sizeof(a), "Room %s", M.found_code);
   text_center(240, 120, a, K->ink);
   w = status(96, 148, "Linking the two PSPs", K->ok, K->ok_text);
   UI2.box(UIP_ROUND2, 96 + w + 10, 156, 96, 4, K->line2, 255);
   if (k > 0)
      UI2.box(UIP_ROUND2, 96 + w + 10, 156, 96 * k / MM_FOUND_FRAMES, 4, K->ink, 255);
   text_center(240, 173, "Your game comes back by itself.", K->ink3);
   out->footer = s_foot_found;
}

/* A pill as the design's (specs.py pill): 12 px pads, the cross piece for
 * the primary; focus = the focus ring.  Returns its width. */
static int pill(int x, int y, const char *label, int primary, int focus)
{
   int w = 12 + (primary ? 20 : 0) + UI.text_w(label) + 12;
   if (focus)
      UI2.box(UIP_FOCUS13, x - 3, y - 3, w + 6, 26, K->ink, 255);
   if (primary)
      UI2.box(UIP_ROUND10, x, y, w, 20, K->btn, 255);
   else
      framed(UIP_ROUND10, UIP_ROUND10_LINE, x, y, w, 20, K->panel, 255, K->line2, 255);
   if (primary)
      UI2.piece(UIP_BTN_CROSS, x + 9, y + 3, K->on_btn, 255);
   UI.text(x + (primary ? 29 : 12), y + 1, label, primary ? K->on_btn : K->ink);
   return w;
}

static int pill_w(const char *label, int primary)
{
   return 12 + (primary ? 20 : 0) + UI.text_w(label) + 12;
}

/* Open rooms' session could not join (browser/closed): the card over the
 * running game (the design's card: 400 x 146 at 40, 60), no header. */
static void draw_rcard(online_mm_out *out)
{
   char t[64];
   const char *l1, *l2;
   uint16_t dot = K->wait;
   int wa = pill_w("Find a match", 1), wb = pill_w("Host it yourself", 0), bx;
   if (M.rcard == 1)
   {
      M.rcard = 2;
      UI2.toast_drop();          /* the join's own toast: this card says why */
   }
   UI.rect(0, 0, 480, 252, K->scrim, 168);
   UI2.box(UIP_SHADOW, 33, 57, 414, 160, K->black, 200);
   framed(UIP_ROUND10, UIP_ROUND10_LINE, 40, 60, 400, 146, K->panel, 255, K->line2, 255);
   if (M.modal == MOD_FULL)
   {
      snprintf(t, sizeof(t), "%s's room is full", M.r_host);
      l1 = "Someone else joined it first.";
      l2 = "Nothing was sent. Your game is running as usual.";
   }
   else if (M.modal == MOD_LEFT)
   {
      snprintf(t, sizeof(t), "%s's room closed", M.r_host);
      l1 = "It closed while your game was starting.";
      l2 = "Nothing was sent. Your game is running as usual.";
   }
   else
   {
      snprintf(t, sizeof(t), "%s", "The PSPs did not link");
      dot = K->bad;
      l1 = M.note;
      l2 = "Your game is running as usual.";
   }
   UI2.piece(UIP_DOT7, 56, 81, dot, 255);
   UI.text_hd(70, 72, t, K->ink);
   UI.text(56, 106, l1, K->ink2);
   UI.text(56, 125, l2, K->ink2);
   bx = 40 + 400 - 16 - wb;
   pill(bx, 60 + 146 - 34, "Host it yourself", 0, M.msel == 1);
   pill(bx - 12 - wa, 60 + 146 - 34, "Find a match", 1, M.msel == 0);
   out->footer = "\x81 Select   \x80 Keep playing   \x85\x86 Move";
   out->crumb = "";
}

/* BOOTING INTO THE GAME (browser/boot): a game Open rooms launched shows,
 * on the loading screen, the chip under the badge ("Joining MEWS · Mika")
 * and, on the Shelf's plate, the pair of covers (yours, the three dots, the
 * host's) where the game's cover would be.  1 = the pick waits for the boot. */
int mm_rooms_loading(int light, int shown, int draw)
{
   char a[48];
   int x = 185, k, w, ph = (int)((now_us() / 300000ull) % 3u);
   if (!M.from_rooms || M.scr != S_AUTO)
      return 0;
   if (!draw)
      return 1;
   K = light ? &INK_DAY : &INK_NIGHT;
   if (!M.r_code[0])
      snprintf(a, sizeof(a), "%s", "Hosting a room");
   else
      snprintf(a, sizeof(a), "Joining %s " DOT " %s", M.r_code, M.r_host);
   /* a long name (the wire allows 20 bytes) is cut with "...", so the chip
    * stays within 250 px of text; the code is never cut */
   for (k = (int)strlen(M.r_host) - 1; M.r_code[0] && k >= 1 && UI.text_w(a) > 250; k--)
      snprintf(a, sizeof(a), "Joining %s " DOT " %.*s...", M.r_code, k, M.r_host);
   w = 7 + 7 + 5 + UI.text_w(a) + 8;
   framed(UIP_ROUND3, UIP_ROUND3_LINE, 460 - w, 38, w, 20, K->panel, 240, K->line2, 255);
   UI2.piece(UIP_DOT7, 460 - w + 7, 45, K->wait, 255);
   UI.text(460 - w + 19, 39, a, K->ink);
   if (shown != 2)
      return 1;
   if (M.r_word[0] && UI2.cover(M.r_word, 36, x, 72, 255))
      UI2.box(UIP_ROUND2_LINE, x - 1, 71, 38, 38, K->shadow, 255);
   else
      UI2.box(UIP_ROUND3_LINE, x, 72, 36, 36, K->ink3, 255);
   for (k = 0; k < 3; k++)
      UI2.piece(UIP_DOT4, x + 45 + 8 * k, 88, K->wait,
                k == ph ? 255 : k == (ph + 2) % 3 ? 165 : 90);
   cover(x + 74, 72, 36, M.r_game, 255);
   return 1;
}

/* A card over the list (the partner left, another version, a failure): the
 * scrim, the shadow, the panel, a status dot by its title. */
static void draw_card(const online_mm_in *in, online_mm_out *out)
{
   char a[160];
   int y = 72;
   (void)in;
   UI.rect(0, 0, 480, 252, K->scrim, 168);
   UI2.box(UIP_SHADOW, 49, 57, 382, 180, K->black, 200);
   framed(UIP_ROUND10, UIP_ROUND10_LINE, 56, 60, 368, 166, K->panel, 255, K->line2, 255);
   UI2.piece(UIP_DOT7, 72, 81, M.modal == MOD_LEFT ? K->wait : K->bad, 255);
   if (M.modal == MOD_LEFT)
   {
      UI.text_hd(86, y, "Your partner left", K->ink);
      snprintf(a, sizeof(a), "%s closed the room before the two PSPs finished "
               "linking.", M.note_nick[0] ? M.note_nick : "The host");
      y = wrap(72, 104, 336, a, K->ink2, 0, 2);
      wrap(72, y + 5, 336, "Nothing was sent or received. Your game is exactly "
           "as you left it.", K->ink3, 0, 2);
   }
   else if (M.modal == MOD_VERSION)
   {
      UI.text_hd(86, y, "Another GBAdhoc version", K->ink);
      snprintf(a, sizeof(a), "%s's PSP runs another version of GBAdhoc than "
               "this one.", M.note_nick[0] ? M.note_nick : "The host");
      y = wrap(72, 104, 336, a, K->ink2, 0, 2);
      wrap(72, y + 5, 336, "Both PSPs must run the same version to link. Update "
           "the older one, then try again.", K->ink3, 0, 2);
   }
   else
   {
      UI.text_hd(86, y, "The PSPs did not link", K->ink);
      y = wrap(72, 104, 336, M.note, K->ink2, 0, 2);
      wrap(72, y + 5, 336, "Your game is exactly as you left it.", K->ink3, 0, 2);
   }
   if (M.modal == MOD_VERSION)
      button(240 - button_w("\x81 Open rooms") / 2, 192, "\x81 Open rooms", 1, 1);
   else
   {
      int w2 = button_w("Open rooms"), w1 = button_w("\x81 Find another partner");
      button(408 - w2 - 12 - w1, 192, "\x81 Find another partner", M.msel == 0, M.msel == 0);
      button(408 - w2, 192, "Open rooms", M.msel == 1, M.msel == 1);
   }
   out->footer = s_foot_card;
}

/* ---- one menu frame ---------------------------------------------------------- */
#define E(b) (in->edges & (b))
#define K_UP     0x0010u
#define K_RIGHT  0x0020u
#define K_DOWN   0x0040u
#define K_LEFT   0x0080u
#define K_L      0x0100u
#define K_R      0x0200u
#define K_TRI    0x1000u
#define K_O      0x2000u
#define K_X      0x4000u
#define K_SQ     0x8000u

static void act_join(online_mm_out *out, const char *code)
{
   out->act = OL_MM_JOIN;
   memcpy(out->code, code, 4);
   out->code[4] = 0;
   evt("mm_pick code=%.4s", code);
}

void mm_frame(const online_mm_in *in, online_mm_out *out)
{
   int empty;
   memset(out, 0, sizeof(*out));
   K = in->light ? &INK_DAY : &INK_NIGHT;
   g_light = in->light;
   if (M.scr == S_AUTO)
   {
      /* Open rooms' pick, right after the boot: today's Join, nothing drawn
       * (the EBOOT's LINKING screen follows at once); a pick with no code is
       * a game to host: today's Host (Create room), its link type in code */
      M.scr = S_LIST;
      out->crumb = "";
      if (M.r_code[0])
         act_join(out, M.r_code);
      else
      {
         out->act = OL_MM_HOST;
         out->code[0] = M.r_mode == 1 ? 'A' : 'C';
         evt("mm_rooms_host game=%s mode=%d", M.r_game, M.r_mode);
      }
      return;
   }
   if (M.rcard && M.modal)
   {
      if (E(K_LEFT | K_RIGHT))
         M.msel = !M.msel;
      if (E(K_O))
      {
         M.modal = MOD_NONE;
         M.rcard = 0;
         out->act = OL_MM_RESUME;
      }
      else if (E(K_X))
      {
         M.modal = MOD_NONE;
         M.rcard = 0;
         if (M.msel == 1)
         {
            out->act = OL_MM_HOST;   /* a room of this game, announced */
            out->ticket = 0;
         }
         else
         {
            /* the room list of this game (its ident is the session's) */
            memcpy(M.me.game, C.who.game, 4);
            memcpy(M.me.rom_id, C.who.rom_id, 4);
            M.me.mode = C.who.mode;
            M.who = C.who;
            M.scr = S_LIST;
            M.lst = L_WAIT;
            list_ask(0, 0);
         }
      }
      if (M.modal)
      {
         draw_rcard(out);
         return;
      }
      if (out->act)
         return;
   }
   out->crumb = M.scr == S_LIST ? "Find a match" : "Quick match";
   poll();
   empty = M.lst == L_OK && M.rooms.total == 0;
   /* ---- input ---- */
   if (M.modal)
   {
      if (E(K_LEFT | K_RIGHT) && M.modal != MOD_VERSION)
         M.msel = !M.msel;
      if (E(K_O))
         M.modal = MOD_NONE;
      else if (E(K_X))
      {
         int find = M.modal != MOD_VERSION && M.msel == 0;
         M.modal = MOD_NONE;
         if (find)
            queue_start();
         else
            list_ask(M.page, 0);
      }
   }
   else if (M.scr == S_SEARCH)
   {
      if (E(K_O) || E(K_TRI))
      {
         queue_cancel();
         M.scr = S_LIST;
         list_ask(0, 0);
      }
   }
   else if (M.scr == S_FOUND)
   {
      if (E(K_O))
      {
         /* a found partner turned down: the ticket goes, the list comes */
         sock_send(mm_req_cancel(M.buf, next_nonce(), M.ticket));
         M.scr = S_LIST;
         list_ask(0, 0);
      }
      else if (++M.found_k > MM_FOUND_FRAMES)
      {
         if (M.found_host)
         {
            out->act = OL_MM_HOST;
            out->ticket = M.ticket;
         }
         else
            act_join(out, M.found_code);
         M.scr = S_LIST;
      }
   }
   else if (M.lst == L_NONE)
   {
      if (E(K_O))
         out->act = OL_MM_BACK;
      else if (E(K_SQ))
      {
         M.lst = L_WAIT;
         list_ask(0, 0);
      }
   }
   else if (empty)
   {
      if (E(K_LEFT | K_RIGHT))
         M.msel = !M.msel;
      if (E(K_O))
         out->act = OL_MM_BACK;
      else if (E(K_SQ))
         list_ask(0, 0);
      else if (E(K_TRI) || (E(K_X) && M.msel == 0))
         queue_start();
      else if (E(K_X))
      {
         out->act = OL_MM_HOST;      /* Create a room: random code, announced */
         out->ticket = 0;
      }
   }
   else
   {
      if (E(K_O))
         out->act = OL_MM_BACK;
      else if (M.lst == L_OK)
      {
         if (E(K_UP) && M.rooms.n)
            M.sel = (M.sel + M.rooms.n - 1) % M.rooms.n;
         if (E(K_DOWN) && M.rooms.n)
            M.sel = (M.sel + 1) % M.rooms.n;
         if (E(K_R) && M.page + 1 < M.rooms.pages)
            list_ask((uint8_t)(M.page + 1), 0);
         if (E(K_L) && M.page > 0)
            list_ask((uint8_t)(M.page - 1), 0);
         if (E(K_SQ))
            list_ask(M.page, 0);
         if (E(K_TRI))
            queue_start();
         else if (E(K_X) && M.sel < M.rooms.n)
         {
            const mm_row *r = &M.rooms.row[M.sel];
            snprintf(M.note_nick, sizeof(M.note_nick), "%s", r->host);
            if (r->compat == MM_COMPAT_VERSION)
            {
               M.modal = MOD_VERSION;
               M.msel = 0;
            }
            else if (r->compat != MM_COMPAT_GAME)   /* that one cannot link */
               act_join(out, r->code);
         }
      }
   }
   /* ---- drawing ---- */
   out->crumb = M.scr == S_LIST ? "Find a match" : "Quick match";
   if (M.scr == S_SEARCH)
      draw_search(in, out);
   else if (M.scr == S_FOUND)
      draw_found(in, out);
   else if (M.lst == L_NONE)
      draw_none(in, out);
   else if (M.lst == L_OK && M.rooms.total == 0)
      draw_empty(in, out);
   else
      draw_list(in, out);
   if (M.modal)
   {
      draw_card(in, out);
      out->crumb = "Find a match";
   }
}

/* The Online screen's side panel: players around this game, once a list
 * came; and the Find-a-match row's value. */
/* v9: Open rooms' part of this module (online_link.h online_mm_ext), the
 * answer to panel(NULL) */
static const online_gw s_gw = {
   mm_gw_up, mm_gw_nonce, mm_gw_send, mm_gw_recv, mm_gw_me_v, mm_rooms_pick
};
static const online_mm_ext s_ext = { sizeof(online_mm_ext), &s_gw, mm_rooms_loading };

const char *mm_panel(const online_mm_in *in)
{
   static char v[32];
   char a[48];
   unsigned around;
   if (!in)
      return (const char *)&s_ext;
   poll();
   if (M.lst != L_OK)
      return M.lst == L_NONE ? "no list here" : "";
   if (now_us() >= M.refresh_us && M.req_type == 0)
      list_ask(0, 0);
   around = (unsigned)M.rooms.total + M.rooms.looking;
   K = in->light ? &INK_DAY : &INK_NIGHT;
   g_light = in->light;
   net_chip(in);
   UI2.picture(0, g_light, 342, 73, 0, 0, 255);   /* the moon behind the count */
   snprintf(a, sizeof(a), "%u", around);
   hd_center(398, 100, a, K->ink);
   text_center(398, 126, around == 1 ? "player around" : "players around", K->ink);
   text_center(398, 142, "for your game", K->ink);
   snprintf(a, sizeof(a), "%u hosting", M.rooms.total);
   text_center(398, 190, a, K->ink3);
   snprintf(a, sizeof(a), "%u in quick match", M.rooms.looking);
   text_center(398, 206, a, K->ink3);
   snprintf(v, sizeof(v), "%u room%s open", M.rooms.total, M.rooms.total == 1 ? "" : "s");
   return v;
}
