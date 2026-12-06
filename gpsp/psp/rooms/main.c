/* main.c -- gbadhoc_rooms.prx, Open rooms (online_link.h, online_rooms_link).
 *
 * WHY A MODULE OF ITS OWN.  The online module (psp/online/) stays loaded from
 * the list into the game, and the ME and HOME modules start after it into
 * the 1 MiB of partition the heap leaves; on a PSP-3000 with Wi-Fi up its
 * largest free block is about 80 KiB.  The list's code (br.c) would make the
 * online module about half as big again, so it is a module of its own,
 * loaded after the online one while the list is on screen and unloaded at
 * the pick: the boot finds the partition exactly as a game joined from the
 * in-game menu does.
 *
 * It imports no network library: the gateway is reached through the online
 * module's socket (online_gw), memory and formatting through the EBOOT's
 * online_host, as the online module does (prx_libc.c). */
#include <pspkernel.h>

#include "online_link.h"
#include "rooms.h"

PSP_MODULE_INFO("gbadhoc_rooms", 0, 1, 0);

const online_host *g_ol_host;
const online_ui *g_ol_ui;
const online_ui2 *g_ol_ui2;
const online_gw *g_gw;

int module_start(SceSize args, void *argp)
{
   online_rooms_link *l;
   if (args < sizeof(void *) || !argp)
      return OL_ERR_ABI;
   l = *(online_rooms_link **)argp;
   if (!l || l->magic != OL_MAGIC_ROOMS || l->version != OL_VERSION ||
       l->size != sizeof(online_rooms_link) || !l->host ||
       l->host->size != sizeof(online_host) || !l->ui || !l->ui2 ||
       l->ui2->size != sizeof(online_ui2) || !l->br)
      return OL_ERR_ABI;
   g_ol_host = l->host;
   g_ol_ui = l->ui;
   g_ol_ui2 = l->ui2;
   g_gw = l->gw;
   l->br->open = br_open;
   l->br->frame = br_frame;
   l->br->close = br_close;
   l->br->screen = br_screen;
   return 0;
}

int module_stop(SceSize args, void *argp)
{
   (void)args;
   (void)argp;
   br_close();              /* the catalogue is the EBOOT's heap: given back */
   return 0;
}
