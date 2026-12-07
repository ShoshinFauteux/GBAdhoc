/* online_link.h -- the ABI between the EBOOT and gbadhoc_online.prx, the
 * on-demand online-play module (docs/ONLINE-TUNNEL.md section 8).
 *
 * WHY A MODULE.  Online play is experimental and most players never turn it
 * on, but in the EBOOT its ~14 KB of code cost 16 KiB of boot heap on every
 * console: the pinned layout moves in 8 KiB steps.  As a PRX it is loaded
 * only when a session goes online, into the 1 MiB of user partition that
 * PSP_HEAP_SIZE_KB(-1024) leaves outside newlib's heap (where the net
 * modules, the ME and HOME modules already live), and unloaded when the
 * session ends.  Boot heap equals an ONLINE=0 build's.
 *
 * THE HANDSHAKE.  The EBOOT starts the module with one argument, a pointer
 * to an online_link.  The module checks the host table's magic, version and
 * size, fills the api table (its own magic, version and size), and returns
 * 0; a mismatch returns OL_ERR_ABI and the EBOOT unloads it.  No exports
 * beyond syslib: everything goes through these two tables (the ADR-0080
 * pattern of gbadhoc_home.prx).
 *
 * The module has no libc of its own: memory and formatting come from the
 * host table, so it never takes a heap of its own from the partition.
 */
#ifndef ONLINE_LINK_H
#define ONLINE_LINK_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#include "../../netdrv/netdrv.h"

