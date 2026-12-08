/* gbadhoc_usb.prx -- USB connection mode's kernel half (docs/USB-LINK.md):
 * the PSP as a vendor-class USB device with two bulk endpoints, carrying the
 * online PRX's datagrams to GBAdhoc Link on a PC.  The contract is
 * usblink.h; the bytes are usblink_wire.h.
 *
 * WHY A KERNEL MODULE.  Registering a USB device driver (sceUsbbdRegister,
 * sceUsbBus_driver) is kernel-only.  This module is GBAdhoc's own, loaded
 * from GBAdhoc's folder with kuKernelLoadModule only for a USB session, as
 * gbadhoc_home.prx is for Menu = HOME.  Not a plugin: nothing is hooked or
 * patched, and LoadExec (every exit) resets the USB stack anyway.
 *
 * THE PATTERN is PSPLink's usbhostfs (pspdev/psplinkusb, BSD): descriptors
 * for high and full speed, completion callbacks that set an event flag, one
 * thread.  Here the thread only moves bytes between the bulk endpoints and
 * the shared block's rings; parsing is in user code (psp/online/).
 *
 * NO POLLING.  The thread sleeps on the event flag the online PRX created:
 * the PRX sets GLE_KICK after it queues records, the callbacks set GLE_RX /
 * GLE_TX / GLE_ATTACH / GLE_DETACH.  The 250 ms timeout only moves kbeat. */
#include <pspsdk.h>
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <pspusb.h>
#include <pspusbbus.h>
#include <string.h>

#include "usblink.h"

PSP_MODULE_INFO("gbadhoc_usb", 0x1006, 1, 0);
PSP_MAIN_THREAD_ATTR(0);

#define THREAD_PRIO 0x12                  /* above the emulation thread (0x20-0x2B) */
/* uOFW (src/kd/usbacc): the USB stack's own codes */
#define USB_ALREADY_DONE   0x80243001       /* sceUsbStart: that driver runs already */
#define USER_LO     0x08800000u
#define USER_HI     0x0C000000u

static gl_link *g_L;
static SceUID g_thid = -1;
static volatile int g_stop;
static volatile int g_ev_attach, g_ev_detach, g_rx_done, g_tx_done;
static volatile int g_speed;
static int g_registered, g_bus_ours, g_driver_started, g_activated;
/* A request the USB stack holds: set when one is posted, cleared by its
 * completion callback (done or cancelled).  The stack keeps a pointer to
 * g_rx_req/g_tx_req and DMAs into g_rx_buf: this module must not go while
 * either is set (teardown). */
static volatile int g_rx_out, g_tx_out;

static unsigned char g_rx_buf[GLW_XFER_MAX] __attribute__((aligned(64)));
static unsigned char g_tx_buf[GLW_XFER_MAX] __attribute__((aligned(64)));
static struct UsbdDeviceReq g_rx_req, g_tx_req;

/* ---- descriptors (usbhostfs's layout, two bulk endpoints) ------------------ */
static struct DeviceDescriptor devdesc = {
   .bLength = 18, .bDescriptorType = 0x01, .bcdUSB = 0x200, .bDeviceClass = 0,
   .bDeviceSubClass = 0, .bDeviceProtocol = 0, .bMaxPacketSize = 64, .idVendor = 0,
   .idProduct = 0, .bcdDevice = 0x100, .iManufacturer = 0, .iProduct = 0,
   .iSerialNumber = 0, .bNumConfigurations = 1
};
static struct ConfigDescriptor confdesc = {
   .bLength = 9, .bDescriptorType = 2, .wTotalLength = (9 + 9 + 2 * 7), .bNumInterfaces = 1,
   .bConfigurationValue = 1, .iConfiguration = 0, .bmAttributes = 0xC0, .bMaxPower = 0
};
static struct InterfaceDescriptor interdesc = {
   .bLength = 9, .bDescriptorType = 4, .bInterfaceNumber = 0, .bAlternateSetting = 0,
   .bNumEndpoints = 2, .bInterfaceClass = 0xFF, .bInterfaceSubClass = 0x47,
   .bInterfaceProtocol = 0x4C, .iInterface = 1
};
static struct EndpointDescriptor endpdesc[2][2] = {
   { /* high speed */
      { .bLength = 7, .bDescriptorType = 5, .bEndpointAddress = 0x81, .bmAttributes = 2,
        .wMaxPacketSize = 512, .bInterval = 0 },
      { .bLength = 7, .bDescriptorType = 5, .bEndpointAddress = 0x02, .bmAttributes = 2,
        .wMaxPacketSize = 512, .bInterval = 0 } },
   { /* full speed */
      { .bLength = 7, .bDescriptorType = 5, .bEndpointAddress = 0x81, .bmAttributes = 2,
        .wMaxPacketSize = 64, .bInterval = 0 },
      { .bLength = 7, .bDescriptorType = 5, .bEndpointAddress = 0x02, .bmAttributes = 2,
        .wMaxPacketSize = 64, .bInterval = 0 } }
};
/* "GBAdhoc Link" */
static struct StringDescriptor strdesc = {
   26, 3, { 'G', 'B', 'A', 'd', 'h', 'o', 'c', ' ', 'L', 'i', 'n', 'k' }
};
static struct UsbEndpoint endp[3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 2, 0, 0 } };
static struct UsbInterface intp = { 0xFFFFFFFF, 0, 1 };
static struct UsbData usbdata[2];

