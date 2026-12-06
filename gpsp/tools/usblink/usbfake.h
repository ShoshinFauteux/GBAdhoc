/* usbfake.h -- the host tests' USB cable: the PSP side (usbnet_core.c, the
 * code the online PRX runs) and the module's two jobs (usblink.h) joined to
 * GBAdhoc Link's core (glh_core.c) in one process, single-threaded.  The
 * helper core does REAL UDP, so a program built on these sockets talks to a
 * real relay through the same records, rings and batches as a PSP would.
 *
 * usbfake_rename.h, force-included into an unmodified BSD-socket program
 * (tools/relay/relay_client.c), turns its socket calls into these -- the
 * same trick psp/online/ol_net.h plays on the online PRX. */
#ifndef USBFAKE_H
#define USBFAKE_H

#include <stdint.h>

#include "glh_core.h"
#include "../../psp/usbnet/usbnet_core.h"

typedef struct usbfake_knobs
{
   unsigned drop_every;            /* drop every Nth batch (each way); 0 = none */
   int unplugged;                  /* 1 = the module reports no host */
} usbfake_knobs;

extern usbfake_knobs g_usbfake;
un_core *usbfake_core(void);
glh *usbfake_helper(void);
void usbfake_pump(void);            /* move every pending batch both ways once */
int  usbfake_up(unsigned timeout_ms);  /* bring the link up (HELLO); 0 = up */
void usbfake_stats(char *out, unsigned cap);

#endif /* USBFAKE_H */
