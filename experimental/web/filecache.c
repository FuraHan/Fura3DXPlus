/* filecache.c: the game data's files read in blocks. In a browser each read is a trip to the storage's own thread, and the C library's are 1 KB (menu.bin alone: 19000
 * of them before the menus). The linker sends every fopen here (--wrap, Makefile); files opened to write and the save's go on as they were. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef DATA
#define DATA "/opfs/data/"
#endif
#define BLOCK (64 << 10)
#define FIRST (4 << 10) /* the block after a jump (menu.bin, 126 MB, has a few bytes to read before each picture); four times the last one when the reading goes on from there */
typedef struct { int fd; off_t pos, size, at; size_t have; unsigned char buf[BLOCK]; } cached; /* buf: the file's have bytes from at on */

static ssize_t c_read(void *u, char *out, size_t n) {
  cached *c = u;
  size_t done = 0;
  while (done < n && c->pos < c->size) {
    if (c->pos >= c->at && c->pos < c->at + (off_t)c->have) {
      size_t k = (size_t)(c->at + (off_t)c->have - c->pos);
      if (k > n - done) k = n - done;
      memcpy(out + done, c->buf + (c->pos - c->at), k);
      done += k, c->pos += (off_t)k;
      continue;
    }
    const int big = n - done >= BLOCK; /* (past the buffer, straight to its place) */
    size_t k = c->have && c->pos == c->at + (off_t)c->have ? c->have * 4 : FIRST;
    if (k < n - done) k = n - done;
    if (k > BLOCK) k = BLOCK;
    const ssize_t r = pread(c->fd, big ? (void *)(out + done) : c->buf, big ? n - done : k, c->pos);
    if (r < 0 && !done) return -1;
    if (r <= 0) break;
    if (big) done += (size_t)r, c->pos += r;
    else c->at = c->pos, c->have = (size_t)r;
  }
  return (ssize_t)done;
}
static int c_seek(void *u, off_t *to, int whence) {
  cached *c = u;
  const off_t p = *to + (whence == SEEK_CUR ? c->pos : whence == SEEK_END ? c->size : 0);
  if (p < 0) return errno = EINVAL, -1;
  return *to = c->pos = p, 0;
}
static int c_close(void *u) {
  cached *c = u;
  const int r = close(c->fd);
  return free(c), r;
}

FILE *__real_fopen(const char *path, const char *mode);
FILE *__wrap_fopen(const char *path, const char *mode) {
  if (strncmp(path, DATA, sizeof DATA - 1) || (strcmp(mode, "rb") && strcmp(mode, "r"))) return __real_fopen(path, mode);
  const int fd = open(path, O_RDONLY);
  if (fd < 0) return NULL;
  struct stat st;
  cached *c = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) ? malloc(sizeof *c) : NULL;
  if (!c) return close(fd), __real_fopen(path, mode);
  c->fd = fd, c->pos = c->at = 0, c->have = 0, c->size = st.st_size;
  FILE *f = fopencookie(c, "r", (cookie_io_functions_t){ .read = c_read, .seek = c_seek, .close = c_close });
  if (!f) c_close(c);
  return f;
}

#ifdef TEST /* the self-check on a PC, random reads and seeks against the plain fopen: cc -DTEST -DDATA='"/tmp/"' -Wl,--wrap=fopen filecache.c && ./a.out */
#include <assert.h>
int main(void) {
  static char a[300000], b[300000];
  FILE *w = __real_fopen("/tmp/filecache.test", "wb");
  for (int i = 0; i < 1000003; ++i) fputc(rand() >> 7, w);
  fclose(w);
  FILE *f = fopen("/tmp/filecache.test", "rb"), *g = __real_fopen("/tmp/filecache.test", "rb");
  assert(f && g && !fopen("/tmp/filecache.none", "rb"));
  for (int i = 0; i < 200000; ++i) {
    const int k = rand() % 8;
    if (k < 3) {
      const int wh = k == 0 ? SEEK_SET : k == 1 ? SEEK_CUR : SEEK_END;
      const long to = k == 0 ? rand() % 1100000 : k == 1 ? rand() % 9000 - 3000 : -(rand() % 1000003);
      assert((fseek(f, to, wh) == 0) == (fseek(g, to, wh) == 0));
    } else {
      const size_t n = k == 7 && rand() % 40 == 0 ? (size_t)rand() % sizeof a : (size_t)rand() % 200, r = fread(a, 1, n, f);
      assert(r == fread(b, 1, n, g) && !memcmp(a, b, r) && !feof(f) == !feof(g));
    }
    assert(ftell(f) == ftell(g));
  }
  fclose(f), fclose(g), remove("/tmp/filecache.test");
  return puts("ok"), 0;
}
#endif