static void wake(unsigned bits)
{
   if (g_L && g_L->evf >= 0)
      sceKernelSetEventFlag(g_L->evf, bits);
}

/* ---- callbacks (interrupt context: set a flag, wake the thread) ----------- */
static int cb_recvctl(int a1, int a2, struct DeviceRequest *req)
{
   (void)a1; (void)a2; (void)req;
   return 0;
}
static int cb_func28(int a1, int a2, int a3) { (void)a1; (void)a2; (void)a3; return 0; }
static int cb_attach(int speed, void *a2, void *a3)
{
   (void)a2; (void)a3;
   g_speed = speed;
   g_ev_attach = 1;
   wake(GLE_ATTACH);
   return 0;
}
static int cb_detach(int a1, int a2, int a3)
{
   (void)a1; (void)a2; (void)a3;
   g_ev_detach = 1;
   wake(GLE_DETACH);
   return 0;
}
static int cb_rx(struct UsbdDeviceReq *req, int a2, int a3)
{
   (void)req; (void)a2; (void)a3;
   g_rx_out = 0;
   g_rx_done = 1;
   wake(GLE_RX);
   return 0;
}
static int cb_tx(struct UsbdDeviceReq *req, int a2, int a3)
{
   (void)req; (void)a2; (void)a3;
   g_tx_out = 0;
   g_tx_done = 1;
   wake(GLE_TX);
   return 0;
}

static int start_func(int size, void *p)
{
   int i;
   (void)size; (void)p;
   memset(usbdata, 0, sizeof(usbdata));
   for (i = 0; i < 2; i++)
   {
      struct UsbData *d = &usbdata[i];
      memcpy(d->devdesc, &devdesc, sizeof(devdesc));
      d->config.pconfdesc = &d->confdesc;
      d->config.pinterfaces = &d->interfaces;
      d->config.pinterdesc = &d->interdesc;
      d->config.pendp = d->endp;
      memcpy(d->confdesc.desc, &confdesc, sizeof(confdesc));
      d->confdesc.pinterfaces = &d->interfaces;
      d->interfaces.pinterdesc[0] = &d->interdesc;
      d->interfaces.intcount = 1;
      memcpy(d->interdesc.desc, &interdesc, sizeof(interdesc));
      d->interdesc.pendp = d->endp;
      memcpy(d->endp[0].desc, &endpdesc[i][0], sizeof(endpdesc[i][0]));
      memcpy(d->endp[1].desc, &endpdesc[i][1], sizeof(endpdesc[i][1]));
   }
   return 0;
}
/* sceUsbStop(this driver): nothing of ours may stay queued in the stack */
static int stop_func(int size, void *p)
{
   (void)size; (void)p;
   sceUsbbdReqCancelAll(&endp[1]);
   sceUsbbdReqCancelAll(&endp[2]);
   return 0;
}

/* The four descriptor pointers are the stack's only route to usbdata (high
 * speed, then full speed); start_func fills what they point to.  NULL here
 * makes sceUsbStart refuse the driver: 0x80243002, invalid argument. */
static struct UsbDriver g_driver = {
   GL_DRIVER_NAME, 3, endp, &intp,
   &usbdata[0].devdesc[0], &usbdata[0].config,
   &usbdata[1].devdesc[0], &usbdata[1].config,
   &strdesc,
   cb_recvctl, cb_func28, cb_attach, cb_detach,
   0, start_func, stop_func, NULL
};

/* ---- the thread ------------------------------------------------------------- */
static int post_rx(void)
{
   sceKernelDcacheInvalidateRange(g_rx_buf, sizeof(g_rx_buf));
   memset(&g_rx_req, 0, sizeof(g_rx_req));
   g_rx_req.endp = &endp[2];
   g_rx_req.data = g_rx_buf;
   g_rx_req.size = sizeof(g_rx_buf);
   g_rx_req.func = cb_rx;
   g_rx_done = 0;
   g_rx_out = 1;
   if (sceUsbbdReqRecv(&g_rx_req) < 0)
   {
      g_rx_out = 0;
      return -1;
   }
   return 0;
}

