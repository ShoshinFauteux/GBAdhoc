/* mm.h -- matchmaking inside gbadhoc_online.prx (mm.c), as main.c calls it. */
#ifndef OL_MM_H
#define OL_MM_H

#include <stdint.h>
#include "online_link.h"

/* online_mm_api (online_link.h).  The gateway is at ip (network order),
 * port online_mm_cfg.port or relay_port + MM_PORT_OFFSET (2: port + 1 is
 * the relay's own PROBE socket). */
void mm_config(const online_mm_cfg *mm);
int  mm_announcing(void);
int  mm_open_at(uint32_t ip, uint16_t relay_port, int quick, char *why, unsigned why_cap);
void mm_frame(const online_mm_in *in, online_mm_out *out);
const char *mm_panel(const online_mm_in *in);
void mm_failed(const char *why);
void mm_close(void);
#ifdef OL_USB
/* main.c: the session's server is the default one in place of the configured
 * (USB mode, un_server_pick): online_mm_port, which belongs to the configured
 * server, is not used; the gateway is the relay's port + MM_PORT_OFFSET */
extern int mm_usb_fallback;
#endif

/* The host's room (main.c): announced once it is up, again every 10 s from
 * the session's display tick while no partner is in it, withdrawn when one
 * arrives or the room goes down.  relay_mode: the room's link type as the
 * relay made it (RL_MODE_*), the one the room is listed with. */
void mm_host_up(uint32_t ip, uint16_t relay_port, const char *code, int relay_mode);
void mm_host_tick(int partner);
void mm_host_down(void);

/* Open rooms (gbadhoc_rooms.prx, online_gw): the gateway socket and this console's ident are the
 * room list's (mm_open_at); the pick is joined by the first menu frame after
 * the boot (mm_frame); the session chip and the toasts use the host's name
 * and the "Next" texts (main.c). */
int  mm_gw_up(void);
uint32_t mm_gw_nonce(void);
void mm_gw_send(const uint8_t *buf, size_t len);
int  mm_gw_recv(uint8_t *buf, size_t cap);
struct mm_ident;
const struct mm_ident *mm_gw_me(void);
const void *mm_gw_me_v(void);           /* online_gw.me */
void mm_rooms_pick(const char *code, const char *host, const char *game, int mode,
                   const char *word);
int  mm_rooms_loading(int light, int shown, int draw);
const char *mm_rooms_host(void);
const char *mm_rooms_next(int linked);

#endif
