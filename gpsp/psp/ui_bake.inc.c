/* ui_bake.inc.c -- the baked UI pieces, logo and faces (included by
 * video_psp.c, after the VRAM tenants it places itself behind).
 *
 * THE METHOD (tools/ui_assets/bake.py).  The shared design is baked into ONE
 * file, <base>/ui/ui.pak: white alpha masks (pills, slips, bands, dots,
 * button glyphs, 9-slice where they stretch), the logo with a palette per
 * theme, and the two text faces (Inter 15, Shippori Mincho 19), all 4-bit
 * but the logo.  The file IS the VRAM image: read once at boot, pointed at
 * by the GE, never decoded.  The code places, tints and fades the pieces
 * every frame they are drawn, so every animation that moves a rectangle
 * today moves a piece the same way.
 *
 * NO HEAP, NO RAM.  The pack lives in the eDRAM above the screenshot buffer
 * (vid_cap_arm's 261,120 B), the last tenant:
 *
 *   [display x 3][depth][staging][ambient][sharp][shot][capture][UI PACK]
 *
 * 1,973,248 .. 2,097,152 with triple buffering: 123,904 B for a pack of
 * about 50 KiB.  Nothing else writes there.  Its one word of state, loaded
 * or not, is the first word of that range (UIB_ST), written at boot.
 *
 * NO PER-FRAME COST.  Nothing here runs unless something is drawn: a menu,
 * or an overlay chip or toast.  The code is linked in the cold tail
 * (.text.fe_cold, psp/cold_tail.ld), after every pinned region, so its size
 * moves no pinned function; it spends the `ro` pin's gap.
 *
 * A missing or stale file leaves the UI as it was (Inter SemiBold titles,
 * the 151x24 wordmark, plain rectangles): make_release.sh refuses to ship
 * without it. */
#include "ui_pak.h"

#define UIB_COLD __attribute__((section(".text.fe_cold"), noinline, optimize("Os")))
#define UIB_ST_OK   0x4B4F4955u          /* 'UIOK': the pack below is good  */
#define UIB_PAK     64                   /* the pack starts 64 B in         */

/* The header bake.py writes (its docstring). */
typedef struct {
   uint32_t magic, size, version, npieces;
   uint32_t pieces, mask, ramp, logo, pal[2];
   struct { uint32_t glyphs, tex; uint16_t w, h; uint8_t asc, lh, first, last; } face[2];
   uint16_t mask_w, mask_h, logo_w, logo_h, logo_tw, logo_th, logo_base;
} uib_hdr;

/* The pack's range: 64-byte aligned after the capture buffer (vid_cap_arm),
 * by the same arithmetic as vram_free_base, sharp_target, shot_vram_off
 * and vid_cap_arm, so it folds to one constant. */
#define UIB_A(v, a)  (((v) + (a) - 1u) & ~((a) - 1u))
#define UIB_OFF      UIB_A(UIB_A(UIB_A(UIB_A(UIB_A(UIB_A( \
                        (uintptr_t)FB_BYTES * (VID_NBUF + 1u), 64u) + \
                        STAGE_BYTES, 64u) + AMB_TEX_BYTES, 0x2000u) + \
                        SHARP_BYTES, 0x2000u) + SHOT_BYTES, 0x2000u) + \
                        CAP_BYTES, 64u)
typedef char uib_fits[UIB_OFF + UIB_PAK + UIPK_BYTES <= 0x200000u ? 1 : -1];
#define UIB_WORD     (*(volatile uint32_t *)(0x44000000u + UIB_OFF))
#define UIB_HDR      ((const uib_hdr *)(0x44000000u + UIB_OFF + UIB_PAK))

/* The pack, or NULL. */
UIB_COLD static const uib_hdr *uib(void)
{
   return UIB_WORD == UIB_ST_OK ? UIB_HDR : NULL;
}

