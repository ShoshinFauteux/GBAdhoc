/* rooms.h -- gbadhoc_rooms.prx, Open rooms (br.c), as main.c calls it. */
#ifndef OL_ROOMS_H
#define OL_ROOMS_H

#include "online_link.h"

/* online_br_api (online_link.h) */
int  br_open(const char *dir, char *why, unsigned why_cap);
void br_frame(const online_br_in *in, online_br_out *out);
void br_close(void);
void br_screen(const online_br_in *in, int which, const char *why, online_br_out *out);

#endif