static int post_tx(uint32_t n)
{
   sceKernelDcacheWritebackRange(g_tx_buf, (n + 63u) & ~63u);
   memset(&g_tx_req, 0, sizeof(g_tx_req));
   g_tx_req.endp = &endp[1];
   g_tx_req.data = g_tx_buf;
   g_tx_req.size = (int)n;
   g_tx_req.func = cb_tx;
   g_tx_done = 0;
   g_tx_out = 1;
   if (sceUsbbdReqSend(&g_tx_req) < 0)
   {
      g_tx_out = 0;
      return -1;
   }
   return 0;
}

static int thread(SceSize args, void *argp)
{
   gl_link *L = g_L;
   pspSdkSetK1(0);
   int rx_posted = 0, tx_busy = 0;
   uint16_t seq = 0;
   uint32_t tx_len = 0;
   (void)args; (void)argp;
   L->mod_version = GL_LINK_VERSION;
   while (!g_stop)
   {
      u32 bits = 0;
      SceUInt to = rx_posted || L->state != GLS_LINKED ? 250000 : 5000;   /* retry a refused post soon */
      sceKernelWaitEventFlag(L->evf, GLE_ALL, PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, &bits, &to);
      L->kbeat++;
      if (g_stop || L->stop)
         break;
      if (g_ev_detach)
      {
         g_ev_detach = 0;
         L->state = GLS_WAITING;
         L->detach_n++;
         rx_posted = tx_busy = 0;       /* the bus cancels both requests */
      }
      if (g_ev_attach)
      {
         g_ev_attach = 0;
         L->state = GLS_LINKED;
         L->speed = (uint32_t)g_speed;
         L->attach_n++;
         rx_posted = tx_busy = 0;
      }
      if (g_rx_done && rx_posted)
      {
         rx_posted = 0;
         g_rx_done = 0;
         if (g_rx_req.retcode == 0 && g_rx_req.recvsize > 0 &&
             g_rx_req.recvsize <= (int)sizeof(g_rx_buf))
            gl_rx_store(L, L, g_rx_buf, (uint32_t)g_rx_req.recvsize,
                        (uint32_t)sceKernelGetSystemTimeLow());
         else if (g_rx_req.retcode != 0 && g_rx_req.retcode != -3)
            L->rx_err++;
      }
      if (g_tx_done && tx_busy)
      {
         tx_busy = 0;
         g_tx_done = 0;
         if (g_tx_req.retcode == 0)
         {
            L->tx_n++;
            L->tx_bytes += tx_len;
         }
         else if (g_tx_req.retcode != -3)
            L->tx_err++;
      }
      if (L->state != GLS_LINKED)
      {
         /* no host: what was queued is lost, as a datagram on a dead link */
         uint8_t *p;
         int32_t n;
         while ((n = gl_ring_peek(&L->tx, L, &p)) >= 0)
            gl_ring_pop(&L->tx, (uint32_t)n);
         continue;
      }
      if (!rx_posted)
      {
         if (post_rx() >= 0)
            rx_posted = 1;
         else
            L->rx_err++;
      }
      if (!tx_busy && (tx_len = gl_batch_from_tx(L, L, g_tx_buf, seq)) != 0)
      {
         if (post_tx(tx_len) >= 0)
         {
            tx_busy = 1;
            seq++;
         }
         else
            L->tx_err++;
      }
   }
   return 0;
}

/* ---- start / stop ---------------------------------------------------------- */
static int fail(int stage, int rc)
{
   if (g_L)
   {
      g_L->err_stage = (uint32_t)stage;
      g_L->err_rc = rc;
      g_L->state = GLS_FAILED;
   }
   return rc < 0 ? rc : -1;
}

/* Every wait here is bounded; what cannot be confirmed in time is left in
 * place, never freed under the USB stack (module_stop then refuses: the
 * module stays loaded, its buffers valid, until the relaunch). */
static int g_leak;
static void cancel_requests(void)
{
   int i;
   if (!g_rx_out && !g_tx_out)
      return;
   sceUsbbdReqCancelAll(&endp[1]);
   sceUsbbdReqCancelAll(&endp[2]);
   for (i = 0; i < 50 && (g_rx_out || g_tx_out); i++)      /* <= 500 ms */
      sceKernelDelayThread(10000);
   if (g_rx_out || g_tx_out)
      g_leak = 1;
}

