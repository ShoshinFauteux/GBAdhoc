/* video_psp.h — GU video layer for the native PSP frontend (Phase 2).
 *
 * Owns: GU init/term, the RGB565→PSP-5650 staging conversion (the hw
 * color-order fix — see stage_convert in video_psp.c), scaling modes +
 * filter (plan §8 Settings/Video), the pre-swap GE drawbuffer readback
 * (color regression check), and overlay primitives (rects + 8x16 text)
 * used by the OSD/toast layer and the menu UI.
 *
 * All calls from the main/emu thread only.
 */
#ifndef VIDEO_PSP_H
#define VIDEO_PSP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VID_SCR_W 480
#define VID_SCR_H 272

enum
{
   VID_SCALE_1X      = 0,  /* 240x160 centered (hw-confirmed v1 default) */
   VID_SCALE_FIT     = 1,  /* aspect-preserving fill: 408x272 centered   */
   VID_SCALE_STRETCH = 2,  /* fullscreen 480x272                          */
   /* Exact 2x, always nearest: every source pixel is a 2x2 block.  A
    * 240x160 GBA picture is 480x320, so the middle 136 source rows are shown
    * (12 cropped top and bottom); a 160x144 GB picture is 320x288 -> the
    * middle 136 rows (4 cropped each side) at 320x272 with 80 px bars.
    * Appended, not inserted: CONFIG.INI stores the number. */
   VID_SCALE_INT2    = 3,
   VID_SCALE_MODES   = 4
};

enum
{
   VID_FILTER_NEAREST  = 0,
   VID_FILTER_BILINEAR = 1,
   /* SHARP BILINEAR (docs/SHARP-BILINEAR.md): nearest-upscale by an integer
    * factor into a VRAM render target, then draw THAT with GU_LINEAR at the
    * final size.  Pixels stay square and crisp, and only the one output pixel
    * on each source-pixel edge is blended, so a non-integer scale (Fit,
    * Stretch) does not shimmer as the picture scrolls.  At an exact integer
    * scale (1x, 2x) it draws plain nearest, pixel-identical.  Appended, not
    * inserted: CONFIG.INI stores the number, and an older build reads 2 as
    * bilinear (its loader maps any non-zero filter to 1). */
   VID_FILTER_SHARP    = 2,
   /* GRID FILTERS (video_psp.c "GRID FILTERS", docs/DISPLAY-FEATURES.md):
    * the picture drawn nearest with a mask whose period is one GAME pixel --
    * LCD grid (rows and columns), dot grid (their crossings), scanlines
    * (rows).  Nothing to draw at 1x, where a game pixel is one screen pixel:
    * those show plain nearest.  Appended: an older build reads 3..5 as
    * bilinear. */
   VID_FILTER_LCD      = 3,
   VID_FILTER_DOT      = 4,
   VID_FILTER_SCAN     = 5,
   VID_FILTER_MODES    = 6
};

/* ---- THE PICTURE AS THREE ROWS (docs/DISPLAY-FEATURES.md "Filters v2") ----
 *
 * Settings shows the look as Smoothing x Screen effect x Colour.  Smoothing
 * and Screen effect are drawn here (the GE); Colour is the core's
 * (video.h PRESENTATION COLOUR) for GBA and the DMG palette for GB/GBC.
 *
 * VID_FILTER_* above stays the CONFIG.INI `filter` value an older build reads:
 * vid_filter_split() turns one into the two rows (0..5 map exactly), and
 * vid_filter_join() gives the closest value for a pair, so an older build
 * reading a new file still shows the same smoothing or grid. */
enum
{
   VID_SMOOTH_NEAREST  = VID_FILTER_NEAREST,
   VID_SMOOTH_BILINEAR = VID_FILTER_BILINEAR,
   VID_SMOOTH_SHARP    = VID_FILTER_SHARP,
   VID_SMOOTH_MODES    = 3
};
/* Screen effects.  Every mask's period is ONE GAME PIXEL at every scale
 * (video_psp.c "GRID FILTERS"); what cannot line up at a scale is not drawn
 * there (vid_fx_state).  The values are CONFIG.INI's `effect_<console>`:
 * append only. */
