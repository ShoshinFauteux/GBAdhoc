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
   got = sceIoRead(f, (void *)UIB_HDR, room);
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
