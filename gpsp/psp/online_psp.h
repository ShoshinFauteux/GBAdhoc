/* online_psp.h -- EXPERIMENTAL online play on the PSP (docs/ONLINE-TUNNEL.md):
 * the link session's netdrv runs over transport_relay (one sceNetInet UDP
 * socket, infrastructure Wi-Fi) instead of transport_adhoc.  Compiled with
 * psp/Makefile ONLINE=1 (-DGBADHOC_ONLINE).  OFF unless asked for, and
 * costs nothing then: every entry point is a session start, a teardown or a
 * once-a-heartbeat stats line; nothing runs per frame.
 *
 * Two ways in:
 *   - the player: Settings > Online play = on, then Wireless > Online >
 *     Create room / Join room (ui_psp.c).  main_psp.c calls online_psp_set()
 *     for that one session.
 *   - the harness / an expert config.ini: online_relay (host or IPv4[:port]),
 *     online_room (4 letters), online_direct, online_wifi,
 *     online_drop_direct_ms -- read once at boot by online_psp_configure().
 *
 * The relay defaults to ONLINE_RELAY_DEFAULT.
 */
#ifndef ONLINE_PSP_H
#define ONLINE_PSP_H

#include "../netdrv/netdrv.h"

#define ONLINE_RELAY_DEFAULT "relay.rayquaza.ca"
/* the side lane's largest datagram: netdrv/transport_relay.h RL_SIDE_MAX (a
 * relay forwards GBR1 datagrams of up to RL_MAX_DGRAM = 600 bytes) */
#define ONLINE_SIDE_MAX 584
/* ... and its pace cap in datagrams a display frame: a relay allows a
 * console 1000 datagrams and 256 KiB a second (relay_core.c), and 6 of up to
 * 584 bytes a frame is ~210 KB/s, room left for the inputs */
#define ONLINE_SIDE_RATE 6u
#define ONLINE_SIDE_SLOTS 32u     /* the side lane's ring, datagrams */

#ifdef GBADHOC_ONLINE
/* Boot: the harness / config.ini keys.  1 = online for every session. */
int  online_psp_configure(const char *harness_ini, const char *config_ini);
/* One session from the menu: relay (NULL = config.ini online_relay or the
 * default), room ("" = host: server picks), Wi-Fi profile (1-based), the
 * host's link mode (RL_MODE_*; the joiner learns it from the server). */
void online_psp_set(const char *relay, const char *room, int wifi, int mode);
/* Back to ad hoc for the next session (a menu session ended). */
void online_psp_clear(void);
int  online_psp_enabled(void);
/* Wi-Fi up, DNS, socket, room.  Blocks up to timeout_ms.  0 = in the room. */
/* < 0 failed (online_psp_why); 0 up; 1 up, and this joiner was told slot 0:
 * "Join with code" into a desktop host's room, the first PSP in hosts. */
int  online_psp_up(int is_host, const char *build, unsigned timeout_ms);
/* The player's cancel for the next online_psp_up (the LINKING screen's O,
 * HW-1 r4-L3): polled in the Wi-Fi association and in the module's server
 * lookup and room waits; nonzero gives up with why "cancelled".  NULL
 * clears it (every other bring-up has none). */
void online_psp_cancel_hook(int (*cancel)(void));
int  online_psp_is_up(void);
const char *online_psp_room(void);     /* the 4 letters, once up */
int  online_psp_room_mode(void);       /* RL_MODE_* the server reported */
void online_psp_iface(nd_transport *out);
void online_psp_down(void);
/* USB (via PC) (online_usb.c, docs/USB-LINK.md): bring the network up for
 * the Online choice `wifi` (Wi-Fi, or nothing for USB: MGNET_OK), and
 * whether it is up. */
int  online_net_up(int wifi);
int  online_net_is_up(int wifi);
/* net_cold.c: 1 = this process already used the other transport; Open
 * rooms' relaunch into Open rooms (returns only if it did not happen) and
 * the marker a booted room writes */
int  online_net_other_used(int wifi);
void rooms_relaunch(void);
void rooms_mark(void);
/* net_cold.c: the first saved Wi-Fi connection, the slots read first (0 =
 * none); the Settings row's step (the Online picker, after a visit's read) */
int  net_first_saved(void);
/* net_cold.c, Open rooms' way in and out: 1 = this process used the network;
 * leaving relaunches into the game list after it did (returns only if the
 * LoadExec did not happen); the bring-up guard's begin / heartbeat / end; the
 * reason to show when the last process's bring-up was cut by the guard */