enum
{
   VID_FX_NONE      = 0,
   VID_FX_LCD       = 1,   /* rows and columns              (GBA, GB, GBC) */
   VID_FX_DOT       = 2,   /* their crossings               (GBA, GB, GBC) */
   VID_FX_SCAN      = 3,   /* rows                          (GBA, GB, GBC) */
   VID_FX_VINTAGE   = 4,   /* faint grid + warm reflective tone   (all)    */
   VID_FX_RGB       = 5,   /* R|G|B stripes per pixel: 3x columns (GB, GBC) */
   VID_FX_RGB_VIVID = 6,   /* the same, stronger                  (GB, GBC) */
   VID_FX_MODES     = 7
};
/* What an effect does at a geometry, for the Settings value text. */
enum
{
   VID_FXS_ON      = 0,    /* drawn as designed                            */
   VID_FXS_OFF_1X  = 1,    /* 1x: a game pixel is one screen pixel: none   */
   VID_FXS_TONE_1X = 2,    /* vintage at 1x: the tone only, no grid        */
   VID_FXS_NEED_3X = 3,    /* RGB stripes need 3 screen px per game px:
                            * GB/GBC Stretch only; nothing drawn elsewhere  */
   VID_FXS_NA      = 4     /* not offered for this console                 */
};

static inline void vid_filter_split(int filter, int *smooth, int *fx)
{
   if (filter >= VID_FILTER_LCD && filter < VID_FILTER_MODES)
   {
      *smooth = VID_SMOOTH_NEAREST;          /* the grids drew nearest */
      *fx = VID_FX_LCD + (filter - VID_FILTER_LCD);
      return;
   }
   *smooth = filter == VID_FILTER_SHARP ? VID_SMOOTH_SHARP
           : filter ? VID_SMOOTH_BILINEAR : VID_SMOOTH_NEAREST;
   *fx = VID_FX_NONE;
}

static inline int vid_filter_join(int smooth, int fx)
{
   /* An older build has one value: the grid when one is on (vintage is the
    * LCD grid's shape, RGB stripes are an LCD grid with tint), else the
    * smoothing. */
   if (fx == VID_FX_LCD || fx == VID_FX_VINTAGE || fx == VID_FX_RGB ||
       fx == VID_FX_RGB_VIVID)
      return VID_FILTER_LCD;
   if (fx == VID_FX_DOT)  return VID_FILTER_DOT;
   if (fx == VID_FX_SCAN) return VID_FILTER_SCAN;
   return smooth >= 0 && smooth < VID_SMOOTH_MODES ? smooth
                                                   : VID_FILTER_NEAREST;
}

/* Is `fx` offered for this console (gb: the picture is GB/GBC)? */
static inline int vid_fx_offered(int fx, int gb)
{
   if (fx < 0 || fx >= VID_FX_MODES)
      return 0;
   return gb || (fx != VID_FX_RGB && fx != VID_FX_RGB_VIVID);
}

void vid_init(void);
void vid_term(void);

void vid_set_mode(int scale, int filter);
/* The two GE rows directly (Settings). */
void vid_set_look(int scale, int smooth, int fx);
int  vid_scale_mode(void);
int  vid_filter(void);           /* legacy join of the two rows */
int  vid_smooth(void);
int  vid_fx(void);
const char *vid_scale_name(int scale);
const char *vid_filter_name(int filter);
const char *vid_smooth_name(int smooth);
const char *vid_fx_name(int fx);
/* VID_FXS_* for effect `fx` at scale `scale` over a w x h source. */
int  vid_fx_state(int fx, int scale, unsigned w, unsigned h);

