/* br.c -- OPEN ROOMS, gbadhoc_rooms.prx: the multiplayer game list that R
 * opens in the game list (online_link.h, online_rooms_link; docs/OPEN-ROOMS.md).
 *
 * WHAT IT IS.  Every open room the lobby gateway lists (its scope 1: all
 * games), sorted into the rooms this PSP can join -- it has the game, under
 * roms/ -- and the others.  A picked room boots the game; the module keeps the
 * room, and the first menu frame after the boot joins it with today's Join
 * (the online module's mm.c, through online_gw.pick).  The screens follow the
 * shared design's browser specs (rooms, other, sheet, version, server, nogame,
 * empty), drawn with the EBOOT's baked pieces.
 *
 * THIS PSP'S GAMES.  Each ROM's header code (GBA 0xAC; GB/GBC the title's
 * first four bytes at 0x134, as online_psp_ident takes them), found by
 * walking roms/ a few entries a frame and kept in roms/.rooms-cache (one line
 * a ROM: size, code, console, path), so a second visit reads no headers.  The
 * catalogue lives in the EBOOT's heap while the list is open (the game list
 * is up: no game is loaded) and is freed when it closes.
 *
 * MATCHING.  A room's candidates are the ROMs with its code, and for an
 * Adapter room (or one whose link type the lobby does not know) of Emerald,
 * FireRed or LeafGreen also the rest of that link group.  A Cable room's
 * session compares the whole cartridge, so before the boot its candidate is
 * confirmed with the gateway (LIST scope 0 with that ROM's fingerprint: the
 * room is listed for it only if it is the same dump); on no answer the boot
 * goes ahead and the session's own check decides.
 *
 * The socket is the room list's (the online module's mm.c, through online_gw):
 * the gateway, its address and this console's ident come from mm_open_at.
 * Nothing here waits. */
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <psprtc.h>

#include "online_link.h"
#include "mm_wire.h"
#include "rooms.h"
#include "../../frontend-common/link_games.h"
#include "../ui_pak.h"

extern const online_host *g_ol_host;
extern const online_gw *g_gw;
extern const online_ui *g_ol_ui;
extern const online_ui2 *g_ol_ui2;

#define UI  (*g_ol_ui)
#define UI2 (*g_ol_ui2)
#define DOT "\x89"

#define BR_ROOMS     48          /* 8 pages of the gateway's 6 */
#define BR_ROMS      1024        /* the game list's own ceiling */
#define BR_POOL      (48 * 1024) /* the ROMs' paths */
#define BR_CAND      8
#define BR_DEPTH     3
#define BR_TRY_US    500000ull
#define BR_TRIES     3
#define BR_REFRESH_US 15000000ull
#define BR_RETRY_S   8           /* the server card tries again by itself */

/* the design's geometry (src/browser/gen.py) */
#define TOP     42
#define LIST_W  300
#define DIV_X   304
#define ROW_H   34
#define PX      396
#define LIST_BOT 242

enum { BR_L_WAIT, BR_L_OK, BR_L_NONE };
enum { BM_NONE, BM_SHEET, BM_VERSION, BM_NOGAME, BM_SERVER, BM_HOST, BM_HSHEET };

typedef struct
{
   uint32_t size;
   char     code[4];
   uint8_t  console;            /* fe_console_t */
   uint8_t  seen;               /* found by this walk */
   uint16_t name;               /* offset in the pool */
} br_rom;

typedef struct
{
   mm_row   r;
   int16_t  cand[BR_CAND];      /* ROM indices that can join it */
   uint8_t  ncand;
} br_room;

typedef struct
{
   SceUID   fd;
   int      len;                /* the relative path's length before it */
} br_dir;

static struct
{
   int open;
   char dir[160];
   /* the catalogue */
   br_rom  *rom;
   char    *pool;
   int      nrom;
   unsigned pool_used;
   int      scan;               /* 0 walking, 1 done */
   int      dirty;              /* the cache file is behind */
   br_dir   ds[BR_DEPTH + 1];
   int      depth;
   char     rel[256];
   /* the rooms */
   br_room  room[BR_ROOMS];
   int      nroom;
   int      order[BR_ROOMS];    /* the shown order: mine, then the others */
   int      nmine;
   int      lst;
   uint32_t req_nonce;
   int      req_tries, req_page, req_pages, req_live;
   uint64_t req_next_us, list_us, refresh_us, retry_at_us;
   br_room  acc[BR_ROOMS];      /* the pages of the request under way */
   int      nacc;
   uint8_t  buf[MM_REQ_LEN];
   void    *covers;             /* the cover cache (ui2.cover_ram), OL_COVER_POOL */
   /* the screen */
   int sel, top, modal, msel, cand, how;
   int confirm;                 /* the Cable confirm under way: its nonce's tries */
   uint32_t c_nonce;
   uint64_t c_next_us;
   uint8_t  c_id[4];
   char     ver[24];            /* this PSP's version (VERSION.txt) */
   int      light;
   int      usb;                /* v10: the list came up over USB (via PC) */
   /* v11: Host a game -- this PSP's games that link, the pick, its link type */
   int16_t  hlist[BR_ROMS];
   int      hn, hsel, htop, hcable;
} B;

/* tokens.json colour.night / colour.day, RGB565 (as mm.c's) */
typedef struct { uint16_t bg, panel, card, line, line2, ink, ink2, ink3, shadow,
                 btn, on_btn, ok, ok_text, wait, wait_text, bad, bad_text,
                 scrim, black; } br_ink;
static const br_ink INK_NIGHT = {
   0x0862, 0x10A3, 0x18E4, 0x2946, 0x39E9, 0xEF5C, 0xC619, 0x8C52, 0x0021,
   0xEF39, 0x18A6, 0x9DE1, 0xBEC9, 0xE5AB, 0xE5AB, 0xEAE8, 0xF44E, 0x0021, 0x0000 };
static const br_ink INK_DAY = {
   0xEF19, 0xF79C, 0xF79C, 0xD634, 0xB530, 0x2107, 0x41EB, 0x62EE, 0xB530,
   0x2929, 0xFF9C, 0x6CA2, 0x4301, 0xD4C3, 0x7A60, 0xB9C4, 0xA983, 0x2107, 0x0000 };
static const br_ink *K = &INK_NIGHT;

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

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int ends_ci(const char *s, const char *ext)
{
   size_t n = strlen(s), m = strlen(ext), i;
   if (n < m)
      return 0;
   for (i = 0; i < m; i++)
      if (lower((unsigned char)s[n - m + i]) != ext[i])
         return 0;
   return 1;
}

/* 0 GBA, 1 GB, 2 GBC, -1 not a ROM */
static int console_of(const char *name)
{
   return ends_ci(name, ".gba") ? 0 : ends_ci(name, ".gbc") ? 2 : ends_ci(name, ".gb") ? 1 : -1;
}

static const char *rom_name(int i) { return B.pool + B.rom[i].name; }