#define OL_MAGIC_HOST 0x474F4C48u   /* 'GOLH' */
#define OL_MAGIC_API  0x474F4C41u   /* 'GOLA' */
/* Bump on ANY change to either table or to the semantics of a call. */
#define OL_VERSION    11u   /* 3: room[16] (invite codes), api.slot; the host chip/toast. 4: both (beta.4 fix 1).
                              5: host.cancel (HW-1 r4-L3: the LINKING screen's O cancel).
                              6: api.side_* (the link session's side lane online).
                              7: matchmaking: link.ui, link.mm (the v6 tables keep
                                 their shape: the EBOOT's .data must not grow)
                              8: link.ui2, the baked UI (pieces, pictures, covers)
                              9: Open rooms (gbadhoc_rooms.prx): mm.panel(NULL)
                                 = online_mm_ext, ui2.logo, ui2.picture 3/4,
                                 ui2.cover_ram; mm out act OL_MM_RESUME, crumb ""
                                 (claude/server-browser); separately, link.dir and
                                 online_cfg.wifi == OL_NET_USB: USB mode
                                 (claude/usb-link).  Both branches took 9.
                              10: both 9s together (claude/release-next): the
                                 Open rooms tables and link.dir/USB mode in one
                                 EBOOT and its three user modules; online_br_in.usb
                                 (Open rooms over USB (via PC))
                              11: hosting from Open rooms: online_gw.pick with an
                                 empty code = host (game, mode); the first menu
                                 frame then answers OL_MM_HOST with code "C" or
                                 "A" (the link type) */
#define OL_ERR_ABI    (-0x4F4C)

/* v9: online_cfg.wifi's value for Network: USB (via PC), above the XMB's ten
 * connection slots.  The module then reaches the network through
 * gbadhoc_usb.prx and GBAdhoc Link on a PC (docs/USB-LINK.md); the EBOOT
 * leaves Wi-Fi off.  CONFIG.INI online_wifi = 11. */
#define OL_NET_USB    11

/* v7: the EBOOT's overlay drawing (video_psp.h), for the matchmaking screens
 * the module draws (online_mm_api frame, panel).  Called only inside the
 * EBOOT's vid_overlay_begin .. end pass of a menu frame.  disc is NULL in a
 * build without it (square dots); seen_band is NULL outside a harness build. */
typedef struct online_ui
{
   void (*rect)(int x, int y, int w, int h, uint16_t rgb565, int alpha);
   void (*text)(int x, int y, const char *s, uint16_t rgb565);
   void (*text_hd)(int x, int y, const char *s, uint16_t rgb565);
   int  (*text_w)(const char *s);
   int  (*text_hd_w)(const char *s);
   void (*disc)(float cx, float cy, float r, uint16_t rgb565, int alpha);
   int  (*band_y)(int text_y, int band_h);
   void (*seen_band)(int y, int h);
} online_ui;

/* v8: the baked UI (psp/ui_bake.inc.c; tools/ui_assets/bake.py) for the
 * matchmaking screens, the same calls the EBOOT's own menus use.  piece /
 * box: a baked piece (ui_pak.h UIP_*), tinted and faded, 1:1 or 9-slice.
 * picture: the woodblock's moon (0), mountain strip (1) or paper grain (2,
 * repeated over w x h) of the theme (light = day), held in VRAM by the
 * EBOOT.  cover: the player's box art whose file name holds `word`, s = 28
 * or 36 px; 0 = none (the screen draws an empty slot).  A const table in
 * the EBOOT's text. */
typedef struct online_ui2
{
   uint32_t size;
   void (*piece)(int id, int x, int y, uint16_t tint, int alpha);
   void (*box)(int id, int x, int y, int w, int h, uint16_t tint, int alpha);
   void (*picture)(int which, int light, int x, int y, int w, int h,
                   int alpha);
   int  (*cover)(const char *word, int s, int x, int y, int alpha);
   /* v9: the logo (its own colours: the day palette when ink is dark);
    * picture also 3 = the game list's plate, 4 = the loading plate (480 x
    * 272, 1:1); cover_ram: a cover of any size up to 64 px from a cache in
    * RAM the caller owns (Open rooms: OL_COVER_POOL bytes, zeroed), so a
    * list of many games keeps its covers */
   void (*logo)(int x, int y, uint16_t ink, int alpha);
   int  (*cover_ram)(void *pool, const char *word, int s, int x, int y, int alpha);
   void (*toast_drop)(void);    /* v9: every queued toast goes (a card says why) */
} online_ui2;
#define OL_COVER_SLOTS 12
#define OL_COVER_POOL  (64 + OL_COVER_SLOTS * 64 * 64 * 2)   /* 98,368 B */


/* v7: who this console is, for the lobby gateway (the wire's ident block,
 * docs/ONLINE-MATCHMAKING.md).  Filled by the EBOOT (online_psp_ident). */
typedef struct online_who
{
   char    build[16];           /* the build stamp, as up() sends it to the relay */
   char    game[4];             /* GBA header code; a GB title's first four */
   uint8_t rom_id[4];           /* the cartridge SHA-1's first bytes (online_psp.c) */
   uint8_t mode;                /* 0 Link Cable, 1 Wireless Adapter */
   uint8_t gba;                 /* 1 GBA, 0 GB/GBC (screen texts only) */
   char    nick[20];            /* UTF-8, cut on a character boundary */
   char    title[48];           /* the running game's name, for the screens */
} online_who;

typedef struct online_host
{
   uint32_t magic, version, size;
   void *(*calloc_)(size_t n, size_t sz);
   void  (*free_)(void *p);
   int   (*vsnprintf_)(char *out, size_t cap, const char *fmt, va_list ap);
   void  (*evt)(const char *line);              /* one EVT line, no newline */
   /* infrastructure Wi-Fi (psp/mgift_net.c): the EBOOT brings it up BEFORE
    * loading the module -- the module imports sceNetInet / sceNetResolver,
    * whose libraries exist only once the net modules are loaded -- and takes
    * it down after unloading it.  The module only asks. */
   int   (*wifi_is_up)(void);
   const char *(*local_ip)(void);
   /* a bounded wait is progress for the harness stall exit; NULL in a release */
   void  (*beat)(void);
   /* the session chip and a toast (osd_psp.c): the module shows the path
    * to the other PSP and its ping, "Online ABCD  Direct 12 ms", and a
    * change of path.  In the host TABLE, not EBOOT code: the EBOOT has no
    * text to spare (docs/LAYOUT-PINNING.md) */
   void  (*chip)(const char *text);
   void  (*toast)(const char *fmt, ...);
   /* v5: nonzero = the player cancelled the bring-up (O on the LINKING
    * screen; the EBOOT holds the power switch over it, so it must end on
    * request).  up() polls it in its waits and gives up as on a failure,
    * why = "cancelled".  NULL = no cancel (every other caller). */
   int   (*cancel)(void);
} online_host;

/* What the session needs from the EBOOT's configuration (online_psp.c). */
typedef struct online_cfg
{
   char relay[64];              /* host name or a.b.c.d[:port] */
   char room[16];               /* as typed: 4 letters (a room code, looked up),
                                   8 or 11 symbols (an invite code), "" = host:
                                   the server picks */
   int  direct, wifi, mode;
   unsigned drop_direct_ms;
} online_cfg;

/* v7: matchmaking's part of the configuration (online_mm_api.config, given
 * before up() and open()).  A host's room is announced to the lobby gateway
 * (the relay's host, port `port`; 0 = the relay's port + 2) while it waits
 * for its partner, with `ticket` when it answers a quick match. */
typedef struct online_mm_cfg
{
   unsigned port;
   uint32_t ticket;
   int      announce;
   online_who who;
} online_mm_cfg;

/* v7: one menu frame of the matchmaking screens (api.mm_frame). */
enum { OL_MM_NONE, OL_MM_BACK, OL_MM_JOIN, OL_MM_HOST,
       OL_MM_RESUME };   /* v9: close the menu, back to the game */
typedef struct online_mm_in
{
   unsigned edges;              /* the menu's pad edges this frame */
   uint16_t sel, item, dim, value, accent, card, con;   /* the theme's colours */
   int      light;              /* the light theme */
   const char *net;             /* the Network row's text */
} online_mm_in;
typedef struct online_mm_out
{
   int      act;                /* OL_MM_* */
   char     code[5];            /* JOIN: the room */
   uint32_t ticket;             /* HOST: the quick match's ticket */
   const char *footer;          /* the keys line */
   const char *crumb;           /* after the screen title: "Find a match";
                                   v9: "" = no header (a card over the game) */
} online_mm_out;

typedef struct online_api
{
   uint32_t magic, version, size;
   /* DNS, socket, room (Wi-Fi is already up); blocks up to timeout_ms.
    * 0 = in the room; otherwise why[] says why, and nothing of the module's
    * is left up (Wi-Fi is the EBOOT's to take down). */
   int  (*up)(const online_cfg *cfg, int is_host, const char *build,
              unsigned timeout_ms, char *why, unsigned why_cap);
   void (*down)(void);
   int  (*is_up)(void);
   const char *(*room)(void);
   int  (*room_mode)(void);
   void (*iface)(nd_transport *out);
   int  (*connected)(void);
   void (*stats_evt)(const char *at);
   void (*status)(char *out, unsigned cap);
   int  (*slot)(void);          /* 0 = this console hosts the room (v3) */
   /* v6: the side lane (transport_relay.h relay_transport_side_*): the link
    * session's bulk datagrams, up to RL_SIDE_MAX bytes, to the peer by its
    * netdrv MAC, on the session's own path (direct or the relay) */
   int  (*side_open)(unsigned slots, const char magic[4]);
   void (*side_close)(void);
   int  (*side_send)(const uint8_t mac[6], const void *buf, size_t len);
   int  (*side_recv)(void *buf, size_t cap);
   unsigned (*side_depth)(void);
} online_api;

/* v7: matchmaking (docs/ONLINE-MATCHMAKING.md), a table of its own so the
 * v6 ones keep their size.  config: who this console is and what to
 * announce (copied).  open: the gateway's address (DNS as up()), a socket,
 * the first room list asked for; Wi-Fi is up; quick = start on Quick match.
 * 0 = open (the list may still say "No room list on this server").
 * frame: one menu frame of the screens (input, the socket, drawing).
 * panel: the Online screen's side panel and its Find-a-match value ("3 rooms
 * open"; "" before any list).  failed: the Create / Join the screens asked
 * for did not happen (why as online_psp_why); they say so.  close: withdraw,
 * cancel, close the socket. */
typedef struct online_mm_api
{
   void (*config)(const online_mm_cfg *mm);
   int  (*open)(const online_cfg *cfg, int quick, char *why, unsigned why_cap);
   void (*frame)(const online_mm_in *in, online_mm_out *out);
   const char *(*panel)(const online_mm_in *in);
   void (*failed)(const char *why);
   void (*close)(void);
} online_mm_api;

/* v9: Open rooms' part of the online module, from panel(NULL) (cast): the
 * table keeps its v8 size, so the EBOOT's .bss does too.
 * gw: the room list's socket for gbadhoc_rooms.prx (online_gw, below).
 * loading: the loading screen of a game Open rooms launched: 1 when the
 * room picked there waits for the boot (the first menu frame joins it); with
 * draw, the chip under the badge and, on the Shelf's plate (shown 2), the
 * pair of covers.  Inside an overlay pass. */
typedef struct online_mm_ext
{
   uint32_t size;
   const struct online_gw *gw;
   int  (*loading)(int light, int shown, int draw);
} online_mm_ext;

/* v9: OPEN ROOMS, the multiplayer game list (R in the game list), is its own
 * module, gbadhoc_rooms.prx, loaded only while the list is on screen: its
 * code never takes the partition the online module and the game share.  The
 * EBOOT brings Wi-Fi, the online module and the room list's socket up
 * (mm.open, quick 0), then loads it with an online_rooms_link; then:
 * open: the list of every game's rooms (the gateway's scope 1), this PSP's
 * games found under dir/roms (their header codes, cached in
 * dir/roms/.rooms-cache), the panel, the sheet, the cards.  0 = open.
 * frame: one frame of the whole screen (the EBOOT draws nothing of it).
 * Picked: act OL_BR_BOOT with the ROM, its console and the room; the module
 * keeps the room for the boot: the first menu frame after it (mm.frame)
 * answers OL_MM_JOIN with it, and the session's display tick says what to
 * do next in the game ("Next: ...").  close: the list only (the module and
 * Wi-Fi are the EBOOT's). */
/* v10: OL_BR_SWITCH, the no-network screens' "Use Wi-Fi / USB instead" (the EBOOT
 * switches the Network choice and tries again, relaunching if this process
 * used the other one: rooms_psp.c) */
enum { OL_BR_NONE, OL_BR_OFFLINE, OL_BR_BOOT, OL_BR_HOST, OL_BR_RETRY, OL_BR_SWITCH };
enum { OL_BR_NOWIFI = 1, OL_BR_WIFIFAIL };   /* online_br_api.screen */
typedef struct online_br_in
{
   unsigned edges;              /* the menu's pad edges this frame */
   int      light;              /* the light theme (woodblock day) */
   const char *net;             /* the network's name, for the chip */
   int      usb;                /* v10: Network is USB (via PC): the list's socket
                                 * is the USB build's (gbadhoc_usbnet.prx, the same
                                 * online_gw), and the words say USB, not Wi-Fi */
} online_br_in;
typedef struct online_br_out
{
   int      act;                /* OL_BR_* */
   char     rom[256];           /* BOOT: the ROM, relative to dir/roms */
   int      console;            /* BOOT: 0 GBA, 1 GB, 2 GBC (fe_console_t) */
   char     code[5];            /* BOOT: the room */
   uint8_t  mode;               /* BOOT: the room's link type: 0 Cable, 1 Adapter, 2 unknown */
   char     host[21];           /* BOOT: who hosts it */
   char     game[5];            /* BOOT: the host's game code */
} online_br_out;
typedef struct online_br_api
{
   int  (*open)(const char *dir, char *why, unsigned why_cap);
   void (*frame)(const online_br_in *in, online_br_out *out);
   void (*close)(void);
   /* the screens with no Wi-Fi (the module loaded alone, gw NULL): which
    * OL_BR_NOWIFI (none saved) or OL_BR_WIFIFAIL (why: the bring-up's);
    * out->act OL_BR_RETRY (Try again) or OL_BR_OFFLINE (Back to games) */
   void (*screen)(const online_br_in *in, int which, const char *why,
                  online_br_out *out);
} online_br_api;

/* v9: the online module's room-list socket and this console's ident (the
 * wire's ident block, mm_wire.h mm_ident), for Open rooms; pick: the room
 * the first menu frame after the boot joins (online_mm_api.frame). */
typedef struct online_gw
{
   int      (*up)(void);
   uint32_t (*nonce)(void);
   void     (*send)(const uint8_t *buf, size_t len);
   int      (*recv)(uint8_t *buf, size_t cap);
   const void *(*me)(void);
   /* word: this PSP's game's name, for its cover on the loading screen */
   void     (*pick)(const char *code, const char *host, const char *game, int mode,
                    const char *word);
} online_gw;

#define OL_MAGIC_ROOMS 0x474F4C52u   /* 'GOLR' */
typedef struct online_rooms_link
{
   uint32_t magic, version, size;
   const online_host *host;
   const online_ui *ui;
   const online_ui2 *ui2;
   const online_gw *gw;         /* NULL: the no-Wi-Fi screens only */
   online_br_api *br;           /* filled by its module_start */
} online_rooms_link;

typedef struct online_link
{
   const online_host *host;
   online_api *api;             /* filled by module_start */
   const online_ui *ui;         /* v7: the EBOOT's drawing */
   online_mm_api *mm;           /* v7: filled by module_start */
   const online_ui2 *ui2;       /* v8: the baked UI */
   const char *dir;             /* v9: the app's folder (gbadhoc_usb.prx is there) */
} online_link;

#endif
