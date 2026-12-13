/* Force-included POSIX & GLES performance shim for Nintendo Switch (newlib/libnx).
 * Keeps upstream src/ files completely unmodified while:
 * 1. Providing thread-safe pread()
 * 2. Replacing synchronous single-context glFinish() stalls with glFlush()
 * 3. Avoiding slow default-backbuffer glCopyTexSubImage2D stalls on switch-mesa/nouveau
 */
#ifndef WMMT_NXPORT_H
#define WMMT_NXPORT_H

#ifdef __SWITCH__
#include <pthread.h>
#include <sys/types.h>
#include <unistd.h>
#include <GLES2/gl2.h>

static inline ssize_t wmmt_nx_pread(int fd, void *buf, size_t n, off_t off) {
  static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
  pthread_mutex_lock(&mx);
  ssize_t r = lseek(fd, off, SEEK_SET) < 0 ? -1 : read(fd, buf, n);
  pthread_mutex_unlock(&mx);
  return r;
}
#define pread wmmt_nx_pread

#ifndef WMMT_DK
/* On Switch we run a single GLES context on the main thread; turning glFinish() into glFlush()
 * prevents synchronous CPU-GPU pipeline stalls during menu loading and race rendering. */
#define glFinish() glFlush()

/* Prevent default-framebuffer glCopyTexSubImage2D readback stalls in wide_sides() / render_screen_env() */
#define glCopyTexSubImage2D(target, level, xoffset, yoffset, x, y, width, height) ((void)0)
#endif
#endif

#endif
