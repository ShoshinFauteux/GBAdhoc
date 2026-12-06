/* online_usb.c -- USB connection mode's few EBOOT lines (docs/USB-LINK.md):
 * the Online picker's USB (via PC) choice, "no radio for USB" and the USB
 * build of the online module (gbadhoc_usbnet.prx).  An object
 * of its own, LAST in the frontend's tail group (psp/Makefile), so nothing
 * that runs every frame moves: online_psp.o and every tail object after it
 * keep their addresses. */
#ifdef GBADHOC_ONLINE

#include "online_psp.h"
#include "online/online_link.h"
#include "mgift_net.h"

#include <stdio.h>

/* USB (via PC): no radio, the module brings the cable up. */
int online_net_up(int wifi)
{
   return wifi == OL_NET_USB ? MGNET_OK : mgnet_wifi_up(wifi, 30000000u);
}

int online_net_is_up(int wifi)
{
   return mgnet_wifi_is_up() || wifi == OL_NET_USB;
}

/* in the tail beside its function: not .rodata (see online_psp.c, s_ui2) */
static const char s_usb_prx[] __attribute__((section(".text.online_prx_fmt.s"))) =
   "%s/gbadhoc_usbnet.prx";
extern char g_dir_base[128];
void online_prx_path(char *path, const char *wifi_fmt, struct online_link *l, int wifi)
{
   snprintf(path, 192, wifi == OL_NET_USB ? s_usb_prx : wifi_fmt, g_dir_base);
   l->dir = g_dir_base;
}

/* THE NETWORK PICKER of an online build (mgift_net.h): the saved
 * connections, then USB (via PC), round again; with none saved, "none
 * saved" (0) and USB. */
int mgnet_pick_saved(int sel, int dir)
{
   int s;
   if (sel == MGNET_USB)
   {
      s = mgnet_pick(0, 0);               /* re-read the slots on a visit */
      if (!dir)
         return MGNET_USB;
      s = mgnet_pick(0, dir);             /* the first or the last saved */
      return s ? s : MGNET_USB;
   }
   s = mgnet_pick(sel, dir);
   if (!s && dir)
      return MGNET_USB;                   /* past either end of the saved list */
   return s ? s : mgnet_pick(0, 1);
}

/* in the tail with its function: not .rodata (see s_ui2), and not the cold
 * text, which sits in front of the import stubs (they would move) */
static const char s_usb[] __attribute__((section(".text.mgnet_usb_label.s"))) = "USB (via PC)";
void mgnet_usb_label(char *out, unsigned out_sz)
{
   snprintf(out, out_sz, "%s", s_usb);
}

#endif /* GBADHOC_ONLINE */
