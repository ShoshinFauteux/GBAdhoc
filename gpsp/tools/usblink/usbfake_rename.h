/* usbfake_rename.h -- force-included (-include) into a BSD-socket program so
 * its socket calls go over the fake USB cable (usbfake.h).  Before any
 * system header: the headers then declare these names. */
#define socket      usbfake_socket
#define bind        usbfake_bind
#define sendto      usbfake_sendto
#define recvfrom    usbfake_recvfrom
#define setsockopt  usbfake_setsockopt
#define getsockname usbfake_getsockname
#define connect     usbfake_connect
#define close       usbfake_close
#define fcntl       usbfake_fcntl
#define usleep      usbfake_usleep
