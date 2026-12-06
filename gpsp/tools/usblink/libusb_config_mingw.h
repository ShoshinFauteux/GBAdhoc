/* config.h for building libusb-1.0 (1.0.27) with MinGW-w64 without autotools
 * (tools/usblink/build-win.sh).  The values configure would pick for
 * x86_64-w64-mingw32. */
#define DEFAULT_VISIBILITY __attribute__((visibility("default")))
#define ENABLE_LOGGING 1
#define PLATFORM_WINDOWS 1
#define PRINTF_FORMAT(a, b) __attribute__((__format__(__printf__, a, b)))
#define HAVE_STDINT_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_STRUCT_TIMESPEC 1
#define _WIN32_WINNT 0x0600
