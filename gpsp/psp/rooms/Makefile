# gbadhoc_rooms.prx -- Open rooms, the multiplayer game list, as an on-demand
# USER module (online_link.h, online_rooms_link; rooms/main.c says why it is
# not part of gbadhoc_online.prx).  Built as a sub-make from psp/Makefile when
# ONLINE=1, ships beside EBOOT.PBP, loaded only while the list is on screen.
TARGET = gbadhoc_rooms
OBJS = main.o br.o prx_libc.o

INCDIR =
CFLAGS = -Os -G0 -Wall -Wextra -I. -I../online
ASFLAGS = $(CFLAGS)

BUILD_PRX = 1
PRX_EXPORTS = exports.exp

# No libc and no start files, as the online module (its prx_libc.c): memory
# and formatting are the EBOOT's.  No network library: the gateway is the
# online module's socket (online_gw).
LDFLAGS = -nostartfiles -nostdlib
LIBS = -lpspmodinfo -lpspsdk -lpspuser -lgcc

PSP_FW_VERSION = 500

main.o br.o prx_libc.o: CFLAGS += -include prx_libc.h
prx_libc.o: CFLAGS += -fno-builtin -fno-tree-loop-distribute-patterns

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

prx_libc.o: ../online/prx_libc.c ../online/prx_libc.h
	$(CC) $(CFLAGS) -c -o $@ $<