/* Cycle the runtime presets (Triangle, plan §8): 1x → fit → fit+bilinear
 * → stretch → stretch+bilinear → 1x. Returns the new preset's name.  2x is
 * NOT in the cycle (opt-in from Settings: it crops the GBA picture, which a
 * player cycling past would not expect); from 2x the cycle goes to fit.
 * The two smoothed presets use the smoothing the player last CHOSE: after
 * sharp bilinear was set (Settings or CONFIG.INI) they are "fit sharp" and
 * "stretch sharp"; otherwise the cycle is exactly what it always was. */
const char *vid_cycle_preset(void);

/* Blit one libretro-RGB565 GBA frame through the GU path at the current
 * scale/filter. Converts channel order into the staging buffer. */
void vid_draw_frame(const uint16_t *pix, unsigned w, unsigned h,
                    size_t pitch_bytes);

/* ADR-0080: draw a frame the Media Engine already staged into a
 * 256-texel-stride main-RAM buffer — the list-build half of
 * vid_draw_frame with the CPU copy removed.  `staged` must be coherent
 * in RAM (ME writes it uncached). */
void vid_draw_prestaged(const uint16_t *staged, unsigned w, unsigned h);

/* ---- staging-buffer placement (ADR-0034, settled by hardware) ------------
 * The blit costs ~2.5 ms/frame on hardware and unlike the rest of the frame
 * budget it IS our code.  All three placements ship and `config.ini
 * blit_mode` picks one with no rebuild; the DEFAULT is 2 (VRAM), decided by
 * measurement on a PSP-1000 (us/frame, 6-8 windows each, ~6 us spread):
 *
 *              stage    gu    tot
 *   0 cached    1337   1176   2513
 *   1 uncached  1041   1174   2215
 *   2 vram      1071    728   1800
 *
 * **Read the `gu` column.**  We predicted these modes would move `stage`
 * only and leave the GE alone; they do not.  VRAM's win is mostly the GE
 * reading its source texture out of local memory (1176 -> 728, -38 %),
 * which dwarfs the fact that its CPU-side writes are marginally SLOWER than
 * mode 1's (1071 vs 1041).  The rig predicted none of this: it reported all
 * three identical to the microsecond. */
enum
{
   /* Cached RAM staging + sceKernelDcacheWritebackRange over 82 KiB every
    * frame.  The original path; kept for the A/B. */
   VID_BLIT_CACHED   = 0,
   /* Same RAM buffer written through the uncached mirror (0x40000000|addr):
    * stores go straight to memory, so there is no cache to write back and
    * the 76.8 KiB never crosses the bus twice.  Best CPU-side number of the
    * three, and still 415 us/frame worse overall than VRAM. */
   VID_BLIT_UNCACHED = 1,
   /* Staging in VRAM (sceGeEdramGetAddr + a bump above the display and
    * depth buffers), written uncached.  No writeback, and — the part that
    * actually won it — the GE fetches the texture from local memory.
    * DEFAULT.  Falls back to VID_BLIT_CACHED if the bump does not fit. */
   VID_BLIT_VRAM     = 2,
   VID_BLIT_MODES    = 3
};

/* Selects the staging placement.  Safe before or after vid_init(); falls
 * back to VID_BLIT_CACHED if VRAM has no room.  Returns the mode actually
 * in force. */
int  vid_set_blit_mode(int mode);
int  vid_blit_mode(void);
const char *vid_blit_mode_name(int mode);

/* Blit cost since the last call, in microseconds, then reset.  `stage` is
 * the RGB565->5650 conversion (plus the cache writeback in mode 0); `gu` is
 * the GE list build and the sceGuSync that waits for it.
 *
 * `wait` SPLITS `gu` (ADR-0038).  It is the sceGuSync alone — the part of
 * the frame where the CPU is stopped doing nothing while the GE rasterises,
 * and therefore the only part a deferred-sync scheme could ever recover.
 * `gu - wait` is list building, which is real CPU work and stays whatever we
 * do.  These were one number until now, which is precisely why nobody could
 * say whether deferring the sync was worth 700 us or 70; measure first. */