/* A file into VRAM through a 4 KiB stack buffer, copied by the CPU through
 * the uncached 0x44000000 alias -- the way every other VRAM tenant is
 * written.  NOT sceIoRead straight into VRAM: on a PSP-1000 and a PSP-3000
 * that killed the boot (the console went dark; PPSSPP accepts it), proved
 * on the Lab 2026-12-06 with journal markers on claude/ui-bake-hwdiag.
 * No heap.  Returns the bytes read, at most room. */
UIB_COLD static int uib_read_vram(SceUID f, void *dst, int room)
{
   unsigned char buf[4096] __attribute__((aligned(64)));
   int got = 0;
   while (got < room)
   {
      int want = room - got < (int)sizeof(buf) ? room - got : (int)sizeof(buf);
      int n = sceIoRead(f, buf, want);
      if (n <= 0)
         break;
      memcpy((char *)dst + got, buf, (size_t)n);
      got += n;
      if (n < want)
         break;
   }
   return got;
}

#define UIB_AT(h, off) ((const void *)((const char *)(h) + (off)))

/* At boot (vid_init, after the base directory is known): <base>/ui/ui.pak
 * straight into VRAM, then the state word.  A file that is not this
 * EBOOT's format (magic, size, piece count) is not used. */
UIB_COLD static void uib_load(void)
{
   extern char g_dir_base[];
   char path[160];
   int room = (int)sceGeEdramGetSize() - (int)(UIB_OFF + UIB_PAK), got = -1;
   SceUID f;
   UIB_WORD = 0;
   snprintf(path, sizeof(path), "%s/ui/ui.pak", g_dir_base);
   f = sceIoOpen(path, PSP_O_RDONLY, 0);
   if (f < 0 || room <= 0)
      return;
   got = uib_read_vram(f, (void *)UIB_HDR, room);
   sceIoClose(f);
   if (got >= (int)sizeof(uib_hdr) && UIB_HDR->magic == UIPK_MAGIC &&
       UIB_HDR->size == (uint32_t)got && UIB_HDR->npieces == UIP_COUNT)
      UIB_WORD = UIB_ST_OK;
}

/* fu_get's face from the pack (1 = title, 0 = body). */
UIB_COLD static int uib_face(int hd, fu_face *f)
{
   const uib_hdr *h = uib();
   if (!h)
      return 0;
   f->g    = (const fu_glyph *)UIB_AT(h, h->face[hd].glyphs);
   f->a    = (const unsigned char *)UIB_AT(h, h->face[hd].tex);
   f->aw   = h->face[hd].w;
   f->ah   = h->face[hd].h;
   f->asc  = h->face[hd].asc;
   f->last = h->face[hd].last;
   f->psm  = GU_PSM_T4;
   f->clut = (const unsigned int *)UIB_AT(h, h->ramp);
   return 1;
}

/* One texture and its CLUT, MODULATE by the vertex colour. */
UIB_COLD static void uib_tex(const void *clut, int blocks, int psm,
                             const void *tex, int tw, int th)
{
   sceGuEnable(GU_TEXTURE_2D);          /* blending: vid_overlay_begin */
   sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
   sceGuClutLoad(blocks, clut);
   sceGuTexMode(psm, 0, 0, GU_FALSE);
   sceGuTexImage(0, tw, th, tw, tex);
   sceGuTexFilter(GU_NEAREST, GU_NEAREST);
   sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
}

UIB_COLD static void uib_spr(tcvtx_t *v, int u0, int v0, int u1, int v1,
                    int x0, int y0, int x1, int y1, unsigned col)
{
   v[0].u = (short)u0; v[0].v = (short)v0; v[0].color = col;
   v[0].x = (short)x0; v[0].y = (short)y0; v[0].z = 0;
   v[1].u = (short)u1; v[1].v = (short)v1; v[1].color = col;
   v[1].x = (short)x1; v[1].y = (short)y1; v[1].z = 0;
}

/* The logo, in its own colours: the day palette for a dark ink, the night
 * one for a light ink.  Returns 0 without a pack. */
