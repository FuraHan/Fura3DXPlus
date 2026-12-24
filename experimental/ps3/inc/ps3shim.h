/* force-included in every file: what PSL1GHT's newlib lacks */
#ifndef PS3SHIM_H
#define PS3SHIM_H
#ifndef __ASSEMBLER__
#include <sys/types.h>
#include <time.h>
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1
#define clock_gettime ps3_clock_gettime
int ps3_clock_gettime(int c, struct timespec *t);
#endif
#define pread ps3_pread
ssize_t ps3_pread(int fd, void *p, size_t n, off_t at);
#endif
#endif