void vid_blit_prof(unsigned *frames,
                   unsigned *stage_us, unsigned *stage_max,
                   unsigned *gu_us,    unsigned *gu_max,
                   unsigned *wait_us,  unsigned *wait_max);

/* Overlay pass (OSD chips/toasts over the game, or full menu screens):
 * begin(clear=1) starts from a cleared black frame (menu screens);
 * begin(clear=0) draws on top of whatever is already in the drawbuffer.
 * Coordinates are screen pixels; colors are libretro RGB565 + alpha. */
void vid_overlay_begin(int clear);
void vid_rect(int x, int y, int w, int h, uint16_t rgb565, int alpha);
void vid_text(int x, int y, const char *str, uint16_t rgb565);
#ifdef GPSP_PERF_RIG
/* WHAT IS ON SCREEN, for a harness `ui_script` (docs/GBA-LINK-UI.md 9): every
 * string drawn and every selection band, one frame at a time, so a fixture
 * reads the menus the way a player does and a changed menu fails by name.
 * Off (one branch per string) unless a script asks. */
void vid_seen_enable(int on);
void vid_seen_band(int y, int h);
void vid_seen_frame(void);            /* a frame ended: it becomes "the view" */
int  vid_seen_has(const char *alts);  /* "A|B": 1 if any is on the view */
int  vid_seen_band_has(const char *alts); /* -1 no band, else on its row? */
const char *vid_seen_band_row(void);  /* the band row's first string, or "" */
void vid_seen_report(void);           /* EVT route_screen, last non-empty view */
#endif
/* PSP button glyphs, baked into both faces after the ASCII range
 * (tools/bake_font.py EXTRAS).  Ordinary proportional glyphs: vid_text_w
 * measures them and vid_text draws them, so a hint is a plain string.
 * CONCATENATE, never embed: "\x81 play" is fine but "\x80exit" reads the
 * 'e' as a hex digit -- always write VID_GLYPH_O " exit". */
#define VID_GLYPH_TRI    "\x7F"
#define VID_GLYPH_O      "\x80"
#define VID_GLYPH_X      "\x81"
#define VID_GLYPH_SQ     "\x82"
#define VID_GLYPH_STAR   "\x83"
#define VID_GLYPH_STAR_O "\x84"
/* The d-pad, as arrows (issue #31): VID_GLYPH_UP VID_GLYPH_DOWN " move". */
#define VID_GLYPH_LEFT   "\x85"
#define VID_GLYPH_RIGHT  "\x86"
#define VID_GLYPH_UP     "\x87"
#define VID_GLYPH_DOWN   "\x88"
/* Larger semibold face, for screen titles. */
void vid_text_hd(int x, int y, const char *str, uint16_t rgb565);
/* Text is PROPORTIONAL: ask for the width, never strlen * FE_FONT_W. */
int  vid_text_w(const char *str);
int  vid_text_hd_w(const char *str);
/* Optical centring of one line of vid_text in a box (a selection band, a
 * chip, a plate): the box top that centres the cap height of text drawn at
 * text_y, and the inverse, the text y that centres it in a given box.  Both
 * read the metrics from the atlas (video_psp.c fu_cap). */
int  vid_band_y(int text_y, int band_h);
int  vid_text_y_in(int box_y, int box_h);
void vid_text_center(int y, const char *str, uint16_t rgb565);
/* GE scissor: confine subsequent draws to a rectangle, then release it. */
/* The GBAdhoc wordmark, tinted like text.  151x24 at the top-left: the
 * grid-snapped 4 px-stroke bake (tools/bake_logo.py), sampled NEAREST 1:1.
 * Drawn size of the wordmark, so callers can centre it without pulling in
 * the generated atlas header. Must match logo_ui.h's LOGO_W/LOGO_H (a
 * static assert in video_psp.c holds them together). */