UIB_COLD static int uib_logo(int x, int y, uint16_t ink, int alpha)
{
   const uib_hdr *h = uib();
   tcvtx_t *v;
   if (!h)
      return 0;
   uib_tex(UIB_AT(h, h->pal[(ink >> 11) < 16]), 256 / 8, GU_PSM_T8,
           UIB_AT(h, h->logo), h->logo_tw, h->logo_th);
   v = (tcvtx_t *)sceGuGetMemory(2 * sizeof(tcvtx_t));
   uib_spr(v, 0, 0, h->logo_w, h->logo_h, x, y, x + h->logo_w,
           y + h->logo_h, ((unsigned)(alpha & 0xFF) << 24) | 0xFFFFFFu);
   sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 |
                  GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
   return 1;
}

UIB_COLD int vid_logo_w(void)
{
   const uib_hdr *h = uib();
   return h ? h->logo_w : VID_LOGO_W;
}

UIB_COLD int vid_ui_ready(void)
{
   return uib() != NULL;
}

/* A piece at (x, y) w x h: 1:1 when it has no 9-slice insets (w, h ignored
 * then), else corners 1:1, edges and centre stretched.  Tinted and faded by
 * the vertex colour. */
UIB_COLD void ui_box(int id, int x, int y, int w, int h, uint16_t tint,
                     int alpha)
{
   const uib_hdr *hd = uib();
   const unsigned char *p;
   tcvtx_t *v;
   unsigned col;
   int xs[4], ys[4], us[4], vs[4], i, j, n = 0;
   if (!hd || (unsigned)id >= hd->npieces || alpha <= 0)
      return;
   p = (const unsigned char *)UIB_AT(hd, hd->pieces) + id * 8;
   if (!(p[4] | p[5] | p[6] | p[7]))
      { w = p[2]; h = p[3]; }
   col = rgb565_to_abgr(tint, alpha > 255 ? 255 : alpha);
   x += g_shift_x;                      /* the Settings slide (vid_rect) */
   uib_tex(UIB_AT(hd, hd->ramp), 16 / 8, GU_PSM_T4, UIB_AT(hd, hd->mask),
           hd->mask_w, hd->mask_h);
   /* the three columns and rows: inset, stretch, inset */
   xs[0] = x; xs[1] = x + p[4]; xs[2] = x + w - p[6]; xs[3] = x + w;
   ys[0] = y; ys[1] = y + p[5]; ys[2] = y + h - p[7]; ys[3] = y + h;
   us[0] = p[0]; us[1] = p[0] + p[4]; us[2] = p[0] + p[2] - p[6]; us[3] = p[0] + p[2];
   vs[0] = p[1]; vs[1] = p[1] + p[5]; vs[2] = p[1] + p[3] - p[7]; vs[3] = p[1] + p[3];
   v = (tcvtx_t *)sceGuGetMemory(18 * sizeof(tcvtx_t));
   for (j = 0; j < 3; j++)
      for (i = 0; i < 3; i++)
         if (xs[i + 1] > xs[i] && ys[j + 1] > ys[j])
            uib_spr(v + 2 * n++, us[i], vs[j], us[i + 1], vs[j + 1],
                    xs[i], ys[j], xs[i + 1], ys[j + 1], col);
   if (n)
      sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 |
                     GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2 * n, 0, v);
}

UIB_COLD void ui_piece(int id, int x, int y, uint16_t tint, int alpha)
{
   ui_box(id, x, y, 0, 0, tint, alpha);
}

/* A progress bar (the design's loading bar): the round2 track in `track` at
 * 160, `done` of `total` filled with the round2 fill in `fill`, 4 px tall. */
UIB_COLD void ui_bar(int x, int y, int w, unsigned done, unsigned total,
                     uint16_t track, uint16_t fill)
{
   int fw = total ? (int)((unsigned long long)(done > total ? total : done) *
                          (unsigned)w / total) : 0;
   ui_box(UIP_ROUND2, x, y, w, 4, track, 160);
   if (fw > 0)
      ui_box(UIP_ROUND2, x, y, fw, 4, fill, 255);
}

