# gbadhoc_usbnet.prx -- the online module's USB build (docs/USB-LINK.md): the
# same sources as gbadhoc_online.prx (psp/online/) with -DOL_USB, the
# sceNetInet calls of main.c and mm.c pointed at the USB cable (ol_net.h),
# plus usbnet.c / usbnet_core.c.  The EBOOT loads it INSTEAD of
# gbadhoc_online.prx when the Network choice is USB (via PC), so the Wi-Fi
# build carries no USB code at all.  Same ABI (online_link.h), same handshake.
# Built as a sub-make from psp/Makefile when ONLINE=1.
TARGET = gbadhoc_usbnet
OBJS = main.o mm.o transport_relay.o prx_libc.o usbnet.o usbnet_core.o

INCDIR =
CFLAGS = -O2 -G0 -Wall -Wextra -I. -I../online -I../../netdrv -DOL_USB
ASFLAGS = $(CFLAGS)

BUILD_PRX = 1
PRX_EXPORTS = ../online/exports.exp

# As the online PRX: no libc, no start files, no heap (prx_libc.h); each stub
# library named once.  KUBridge: usbnet.c loads the kernel module.
LDFLAGS = -nostartfiles -nostdlib
LIBS = -lpspnet_resolver -lpspnet_inet -lpsputility -lpspkubridge -lpspmodinfo -lpspsdk -lpspuser -lgcc

PSP_FW_VERSION = 500

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

ONLINE = ../online
PRX_LIBC = -include $(ONLINE)/prx_libc.h
main.o: $(ONLINE)/main.c $(ONLINE)/online_link.h $(ONLINE)/ol_net.h usbnet_link.h
	$(CC) $(CFLAGS) $(PRX_LIBC) -include $(ONLINE)/ol_net.h -c -o $@ $<
mm.o: $(ONLINE)/mm.c $(ONLINE)/mm.h $(ONLINE)/mm_wire.h $(ONLINE)/ol_net.h
	$(CC) $(CFLAGS) -Os $(PRX_LIBC) -include $(ONLINE)/ol_net.h -c -o $@ $<
transport_relay.o: ../../netdrv/transport_relay.c ../../netdrv/transport_relay.h ../../netdrv/relay_proto.h
	$(CC) $(CFLAGS) $(PRX_LIBC) -c -o $@ $<
prx_libc.o: $(ONLINE)/prx_libc.c $(ONLINE)/prx_libc.h
	$(CC) $(CFLAGS) $(PRX_LIBC) -fno-builtin -fno-tree-loop-distribute-patterns -c -o $@ $<
usbnet.o usbnet_core.o: CFLAGS += -Os $(PRX_LIBC)
