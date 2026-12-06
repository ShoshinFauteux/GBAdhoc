# gbadhoc_usb.prx -- USB connection mode's kernel module (docs/USB-LINK.md):
# the PSP as a USB device for GBAdhoc Link on a PC.  Built as a sub-make from
# psp/Makefile when ONLINE=1, ships beside EBOOT.PBP, loaded by the online
# PRX with kuKernelLoadModule only for a USB session.  The contract with the
# online PRX is usblink.h.
TARGET = gbadhoc_usb
OBJS = main.o

INCDIR =
CFLAGS = -Os -G0 -Wall -Wextra
ASFLAGS = $(CFLAGS)

BUILD_PRX = 1
PRX_EXPORTS = exports.exp

USE_KERNEL_LIBC = 1
USE_KERNEL_LIBS = 1

LDFLAGS = -nostartfiles
# sceUsbBus_driver and sceUsb_driver, as PSPLink's usbhostfs.  The kernel
# tail of build.mak names neither (the stub-order trap: never name a library
# twice).
LIBS = -lpspusbbus_driver -lpspusb_driver

PSP_FW_VERSION = 500

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