#define VID_LOGO_W 151
#define VID_LOGO_H 24
void vid_logo(int x, int y, uint16_t rgb565, int alpha);
/* THE BAKED UI (ui_bake.inc.c; tools/ui_assets/bake.py): ui.pak, read into
 * VRAM at boot.  With it, vid_logo draws the logo in its own colours (the
 * day palette for a dark ink, else night) and vid_text / vid_text_hd draw
 * the baked faces (Inter 15, Shippori Mincho 19), which add UI_GLYPH_*
 * (ui_pak.h).  vid_ui_ready: 1 when it loaded.  vid_logo_w: the logo's
 * width (VID_LOGO_W without the pack). */
int  vid_ui_ready(void);
int  vid_logo_w(void);
/* A piece (UIP_*, ui_pak.h) at x,y, tinted and faded: ui_piece 1:1;
 * ui_box w x h, a 9-slice piece's corners 1:1 and its edges stretched.
 * Inside an overlay pass; nothing without the pack. */
void ui_piece(int id, int x, int y, uint16_t tint, int alpha);
void ui_box(int id, int x, int y, int w, int h, uint16_t tint, int alpha);
/* The matchmaking screens' pictures and covers (ui_bake.inc.c; the online
 * module's online_ui2): picture 0 moon, 1 mountain strip, 2 paper grain
 * repeated over w x h, of the day (light) or night set; cover: the box art
 * whose file name holds `word`, 28 or 36 px, 0 = none. */
void ui_picture(int which, int light, int x, int y, int w, int h, int alpha);
int  ui_cover(const char *word, int s, int x, int y, int alpha);
/* Open rooms: a cover of s <= 64 px from a RAM cache the caller owns
 * (online_link.h OL_COVER_POOL bytes, zeroed). */
int  ui_cover_ram(void *pool, const char *word, int s, int x, int y, int alpha);
/* A progress bar 4 px tall from the round2 piece: the track in `track`,
 * done / total of it in `fill`. */
void ui_bar(int x, int y, int w, unsigned done, unsigned total,
            uint16_t track, uint16_t fill);
/* vid_text with an alpha: the vertex alpha multiplies the glyph coverage
 * exactly as vid_logo's does (T8 + alpha CLUT, MODULATE, GU_TCC_RGBA).
 * The game-list crossfade (docs/INPROC-RETURN.md). */
void vid_text_a(int x, int y, const char *str, uint16_t rgb565, int alpha);
void vid_clip(int x, int y, int w, int h);
void vid_clip_off(void);
/* Rects, gradients, images and text draw `dx` px to the right until the
 * next call; 0 = where asked.  The Settings L / R slide (ui_psp.c). */
void vid_shift_x(int dx);
/* Vertical gradient fill (top color -> bottom color), same pass/rules as
 * vid_rect.  Drawn as one triangle strip so the GE interpolates per-pixel. */
/* Constant colour, ramped alpha -- a scrim that fades out per-pixel. */
void vid_gradient_a(int x, int y, int w, int h,
                    uint16_t rgb565, int a_top, int a_bot);
void vid_gradient(int x, int y, int w, int h,
                  uint16_t top565, uint16_t bot565, int alpha);
/* Draw the top-left srcw x srch texels of a texw x texh RGB565 (PSP channel
 * order) buffer, scaled to w x h at x,y.  texw/texh MUST be powers of two —
 * the GE samples nothing else — while srcw/srch may be any sub-rect, which
 * is how portrait box art lives inside a square allocation.  `pix` must be
 * 16-byte aligned and the caller must have written the texels back to memory
 * before the overlay pass ends — the UI box-art loader does this once at
 * load.  alpha 255 = opaque.  Used by the game-gallery browser. */