/* ---- THE MATCHMAKING SCREENS' PICTURES AND COVERS ------------------------
 *
 * The rest of the eDRAM after ui.pak (the state area's word 1 says which):
 *
 *   [UIB_OFF: state 64][ui.pak][mm-<theme>.pak 65,600][cover pool][2 MiB]
 *
 * mm-<theme>.pak (tools/ui_assets/bake.py pictures): the moon, the mountain
 * strip and the paper grain of the woodblock plate, T8, for the screens that
 * show no game (empty, no list, searching, found; the Online panel's moon).
 * One theme is held; the other theme's file replaces it when asked for.
 *
 * The cover pool: the player's own box art (<base>/boxart/<name>.565),
 * found by a word of the game's title and area-filtered to 28 or 36 px,
 * in four slots of 32 x 28 or two of 40 x 36 texels, keyed in state words
 * 2..5 (a hash of the word, the size, made or not; word 6 the next slot).
 * A cover is made the first frame it is asked for, at most one a frame. */
typedef struct {
   uint32_t magic, size, version, moon, moon_pal, strip, strip_pal, grain;
   uint16_t moon_w, moon_h, strip_w, strip_h, grain_w, grain_h, strip_tw;
} uib_pic;
#define UIB_PIC_MAGIC 0x314D4955u        /* 'UIM1' */
#define UIB_ST(i)     (((volatile uint32_t *)(0x44000000u + UIB_OFF))[i])

UIB_COLD static const uib_pic *uib_pic_at(void)
{
   const uib_hdr *h = uib();
   return h ? (const uib_pic *)((const char *)h + UIB_A(h->size, 64u)) : NULL;
}

/* The theme's pictures in VRAM, read when the other theme's (or none) are
 * held: word 1 = 1 + light when good, 0x80 | (1 + light) when the file is
 * not there (not asked for again). */
UIB_COLD static const uib_pic *uib_pictures(int light)
{
   extern char g_dir_base[];
   const uib_pic *p = uib_pic_at();
   char path[160];
   uint32_t want = 1u + (light != 0);
   int room, got;
   SceUID f;
   if (!p || UIB_ST(1) == (0x80u | want))
      return NULL;
   if (UIB_ST(1) == want)
      return p;
   UIB_ST(1) = 0x80u | want;
   UIB_ST(2) = UIB_ST(3) = UIB_ST(4) = UIB_ST(5) = 0;  /* the pool moves */
   room = (int)sceGeEdramGetSize() - (int)((uintptr_t)p & 0x1FFFFFu);
   snprintf(path, sizeof(path), "%s/ui/mm-%s.pak", g_dir_base,
            light ? "day" : "night");
   f = sceIoOpen(path, PSP_O_RDONLY, 0);
   if (f < 0)
      return NULL;
   got = uib_read_vram(f, (void *)p, room);
   sceIoClose(f);
   if (got < (int)sizeof(uib_pic) || p->magic != UIB_PIC_MAGIC ||
       p->size != (uint32_t)got)
      return NULL;
   sceGuTexFlush();
   UIB_ST(1) = want;
   return p;
}

/* A picture of the theme: 0 the moon (its own size), 1 the strip (its own
 * size), 2 the grain repeated over w x h. */
UIB_COLD void ui_picture(int which, int light, int x, int y, int w, int h,
                         int alpha)
{
   const uib_pic *p = uib_pictures(light);
   tcvtx_t *v;
   unsigned col = ((unsigned)(alpha & 0xFF) << 24) | 0xFFFFFFu;
   if (!p)
      return;
   if (which == 0)
   {
      uib_tex(UIB_AT(p, p->moon_pal), 256 / 8, GU_PSM_T8, UIB_AT(p, p->moon),
              128, 128);
      w = p->moon_w;
      h = p->moon_h;
   }
   else
      uib_tex(UIB_AT(p, p->strip_pal), 256 / 8, GU_PSM_T8,
              UIB_AT(p, which == 1 ? p->strip : p->grain),
              which == 1 ? p->strip_tw : p->grain_w,
              which == 1 ? 128 : p->grain_h);
   if (which == 1)
   {
      w = p->strip_w;
      h = p->strip_h;
   }
   if (which == 2)
      sceGuTexWrap(GU_REPEAT, GU_REPEAT);
   v = (tcvtx_t *)sceGuGetMemory(2 * sizeof(tcvtx_t));
   uib_spr(v, 0, 0, w, h, x, y, x + w, y + h, col);
   sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 |
                  GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
   if (which == 2)
      sceGuTexWrap(GU_CLAMP, GU_CLAMP);
}

