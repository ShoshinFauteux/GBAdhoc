/* glh_compat.h -- the few OS differences GBAdhoc Link needs: sockets,
 * a mutex, a thread, a monotonic clock, a sleep.  Windows (MinGW-w64) and
 * POSIX (Linux, macOS). */
#ifndef GLH_COMPAT_H
#define GLH_COMPAT_H

#include <stdint.h>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
typedef SOCKET glh_sock;
#  define GLH_BADSOCK INVALID_SOCKET
#  define glh_closesock closesocket
#  define glh_sockerr() WSAGetLastError()
#  define GLH_EADDRINUSE WSAEADDRINUSE
#  define GLH_EADDRNOTAVAIL WSAEADDRNOTAVAIL
#  define GLH_EWOULDBLOCK WSAEWOULDBLOCK
typedef CRITICAL_SECTION glh_mutex;
#  define glh_mutex_init(m) InitializeCriticalSection(m)
#  define glh_lock(m) EnterCriticalSection(m)
#  define glh_unlock(m) LeaveCriticalSection(m)
typedef HANDLE glh_thread;
static inline int glh_thread_start(glh_thread *t, DWORD (WINAPI *fn)(void *), void *arg)
{
   *t = CreateThread(NULL, 0, fn, arg, 0, NULL);
   return *t ? 0 : -1;
}
static inline void glh_thread_join(glh_thread t) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
#  define GLH_THREAD_FN(name) DWORD WINAPI name(void *arg)
#  define GLH_THREAD_RET 0
static inline uint64_t glh_now_us(void)
{
   static LARGE_INTEGER f;
   LARGE_INTEGER c;
   if (!f.QuadPart)
      QueryPerformanceFrequency(&f);
   QueryPerformanceCounter(&c);
   return (uint64_t)(c.QuadPart / f.QuadPart) * 1000000u +
          (uint64_t)(c.QuadPart % f.QuadPart) * 1000000u / (uint64_t)f.QuadPart;
}
static inline void glh_sleep_ms(unsigned ms) { Sleep(ms); }
static inline int glh_set_nonblock(glh_sock s) { u_long one = 1; return ioctlsocket(s, FIONBIO, &one); }
#else
#  include <arpa/inet.h>
#  include <errno.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <pthread.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <time.h>
#  include <unistd.h>
typedef int glh_sock;
#  define GLH_BADSOCK (-1)
#  define glh_closesock close
#  define glh_sockerr() errno
#  define GLH_EADDRINUSE EADDRINUSE
#  define GLH_EADDRNOTAVAIL EADDRNOTAVAIL
#  define GLH_EWOULDBLOCK EWOULDBLOCK
typedef pthread_mutex_t glh_mutex;
#  define glh_mutex_init(m) pthread_mutex_init(m, NULL)
#  define glh_lock(m) pthread_mutex_lock(m)
#  define glh_unlock(m) pthread_mutex_unlock(m)
typedef pthread_t glh_thread;
static inline int glh_thread_start(glh_thread *t, void *(*fn)(void *), void *arg)
{
   return pthread_create(t, NULL, fn, arg);
}
static inline void glh_thread_join(glh_thread t) { pthread_join(t, NULL); }
#  define GLH_THREAD_FN(name) void *name(void *arg)
#  define GLH_THREAD_RET NULL
static inline uint64_t glh_now_us(void)
{
   struct timespec ts;
   clock_gettime(CLOCK_MONOTONIC, &ts);
   return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}
static inline void glh_sleep_ms(unsigned ms) { usleep(ms * 1000u); }
static inline int glh_set_nonblock(glh_sock s)
{
   return fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
}
#endif

#endif /* GLH_COMPAT_H */