/* vid_image onto the emulator's own destination rect (honours scale/filter).
 * Overlay-safe: unlike vid_draw_prestaged it does not open a display list. */
void vid_image_screen(const uint16_t *pix, int texw, int texh,
                      int srcw, int srch, int alpha);
void vid_image(int x, int y, int w, int h, const uint16_t *pix,
               int texw, int texh, int srcw, int srch, int alpha);
/* 1:1, NEAREST, opaque: the top-left w x h texels at x,y unfiltered (the
 * harness's injected menu backdrop, docs/UI-OVERLAY.md). */
void vid_image_px(int x, int y, int w, int h, const uint16_t *pix,
                  int texw, int texh);
/* vid_image with NEAREST sampling, opaque. */
void vid_image_nearest(int x, int y, int w, int h, const uint16_t *pix,
                       int texw, int texh, int srcw, int srch);
/* THE SAVE STATES PAGE'S PREVIEW TEXTURE (docs/UI-OVERLAY.md section 13):
 * 256x256 RGB565 in VRAM above the sharp target, uncached; NULL when the
 * eDRAM has no room (the page then never reads a .shot).  vid_shot_rows
 * copies `rows` rows of 256 texels into it from row y0; vid_shot_draw draws
 * its top-left w x h at x,y 1:1, nearest, inside an overlay pass. */
uint16_t *vid_shot_tex(void);
void vid_shot_rows(int y0, const void *src, int rows);
void vid_shot_draw(int x, int y, int w, int h);
void vid_overlay_end(void);
#ifdef REWIND
/* The rewind ring (docs/REWIND.md): the three shapes it is made of, inside
 * a vid_overlay_begin / _end pair.  Angles in radians, 0 = right, growing
 * clockwise on screen (y down).
 * vid_arc: a band of width `w` centred on radius `r` from a0 to a1, its
 * alpha running from alpha0 at a0 to alpha1 at a1; additive = brightens
 * what is under it instead of covering it.
 * vid_disc: a filled dot.  vid_seg: a straight stroke of width `w`. */
void vid_arc(float cx, float cy, float r, float w, float a0, float a1,
             uint16_t rgb565, int alpha0, int alpha1, int additive);
void vid_disc(float cx, float cy, float r, uint16_t rgb565, int alpha);
void vid_seg(float x0, float y0, float x1, float y1, float w,
             uint16_t rgb565, int alpha);
#endif

/* ---- deferred GE sync (ADR-0040, `config.ini gu_defer`, DEFAULT OFF) -----
 * ON leaves a finished display list running on the GE instead of blocking
 * on it, and waits at the last safe moment — after the main loop's vblank
 * wait, immediately before the swap — so the GE rasterises through idle
 * time the frame was spending anyway.  The recoverable amount is exactly
 * the loop's idle: small at full speed, ~9 ms during a 40 fps clamped
 * session.  A/B it IN A SESSION and read `wait=` in blit_prof.
 *
 * Off by default: it is a concurrency change to the display path, and the
 * test rig can prove it draws correctly but cannot price it. */
int  vid_gu_defer(void);
void vid_set_gu_defer(int on);

/* Wait for any in-flight display list. Call before modifying/freeing a
 * texture the GE may still be reading, or touching its drawbuffer behind
 * the GU's back; vid_swap() and vid_dump_ge() already do it. */
void vid_gu_flush(void);

/* Swap buffers (tracks which VRAM buffer is being drawn).  Flushes first. */
/* Black both display buffers with plain stores (no GE).  For the suspend
 * path: the LCD shows stale VRAM the instant it powers on. */
void vid_blank_all(void);
/* Returns 1 when a flip was submitted (PSP_DISPLAY_SETBUF_NEXTFRAME: it
 * latches at the NEXT vblank start), 0 when nothing was drawn and the screen
 * is held, or the submit failed.  Callers that ignore it are unchanged. */
int  vid_swap(void);