/* The box art whose file name holds `word` (any case), area-filtered to
 * s x s into `dst` (stride tw texels).  0 = made. */
UIB_COLD static int uib_cover_make(const char *word, int s, uint16_t *dst,
                                   int tw)
{
   extern char g_dir_base[];
   char path[320];
   unsigned char hd[16];
   uint16_t row[256], sum[36 * 36][3];
   unsigned char cnt[36 * 36];
   SceIoDirent de;
   SceUID d, f = -1;
   int w = 0, h = 0, st = 0, y, x, k, n = (int)strlen(word);
   snprintf(path, sizeof(path), "%s/boxart", g_dir_base);
   d = sceIoDopen(path);
   if (d < 0 || n < 3)
      return -1;
   memset(&de, 0, sizeof(de));
   while (f < 0 && sceIoDread(d, &de) > 0)
   {
      const char *nm = de.d_name;
      int ln = (int)strlen(nm);
      if (ln < 5 || strcasecmp(nm + ln - 4, ".565"))
         continue;
      for (k = 0; k + n <= ln && strncasecmp(nm + k, word, (size_t)n); k++)
         ;
      if (k + n <= ln)
      {
         snprintf(path, sizeof(path), "%s/boxart/%.200s", g_dir_base, nm);
         f = sceIoOpen(path, PSP_O_RDONLY, 0);
      }
   }
   sceIoDclose(d);
   if (f < 0)
      return -1;
   if (sceIoRead(f, hd, 16) == 16 && hd[0] == '5' && hd[3] == 'R')
   {
      w = hd[4] | hd[5] << 8;
      h = hd[6] | hd[7] << 8;
      st = hd[8] | hd[9] << 8;
   }
   if (w < s || h < s || st > 256 || st < w)
   {
      sceIoClose(f);
      return -1;
   }
   memset(sum, 0, sizeof(sum));
   memset(cnt, 0, sizeof(cnt));
   for (y = 0; y < h && sceIoRead(f, row, st * 2) == st * 2; y++)
      for (x = 0; x < w; x++)
      {
         int i = (y * s / h) * s + x * s / w;
         unsigned p = row[x];
         sum[i][0] += p & 31;
         sum[i][1] += (p >> 5) & 63;
         sum[i][2] += p >> 11;
         cnt[i]++;
      }
   sceIoClose(f);
   if (y < h)
      return -1;
   for (y = 0; y < s; y++)
      for (x = 0; x < s; x++)
      {
         int i = y * s + x, c = cnt[i] ? cnt[i] : 1;
         dst[y * tw + x] = (uint16_t)((sum[i][0] + c / 2) / c |
                                      ((sum[i][1] + c / 2) / c) << 5 |
                                      ((sum[i][2] + c / 2) / c) << 11);
      }
   return 0;
}

/* The cover for `word` at s px (28 or 36) at x, y; 0 = none (no pool, no
 * file, or not made yet this frame). */
