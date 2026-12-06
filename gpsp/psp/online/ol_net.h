/* ol_net.h -- force-included into main.o and mm.o of the online module's USB
 * build only (psp/usbnet/Makefile; docs/USB-LINK.md): every sceNetInet call
 * of the session and of matchmaking goes over the USB cable (usbnet.c),
 * whose functions have sceNetInet's shapes.  pspnet_inet.h is read first,
 * under the real names; then the names are the table's entries.  The Wi-Fi
 * build (psp/online/Makefile) never sees this file. */
#ifndef OL_NET_H
#define OL_NET_H

#include <sys/types.h>
#include <sys/socket.h>
#include <pspnet_inet.h>
#include "../usbnet/usbnet_link.h"

#define sceNetInetSocket      (*g_usbnet_api.socket)
#define sceNetInetBind        (*g_usbnet_api.bind)
#define sceNetInetSetsockopt  (*g_usbnet_api.setsockopt)
#define sceNetInetSendto      (*g_usbnet_api.sendto)
#define sceNetInetRecvfrom    (*g_usbnet_api.recvfrom)
#define sceNetInetClose       (*g_usbnet_api.close)
#define sceNetInetGetsockname (*g_usbnet_api.getsockname)
#define sceNetInetGetErrno    (*g_usbnet_api.geterrno)

#endif