/* ---- the catalogue: roms/.rooms-cache ------------------------------------- */
static int hexv(int c)
{
   return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10
          : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static uint32_t hex32(const char *p, int n)
{
   uint32_t v = 0;
   while (n-- > 0)
   {
      int h = hexv((unsigned char)*p++);
      if (h < 0)
         return 0;
      v = v << 4 | (uint32_t)h;
   }
   return v;
}

static int rom_add(const char *rel, uint32_t size, const char code[4], int console, int seen)
{
   size_t n = strlen(rel) + 1;
   br_rom *r;
   if (B.nrom >= BR_ROMS || B.pool_used + n > BR_POOL)
      return -1;
   r = &B.rom[B.nrom];
   memcpy(B.pool + B.pool_used, rel, n);
   r->name = (uint16_t)(B.pool_used >> 0);
   B.pool_used += (unsigned)n;
   r->size = size;
   memcpy(r->code, code, 4);
   r->console = (uint8_t)console;
   r->seen = (uint8_t)seen;
   return B.nrom++;
}

static void cache_path(char *out, size_t cap)
{
   snprintf(out, cap, "%s/roms/.rooms-cache", B.dir);
}

/* Lines "SSSSSSSS CCCCCCCC N path": size and code in hex, the console. */
static void cache_load(void)
{
   char path[200], line[300];
   static char blk[2048];
   int n, k = 0, i;
   SceUID f;
   cache_path(path, sizeof(path));
   f = sceIoOpen(path, PSP_O_RDONLY, 0);
   if (f < 0)
      return;
   while ((n = sceIoRead(f, blk, sizeof(blk))) > 0)
      for (i = 0; i < n; i++)
      {
         char c = blk[i];
         if (c != '\n' && k < (int)sizeof(line) - 1)
         {
            line[k++] = c;
            continue;
         }
         line[k] = 0;
         if (k > 20 && line[8] == ' ' && line[17] == ' ' && line[19] == ' ')
         {
            uint32_t cv = hex32(line + 9, 8);
            char code[4] = { (char)(cv >> 24), (char)(cv >> 16), (char)(cv >> 8), (char)cv };
            rom_add(line + 20, hex32(line, 8), code, line[18] - '0', 0);
         }
         k = 0;
      }
   sceIoClose(f);
}

static void cache_save(void)
{
   char path[200], line[300];
   SceUID f;
   int i;
   cache_path(path, sizeof(path));
   f = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
   if (f < 0)
      return;
   for (i = 0; i < B.nrom; i++)
   {
      const br_rom *r = &B.rom[i];
      int n;
      if (!r->seen)
         continue;
      n = snprintf(line, sizeof(line), "%08X %02X%02X%02X%02X %d %s\n", (unsigned)r->size,
                   (unsigned char)r->code[0], (unsigned char)r->code[1],
                   (unsigned char)r->code[2], (unsigned char)r->code[3], r->console,
                   rom_name(i));
      if (n > 0 && n < (int)sizeof(line))
         sceIoWrite(f, line, (SceSize)n);
   }
   sceIoClose(f);
   B.dirty = 0;
}

static int cache_find(const char *rel, uint32_t size)
{
   int i;
   for (i = 0; i < B.nrom; i++)
      if (B.rom[i].size == size && !strcmp(rom_name(i), rel))
         return i;
   return -1;
}

/* The header code of roms/<rel>: 0 read, -1 not. */
static int header_code(const char *rel, int console, char code[4])
{
   char path[420];
   SceUID f;
   int ok;
   snprintf(path, sizeof(path), "%s/roms/%s", B.dir, rel);
   f = sceIoOpen(path, PSP_O_RDONLY, 0);
   if (f < 0)
      return -1;
   ok = sceIoLseek32(f, console == 0 ? 0xAC : 0x134, PSP_SEEK_SET) >= 0 &&
        sceIoRead(f, code, 4) == 4;
   sceIoClose(f);
   return ok ? 0 : -1;
}

static void classify(void);

/* A step of the walk: up to `budget` directory entries and 4 header reads. */
static void scan_step(int budget)
{
   int reads = 4;
   while (!B.scan && budget-- > 0)
   {
      SceIoDirent de;
      br_dir *d;
      int n;
      if (B.depth < 0)
      {
         int i, j = 0;
         /* done: the ROMs not found again leave the catalogue */
         for (i = 0; i < B.nrom; i++)
            if (B.rom[i].seen)
               B.rom[j++] = B.rom[i];
            else
               B.dirty = 1;
         B.nrom = j;
         B.scan = 1;
         if (B.dirty)
            cache_save();
         evt("br_scan roms=%d", B.nrom);
         classify();
         return;
      }
      d = &B.ds[B.depth];
      memset(&de, 0, sizeof(de));
      n = sceIoDread(d->fd, &de);
      if (n <= 0)
      {
         sceIoDclose(d->fd);
         B.rel[d->len > 0 ? d->len - 1 : 0] = 0;   /* drop the '/' too */
         B.depth--;
         continue;
      }
      if (de.d_name[0] == '.')
         continue;
      n = snprintf(B.rel + d->len, sizeof(B.rel) - (size_t)d->len, "%s", de.d_name);
      if (n <= 0 || d->len + n >= (int)sizeof(B.rel) - 2)
         continue;
      if (FIO_S_ISDIR(de.d_stat.st_mode))
      {
         char path[420];
         SceUID fd;
         if (B.depth + 1 > BR_DEPTH)
            continue;
         snprintf(path, sizeof(path), "%s/roms/%s", B.dir, B.rel);
         fd = sceIoDopen(path);
         if (fd < 0)
            continue;
         B.depth++;
         B.ds[B.depth].fd = fd;
         B.ds[B.depth].len = d->len + n + 1;
         B.rel[d->len + n] = '/';
         B.rel[d->len + n + 1] = 0;
      }
      else
      {
         int con = console_of(B.rel), i;
         char code[4];
         uint32_t size = (uint32_t)de.d_stat.st_size;
         if (con < 0)
            continue;
         i = cache_find(B.rel, size);
         if (i >= 0)
         {
            B.rom[i].seen = 1;
            continue;
         }
         if (reads-- <= 0)
         {
            /* this entry again next frame: the directory cannot unread, so
             * it is read now and counted as the budget's last */
            if (header_code(B.rel, con, code) == 0)
            {
               rom_add(B.rel, size, code, con, 1);
               B.dirty = 1;
            }
            return;
         }
         if (header_code(B.rel, con, code) == 0)
         {
            rom_add(B.rel, size, code, con, 1);
            B.dirty = 1;
         }
      }
   }
}

/* ---- matching ---------------------------------------------------------------- */
static int gen3(const char *c)
{
   return !memcmp(c, "BPE", 3) || !memcmp(c, "BPR", 3) || !memcmp(c, "BPG", 3);
}

/* The candidates of a room: the same code first, then (an Adapter room, or
 * one of unknown link type) the rest of Emerald / FireRed / LeafGreen. */
static void match(br_room *R)
{
   int i, pass;
   R->ncand = 0;
   if (!B.rom)
      return;
   for (pass = 0; pass < 2; pass++)
      for (i = 0; i < B.nrom && R->ncand < BR_CAND; i++)
      {
         const br_rom *m = &B.rom[i];
         int same = !memcmp(m->code, R->r.game, 4);
         if (pass == 0 ? same
                       : !same && R->r.mode != 0 && gen3(R->r.game) && gen3(m->code) &&
                            m->console == 0)
            R->cand[R->ncand++] = (int16_t)i;
      }
}

static void classify(void)
{
   int i, n = 0;
   for (i = 0; i < B.nroom; i++)
      match(&B.room[i]);
   for (i = 0; i < B.nroom; i++)
      if (B.room[i].ncand)
         B.order[n++] = i;
   B.nmine = n;
   for (i = 0; i < B.nroom; i++)
      if (!B.room[i].ncand)
         B.order[n++] = i;
   if (B.sel >= B.nroom)
      B.sel = B.nroom ? B.nroom - 1 : 0;
}

/* ---- the list: every page of scope 1 ---------------------------------------- */
static void list_send(void)
{
   B.req_nonce = g_gw->nonce();
   g_gw->send(B.buf, mm_req_list(B.buf, B.req_nonce, ((const mm_ident *)g_gw->me()), (uint8_t)B.req_page, 1));
   B.req_tries++;
   B.req_next_us = now_us() + BR_TRY_US;
}

static void list_ask(void)
{
   B.req_live = 1;
   B.req_page = 0;
   B.req_tries = 0;
   B.nacc = 0;
   list_send();
}

/* The Cable confirm: is the room listed for this ROM's fingerprint? */
static void confirm_send(void)
{
   mm_ident id = *(const mm_ident *)((const mm_ident *)g_gw->me());
   const br_room *R = &B.room[B.order[B.sel]];
   int r = R->cand[B.cand];
   memcpy(id.game, B.rom[r].code, 4);
   memcpy(id.rom_id, B.c_id, 4);
   id.mode = 0;
   B.c_nonce = g_gw->nonce();
   g_gw->send(B.buf, mm_req_list(B.buf, B.c_nonce, &id, 0, 0));
   B.c_next_us = now_us() + BR_TRY_US;
}

static void boot_out(online_br_out *out);

static void on_rooms(const uint8_t *b, int n, online_br_out *out)
{
   mm_rooms r;
   int i;
   if (mm_parse_rooms(b, (size_t)n, &r) != 0)
      return;
   if (B.confirm)
   {
      const br_room *R = &B.room[B.order[B.sel]];
      int ok = 0;
      for (i = 0; i < r.n; i++)
         ok |= !memcmp(r.row[i].code, R->r.code, 4) && r.row[i].compat != MM_COMPAT_VERSION;
      evt("br_confirm code=%s rom=%d ok=%d", R->r.code, R->cand[B.cand], ok);
      B.confirm = 0;
      if (ok)
         boot_out(out);
      else
         B.modal = BM_NOGAME;       /* this dump is not the host's */
      return;
   }
   for (i = 0; i < r.n && B.nacc < BR_ROOMS; i++)
   {
      /* a room already listed from an earlier page (the list moved) once */
      int j, dup = 0;
      for (j = 0; j < B.nacc; j++)
         dup |= !memcmp(B.acc[j].r.code, r.row[i].code, 4);
      if (!dup)
         B.acc[B.nacc++].r = r.row[i];
   }
   if (r.page + 1 < r.pages && r.page + 1 < (int)(BR_ROOMS / MM_ROWS_MAX))
   {
      B.req_page = r.page + 1;
      B.req_tries = 0;
      list_send();
      return;
   }
   /* the whole list: the selection stays on its room when it is still there */
   {
      char keep[5] = "";
      if (B.nroom && B.sel < B.nroom)
         memcpy(keep, B.room[B.order[B.sel]].r.code, 5);
      memcpy(B.room, B.acc, sizeof(br_room) * (size_t)B.nacc);
      B.nroom = B.nacc;
      classify();
      for (i = 0; keep[0] && i < B.nroom; i++)
         if (!memcmp(B.room[B.order[i]].r.code, keep, 4))
            B.sel = i;
   }
   B.req_live = 0;
   B.lst = BR_L_OK;
   B.list_us = now_us();
   B.refresh_us = B.list_us + BR_REFRESH_US;
   if (B.modal == BM_SERVER)
      B.modal = BM_NONE;
   evt("br_rooms total=%u n=%d mine=%d", r.total, B.nroom, B.nmine);
}

static void poll(online_br_out *out)
{
   uint64_t t = now_us();
   int n;
   uint32_t nonce;
   while ((n = g_gw->recv(B.buf, sizeof(B.buf))) > 0)
      if (mm_reply(B.buf, (size_t)n, &nonce) == MM_ROOMS &&
          ((B.req_live && nonce == B.req_nonce) || (B.confirm && nonce == B.c_nonce)))
         on_rooms(B.buf, n, out);
   if (B.req_live && t >= B.req_next_us)
   {
      if (B.req_tries < BR_TRIES)
         list_send();
      else
      {
         B.req_live = 0;
         if (B.lst != BR_L_OK || !B.nroom)
         {
            B.lst = BR_L_NONE;
            if (!B.modal || B.modal == BM_SERVER)
            {
               B.modal = BM_SERVER;
               B.msel = 0;
            }
         }
         B.retry_at_us = t + BR_RETRY_S * 1000000ull;
         evt("br_nolist tries=%d", B.req_tries);
      }
   }
   if (B.confirm && t >= B.c_next_us)
   {
      if (B.confirm < BR_TRIES)
      {
         B.confirm++;
         confirm_send();
      }
      else
      {
         /* no answer: the session's own check decides */
         B.confirm = 0;
         evt("br_confirm noanswer");
         boot_out(out);
      }
   }
   if (!B.req_live && !B.confirm)
   {
      if (B.lst == BR_L_NONE && t >= B.retry_at_us)
         list_ask();
      else if (B.lst == BR_L_OK && !B.modal && t >= B.refresh_us)
         list_ask();
   }
}

/* ---- drawing helpers (specs.py) ---------------------------------------------- */
static void framed(int fill, int line, int x, int y, int w, int h, uint16_t f, int fa,
                   uint16_t l, int la)
{
   UI2.box(fill, x, y, w, h, f, fa);
   UI2.box(line, x, y, w, h, l, la);
}

static void text_center(int cx, int y, const char *s, uint16_t c)
{
   UI.text(cx - UI.text_w(s) / 2, y, s, c);
}

static void text_right(int xr, int y, const char *s, uint16_t c)
{
   UI.text(xr - UI.text_w(s), y, s, c);
}

/* specs.chip: the paper slip right-aligned at `right`. */
static void chip(int right, int y, uint16_t dot, const char *s)
{
   int w = 7 + 7 + 5 + UI.text_w(s) + 8, x = right - w;
   framed(UIP_ROUND3, UIP_ROUND3_LINE, x, y, w, 20, K->panel, 240, K->line2, 255);
   UI2.piece(UIP_DOT7, x + 7, y + 7, dot, 255);
   UI.text(x + 19, y + 1, s, K->ink);
}

static int pill_w(const char *label, int icon)
{
   return 12 + (icon ? 20 : 0) + UI.text_w(label) + 12;
}

static int pill(int x, int y, const char *label, int icon, int primary, int focus)
{
   int w = pill_w(label, icon);
   if (focus)
      UI2.box(UIP_FOCUS13, x - 3, y - 3, w + 6, 26, K->ink, 255);
   if (primary)
      UI2.box(UIP_ROUND10, x, y, w, 20, K->btn, 255);
   else
      framed(UIP_ROUND10, UIP_ROUND10_LINE, x, y, w, 20, K->panel, 255, K->line2, 255);
   if (icon)
      UI2.piece(UIP_BTN_CROSS, x + 9, y + 3, primary ? K->on_btn : K->ink, 255);
   UI.text(x + (icon ? 29 : 12), y + 1, label, primary ? K->on_btn : K->ink);
   return w;
}

/* specs.two_pills, centred */
static void two_pills(int y, const char *a, const char *b)
{
   int wa = pill_w(a, 1), wb = pill_w(b, 0), x = (480 - wa - 12 - wb) / 2;
   pill(x, y, a, 1, 1, B.msel == 0);
   pill(x + wa + 12, y, b, 0, 0, B.msel == 1);
}

/* the same, three: the no-network screens' Try again / Use .. instead / Back */
static void three_pills(int y, const char *a, const char *b, const char *c)
{
   int wa = pill_w(a, 1), wb = pill_w(b, 0), wc = pill_w(c, 0),
       x = (480 - wa - wb - wc - 24) / 2;
   pill(x, y, a, 1, 1, B.msel == 0);
   pill(x + wa + 12, y, b, 0, 0, B.msel == 1);
   pill(x + wa + wb + 24, y, c, 0, 0, B.msel == 2);
}

/* One hint: a face button (the body face draws 0x7F..0x82 as the round
 * pieces, 15 px wide) or a glyph string, 5 px, the label. */
static int hint(int x, const char *icon, const char *label, int lit)
{
   int iw = (unsigned char)icon[0] >= 0x7F && (unsigned char)icon[0] <= 0x82 && !icon[1]
               ? 15 : UI.text_w(icon);
   UI.text(x, 252, icon, K->ink);
   UI.text(x + iw + 5, 252, label, lit ? K->ink : K->ink3);
   return iw + 5 + UI.text_w(label);
}

/* gen.py hints(): the strip, the hints from x 14, a figure at the right end */
static void hints(const char *const *it, int n, int lit_mask, const char *end)
{
   int i, x = 14;
   UI.rect(0, 247, 480, 25, K->bg, 205);
   UI.rect(0, 246, 480, 1, K->line, 255);
   for (i = 0; i < n; i++)
      x += hint(x, it[2 * i], it[2 * i + 1], lit_mask >> i & 1) + 14;
   if (end)
      text_right(466, 252, end, K->ink3);
}

/* gen.py head(): the logo, the name on its baseline, the chip */
static void head(uint16_t dot, const char *chip_s)
{
   UI2.logo(20, 3, K->ink, 255);
   UI.text_hd(146, 13, "Open rooms", K->ink);
   if (chip_s)
      chip(460, 12, dot, chip_s);
}

static void cover(int x, int y, int s, const char *word, int alpha)
{
   if (!word || !UI2.cover_ram(B.covers, word, s, x, y, alpha))
      UI2.box(UIP_ROUND3_LINE, x, y, s, s, K->line2, alpha);
   else
      UI2.box(UIP_ROUND2_LINE, x - 1, y - 1, s + 2, s + 2, K->shadow, alpha);
}

/* The four letters in tiles 17 x 19, 18 px apart, centred on their ink
 * (mm.c code_tiles: ui_ink.h). */
#include "../online/ui_ink.h"
static void code_tiles(int x0, int y, const char *code, int lit)
{
   int i;
   for (i = 0; i < 4; i++)
   {
      char ch[2] = { code[i], 0 };
      int x = x0 + i * 18, px = ch[0] >= 'A' && ch[0] <= 'Z'
               ? x + (17 - ui_caps_ink[ch[0] - 'A'][1]) / 2 - ui_caps_ink[ch[0] - 'A'][0]
               : x + (17 - UI.text_w(ch)) / 2;
      if (lit)
         UI2.box(UIP_ROUND3, x, y, 17, 19, K->btn, 255);
      else
         UI2.box(UIP_ROUND3_LINE, x, y, 17, 19, K->line2, 255);
      UI.text(px, y, ch, lit ? K->on_btn : K->ink3);
   }
}

/* The ROM's file name without its folders and extension: its box art's name. */
static const char *stem(const char *rel, char *out, size_t cap)
{
   const char *b = rel, *p;
   size_t n;
   for (p = rel; *p; p++)
      if (*p == '/')
         b = p + 1;
   n = strlen(b);
   for (p = b + n; p > b; p--)
      if (p[-1] == '.')
      {
         n = (size_t)(p - 1 - b);
         break;
      }
   if (n >= cap)
      n = cap - 1;
   memcpy(out, b, n);
   out[n] = 0;
   return out;
}

/* A file name as the sheet shows it: its region and version tags off
 * ("Pokemon - FireRed Version (USA)" -> "Pokemon - FireRed Version"), cut
 * with "..." to px. */
static void fit_name(char *s, int px)
{
   size_t n = strlen(s);
   while (n > 2 && s[n - 1] == ')')
   {
      size_t k = n;
      while (k > 0 && s[k - 1] != '(')
         k--;
      if (k < 2 || s[k - 2] != ' ')
         break;
      n = k - 2;
      s[n] = 0;
   }
   if (UI.text_w(s) <= px)
      return;
   while (n > 1 && (s[n] = 0, UI.text_w(s) + UI.text_w("...") > px))
      n--;
   s[n] = 0;
   while (n > 0 && s[n - 1] == ' ')
      s[--n] = 0;
   memcpy(s + n, "...", 4);
}

/* A room's game by name: the link table's, else "Game ABCD". */
static const char *game_name(const char *code, char *out, size_t cap)
{
   const char *t = link_game_title(code);
   if (t && !strncmp(t, "Pokemon ", 8))
      snprintf(out, cap, "Pok\x8Amon %s", t + 8);
   else if (t)
      snprintf(out, cap, "%s", t);
   else
   {
      char c[5];
      int i;
      for (i = 0; i < 4; i++)
         c[i] = code[i] >= 0x20 && code[i] < 0x7F ? code[i] : ' ';
      c[4] = 0;
      snprintf(out, cap, "%s", c);
   }
   return out;
}

/* The host's game as box art names it: the link table's name, "Pokemon " off
 * (mm.c short_title); NULL when the table does not know it. */
static const char *short_word(const char *code)
{
   const char *t = link_game_title(code);
   return t && !strncmp(t, "Pokemon ", 8) ? t + 8 : t;
}

static const char *kind_name(uint8_t k)
{
   return k == 1 ? "Trade" : k == 2 ? "Battle" : k == 3 ? "Versus" : NULL;
}

static const char *mode_name(uint8_t m, int long_form)
{
   return m == 0 ? (long_form ? "Link Cable" : "Cable")
        : m == 1 ? (long_form ? "Wireless Adapter" : "Adapter") : NULL;
}

static void waited(char *out, size_t cap, const mm_row *r)
{
   unsigned s = r->wait_s + (unsigned)((now_us() - B.list_us) / 1000000ull);
   if (s < 60)
      snprintf(out, cap, "<1 min");
   else if (s < 3600)
      snprintf(out, cap, "%u min", s / 60);
   else
      snprintf(out, cap, "%u h", s / 3600);
}

/* "Mika · Trade · Adapter" (each part only when known) */
static void who_line(char *out, size_t cap, const mm_row *r, int long_mode)
{
   const char *k = kind_name(r->kind), *m = mode_name(r->mode, long_mode);
   int n = snprintf(out, cap, "%s", r->host[0] ? r->host : "Someone");
   if (k && n < (int)cap)
      n += snprintf(out + n, cap - (size_t)n, " " DOT " %s", k);
   if (m && n < (int)cap)
      snprintf(out + n, cap - (size_t)n, " " DOT " %s", m);
}

/* ---- the list ---------------------------------------------------------------- */
static void section(int y, const char *label, int count)
{
   char c[16];
   int xe = 20 + UI.text_w(label);
   UI.text(20, y, label, count ? K->ink2 : K->ink3);
   if (count)
   {
      snprintf(c, sizeof(c), " " DOT " %d", count);
      UI.text(xe, y, c, K->ink3);
      xe += UI.text_w(c);
   }
   if (xe + 8 < 292)
      UI.rect(xe + 8, y + 10, 292 - xe - 8, 1, K->line2, 180);
}

static void room_row(int y, const br_room *R, int on)
{
   char a[64], g[48];
   int no = !R->ncand, ver = R->r.compat == MM_COMPAT_VERSION;
   if (on)
   {
      UI2.box(UIP_BAND, 0, y, LIST_W, ROW_H, K->card, 255);
      UI.rect(0, y, 3, ROW_H, K->ink, 255);
      if (UI.seen_band)
         UI.seen_band(y, ROW_H);
   }
   cover(20, y + 3, 28, no ? NULL : stem(rom_name(R->cand[0]), g, sizeof(g)), 255);
   UI.text(56, y, game_name(R->r.game, g, sizeof(g)), no ? K->ink3 : K->ink);
   who_line(a, sizeof(a), &R->r, 0);
   UI.text(56, y + 15, a, no ? K->ink3 : K->ink2);
   if (ver)
      text_right(288, y, "Other version", K->wait_text);
   else
   {
      waited(a, sizeof(a), &R->r);
      text_right(288, y, a, K->ink3);
   }
}

/* The rows' y: a section's label takes 19 px, a room 34, a section after
 * rooms starts 1 px below them. */
static int item_y(int i)
{
   int y = TOP + (B.nmine ? 19 : 0);
   if (i < B.nmine)
      return y + i * ROW_H;
   y += B.nmine * ROW_H + (B.nmine ? 1 : 0) + 19;
   return y + (i - B.nmine) * ROW_H;
}

static void draw_list(int lit_sel)
{
   int i, others = B.nroom - B.nmine, off, total;
   /* scroll so the selected row is whole */
   off = 0;
   if (B.nroom)
   {
      int ys = item_y(B.sel);
      if (ys - B.top < TOP + 19)
         B.top = ys - (TOP + 19);
      if (ys - B.top + ROW_H > LIST_BOT)
         B.top = ys + ROW_H - LIST_BOT;
      if (B.top < 0 || B.sel == 0)
         B.top = 0;
      off = B.top;
   }
   if (B.nmine && TOP - off >= TOP - 19)
      section(TOP - off, "On this PSP", B.nmine);
   for (i = 0; i < B.nroom; i++)
   {
      int y = item_y(i) - off;
      if (i == B.nmine && others)
      {
         int sy = y - 19;
         if (sy >= TOP && sy < LIST_BOT)
            section(sy, "Other rooms", others);
      }
      if (y >= TOP && y + ROW_H <= LIST_BOT + 2)
         room_row(y, &B.room[B.order[i]], lit_sel && i == B.sel);
   }
   /* the divider and where the list is */
   total = B.nroom ? item_y(B.nroom - 1) + ROW_H - TOP : 1;
   UI.rect(DIV_X, 44, 2, 198, K->card, 255);
   if (total > LIST_BOT - TOP)
   {
      int th = 198 * (LIST_BOT - TOP) / total, ty = 198 * off / total;
      UI.rect(DIV_X, 44 + ty, 2, th, K->ink3, 255);
   }
}

static void moon(void)
{
   UI2.picture(0, B.light, PX - 56, TOP, 0, 0, 255);
}

static void panel(void)
{
   char g[64], a[64];
   const br_room *R;
   int no;
   moon();
   if (!B.nroom)
      return;
   R = &B.room[B.order[B.sel]];
   no = !R->ncand;
   if (!no && UI2.cover_ram(B.covers, stem(rom_name(R->cand[0]), g, sizeof(g)), 64, PX - 32, TOP + 24, 255))
   {
      UI.rect(PX - 32 + 3, TOP + 24 + 4, 64, 64, K->shadow, 110);
      UI2.cover_ram(B.covers, g, 64, PX - 32, TOP + 24, 255);
      UI2.box(UIP_ROUND2_LINE, PX - 33, TOP + 23, 66, 66, K->shadow, 255);
   }
   else
      UI2.box(UIP_ROUND3_LINE, PX - 32, TOP + 24, 64, 64, K->ink3, 255);
   code_tiles(PX - 35, TOP + 119, R->r.code, !no && R->r.compat != MM_COMPAT_VERSION);
   if (no)
      text_center(PX, TOP + 143, "Not on this PSP", K->ink3);
   else if (R->r.compat == MM_COMPAT_VERSION)
      text_center(PX, TOP + 143, "Other version", K->wait_text);
   else
   {
      const char *k = kind_name(R->r.kind), *m = mode_name(R->r.mode, 0);
      if (m && !strcmp(m, "Cable"))
         m = "Link Cable";
      snprintf(a, sizeof(a), "%s%s%s", k ? k : "", k && m ? " " DOT " " : "", m ? m : "");
      if (a[0])
         text_center(PX, TOP + 143, a, K->ink);
      waited(g, sizeof(g), &R->r);
      snprintf(a, sizeof(a), "Waiting %s", g);
      text_center(PX, TOP + 160, a, K->ink2);
   }
}

/* ---- the cards --------------------------------------------------------------- */
static void dialog(int x, int y, int w, int h)
{
   UI.rect(0, 0, 480, 252, K->scrim, 168);
   UI2.box(UIP_SHADOW, x - 7, y - 3, w + 14, h + 14, K->black, 200);
   framed(UIP_ROUND10, UIP_ROUND10_LINE, x, y, w, h, K->panel, 255, K->line2, 255);
}

/* gen.py card(): the dialog, the dot and serif title, up to two lines, the
 * pills bottom right (the first primary); each line is up to three runs,
 * odd runs in the line ink, even runs in ink (a name, a number) */
static void card(uint16_t dot, const char *title, const char *const l1[3],
                 const char *const l2[3], const char *a, const char *b)
{
   const char *const *ls[2] = { l1, l2 };
   int i, j, wa = pill_w(a, 1), wb = b ? pill_w(b, 0) : -12, bx;
   dialog(40, 60, 400, 146);
   UI2.piece(UIP_DOT7, 56, 81, dot, 255);
   UI.text_hd(70, 72, title, K->ink);
   for (i = 0; i < 2; i++)
   {
      int x = 56;
      if (!ls[i])
         continue;
      for (j = 0; j < 3 && ls[i][j]; j++)
      {
         UI.text(x, 106 + i * 19, ls[i][j], j & 1 ? K->ink : K->ink2);
         x += UI.text_w(ls[i][j]);
      }
   }
   bx = 40 + 400 - 16 - wb;
   if (b)
      pill(bx, 172, b, 0, 0, B.msel == 1);
   pill(bx - 12 - wa, 172, a, 1, 1, B.msel == 0);
}

/* ---- the sheet: the picked room, your game, your save ------------------------ */
static void save_line(int rom, char *out, size_t cap)
{
   char st[200], path[420];
   SceIoStat s;
   static const char mon[12][4] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
   int k, ok = 0;
   size_t n;
   snprintf(st, sizeof(st), "%s", rom_name(rom));
   n = strlen(st);
   while (n > 0 && st[n - 1] != '.' && st[n - 1] != '/')
      n--;
   if (n > 0 && st[n - 1] == '.')
      st[n - 1] = 0;
   /* saves/<path>.sav (the saves folder mirrors roms/), else beside the ROM */
   for (k = 0; k < 2 && !ok; k++)
   {
      snprintf(path, sizeof(path), k ? "%s/roms/%s.sav" : "%s/saves/%s.sav", B.dir, st);
      memset(&s, 0, sizeof(s));
      ok = sceIoGetstat(path, &s) >= 0 && s.st_size > 0;
   }
   if (!ok)
      snprintf(out, cap, "None " DOT " a new game");
   else
   {
      const ScePspDateTime *t = &s.sce_st_mtime;
      snprintf(out, cap, "Battery save " DOT " %d %s, %02d:%02d", t->day,
               mon[(t->month + 11) % 12], t->hour, t->minute);
   }
}

static void draw_sheet(void)
{
   const br_room *R = &B.room[B.order[B.sel]];
   int r = R->cand[B.cand], i, y, w;
   char a[96], g[64], c[16];
   int ys = item_y(B.sel) - B.top;
   UI.rect(0, 0, 480, 272, K->scrim, 168);
   room_row(ys, R, 1);
   y = ys + ROW_H + 2;
   framed(UIP_ROUND10, UIP_ROUND10_LINE, -1, y, 482, 272 - y + 12, K->panel, 255, K->line2, 255);
   snprintf(a, sizeof(a), "Join %s's room", R->r.host[0] ? R->r.host : "the");
   UI.text_hd(16, y + 9, a, K->ink);
   code_tiles(464 - 71, y + 12, R->r.code, 1);
   cover(20, y + 44, 36, stem(rom_name(r), g, sizeof(g)), 255);
   for (i = 0; i < 3; i++)
      UI2.piece(UIP_DOT4, 65 + 8 * i, y + 60, K->wait, i == 0 ? 255 : i == 1 ? 165 : 90);
   cover(94, y + 44, 36, short_word(R->r.game), 255);
   UI.text(146, y + 38, "Your game", K->ink3);
   c[0] = 0;
   if (R->ncand > 1)
      snprintf(c, sizeof(c), "%d of %d", B.cand + 1, R->ncand);
   stem(rom_name(r), g, sizeof(g));
   fit_name(g, 472 - 228 - (c[0] ? UI.text_w(c) + 10 : 0));   /* as the design, to x 472 */
   UI.text(228, y + 38, g, K->ink);
   if (c[0])
      UI.text(228 + UI.text_w(g) + 10, y + 38, c, K->ink3);
   UI.text(146, y + 56, "Your save", K->ink3);
   save_line(r, a, sizeof(a));
   UI.text(228, y + 56, a, K->ink);
   UI.text(146, y + 74, "Partner", K->ink3);
   who_line(a, sizeof(a), &R->r, 1);
   UI.text(228, y + 74, a, K->ink);
   w = pill(16, y + 114, B.confirm ? "Checking..." : "Join", 1, 1, B.msel == 0);
   pill(16 + w + 12, y + 114, "Not now", 0, 0, B.msel == 1);
   text_right(464, y + 115, B.usb ? "USB link stays connected" : "Wi-Fi stays connected",
              K->ink2);
}

/* ---- a pick ------------------------------------------------------------------- */
static void boot_out(online_br_out *out)
{
   const br_room *R = &B.room[B.order[B.sel]];
   int r = R->cand[B.cand];
   out->act = OL_BR_BOOT;
   snprintf(out->rom, sizeof(out->rom), "%s", rom_name(r));
   out->console = B.rom[r].console;
   memcpy(out->code, R->r.code, 5);
   out->mode = R->r.mode;
   snprintf(out->host, sizeof(out->host), "%s", R->r.host[0] ? R->r.host : "Someone");
   memcpy(out->game, R->r.game, 5);
   {
      char w[64];
      g_gw->pick(R->r.code, out->host, R->r.game, R->r.mode, stem(rom_name(r), w, sizeof(w)));
   }
   evt("br_pick code=%s rom=\"%s\" console=%d mode=%u", R->r.code, out->rom, out->console,
       (unsigned)R->r.mode);
   B.modal = BM_NONE;
}

/* ---- the cartridge's fingerprint (online_psp.c rom_id_take, fe_gblink.c):
 * SHA-1 over a GBA cartridge's size and 64 slices of 4 KiB spread over it
 * when it is over 256 KiB, else over the whole file; the first 4 bytes. */
typedef struct { uint32_t h[5], n; uint8_t buf[64]; uint32_t lo, hi; } br_sha;

static uint32_t rol(uint32_t x, int k) { return x << k | x >> (32 - k); }

static void sha_block(br_sha *c, const uint8_t *p)
{
   uint32_t w[80], a = c->h[0], b = c->h[1], d = c->h[3], e = c->h[4], cc = c->h[2], t;
   int i;
   for (i = 0; i < 16; i++)
      w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 |
             (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
   for (; i < 80; i++)
      w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
   for (i = 0; i < 80; i++)
   {
      uint32_t f = i < 20 ? ((b & cc) | (~b & d)) + 0x5A827999u
                 : i < 40 ? (b ^ cc ^ d) + 0x6ED9EBA1u
                 : i < 60 ? ((b & cc) | (b & d) | (cc & d)) + 0x8F1BBCDCu
                          : (b ^ cc ^ d) + 0xCA62C1D6u;
      t = rol(a, 5) + f + e + w[i];
      e = d;
      d = cc;
      cc = rol(b, 30);
      b = a;
      a = t;
   }
   c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e;
}

static void sha_init(br_sha *c)
{
   static const uint32_t h0[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u,
                                   0xC3D2E1F0u };
   memset(c, 0, sizeof(*c));
   memcpy(c->h, h0, sizeof(h0));
}

static void sha_update(br_sha *c, const uint8_t *p, size_t n)
{
   while (n--)
   {
      c->buf[c->n++] = *p++;
      if ((c->lo += 8) < 8)
         c->hi++;
      if (c->n == 64)
      {
         sha_block(c, c->buf);
         c->n = 0;
      }
   }
}

static void sha_final(br_sha *c, uint8_t out[20])
{
   uint32_t lo = c->lo, hi = c->hi;
   uint8_t one = 0x80, z = 0, len[8];
   int i;
   sha_update(c, &one, 1);
   while (c->n != 56)
      sha_update(c, &z, 1);
   for (i = 0; i < 4; i++)
   {
      len[i] = (uint8_t)(hi >> (24 - 8 * i));
      len[4 + i] = (uint8_t)(lo >> (24 - 8 * i));
   }
   sha_update(c, len, 8);
   for (i = 0; i < 20; i++)
      out[i] = (uint8_t)(c->h[i / 4] >> (24 - 8 * (i % 4)));
}

/* 0 with out = the fingerprint's first 4 bytes; -1 unreadable */
static int rom_id(const char *path, int gba, uint8_t out[4])
{
   uint8_t *blk = (uint8_t *)calloc(1, 4096), d[20];
   br_sha c;
   uint32_t size, k;
   int n, ok = 1;
   SceUID f;
   if (!blk)
      return -1;
   f = sceIoOpen(path, PSP_O_RDONLY, 0);
   if (f < 0)
   {
      free(blk);
      return -1;
   }
   size = (uint32_t)sceIoLseek32(f, 0, PSP_SEEK_END);
   sceIoLseek32(f, 0, PSP_SEEK_SET);
   sha_init(&c);
   if (gba && size > 64u * 4096u)
   {
      uint8_t sz[4] = { (uint8_t)size, (uint8_t)(size >> 8), (uint8_t)(size >> 16),
                        (uint8_t)(size >> 24) };
      sha_update(&c, sz, 4);
      for (k = 0; k < 64u && ok; k++)
      {
         sceIoLseek32(f, (int)((uint32_t)((uint64_t)(size - 4096u) * k / 63u) & ~3u),
                      PSP_SEEK_SET);
         ok = sceIoRead(f, blk, 4096) == 4096;
         if (ok)
            sha_update(&c, blk, 4096);
      }
   }
   else
      while ((n = sceIoRead(f, blk, 4096)) > 0)
         sha_update(&c, blk, (size_t)n);
   sceIoClose(f);
   free(blk);
   if (!ok)
      return -1;
   sha_final(&c, d);
   memcpy(out, d, 4);
   return 0;
}

/* X on Join: a Cable room is confirmed first (the session compares the whole
 * cartridge); an Adapter one boots. */
static void join(online_br_out *out)
{
   const br_room *R = &B.room[B.order[B.sel]];
   int r = R->cand[B.cand];
   char path[420];
   if (R->r.mode == 0)
   {
      snprintf(path, sizeof(path), "%s/roms/%s", B.dir, rom_name(r));
      if (rom_id(path, B.rom[r].console == 0, B.c_id) == 0)
      {
         B.confirm = 1;
         confirm_send();
         return;
      }
   }
   boot_out(out);
}

/* ---- the api ------------------------------------------------------------------ */
#define E(b) (in->edges & (b))
#define K_UP     0x0010u
#define K_RIGHT  0x0020u
#define K_DOWN   0x0040u
#define K_LEFT   0x0080u
#define K_TRI    0x1000u
#define K_O      0x2000u
#define K_X      0x4000u
#define K_SQ     0x8000u

static void version_read(void)
{
   char path[200];
   SceUID f;
   int n, i;
   B.ver[0] = 0;
   snprintf(path, sizeof(path), "%s/VERSION.txt", B.dir);
   f = sceIoOpen(path, PSP_O_RDONLY, 0);
   if (f < 0)
      return;
   n = sceIoRead(f, B.ver, sizeof(B.ver) - 1);
   sceIoClose(f);
   if (n < 0)
      n = 0;
   B.ver[n] = 0;
   for (i = 0; i < n; i++)
      if (B.ver[i] == '\r' || B.ver[i] == '\n' || B.ver[i] == ' ')
         B.ver[i] = 0;
}

int br_open(const char *dir, char *why, unsigned why_cap)
{
   SceUID fd;
   char path[200];
   br_close();
   memset(&B, 0, sizeof(B));
   snprintf(B.dir, sizeof(B.dir), "%s", dir);
   if (!g_gw || !g_gw->up())
   {
      snprintf(why, why_cap, "%s", "no room list socket");
      return -1;
   }
   B.rom = (br_rom *)calloc(BR_ROMS, sizeof(br_rom));
   B.pool = (char *)calloc(1, BR_POOL);
   B.covers = calloc(1, OL_COVER_POOL);
   if (!B.rom || !B.pool || !B.covers)
   {
      free(B.rom);
      free(B.pool);
      free(B.covers);
      B.rom = NULL;
      B.pool = NULL;
      B.covers = NULL;
      snprintf(why, why_cap, "%s", "no memory for the list");
      return -1;
   }
   cache_load();
   snprintf(path, sizeof(path), "%s/roms", B.dir);
   fd = sceIoDopen(path);
   B.depth = fd >= 0 ? 0 : -1;
   B.ds[0].fd = fd;
   B.ds[0].len = 0;
   B.rel[0] = 0;
   version_read();
   B.open = 1;
   B.lst = BR_L_WAIT;
   list_ask();
   evt("br_open cached=%d ver=%s", B.nrom, B.ver[0] ? B.ver : "-");
   return 0;
}

void br_close(void)
{
   int i;
   if (!B.open)
      return;
   for (i = B.depth; i >= 0; i--)
      sceIoDclose(B.ds[i].fd);
   B.depth = -1;
   if (B.dirty && B.scan)
      cache_save();
   free(B.rom);
   free(B.pool);
   free(B.covers);
   B.rom = NULL;
   B.pool = NULL;
   B.covers = NULL;
   B.open = 0;
}

/* NO WI-FI (browser/nowifi), and Wi-Fi that did not connect: the module
 * loaded alone, before any network (online_br_api.screen). */
static const char *const H_NOWIFI[] = { "\x81", "Select", "\x80", "Back to games",
                                        "\x85\x86", "Move" };
void br_screen(const online_br_in *in, int which, const char *why, online_br_out *out)
{
   /* v10: Network is USB (via PC): no radio was asked, the USB build of the
    * online module (usb_up) said why the cable link did not come up */
   const int usb = which != OL_BR_NOWIFI && in->usb;
   const char *t = which == OL_BR_NOWIFI ? "No Wi-Fi connection on this PSP"
                 : usb ? "The USB link did not connect"
                       : "Wi-Fi did not connect";
   /* the bring-up's reason in plain words (online_psp.c s_wifi_fmt: the
    * stage first): the switch, the access point, else the reason as it is */
   int sw = !usb && why && strstr(why, "wlan_switch"),
       ap = !usb && why && strstr(why, "apctl");
   const char *l1 = which == OL_BR_NOWIFI
                       ? "Add one in the PSP menu: Settings, Network Settings,"
                       : sw ? "The PSP's WLAN switch is off."
                       : ap ? "The PSP could not join its saved network."
                       : why && why[0] ? why : "The connection did not come up.";
   const int used = why && strstr(why, "was used") != NULL;   /* one transport per process */
   const char *l2 = which == OL_BR_NOWIFI ? "Infrastructure Mode. Then open this again."
                  : used ? "Exit GBAdhoc and start it again to switch."
                  : usb ? "Plug in the cable and start GBAdhoc Link on the PC."
                  : sw ? "Turn it on, then try again."
                       : "Check that the network is in range, then try again.";
   int w = UI.text_hd_w(t), x = 240 - (w + 14) / 2;
   memset(out, 0, sizeof(*out));
   K = in->light ? &INK_DAY : &INK_NIGHT;
   B.light = in->light;
   /* v10: Try again, the other network (Use Wi-Fi instead after USB; Use
    * USB instead after Wi-Fi, or with none saved: OL_BR_SWITCH, the EBOOT
    * changes the Network choice), Back to games */
   if (E(K_LEFT))
      B.msel = (B.msel + 2) % 3;
   if (E(K_RIGHT))
      B.msel = (B.msel + 1) % 3;
   if (E(K_O))
      out->act = OL_BR_OFFLINE;
   else if (E(K_X))
      out->act = B.msel == 0 ? OL_BR_RETRY : B.msel == 1 ? OL_BR_SWITCH : OL_BR_OFFLINE;
   if (out->act)
   {
      B.msel = 0;
      return;
   }
   UI2.picture(4, B.light, 0, 0, 480, 272, 255);
   head(K->bad, usb ? "No USB link" : "No Wi-Fi");
   UI2.piece(UIP_DOT7, x, 113, K->bad, 255);
   UI.text_hd(x + 14, 104, t, K->ink);
   text_center(240, 134, l1, K->ink2);
   text_center(240, 151, l2, K->ink2);
   three_pills(182, "Try again", usb ? "Use Wi-Fi instead" : "Use USB instead",
               "Back to games");
   hints(H_NOWIFI, 3, 1, NULL);
}

static const char *const H_ROOMS[] = { "\x81", "Join", "\x7F", "Host", "\x82", "Refresh",
                                       "\x80", "Go offline" };
static const char *const H_CARD2[] = { "\x81", "Select", "\x80", "Back", "\x85\x86", "Move" };
static const char *const H_SERVER[] = { "\x81", "Select", "\x80", "Go offline", "\x85\x86", "Move" };
static const char *const H_OK[] = { "\x81", "OK", "\x80", "Back" };
static const char *const H_SHEET[] = { "\x81", "Join", "\x80", "Back", "\x85\x86", "Other game" };
static const char *const H_EMPTY[] = { "\x81", "Select", "\x82", "Refresh", "\x80", "Go offline" };
static const char *const H_WAIT[] = { "\x80", "Go offline" };

/* ---- Host a game (v11) -----------------------------------------------------------
 * This PSP's games that link (a GB / GBC game by Link Cable; a GBA game the
 * link table knows: Link Cable, Wireless Adapter or either), picked, its link
 * type chosen, then booted as a join is: the online module keeps the pick
 * with no room code (online_gw.pick), and the first menu frame after the
 * boot is today's Host (Create room), so the room is made and announced as
 * from the game's own Online screen. */
static const char *const H_HOST[] = { "\x81", "Select", "\x80", "Back", "\x87\x88", "Move" };
static const char *const H_HSHEET[] = { "\x81", "Host", "\x80", "Back", "\x85\x86", "Link type" };

static int host_mode(int r)
{
   if (B.rom[r].console != 0)
      return LINK_CABLE;                    /* GB / GBC: the Link Cable */
   return link_game_mode(B.rom[r].code);    /* -1: not a game that links */
}

static void host_build(void)
{
   int i;
   B.hn = 0;
   for (i = 0; i < B.nrom && B.hn < BR_ROMS; i++)
      if (host_mode(i) >= 0)
         B.hlist[B.hn++] = (int16_t)i;
   if (B.hsel >= B.hn)
      B.hsel = B.hn ? B.hn - 1 : 0;
}

static void host_open(void)
{
   B.modal = BM_HOST;
   B.hsel = B.htop = 0;
   B.msel = 0;
   host_build();
   evt("br_host_open games=%d", B.hn);
}

static void host_out(online_br_out *out)
{
   int r = B.hlist[B.hsel];
   char w[64], code[5];
   memcpy(code, B.rom[r].code, 4);
   code[4] = 0;
   out->act = OL_BR_BOOT;
   snprintf(out->rom, sizeof(out->rom), "%s", rom_name(r));
   out->console = B.rom[r].console;
   out->code[0] = 0;                          /* no room: a host */
   out->mode = B.hcable ? 0 : 1;
   out->host[0] = 0;
   memcpy(out->game, code, 5);
   g_gw->pick("", "", code, out->mode, stem(rom_name(r), w, sizeof(w)));
   evt("br_host rom=\"%s\" console=%d mode=%u", out->rom, out->console, (unsigned)out->mode);
   B.modal = BM_NONE;
}

static void host_frame(const online_br_in *in, online_br_out *out)
{
   int i, y, r, m;
   char g[64], a[96];
   host_build();                              /* the walk may still be finding games */
   r = B.hn ? B.hlist[B.hsel] : -1;
   m = r >= 0 ? host_mode(r) : -1;
   /* ---- input ---- */
   if (B.modal == BM_HOST)
   {
      if (E(K_O))
         B.modal = BM_NONE;
      else if (B.hn)
      {
         if (E(K_UP))
            B.hsel = (B.hsel + B.hn - 1) % B.hn;
         if (E(K_DOWN))
            B.hsel = (B.hsel + 1) % B.hn;
         if (E(K_X))
         {
            r = B.hlist[B.hsel];
            m = host_mode(r);
            B.hcable = m != LINK_ADAPTER;         /* either way: Link Cable first */
            B.msel = 0;
            B.modal = BM_HSHEET;
         }
      }
   }
   else
   {
      if (E(K_LEFT | K_RIGHT) && m == LINK_BOTH)
         B.hcable = !B.hcable;
      if (E(K_UP | K_DOWN))
         B.msel = !B.msel;
      if (E(K_O) || (E(K_X) && B.msel == 1))
         B.modal = BM_HOST;
      else if (E(K_X))
      {
         host_out(out);
         return;
      }
   }
   if (!B.modal)
      return;                                 /* back to the rooms next frame */
   /* ---- drawing: the list's ground, this PSP's games ---- */
   UI2.picture(3, B.light, 0, 0, 480, 272, 255);
   head(K->ok, in->net);
   section(TOP, "Host a game", B.hn);
   if (B.hsel * ROW_H - B.htop > LIST_BOT - TOP - 19 - ROW_H)
      B.htop = B.hsel * ROW_H - (LIST_BOT - TOP - 19 - ROW_H);
   if (B.hsel * ROW_H < B.htop)
      B.htop = B.hsel * ROW_H;
   for (i = 0; i < B.hn; i++)
   {
      int ri = B.hlist[i], mi = host_mode(ri);
      y = TOP + 19 + i * ROW_H - B.htop;
      if (y < TOP + 19 || y + ROW_H > LIST_BOT + 2)
         continue;
      if (i == B.hsel && B.modal == BM_HOST)
      {
         UI2.box(UIP_BAND, 0, y, LIST_W, ROW_H, K->card, 255);
         UI.rect(0, y, 3, ROW_H, K->ink, 255);
      }
      stem(rom_name(ri), g, sizeof(g));
      cover(20, y + 3, 28, g, 255);
      fit_name(g, 288 - 56);
      UI.text(56, y, g, K->ink);
      UI.text(56, y + 15, mi == LINK_BOTH ? "Link Cable or Wireless Adapter"
                          : mi == LINK_ADAPTER ? "Wireless Adapter" : "Link Cable", K->ink2);
   }
   UI.rect(DIV_X, 44, 2, 198, K->card, 255);
   moon();
   if (!B.hn)
   {
      text_center(150, 104, B.scan ? "None of the games on this PSP link."
                                   : "Looking at the games on this PSP...", K->ink2);
      hints(H_HOST, 2, 1, NULL);
      return;
   }
   if (B.modal == BM_HOST)
   {
      hints(H_HOST, 3, 1, NULL);
      return;
   }
   /* the sheet: the game, its link type, your save, Host / Not now */
   dialog(40, 52, 400, 170);
   stem(rom_name(r), g, sizeof(g));
   snprintf(a, sizeof(a), "Host %s", g);
   fit_name(a, 400 - 32);
   UI.text_hd(56, 62, a, K->ink);
   cover(56, 96, 36, g, 255);
   UI.text(108, 92, "Link type", K->ink3);
   snprintf(a, sizeof(a), m == LINK_BOTH ? "\x85 %s \x86" : "%s",
            B.hcable ? "Link Cable" : "Wireless Adapter");
   UI.text(190, 92, a, K->ink);
   UI.text(108, 110, "Your save", K->ink3);
   save_line(r, a, sizeof(a));
   UI.text(190, 110, a, K->ink);
   UI.text(108, 128, "Others see the room once the game is up.", K->ink3);
   i = pill(56, 182, "Host", 1, 1, B.msel == 0);
   pill(56 + i + 12, 182, "Not now", 0, 0, B.msel == 1);
   hints(H_HSHEET, m == LINK_BOTH ? 3 : 2, 1, NULL);
}

void br_frame(const online_br_in *in, online_br_out *out)
{
   const br_room *R;
   int empty;
   memset(out, 0, sizeof(*out));
   K = in->light ? &INK_DAY : &INK_NIGHT;
   B.light = in->light;
   B.usb = in->usb;
   if (!B.open)
   {
      out->act = OL_BR_OFFLINE;
      return;
   }
   scan_step(24);
   poll(out);
   if (out->act)
      return;
   if (B.modal == BM_HOST || B.modal == BM_HSHEET)
   {
      host_frame(in, out);
      return;
   }
   empty = B.lst == BR_L_OK && !B.nroom;
   R = B.nroom ? &B.room[B.order[B.sel]] : NULL;
   /* ---- input ---- */
   if (B.confirm)
      ;                                   /* the sheet waits for the gateway */
   else if (B.modal == BM_SHEET && R)
   {
      if (E(K_UP | K_DOWN))
         B.msel = !B.msel;
      if (E(K_LEFT) && R->ncand > 1)
         B.cand = (B.cand + R->ncand - 1) % R->ncand;
      if (E(K_RIGHT) && R->ncand > 1)
         B.cand = (B.cand + 1) % R->ncand;
      if (E(K_O) || (E(K_X) && B.msel == 1))
         B.modal = BM_NONE;
      else if (E(K_X))
         join(out);
   }
   else if (B.modal == BM_SERVER)
   {
      if (E(K_LEFT | K_RIGHT))
         B.msel = !B.msel;
      if (E(K_O) || (E(K_X) && B.msel == 1))
         out->act = OL_BR_OFFLINE;
      else if (E(K_X) && !B.req_live)
         list_ask();
   }
   else if (B.modal)
   {
      /* version (Other rooms / How to update), no game (OK) */
      if (E(K_LEFT | K_RIGHT) && B.modal == BM_VERSION && !B.how)
         B.msel = !B.msel;
      if (E(K_X) && B.modal == BM_VERSION && B.msel == 1 && !B.how)
      {
         B.how = 1;
         B.msel = 0;
      }
      else if (E(K_O) || E(K_X))
      {
         B.modal = BM_NONE;
         B.how = 0;
      }
   }
   else if (empty)
   {
      if (E(K_LEFT | K_RIGHT))
         B.msel = !B.msel;
      if (E(K_O) || (E(K_X) && B.msel == 1))
         out->act = OL_BR_OFFLINE;
      else if (E(K_X) || E(K_TRI))
         host_open();
      else if (E(K_SQ) && !B.req_live)
         list_ask();
   }
   else
   {
      if (E(K_O))
         out->act = OL_BR_OFFLINE;
      else if (E(K_TRI))
         host_open();
      else if (E(K_SQ) && !B.req_live)
         list_ask();
      if (B.nroom)
      {
         if (E(K_UP))
            B.sel = (B.sel + B.nroom - 1) % B.nroom;
         if (E(K_DOWN))
            B.sel = (B.sel + 1) % B.nroom;
         R = &B.room[B.order[B.sel]];
         if (E(K_X))
         {
            B.msel = 0;
            B.cand = 0;
            B.modal = R->r.compat == MM_COMPAT_VERSION ? BM_VERSION
                    : !R->ncand ? BM_NOGAME : BM_SHEET;
            evt("br_x code=%s card=%d", R->r.code, B.modal);
         }
      }
   }
   if (out->act)
      return;

   /* ---- drawing ---- */
   if (empty)
   {
      /* nothing listed: the loading plate's moon, a message, two pills */
      int w = UI.text_hd_w("No rooms open right now");
      UI2.picture(4, B.light, 0, 0, 480, 272, 255);
      head(K->ok, in->net);
      UI.text_hd(240 - w / 2, 104, "No rooms open right now", K->ink);
      text_center(240, 134, "Rooms show up here by themselves when someone hosts.", K->ink2);
      two_pills(165, "Host a game", "Go offline");
      hints(H_EMPTY, 3, 1, NULL);
      return;
   }
   UI2.picture(3, B.light, 0, 0, 480, 272, 255);
   head(K->ok, in->net);
   if (B.lst != BR_L_OK)
   {
      section(TOP, "Looking for rooms", 0);
      UI.rect(DIV_X, 44, 2, 198, K->card, 255);
      moon();
      if (B.modal == BM_SERVER)
      {
         char t[16];
         const char *l1[3] = { "", in->net ? in->net : "Wi-Fi",
                               " is connected, so it is not your network." };
         const char *l2[3] = { "Trying again by itself in ", t, "." };
         uint64_t now = now_us();
         unsigned s = B.req_live ? 0 : B.retry_at_us > now
                      ? (unsigned)((B.retry_at_us - now + 999999ull) / 1000000ull) : 0;
         if (B.req_live)
            snprintf(t, sizeof(t), "%s", "now");
         else
            snprintf(t, sizeof(t), "%u s", s);
         card(K->wait, "The room server did not answer", l1, l2, "Try now", "Go offline");
         hints(H_SERVER, 3, 1, NULL);
      }
      else
         hints(H_WAIT, 1, 1, NULL);
      return;
   }
   draw_list(B.modal != BM_VERSION && B.modal != BM_NOGAME);
   panel();
   if (B.modal == BM_SHEET && R)
   {
      draw_sheet();
      hints(H_SHEET, R->ncand > 1 ? 3 : 2, 1, NULL);
   }
   else if (B.modal == BM_VERSION && R)
   {
      const char *l1[3] = { "", R->r.host[0] ? R->r.host : "Someone",
                            " hosts on another version than this PSP." };
      const char *l2[3] = { "This PSP has ", B.ver, ". Both need the same one to link." };
      const char *l2b[3] = { "Both PSPs need the same GBAdhoc to link.", NULL, NULL };
      const char *u1[3] = { "Copy the newer GBAdhoc to the other PSP:", NULL, NULL };
      const char *u2[3] = { "the folder PSP/GAME/GBAdhoc, saves and all.", NULL, NULL };
      if (B.how)
         card(K->bad, "How to update", u1, u2, "Other rooms", NULL);
      else
         card(K->bad, "A different GBAdhoc version", l1, B.ver[0] ? l2 : l2b, "Other rooms",
              "How to update");
      hints(H_CARD2, B.how ? 2 : 3, 1, NULL);
   }
   else if (B.modal == BM_NOGAME && R)
   {
      char t[64], g[48], h[48];
      const char *k = kind_name(R->r.kind), *m = mode_name(R->r.mode, 1);
      const char *l1[3] = { "", R->r.host[0] ? R->r.host : "Someone", h };
      const char *l2[3] = { "To join, this PSP needs the same game.", NULL, NULL };
      const char *l2d[3] = { "This PSP's copy is not the same dump as theirs.", NULL, NULL };
      int kk;
      game_name(R->r.game, g, sizeof(g));
      if (!strncmp(g, "Pok\x8Amon ", 8))
         memmove(g, g + 8, strlen(g + 8) + 1);
      /* the card's title fits: the name's first two words, else "This game" */
      for (kk = 0; kk < 3; kk++)
      {
         snprintf(t, sizeof(t), R->ncand ? "%s does not match" : "%s is not on this PSP",
                  kk < 2 ? g : "This game");
         if (UI.text_hd_w(t) <= 400 - 30 - 16)
            break;
         if (kk == 0)
         {
            char *sp = strchr(g, ' ');
            sp = sp ? strchr(sp + 1, ' ') : NULL;
            if (sp)
               *sp = 0;
            else
               kk = 1;
         }
      }
      snprintf(h, sizeof(h), " hosts%s%s%s%s.", k ? " " : "", k ? k : "", m ? " over " : "",
               m ? m : "");
      card(K->ink3, t, l1, R->ncand ? l2d : l2, "OK", NULL);
      hints(H_OK, 2, 1, NULL);
   }
   else
      hints(H_ROOMS, 4, R && R->ncand && R->r.compat != MM_COMPAT_VERSION ? 1 : 0, NULL);
}