UIB_COLD int ui_cover(const char *word, int s, int x, int y, int alpha)
{
   const uib_pic *p = uib_pic_at();
   uint32_t key = 2166136261u;
   const char *c;
   int tw = s > 28 ? 40 : 32, slots = s > 28 ? 2 : 4, i, slot = -1;
   uint16_t *pool;
   if (!p || !word || (s != 28 && s != 36))
      return 0;
   pool = (uint16_t *)((char *)p + 65600u);      /* after a picture pack */
   if ((uintptr_t)pool - 0x44000000u + (uintptr_t)(slots * tw * s * 2) >
       (uintptr_t)sceGeEdramGetSize())
      return 0;
   for (c = word; *c; c++)
      key = (key ^ (unsigned char)(*c | 0x20)) * 16777619u;
   /* key: the word's hash, the size in bits 1-7, bit 0 = made */
   key = (key & ~0xFFu) | (uint32_t)s << 1 | 1u;
   for (i = 0; i < slots; i++)
      if ((UIB_ST(2 + i) | 1u) == key)
         slot = i;
   if (slot < 0)
   {
      for (i = 0; i < 4; i++)          /* the other size's slots overlap */
         if ((UIB_ST(2 + i) >> 1 & 0x7Fu) != (uint32_t)s)
            UIB_ST(2 + i) = 0;
      slot = (int)(UIB_ST(6) % (uint32_t)slots);
      UIB_ST(6) = (uint32_t)slot + 1u;
      UIB_ST(2 + slot) = uib_cover_make(word, s, pool + slot * tw * s, tw) == 0
                            ? key : key & ~1u;   /* even: no file, not again */
      sceGuTexFlush();
   }
   if (!(UIB_ST(2 + slot) & 1u))
      return 0;
   sceGuEnable(GU_TEXTURE_2D);
   sceGuTexMode(GU_PSM_5650, 0, 0, GU_FALSE);
   sceGuTexImage(0, 64, 64, tw, pool + slot * tw * s);
   sceGuTexFilter(GU_NEAREST, GU_NEAREST);
   sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
   {
      tcvtx_t *v = (tcvtx_t *)sceGuGetMemory(2 * sizeof(tcvtx_t));
      uib_spr(v, 0, 0, s, s, x, y, x + s, y + s,
              ((unsigned)(alpha & 0xFF) << 24) | 0xFFFFFFu);
      sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 |
                     GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
   }
   return 1;
}

/* ---- Open rooms' covers (online_link.h ui2.cover_ram) ------------------------
 * Linked after the syscall stubs (cold_tail.ld .text.fe_cold2), so nothing in
 * the cold tail above moves (osd_draw_body runs each frame a chip shows).
 * Open rooms runs before any game is loaded: its covers come from a cache in
 * RAM its module owns (OL_COVER_POOL bytes, zeroed: a 64-byte header -- the
 * slots' keys as ui_cover's, the round-robin word, the last make's time --
 * and 12 slots of 64 x 64 texels), up to 64 px (the panel), and their sums
 * on the heap, where uib_cover_make keeps them on the stack up to 36 px. */
/* each flavour spends the gap it has room in: a player build the ro pin's, a
 * rig build the core pin's (rooms_psp.c RS_DRAW says why) */
#ifdef GPSP_PERF_RIG
#define UIB_COLD2 __attribute__((section(".fe_tail_cold"), noinline, optimize("Os")))
#else
#define UIB_COLD2 __attribute__((section(".text.fe_cold2"), noinline, optimize("Os")))
#endif
#define UIB_RAM_SLOTS 12

