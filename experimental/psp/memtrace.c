/* memtrace.c: make C=psp MEMTRACE=1: who holds the heap, by caller, largest first (memtrace(); addresses for psp-addr2line -e game.elf) */
#include <malloc.h>
#include <pspkernel.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef malloc
void *__real_malloc(size_t); void __real_free(void *); void *__real_memalign(size_t, size_t);
typedef struct { uint32_t magic, by, n, back; } head;
static struct { uint32_t by, n, k; } T[1024];
static void add(uint32_t by, int n) {
  for (unsigned i = by >> 2 & 1023, j = 0; j < 1024; ++j, i = (i + 1) & 1023) if (T[i].by == by || !T[i].by) { T[i].by = by, T[i].n += (uint32_t)n, T[i].k += n > 0 ? 1 : -1; return; }
}
static void *take(size_t a, size_t n, void *by) {
  if (a < 16) a = 16;
  uint8_t *p = __real_memalign(a, n + a);
  if (!p) return NULL;
  head *h = (head *)(p + a) - 1;
  h->magic = 0x4d454d54, h->by = (uint32_t)(uintptr_t)by, h->n = (uint32_t)n, h->back = (uint32_t)a;
  add(h->by, (int)n);
  return h + 1;
}
void *__wrap_malloc(size_t n) { return take(16, n, __builtin_return_address(0)); }
void *__wrap_memalign(size_t a, size_t n) { return take(a, n, __builtin_return_address(0)); }
void *__wrap_calloc(size_t a, size_t b) { void *p = take(16, a * b, __builtin_return_address(0)); if (p) memset(p, 0, a * b); return p; }
void __wrap_free(void *p) {
  head *h = (head *)p - 1;
  if (!p) return;
  if (h->magic != 0x4d454d54) { __real_free(p); return; }
  h->magic = 0, add(h->by, -(int)h->n), __real_free((uint8_t *)p - h->back);
}
void *__wrap_realloc(void *p, size_t n) {
  void *q = take(16, n, __builtin_return_address(0));
  if (p && q) memcpy(q, p, ((head *)p - 1)->n < n ? ((head *)p - 1)->n : n), __wrap_free(p);
  return q;
}
extern char __executable_start[] __attribute__((weak));
int main(void);
void memtrace(void) {
  fprintf(stderr, "memtrace main %08x\n", (unsigned)(uintptr_t)main);
  for (int r = 0; r < 45; ++r) {
    int m = 0;
    for (int i = 1; i < 1024; ++i) if (T[i].n > T[m].n) m = i;
    if (!T[m].n) break;
    fprintf(stderr, "M %08x %u KB in %u\n", (unsigned)T[m].by, (unsigned)(T[m].n >> 10), (unsigned)T[m].k);
    T[m].n = 0;
  }
}

