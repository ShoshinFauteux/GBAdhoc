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

extern const online_host *g_ol_host;
extern const online_ui *g_ol_ui;

/* Timers (PROTOCOL v1, client rules) */
#define MM_TRY_US      500000ull   /* a request is sent again after 500 ms ... */
#define MM_TRIES       3           /* ... 3 times: no answer in ~1.5 s = no list */
#define MM_QUEUE_US    2000000ull  /* QUEUE keep-alive */
#define MM_ANNOUNCE_US 10000000ull /* ANNOUNCE while the room waits */
#define MM_REFRESH_US  15000000ull /* the list on screen asks again */
#define MM_FOUND_FRAMES 45         /* "Partner found" before the Create / Join */

enum { S_LIST, S_SEARCH, S_FOUND };            /* the screen */
enum { MOD_NONE, MOD_LEFT, MOD_VERSION, MOD_FAIL };  /* a card over it */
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

static void sock_send(size_t len)
{
   struct sockaddr_in a;
   int n;
   if (M.fd < 0 || !M.ip)
      return;
   memset(&a, 0, sizeof(a));
   a.sin_family = AF_INET;
   a.sin_addr.s_addr = M.ip;
   a.sin_port = htons(M.port);
   n = (int)sceNetInetSendto(M.fd, M.buf, len, 0, (struct sockaddr *)&a, sizeof(a));
   if (n < 0)
      evt("mm_error stage=sendto type=%u rc=0x%08X errno=%d", M.buf[5],
          (unsigned)n, sceNetInetGetErrno());
}

static uint32_t next_nonce(void)
{
   M.nonce = M.nonce * 1103515245u + 12345u + (uint32_t)now_us();
   return M.nonce ? M.nonce : 1u;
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
   M.port = (uint16_t)(C.port ? C.port : relay_port + MM_PORT_OFFSET);
}

void mm_config(const online_mm_cfg *mm)
{
   C = *mm;
}

int mm_announcing(void) { return C.announce; }

