/* glh_usb.h -- GBAdhoc Link's USB side (libusb-1.0): find the PSP in USB
 * connection mode (054C:01CF unless told), claim its vendor interface, and
 * move whole transfers on its two bulk endpoints. */
#ifndef GLH_USB_H
#define GLH_USB_H

#include <stdint.h>

#include "glh_compat.h"

enum { GLH_USB_OK = 0, GLH_USB_ABSENT = -1, GLH_USB_NODRIVER = -2, GLH_USB_BUSY = -3 };

typedef struct glh_usb
{
   void *ctx, *h;                  /* libusb_context, libusb_device_handle */
   uint16_t vid, pid;
   uint8_t ep_in, ep_out, iface;
   int speed;                      /* libusb_speed */
   glh_mutex wmu;
   volatile int dead;
   char why[96];
} glh_usb;

int  glh_usb_init(glh_usb *u, uint16_t vid, uint16_t pid);
int  glh_usb_open(glh_usb *u);     /* GLH_USB_*; why[] for the player */
/* one transfer each way: n / 0 on timeout / -1 when the device is gone */
int  glh_usb_read(glh_usb *u, uint8_t *buf, uint32_t cap, unsigned timeout_ms);
int  glh_usb_write(void *u, const uint8_t *buf, uint32_t n);   /* 0 / -1 */
void glh_usb_close(glh_usb *u);
void glh_usb_exit(glh_usb *u);

#endif /* GLH_USB_H */