UIB_COLD2 static int uib_cover_make_ram(const char *word, int s, uint16_t *dst,
                                        int tw)
{
   extern char g_dir_base[];
   char path[320];
   unsigned char hd[16];
   uint16_t row[256], (*sum)[3];
   unsigned char *cnt;
   SceIoDirent de;
   SceUID d, f = -1;
   int w = 0, h = 0, st = 0, y, x, k, n = (int)strlen(word);
   void *big;
   snprintf(path, sizeof(path), "%s/boxart", g_dir_base);
   d = sceIoDopen(path);
   if (d < 0 || n < 3)
      return -1;
   memset(&de, 0, sizeof(de));
   while (f < 0 && sceIoDread(d, &de) > 0)
   {
      const char *nm = de.d_name;
      int ln = (int)strlen(nm);
      if (ln < 5 || strcasecmp(nm + ln - 4, ".565"))
         continue;
      for (k = 0; k + n <= ln && strncasecmp(nm + k, word, (size_t)n); k++)
         ;
      if (k + n <= ln)
      {
         snprintf(path, sizeof(path), "%s/boxart/%.200s", g_dir_base, nm);
         f = sceIoOpen(path, PSP_O_RDONLY, 0);
      }
   }
   sceIoDclose(d);
   if (f < 0)
      return -1;
   if (sceIoRead(f, hd, 16) == 16 && hd[0] == '5' && hd[3] == 'R')
   {
      w = hd[4] | hd[5] << 8;
      h = hd[6] | hd[7] << 8;
      st = hd[8] | hd[9] << 8;
   }
   big = w >= s && h >= s && st <= 256 && st >= w ? calloc(1, (size_t)(s * s * 7)) : NULL;
   if (!big)
   {
      sceIoClose(f);
      return -1;
   }
   sum = (uint16_t (*)[3])big;
   cnt = (unsigned char *)big + s * s * 6;
   for (y = 0; y < h && sceIoRead(f, row, st * 2) == st * 2; y++)
      for (x = 0; x < w; x++)
      {
         int i = (y * s / h) * s + x * s / w;
         unsigned p = row[x];
         sum[i][0] += p & 31;
         sum[i][1] += (p >> 5) & 63;
         sum[i][2] += p >> 11;
         cnt[i]++;
      }
   sceIoClose(f);
   if (y < h)
   {
      free(big);
      return -1;
   }
   for (y = 0; y < s; y++)
      for (x = 0; x < s; x++)
      {
         int i = y * s + x, c = cnt[i] ? cnt[i] : 1;
         dst[y * tw + x] = (uint16_t)((sum[i][0] + c / 2) / c |
                                      ((sum[i][1] + c / 2) / c) << 5 |
                                      ((sum[i][2] + c / 2) / c) << 11);
      }
   free(big);
   return 0;
}

/* A cover of s <= 64 px for `word` from the RAM cache; 0 = none yet.  At
 * most one is made a frame (a box-art read), so a list fills its covers in
 * one by one. */
UIB_COLD2 int ui_cover_ram(void *pool, const char *word, int s, int x, int y,
                           int alpha)
{
   uint32_t *keys = (uint32_t *)pool, key = 2166136261u;
   uint16_t *tex;
   const char *c;
   int i, slot = -1;
   if (!pool || !word || s < 8 || s > 64)
      return 0;
   for (c = word; *c; c++)
      key = (key ^ (unsigned char)(*c | 0x20)) * 16777619u;
   key = (key & ~0xFFu) | (uint32_t)s << 1 | 1u;
   for (i = 0; i < UIB_RAM_SLOTS; i++)
      if ((keys[i] | 1u) == key)
         slot = i;
   if (slot < 0)
   {
      unsigned now = sceKernelGetSystemTimeLow();
      if (now - keys[13] < 12000u)
         return 0;
      keys[13] = now;
      slot = (int)(keys[12] % UIB_RAM_SLOTS);
      keys[12] = (uint32_t)slot + 1u;
      tex = (uint16_t *)((char *)pool + 64) + slot * 64 * 64;
      keys[slot] = uib_cover_make_ram(word, s, tex, 64) == 0 ? key : key & ~1u;
      sceKernelDcacheWritebackRange(tex, 64 * 64 * 2);
      sceGuTexFlush();
   }
   if (!(keys[slot] & 1u))
      return 0;
   tex = (uint16_t *)((char *)pool + 64) + slot * 64 * 64;
   sceGuEnable(GU_TEXTURE_2D);
   sceGuTexMode(GU_PSM_5650, 0, 0, GU_FALSE);
   sceGuTexImage(0, 64, 64, 64, tex);
   sceGuTexFilter(GU_NEAREST, GU_NEAREST);
   sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
   {
      tcvtx_t *v = (tcvtx_t *)sceGuGetMemory(2 * sizeof(tcvtx_t));
      uib_spr(v, 0, 0, s, s, x, y, x + s, y + s,
              ((unsigned)(alpha & 0xFF) << 24) | 0xFFFFFFu);
      sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 |
                     GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
   }
   return 1;
}
