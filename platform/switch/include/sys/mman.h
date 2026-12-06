/* POSIX mmap/munmap shim for Nintendo Switch (newlib/libnx) so src/collide.c compiles unmodified. */
#ifndef WMMT_SWITCH_SYS_MMAN_H
#define WMMT_SWITCH_SYS_MMAN_H

#include <stdlib.h>
#include <sys/types.h>
#include <unistd.h>

#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_PRIVATE 2
#define MAP_FAILED ((void *)-1)

static inline void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off) {
  (void)addr;
  (void)prot;
  (void)flags;
  if (len == 0) return MAP_FAILED;
  void *p = malloc(len);
  if (!p) return MAP_FAILED;
  if (lseek(fd, off, SEEK_SET) < 0) {
    free(p);
    return MAP_FAILED;
  }
  size_t total = 0;
  while (total < len) {
    ssize_t r = read(fd, (char *)p + total, len - total);
    if (r <= 0) {
      free(p);
      return MAP_FAILED;
    }
    total += (size_t)r;
  }
  return p;
}

static inline int munmap(void *addr, size_t len) {
  (void)len;
  if (addr && addr != MAP_FAILED) free(addr);
  return 0;
}

#endif
