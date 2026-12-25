/* sample.c: make C=psp B=psp/build-sample SAMPLE=1: where the main thread is, looked at each ms (PPSSPP tells no program counter: each function says when it begins
 * and ends, -finstrument-functions, so small ones look some dearer than they are). psp/sample.py reads the log */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#define NO __attribute__((no_instrument_function))
#define DEEP 256
static void *volatile UP[DEEP];
static volatile int at;
NO void __cyg_profile_func_enter(void *f, void *from) { (void)from; const int i = at + 1; if (i < DEEP) UP[i] = f; at = i; }
NO void __cyg_profile_func_exit(void *f, void *from) { (void)f, (void)from, at = at - 1; }
#define N 4096
static struct { uint32_t f, n; } H[N];
static uint32_t audio_n, wait_n, all_n;
extern SceUID sample_audio; /* plat_psp.c */
static SceUID MAIN;
NO static int state(SceUID t) { SceKernelThreadInfo i; i.size = sizeof i; return t > 0 && sceKernelReferThreadStatus(t, &i) >= 0 ? i.status : 0; }
NO static int look(SceSize n, void *a) {
  (void)n, (void)a;
  for (;;) {
    sceKernelDelayThread(977);
    ++all_n;
    if (state(sample_audio) & PSP_THREAD_READY) { ++audio_n; continue; }
    if (!(state(MAIN) & PSP_THREAD_READY)) { ++wait_n; continue; }
    const uint32_t f = at > 0 && at < DEEP ? (uint32_t)UP[at] : 0;
    uint32_t h = (f >> 2) * 2654435761u >> 20;
    while (H[h].n && H[h].f != f) h = (h + 1) & (N - 1);
    H[h].f = f, H[h].n++;
  }
  return 0;
}
/* (prof.c calls it: each 5 s, and from then on again) */
NO void sample_out(uint32_t frames) {
  if (!MAIN) MAIN = sceKernelGetThreadId(), sceKernelStartThread(sceKernelCreateThread("look", look, 0x10, 0x2000, 0, NULL), 0, NULL);
  fprintf(stderr, "sample base %08x frames %u all %u audio %u wait %u\nsamples", (unsigned)(uintptr_t)sample_out, (unsigned)frames, (unsigned)all_n, (unsigned)audio_n, (unsigned)wait_n);
  for (int i = 0; i < N; ++i) if (H[i].n > 2) fprintf(stderr, " %x:%u", (unsigned)H[i].f, (unsigned)H[i].n), H[i].n = 0;
  fprintf(stderr, "\n"), all_n = audio_n = wait_n = 0;
}