/* LOW LATENCY (docs/LOW-LATENCY.md).  1 while a deferred display list is
 * still executing on the GE -- a peek, never a wait.  Lets the main loop
 * submit a flip BEFORE the vblank it is meant to latch on, without stalling
 * the CPU on a list that has not finished. */
int  vid_gu_busy(void);
/* 1 when the buffer the last vid_swap() submitted is the one the display
 * shows now (sceDisplayGetFrameBuf IMMEDIATE).  Hardware evidence for WHICH
 * vblank a NEXTFRAME flip latches on. */
int  vid_flip_latched(void);

/* GE drawbuffer readback (color-order regression check): writes the buffer
 * that was just drawn (pre-swap) as a 24bpp BMP, decoding VRAM bytes with
 * the REAL GE 5650 layout. Returns 0 on success. */
int vid_dump_ge(const char *path);

/* "As displayed" screenshots (video_psp.c, the section of that name): the
 * 480x272 game picture as the GE drew it -- scaled, smoothed, effects,
 * colour, ambient bars -- without anything drawn over it (OSD, rewind HUD,
 * menus).  vid_cap_frame: that picture, uncached VRAM in the GE's 5650
 * layout, with its size and pitch, or NULL when the newest picture has an
 * overlay on it; vid_cap_arm then has the next game picture taken before
 * its overlay is drawn (1 = armed; 0 = no VRAM for it, or not a triple-
 * buffered build); vid_cap_reset forgets an armed or held picture.  Main
 * thread only, like every GE call. */
const uint16_t *vid_cap_frame(unsigned *w, unsigned *h, size_t *pitch_bytes);
int  vid_cap_arm(void);
void vid_cap_reset(void);

/* ---- ambient bars (docs/DISPLAY-FEATURES.md, look in ambient_look.h) -----
 *
 * What fills the screen outside the picture, drawn by vid_draw_frame /
 * vid_draw_prestaged IN PLACE OF the clear they already did; nothing when
 * the picture covers the screen.  Two looks:
 *   ART   one AMB_W x AMB_H texture in VRAM above the staging buffer (no
 *         main RAM: on a PSP-1000 the core takes every heap byte at ROM
 *         load), baked once from the hero art at launch; one textured sprite
 *         per bar, the scrim folded in as a MODULATE colour.
 *   GLOW  the picture's own left and right edges, sampled live (a few dozen
 *         pixels every other frame), eased, drawn as gouraud strips.
 * `mode` is a PCFG_AMB_*: none, art (the art, else the glow), game (the
 * glow).  Setting it restarts the glow from the next frame. */
void vid_ambient_mode(int mode);
/* Bake from a PSP-order RGB565 image (w x h at `stride` texels), cover-
 * cropped to the screen's shape.  `precomposed` = it came from hero/ (the
 * lighter scrim).  0 = ok, -1 = no VRAM room (the bars then show the
 * glow, never an error anywhere else).  Logs EVT ambient_bake. */
int  vid_ambient_bake_art(const uint16_t *src, int stride, int w, int h,
                          int precomposed);
/* The same from a small box-art cover (the browser's 128-px cache), blurred
 * AMB_COVER_BLUR_PASSES more so its lettering does not read through a
 * menu.  The browser's Settings backdrop only. */
int  vid_ambient_bake_cover(const uint16_t *src, int stride, int w, int h);
/* 0 = nothing baked, 1 = art. */
int  vid_ambient_source(void);
/* Draw the baked ART at x,y,w,h inside an overlay pass --
 * the loading screen's background.  Returns 0 when there is none. */
int  vid_ambient_image(int x, int y, int w, int h, int alpha);
/* Forget a baked ART source (the texture's bytes stay, unused): the
 * browser's Settings backdrop is put back to "nothing baked" on close. */
void vid_ambient_drop(void);

#ifdef __cplusplus
}
#endif

#endif /* VIDEO_PSP_H */