/* ---- the host's room ------------------------------------------------------- */
void mm_host_up(uint32_t ip, uint16_t relay_port, const char *code)
{
   me_take(ip, relay_port);
   if (sock_open() != 0)
      return;
   memcpy(M.ann_code, code, 4);
   M.ann_ticket = C.ticket;
   M.ann = 1;
   announce_send();
   evt("mm_announce code=%.4s ticket=%08X port=%u", code, (unsigned)M.ann_ticket,
       (unsigned)M.port);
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

void mm_failed(const char *why)
{
   M.scr = S_LIST;
   M.msel = 0;
   M.modal = MOD_NONE;
   if (why && !strcmp(why, "cancelled"))
      return;
   /* the relay's "no room"/"room not found": the host left before the
    * link formed.  Anything else is a plain failure card. */
   M.modal = why && (strstr(why, "room") || strstr(why, "not found")) ? MOD_LEFT
                                                                     : MOD_FAIL;
   snprintf(M.note, sizeof(M.note), "%s", why ? why : "");
   evt("mm_failed why=\"%s\" card=%d", M.note, M.modal);
   M.refresh_us = 0;               /* the list is stale: ask again */
}

/* ---- drawing helpers ------------------------------------------------------- */
#define UI (*g_ol_ui)
#define C_GREEN 0x9E27u             /* #9BC53D */
#define C_AMBER 0xED89u             /* #E8B04A */
#define C_RED   0xE287u             /* #E5533D */
#define C_CREAM 0xF759u             /* #F2E8C9 */
#define C_INK   0x18E3u             /* #1C1C1C */
#define BODY_Y  44
#define FOOT_Y  252

static void dot(int x, int y, uint16_t c)
{
   if (UI.disc)
      UI.disc((float)x, (float)y, 3.0f, c, 255);
   else
      UI.rect(x - 2, y - 2, 5, 5, c, 255);
}

/* A pill: rounded ends when discs exist.  filled = solid, else outline. */
static void pill(int x, int y, int w, int h, uint16_t c, int alpha, int filled)
{
   int r = h / 2;
   if (UI.disc)
   {
      UI.disc((float)(x + r), (float)y + h / 2.0f, (float)r, c, alpha);
      UI.disc((float)(x + w - r), (float)y + h / 2.0f, (float)r, c, alpha);
      UI.rect(x + r, y, w - 2 * r, h, c, alpha);
   }
   else
      UI.rect(x, y, w, h, c, alpha);
   (void)filled;
}

/* A pill with a label (and a glyph before it): selected = cream, else dark
 * with a light outline.  Returns its width. */
static int button(int x, int y, const char *label, int sel, const online_mm_in *in)
{
   int w = UI.text_w(label) + 20, h = 20;
   if (sel)
   {
      pill(x - 2, y - 2, w + 4, h + 4, in->sel, 255, 1);
      pill(x, y, w, h, C_CREAM, 255, 1);
      UI.text(x + 10, y + 2, label, C_INK);
   }
   else
   {
      pill(x, y, w, h, in->dim, 255, 1);
      pill(x + 1, y + 1, w - 2, h - 2, in->light ? 0xFFFF : 0x0000, 255, 1);
      UI.text(x + 10, y + 2, label, in->sel);
   }
   return w;
}

static void text_center(int cx, int y, const char *s, uint16_t c)
{
   UI.text(cx - UI.text_w(s) / 2, y, s, c);
}

static void hd_center(int cx, int y, const char *s, uint16_t c)
{
   UI.text_hd(cx - UI.text_hd_w(s) / 2, y, s, c);
}

/* Up to `lines` lines of `s` wrapped to w px at x (centred when cx), from y;
 * returns the y after the last. */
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
      y += 16;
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

static const char *long_title(const char *code, char *out, size_t cap)
{
   const char *t = link_game_title(code);
   char c4[5];
   if (t)
      return t;
   if (code == M.who.game && M.who.title[0])
      return M.who.title;
   memcpy(c4, code, 4);
   c4[4] = 0;
   snprintf(out, cap, "Game %s", c4);
   return out;
}

/* The adapter's link group (the lobby's links_with): Emerald, FireRed and
 * LeafGreen trade with each other.  Cable rooms link only with the same
 * cartridge. */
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

/* A cartridge tile: the game's colour and its initial (no box art on the
 * stick for other players' games). */
static uint16_t game_colour(const char *code)
{
   if (!memcmp(code, "BPE", 3)) return 0x2C8Au;   /* emerald */
   if (!memcmp(code, "BPR", 3)) return 0xC924u;   /* fire red */
   if (!memcmp(code, "BPG", 3)) return 0x5D46u;   /* leaf green */
   if (!memcmp(code, "AXV", 3)) return 0xB0C4u;   /* ruby */
   if (!memcmp(code, "AXP", 3)) return 0x2AD5u;   /* sapphire */
   return (uint16_t)(0x4208u + ((code[0] * 31u + code[1] * 7u + code[2]) & 0x3Fu) * 0x0421u);
}

static void tile(int x, int y, const char *code, int dim, const online_mm_in *in)
{
   char ch[2];
   const char *t = link_game_title(code);
   if (t && !strncmp(t, "Pokemon ", 8))
      t += 8;
   ch[0] = t ? t[0] : code[0] ? code[0] : '?';
   ch[1] = 0;
   UI.rect(x, y, 22, 28, dim ? in->dim : game_colour(code), dim ? 120 : 255);
   UI.rect(x + 2, y + 2, 18, 5, 0xFFFF, 60);
   text_center(x + 11, y + 8, ch, 0xFFFF);
}

/* The room code as four tiles, right edge at xr. */
static void code_tiles(int xr, int y, const char *code, int dim)
{
   int i;
   for (i = 0; i < 4; i++)
   {
      char ch[2] = { code[i], 0 };
      int x = xr - (4 - i) * 17;
      UI.rect(x, y, 15, 18, C_CREAM, dim ? 70 : 255);
      text_center(x + 8, y + 1, ch, dim ? 0x8C71u : C_INK);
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
      n += snprintf(out + n, cap - (size_t)n, " - %s", k);
   if (r->region[0] && strcmp(r->region, "--") && n < (int)cap)
      n += snprintf(out + n, cap - (size_t)n, " - %s", r->region);
   if (n < (int)cap)
      snprintf(out + n, cap - (size_t)n, " - %s", r->mode ? "Adapter" : "Cable");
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

/* The night sky behind the waiting screens: a moon, a darker band low down. */
static void sky(const online_mm_in *in)
{
   if (UI.disc)
      UI.disc(240.0f, 96.0f, 54.0f, in->light ? 0x0000 : 0xFFFF, 14);
   UI.rect(0, 196, 480, 56, 0x0000, in->light ? 10 : 60);
}

/* ---- the screens ------------------------------------------------------------ */
static const char *s_foot_list =
   "\x81 join   \x7F quick match   \x82 refresh   \x80 back";
static const char *s_foot_sel = "\x81 select   \x82 refresh   \x80 back";
static const char *s_foot_none = "\x82 try again   \x80 back";
static const char *s_foot_search = "\x80 cancel   \x7F see open rooms";
static const char *s_foot_found = "\x80 cancel";
static const char *s_foot_card = "\x81 select   \x80 back";
static const char *s_foot_back = "\x80 back";

static void draw_list(const online_mm_in *in, online_mm_out *out)
{
   char a[64], b[64], g[48];
   int i, y = 66, x, lw;
   const mm_rooms *R = &M.rooms;
   out->footer = s_foot_list;
   /* the line under the header: how many, how many looking, Quick match */
   if (M.lst != L_OK)
   {
      spinner(240, 122, in->sel);
      text_center(240, 140, "Looking for open rooms...", in->dim);
      out->footer = s_foot_back;
      return;
   }
   snprintf(a, sizeof(a), "%u room%s", R->total, R->total == 1 ? "" : "s");
   UI.text(18, 46, a, in->sel);
   snprintf(b, sizeof(b), " can link with your %s", short_title(M.who.game, g, sizeof(g)));
   UI.text(18 + UI.text_w(a), 46, b, in->dim);
   lw = 18 + UI.text_w(a) + UI.text_w(b);
   x = 460 - UI.text_w("\x7F Quick match") - 20;
   pill(x, 44, UI.text_w("\x7F Quick match") + 20, 20, in->dim, 255, 0);
   pill(x + 1, 45, UI.text_w("\x7F Quick match") + 18, 18, in->light ? 0xFFFF : 0x0000, 255, 0);
   UI.text(x + 10, 46, "\x7F Quick match", in->sel);
   /* how many wait in quick match: on this line when it fits, else under
    * the rows (the PSP's font is wider than the design's) */
   snprintf(a, sizeof(a), "%u looking now", R->looking);
   if (lw + UI.text_w(a) + 20 < x)
      UI.text(x - 10 - UI.text_w(a), 46, a, in->dim);
   else
      UI.text(18, FOOT_Y - 18, a, in->dim);
   for (i = 0; i < R->n; i++, y += 32)
   {
      const mm_row *r = &R->row[i];
      int sel = i == M.sel && !M.modal, ver = r->compat == MM_COMPAT_VERSION;
      int other = r->compat == MM_COMPAT_GAME;    /* A2: same build, no link */
      if (sel)
      {
         UI.rect(0, y - 1, 470, 31, in->accent, 40);
         UI.rect(0, y - 1, 4, 31, in->accent, 255);
         if (UI.seen_band)
            UI.seen_band(y - 1, 31);
      }
      tile(16, y, r->game, 0, in);
      UI.text(46, y - 1, long_title(r->game, g, sizeof(g)), sel ? in->sel : in->item);
      row_sub(a, sizeof(a), r);
      UI.text(46, y + 14, a, in->dim);
      if (ver)
         UI.text(392 - UI.text_w("Other version") - 8, y + 6, "Other version", C_AMBER);
      else if (other)
         UI.text(384 - UI.text_w("Different game"), y + 6, "Different game", in->dim);
      else
      {
         unsigned w = r->wait_s + (unsigned)((now_us() - M.list_us) / 1000000ull);
         wait_text(b, sizeof(b), w > 65535u ? 65535u : w);
         UI.text(384 - UI.text_w(b), y + 6, b, in->dim);
         dot(384 - UI.text_w(b) - 8, y + 14, C_GREEN);
      }
      code_tiles(460, y + 5, r->code, ver || other);
   }
   if (!R->n && R->total)
      text_center(240, 120, "This page is empty now.", in->dim);
   /* the other games, greyed, on the last page */
   if (M.have_others && M.others.total > R->total && R->n <= 3)
   {
      unsigned more = (unsigned)M.others.total - R->total;
      int k;
      y += 2;
      snprintf(a, sizeof(a), "OTHER GAMES - %u ROOM%s - CAN'T LINK WITH %s", more,
               more == 1 ? "" : "S", short_title(M.who.game, g, sizeof(g)));
      for (k = 0; a[k]; k++)
         if (a[k] >= 'a' && a[k] <= 'z')
            a[k] = (char)(a[k] - 32);
      UI.text(18, y, a, in->dim);
      UI.rect(18 + UI.text_w(a) + 8, y + 8, 452 - (18 + UI.text_w(a) + 8), 1, in->dim, 120);
      y += 20;
      for (k = 0; k < M.others.n && y < FOOT_Y - 30; k++)
      {
         const mm_row *r = &M.others.row[k];
         int j, mine = 0;
         for (j = 0; j < R->n; j++)
            mine |= !memcmp(R->row[j].code, r->code, 4);
         if (mine || r->compat == MM_COMPAT_YES || r->compat == MM_COMPAT_VERSION)
            continue;
         tile(16, y, r->game, 1, in);
         UI.text(46, y - 1, long_title(r->game, g, sizeof(g)), in->dim);
         row_sub(a, sizeof(a), r);
         UI.text(46, y + 14, a, in->dim);
         UI.text(384 - UI.text_w("Different game"), y + 6, "Different game", in->dim);
         code_tiles(460, y + 5, r->code, 1);
         y += 32;
      }
   }
   if (R->pages > 1)
   {
      snprintf(a, sizeof(a), "L/R page %u/%u", R->page + 1u, R->pages);
      UI.text(460 - UI.text_w(a), FOOT_Y - 18, a, in->dim);
   }
}

static void draw_empty(const online_mm_in *in, online_mm_out *out)
{
   char a[120], g[48];
   int w1, w2, x;
   sky(in);
   hd_center(240, 92, "No rooms open right now", in->sel);
   snprintf(a, sizeof(a), "Nobody is hosting %s at the moment.", group_or(g, sizeof(g)));
   wrap(240, 120, 440, a, in->dim, 1, 2);
   w1 = UI.text_w("\x81 Quick match") + 20;
   w2 = UI.text_w("Create a room") + 20;
   x = 240 - (w1 + w2 + 12) / 2;
   button(x, 156, "\x81 Quick match", M.msel == 0, in);
   button(x + w1 + 12, 156, "Create a room", M.msel == 1, in);
   out->footer = s_foot_sel;
}

static void draw_none(const online_mm_in *in, online_mm_out *out)
{
   sky(in);
   hd_center(240, 92, "No room list on this server", in->sel);
   wrap(240, 122, 420, "Join with code still works: ask a friend for the four "
        "letters their PSP shows.", in->dim, 1, 2);
   out->footer = s_foot_none;
}

static void draw_search(const online_mm_in *in, online_mm_out *out)
{
   char a[120], g[48];
   unsigned s = (unsigned)((now_us() - M.q_t0) / 1000000ull);
   int k, x;
   sky(in);
   tile(196, 60, M.who.game, 0, in);
   for (k = 0; k < 3; k++)
      dot(228 + k * 8, 74, k == (int)((now_us() / 300000ull) % 3u) ? C_AMBER : in->dim);
   UI.rect(258, 60, 26, 28, in->dim, 255);
   UI.rect(259, 61, 24, 26, in->light ? 0xFFFF : 0x0000, 255);
   text_center(271, 66, "?", in->dim);
   hd_center(240, 102, "Looking for a partner", in->sel);
   snprintf(a, sizeof(a), "The first player with %s links with you.", group_or(g, sizeof(g)));
   wrap(240, 130, 440, a, in->dim, 1, 1);
   snprintf(a, sizeof(a), "Searching - %u:%02u", s / 60, s % 60);
   x = 240 - (UI.text_w(a) + 28 + 12 + UI.text_w("Nothing to press") + 20) / 2;
   pill(x, 154, UI.text_w(a) + 28, 20, C_AMBER, 70, 1);
   dot(x + 10, 164, C_AMBER);
   UI.text(x + 18, 156, a, C_AMBER);
   x += UI.text_w(a) + 28 + 12;
   pill(x, 154, UI.text_w("Nothing to press") + 20, 20, in->dim, 90, 1);
   UI.text(x + 10, 156, "Nothing to press", in->sel);
   if (M.qs.looking > 1)
   {
      snprintf(a, sizeof(a), "%u players looking for this game", M.qs.looking);
      text_center(240, 182, a, in->dim);
   }
   out->footer = s_foot_search;
}

static void draw_found(const online_mm_in *in, online_mm_out *out)
{
   char a[64];
   int w = 96, k = M.found_k > MM_FOUND_FRAMES ? MM_FOUND_FRAMES : M.found_k;
   sky(in);
   tile(196, 60, M.who.game, 0, in);
   UI.rect(222, 73, 36, 2, C_GREEN, 255);
   dot(222, 74, C_GREEN);
   dot(258, 74, C_GREEN);
   UI.rect(262, 60, 22, 28, in->dim, 255);
   text_center(273, 66, "?", 0xFFFF);
   hd_center(240, 102, "Partner found", in->sel);
   if (M.found_host)
      snprintf(a, sizeof(a), "This PSP opens the room");
   else
      snprintf(a, sizeof(a), "Room %s", M.found_code);
   text_center(240, 130, a, in->item);
   pill(126, 154, UI.text_w("Linking the two PSPs") + 28, 20, C_GREEN, 60, 1);
   dot(136, 164, C_GREEN);
   UI.text(144, 156, "Linking the two PSPs", C_GREEN);
   UI.rect(126 + UI.text_w("Linking the two PSPs") + 40, 163, w, 3, in->dim, 120);
   UI.rect(126 + UI.text_w("Linking the two PSPs") + 40, 163, w * k / MM_FOUND_FRAMES, 3,
           0xFFFF, 255);
   out->footer = s_foot_found;
}

/* A card over the list (the partner left, another version, a failure). */
static void draw_card(const online_mm_in *in, online_mm_out *out)
{
   char a[160];
   int y = 70;
   uint16_t dc = M.modal == MOD_LEFT ? C_AMBER : C_RED;
   UI.rect(0, 0, 480, 272, 0x0000, 150);
   UI.rect(62, 54, 356, 152, in->dim, 255);
   UI.rect(63, 55, 354, 150, in->light ? 0xFFFF : 0x10A2, 255);
   dot(80, y + 10, dc);
   if (M.modal == MOD_LEFT)
   {
      UI.text_hd(90, y, "Your partner left", in->sel);
      snprintf(a, sizeof(a), "%s closed the room before the two PSPs finished "
               "linking.", M.note_nick[0] ? M.note_nick : "The host");
      y = wrap(76, y + 28, 330, a, in->item, 0, 2);
      wrap(76, y + 4, 330, "Nothing was sent or received. Your game is exactly "
           "as you left it.", in->dim, 0, 2);
   }
   else if (M.modal == MOD_VERSION)
   {
      UI.text_hd(90, y, "Another GBAdhoc version", in->sel);
      snprintf(a, sizeof(a), "%s's PSP runs another version of GBAdhoc than "
               "this one.", M.note_nick[0] ? M.note_nick : "The host");
      y = wrap(76, y + 28, 330, a, in->item, 0, 2);
      wrap(76, y + 4, 330, "Both PSPs must run the same version to link. Update "
           "the older one, then try again.", in->dim, 0, 2);
   }
   else
   {
      UI.text_hd(90, y, "The PSPs did not link", in->sel);
      y = wrap(76, y + 28, 330, M.note, in->item, 0, 2);
      wrap(76, y + 4, 330, "Your game is exactly as you left it.", in->dim, 0, 2);
   }
   if (M.modal == MOD_VERSION)
      button(240 - (UI.text_w("\x81 Open rooms") + 20) / 2, 176, "\x81 Open rooms", 1, in);
   else
   {
      int w1 = UI.text_w("\x81 Find another partner") + 20;
      button(406 - w1 - 12 - UI.text_w("Open rooms") - 20, 176,
             "\x81 Find another partner", M.msel == 0, in);
      button(406 - UI.text_w("Open rooms") - 20, 176, "Open rooms", M.msel == 1, in);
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
   out->crumb = M.scr == S_LIST ? "FIND A MATCH" : "QUICK MATCH";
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
   /* the design's dark page over the game (the menu's scrim lets it show) */
   UI.rect(0, 0, 480, 272, in->light ? 0xF79Eu : 0x0841u, 220);
   out->crumb = M.scr == S_LIST ? "FIND A MATCH" : "QUICK MATCH";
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
      out->crumb = "FIND A MATCH";
   }
}

/* The Online screen's side panel: players around this game, once a list
 * came; and the Find-a-match row's value. */
const char *mm_panel(const online_mm_in *in)
{
   static char v[32];
   char a[48];
   unsigned around;
   poll();
   if (M.lst != L_OK)
      return M.lst == L_NONE ? "no list here" : "";
   if (now_us() >= M.refresh_us && M.req_type == 0)
      list_ask(0, 0);
   around = (unsigned)M.rooms.total + M.rooms.looking;
   if (UI.disc)
      UI.disc(402.0f, 132.0f, 56.0f, in->light ? 0x0000 : 0xFFFF, 22);
   snprintf(a, sizeof(a), "%u", around);
   hd_center(402, 102, a, in->sel);
   text_center(402, 128, around == 1 ? "player around" : "players around", in->sel);
   text_center(402, 144, "for your game", in->sel);
   snprintf(a, sizeof(a), "%u hosting", M.rooms.total);
   text_center(402, 194, a, in->dim);
   snprintf(a, sizeof(a), "%u in quick match", M.rooms.looking);
   text_center(402, 210, a, in->dim);
   snprintf(v, sizeof(v), "%u room%s open", M.rooms.total, M.rooms.total == 1 ? "" : "s");
   return v;
}