static void teardown(void)
{
   unsigned k1 = pspSdkSetK1(0);
   g_stop = 1;
   if (g_thid >= 0)
   {
      SceUInt to = 500000;
      wake(GLE_STOP);
      if (sceKernelWaitThreadEnd(g_thid, &to) < 0)
         sceKernelTerminateThread(g_thid);
      sceKernelDeleteThread(g_thid);
      g_thid = -1;
   }
   if (g_registered)
      cancel_requests();               /* before the bus can let them dangle */
   if (g_activated)
      sceUsbDeactivate(g_L ? g_L->pid : GL_USB_PID);
   if (g_driver_started)
      sceUsbStop(GL_DRIVER_NAME, 0, 0);
   if (g_bus_ours)
      sceUsbStop(PSP_USBBUS_DRIVERNAME, 0, 0);
   if (g_rx_out || g_tx_out)
      g_leak = 1;                      /* the stack still holds one: keep the driver */
   if (g_registered && !g_leak)
      sceUsbbdUnregister(&g_driver);
   g_activated = g_driver_started = g_bus_ours = g_registered = 0;
   if (g_L && g_L->state != GLS_FAILED)
      g_L->state = GLS_DOWN;
   pspSdkSetK1(k1);
}

/* module_start runs on behalf of the online PRX, a USER caller: $k1 says so,
 * and the USB stack checks every pointer against it, so our driver's name
 * (kernel memory) read as a bad argument (0x80243002 SCE_ERROR_USB_INVALID_
 * ARGUMENT on the Go, usblink-test1).  PSPLink and gbadhoc_home.prx clear
 * $k1 around such calls for the same reason. */
static int start_usb(gl_link *L);

int module_start(SceSize args, void *argp)
{
   unsigned k1 = pspSdkSetK1(0);
   int rc = start_usb(args >= sizeof(void *) && argp ? *(gl_link **)argp : NULL);
   pspSdkSetK1(k1);
   return rc;
}

static int start_usb(gl_link *L)
{
   int rc;
   if (!L || (uint32_t)L < USER_LO || (uint32_t)L + sizeof(*L) > USER_HI || ((uint32_t)L & 63u))
      return -1;
   if (L->magic != GL_LINK_MAGIC || L->version != GL_LINK_VERSION || L->size < sizeof(*L) ||
       (uint32_t)L + L->size > USER_HI || L->tx.off + L->tx.size > L->size ||
       L->rx.off + L->rx.size > L->size || L->evf < 0)
      return -1;
   g_L = L;
   g_stop = 0;
   L->kfree0 = (uint32_t)sceKernelPartitionTotalFreeMemSize(1);
   if ((rc = sceUsbbdRegister(&g_driver)) < 0)
      return fail(GLF_REGISTER, rc);
   g_registered = 1;
   g_thid = sceKernelCreateThread("gbadhoc_usb", thread, THREAD_PRIO, 0x1000, 0, NULL);
   if (g_thid < 0)
   {
      rc = g_thid;
      teardown();
      return fail(GLF_THREAD, rc);
   }
   L->state = GLS_WAITING;
   sceKernelStartThread(g_thid, 0, NULL);
   /* the bus: someone else may have started it (charging, a plugin); then it
    * is theirs to stop.  Any other refusal is the bus's failure. */
   rc = sceUsbStart(PSP_USBBUS_DRIVERNAME, 0, 0);
   L->bus_rc = rc;
   if (rc >= 0)
      g_bus_ours = 1;
   else if ((unsigned)rc == USB_ALREADY_DONE)
      L->bus_was_up = 1;
   else
   {
      teardown();
      return fail(GLF_BUS, rc);
   }
   rc = sceUsbStart(GL_DRIVER_NAME, 0, 0);
   L->drv_rc = rc;
   if (rc < 0)
   {
      teardown();
      return fail(GLF_DRIVER, rc);
   }
   g_driver_started = 1;
   if ((rc = sceUsbActivate(L->pid)) < 0)
   {
      teardown();
      return fail(GLF_ACTIVATE, rc);
   }
   g_activated = 1;
   L->kfree1 = (uint32_t)sceKernelPartitionTotalFreeMemSize(1);
   L->kmax1 = (uint32_t)sceKernelPartitionMaxFreeMemSize(1);
   return 0;
}

int module_stop(SceSize args, void *argp)
{
   (void)args; (void)argp;
   teardown();                      /* clears $k1 itself */
   if (g_L)
      g_L->leak = (uint32_t)g_leak;
   g_L = NULL;                      /* a late callback no longer wakes anyone */
   return g_leak ? -1 : 0;          /* a request still held: stay loaded */
}