int  rooms_net_used(void);
void rooms_leave(void);
void rooms_guard_begin(void);
void rooms_guard_beat(void);
void rooms_guard_end(void);
const char *rooms_stall_why(void);
int  ui_network_step(int wifi, int dir);
/* prx_load's path (192 bytes) for the choice `wifi`: wifi_fmt
 * ("%s/gbadhoc_online.prx"), or the USB build "%s/gbadhoc_usbnet.prx" for
 * USB (via PC).  Out of line, so prx_load keeps its size and the session
 * code after it its addresses. */
void online_prx_path(char *path, const char *wifi_fmt, int wifi);
int  online_psp_connected(void);
/* EVT online_stats (heartbeat); nothing when no online session */
void online_psp_stats_evt(const char *at);
const char *online_psp_why(void);
/* The link session's bulk lane (fe_host.h gb_bulk_enable).  Online it is
 * the module's side lane (api.side_*): bulk_lane opens it for datagrams
 * that begin with `magic` (lane != NULL) or closes it (NULL), and cuts the
 * session's lane to what a relay carries: datagrams of at most
 * ONLINE_SIDE_MAX bytes, the adaptive pace capped at ONLINE_SIDE_RATE a
 * frame (harness gblink_bulk_rate_max overrides it).  bulk_send / bulk_recv
 * take the lane that is open: the side lane online, transport_adhoc.h's
 * bulk lane ad hoc -- one call site in the frontend for both. */
struct fe_bulk_lane;
int  online_psp_bulk_lane(struct fe_bulk_lane *lane, const char magic[4]);
int  online_psp_bulk_send(const uint8_t mac[6], const void *buf, size_t len);
int  online_psp_bulk_recv(void *buf, size_t cap);

/* MATCHMAKING (docs/ONLINE-MATCHMAKING.md): the room list and quick match
 * on the Online screens, drawn by the module.  online_psp_ident says who
 * this console is (the running game, its file, the link mode) before a
 * Create, a Join or online_psp_mm_open.  Every room a menu Create opens is
 * announced (online_psp_set); a quick match's host passes its ticket.
 * mm_open brings Wi-Fi and the module up (blocks while associating, like
 * online_psp_up, and takes the same cancel hook); they stay up, for the
 * screens and for a Create / Join from them, until mm_close or the
 * session's end.  < 0: online_psp_why says why.  A Create / Join from them
 * that fails keeps both up and opens the menu on the list again
 * (ui_online_back), which says why. */
struct online_mm_in;
struct online_mm_out;
/* rom_key: the game's file under roms/ (ui_set_game's key) */
void online_psp_ident(const char *rom_key, const char *game, const char *title,
                      int gba, int adapter);

void online_psp_mm_ticket(uint32_t ticket);
int  online_psp_mm_open(int wifi, int adapter);
int  online_psp_mm_is_open(void);
void online_psp_mm_close(void);
void online_psp_mm_frame(const struct online_mm_in *in, struct online_mm_out *out);
const char *online_psp_mm_panel(const struct online_mm_in *in);
/* Open rooms (online_link.h, gbadhoc_rooms.prx, loaded by rooms_psp.c):
 * its link, over an open list (online_psp_mm_open; list 1) or alone (its
 * no-Wi-Fi screens; list 0); 0, or -1 when the list is not open. */
struct online_rooms_link;
int  online_psp_rooms_link(struct online_rooms_link *l, int list);
/* the loading screen of a game Open rooms launched (online_mm_api.loading) */
int  online_psp_mm_loading(int light, int shown, int draw);
#else
#define online_psp_configure(h, c) 0
#define online_psp_set(r, c, w, m) ((void)0)
#define online_psp_clear() ((void)0)
#define online_psp_enabled() 0
#define online_psp_up(h, b, t) (-1)
#define online_psp_cancel_hook(c) ((void)0)
#define online_psp_is_up() 0
#define online_psp_room() ""
#define online_psp_room_mode() 0
#define online_psp_iface(o) ((void)0)
#define online_psp_down() ((void)0)
#define online_psp_connected() 0
#define online_psp_stats_evt(a) ((void)0)
#define online_psp_why() ""
#define online_psp_bulk_lane(l, m) (-1)
#define online_psp_bulk_send adhoc_transport_bulk_send
#define online_psp_bulk_recv adhoc_transport_bulk_recv
#define online_psp_mm_is_open() 0
#endif

#endif
