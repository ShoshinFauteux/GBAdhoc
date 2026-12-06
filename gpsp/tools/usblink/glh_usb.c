/* glh_usb.c -- see glh_usb.h. */
#include "glh_usb.h"

#include <libusb.h>
#include <stdio.h>
#include <string.h>

#define CTX(u) ((libusb_context *)(u)->ctx)
#define DEV(u) ((libusb_device_handle *)(u)->h)

int glh_usb_init(glh_usb *u, uint16_t vid, uint16_t pid)
{
   libusb_context *c = NULL;
   memset(u, 0, sizeof(*u));
   u->vid = vid;
   u->pid = pid;
   glh_mutex_init(&u->wmu);
   if (libusb_init(&c) != 0)
      return -1;
   u->ctx = c;
   return 0;
}

/* the vendor interface with one bulk IN and one bulk OUT endpoint */
static int find_eps(glh_usb *u, libusb_device *d)
{
   struct libusb_config_descriptor *cfg = NULL;
   int i, j, k, ok = 0;
   if (libusb_get_active_config_descriptor(d, &cfg) != 0 &&
       libusb_get_config_descriptor(d, 0, &cfg) != 0)
      return 0;
   for (i = 0; i < cfg->bNumInterfaces && !ok; i++)
      for (j = 0; j < cfg->interface[i].num_altsetting && !ok; j++)
      {
         const struct libusb_interface_descriptor *in = &cfg->interface[i].altsetting[j];
         uint8_t ein = 0, eout = 0;
         if (in->bInterfaceClass != 0xFF)
            continue;
         for (k = 0; k < in->bNumEndpoints; k++)
         {
            const struct libusb_endpoint_descriptor *e = &in->endpoint[k];
            if ((e->bmAttributes & 3) != LIBUSB_TRANSFER_TYPE_BULK)
               continue;
            if (e->bEndpointAddress & 0x80)
               ein = ein ? ein : e->bEndpointAddress;
            else
               eout = eout ? eout : e->bEndpointAddress;
         }
         if (ein && eout)
         {
            u->ep_in = ein;
            u->ep_out = eout;
            u->iface = in->bInterfaceNumber;
            ok = 1;
         }
      }
   libusb_free_config_descriptor(cfg);
   return ok;
}

int glh_usb_open(glh_usb *u)
{
   libusb_device **list = NULL, *dev = NULL;
   libusb_device_handle *h = NULL;
   ssize_t n, i;
   int rc;
   u->why[0] = 0;
   n = libusb_get_device_list(CTX(u), &list);
   for (i = 0; i < n && !dev; i++)
   {
      struct libusb_device_descriptor dd;
      if (libusb_get_device_descriptor(list[i], &dd) == 0 && dd.idVendor == u->vid &&
          dd.idProduct == u->pid)
         dev = libusb_ref_device(list[i]);
   }
   if (list)
      libusb_free_device_list(list, 1);
   if (!dev)
      return GLH_USB_ABSENT;
   if (!find_eps(u, dev))
   {
      snprintf(u->why, sizeof(u->why), "the PSP's USB interface looks wrong (an old GBAdhoc?)");
      libusb_unref_device(dev);
      return GLH_USB_BUSY;
   }
   rc = libusb_open(dev, &h);
   u->speed = libusb_get_device_speed(dev);
   libusb_unref_device(dev);
   if (rc != 0)
   {
      snprintf(u->why, sizeof(u->why), rc == LIBUSB_ERROR_NOT_SUPPORTED || rc == LIBUSB_ERROR_NOT_FOUND
                                           ? "no WinUSB driver for the PSP yet (see INSTALL.txt)"
                                           : "cannot open the PSP: %s", libusb_error_name(rc));
      return GLH_USB_NODRIVER;
   }
#ifndef _WIN32
   libusb_set_auto_detach_kernel_driver(h, 1);
#endif
   rc = libusb_claim_interface(h, u->iface);
   if (rc != 0)
   {
      snprintf(u->why, sizeof(u->why), "the PSP is in use by another program: %s",
               libusb_error_name(rc));
      libusb_close(h);
      return GLH_USB_BUSY;
   }
   u->h = h;
   u->dead = 0;
   return GLH_USB_OK;
}

int glh_usb_read(glh_usb *u, uint8_t *buf, uint32_t cap, unsigned timeout_ms)
{
   int got = 0, rc;
   if (!u->h || u->dead)
      return -1;
   rc = libusb_bulk_transfer(DEV(u), u->ep_in, buf, (int)cap, &got, timeout_ms);
   if (rc == 0 || (rc == LIBUSB_ERROR_TIMEOUT && got > 0))
      return got;
   if (rc == LIBUSB_ERROR_TIMEOUT)
      return 0;
   if (rc == LIBUSB_ERROR_OVERFLOW)
      return 0;                    /* a transfer bigger than ours: not a PSP batch */
   u->dead = 1;
   return -1;
}

int glh_usb_write(void *p, const uint8_t *buf, uint32_t n)
{
   glh_usb *u = (glh_usb *)p;
   int got = 0, rc;
   if (!u->h || u->dead)
      return -1;
   glh_lock(&u->wmu);
   rc = libusb_bulk_transfer(DEV(u), u->ep_out, (unsigned char *)buf, (int)n, &got, 250);
   glh_unlock(&u->wmu);
   if (rc == LIBUSB_ERROR_NO_DEVICE || rc == LIBUSB_ERROR_IO || rc == LIBUSB_ERROR_PIPE)
      u->dead = 1;
   return rc == 0 && got == (int)n ? 0 : -1;
}

void glh_usb_close(glh_usb *u)
{
   if (u->h)
   {
      libusb_release_interface(DEV(u), u->iface);
      libusb_close(DEV(u));
      u->h = NULL;
   }
}

void glh_usb_exit(glh_usb *u)
{
   glh_usb_close(u);
   if (u->ctx)
      libusb_exit(CTX(u));
   u->ctx = NULL;
}
