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

/* The host's room (main.c): announced once it is up, again every 10 s from
 * the session's display tick while no partner is in it, withdrawn when one
 * arrives or the room goes down. */
void mm_host_up(uint32_t ip, uint16_t relay_port, const char *code);
void mm_host_tick(int partner);
void mm_host_down(void);

#endif
