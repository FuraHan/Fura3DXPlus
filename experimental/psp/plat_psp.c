/* plat_psp.c: plat.h on PSPSDK */
#include "../common/plat.h"
#include "bind.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <pspkernel.h>
#include <pspaudio.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <pspfpu.h>
#include <pspdisplay.h>
#include <psppower.h>
#include <psprtc.h>

PSP_MODULE_INFO("Fura3DXPlus", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);
PSP_MAIN_THREAD_STACK_SIZE_KB(1024);
PSP_HEAP_SIZE_KB(-512); /* all but the audio thread's and the system's */
const int PLAT_W = 480, PLAT_H_ = 272;
static volatile int QUIT;

static int exit_cb(int a, int b, void *c) { (void)a, (void)b, (void)c, QUIT = 1; return 0; }
static int callbacks(SceSize n, void *a) {
  (void)n, (void)a;
  sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", exit_cb, NULL));
  return sceKernelSleepThreadCB();
}
static void other(char *p) { memcpy(p, *p == 'm' ? "ef0" : "ms0", 3); } /* the memory stick, or a PSP Go's own storage */
/* Custom firmware gives a folder's EBOOT.PBP the memory MEMSIZE asks for, an ISO only what its settings say: a real PSP Go had some 36 MB, white boxes
 * for the pictures and a crash at the race. 48 MB (30 free here) run every mode, 44 lack some pictures */
#define NEED_MB 30
static void check_memory(void) {
  unsigned mb = plat_mem_free() >> 20;
  if (mb >= NEED_MB) return;
  pspDebugScreenInit();
  pspDebugScreenPrintf("\n Not enough memory: %u MB free, the game needs %d.\n\n"
                       " Pictures will be white and races will crash.\n\n"
                       " - Best: the folder version, PSP/GAME/Fura3DXPlus, not the ISO.\n"
                       "   Custom firmware gives it the extra memory by itself.\n\n"
                       " - With the ISO: turn on extra (high) memory in the custom\n"
                       "   firmware's settings, and turn off its ISO cache.\n\n"
                       " - A PSP-1000 does not have enough memory.\n\n\n"
                       " X: try all the same     O: quit\n", mb, NEED_MB);
  for (SceCtrlData d;; sceDisplayWaitVblankStart()) {
    sceCtrlPeekBufferPositive(&d, 1);
    if (d.Buttons & PSP_CTRL_CROSS) return;
    if (QUIT || d.Buttons & PSP_CTRL_CIRCLE) sceKernelExitGame();
  }
}
/* each thread for itself: they start with traps on, and PPSSPP has none. The arcade code divides by zero and counts on the result */
void plat_fpu(void) { pspFpuSetEnable(0), pspFpuSetFS(1); }
int plat_init(const char *self, char *root, char *data, int cap) {
  if (self && !strncmp(self, "disc0:", 6)) { /* (the ISO, read-only: the saves go to a folder of their own) */
    snprintf(root, (size_t)cap, "ms0:/Fura3DXPlus"), mkdir(root, 0777);
    if (access(root, F_OK)) other(root), mkdir(root, 0777);
    snprintf(data, (size_t)cap, "disc0:/PSP_GAME/USRDIR/data");
  } else {
    const char *end = self ? strrchr(self, '/') : NULL;
    if (end) snprintf(root, (size_t)cap, "%.*s", (int)(end - self), self);
    else snprintf(root, (size_t)cap, "ms0:/PSP/GAME/Fura3DXPlus");
    snprintf(data, (size_t)cap, "%s/data", root);
    if (access(data, F_OK)) other(root), other(data);
  }
  SceUID t = sceKernelCreateThread("callbacks", callbacks, 0x11, 0x1000, 0, NULL);
  if (t >= 0) sceKernelStartThread(t, 0, NULL);
  scePowerSetClockFrequency(333, 333, 166);
  plat_fpu();
  sceCtrlSetSamplingCycle(0), sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
  check_memory();
  return 0;
}
int plat_running(void) { return !QUIT; }
double plat_time(void) {
  u64 t;
  sceRtcGetCurrentTick(&t);
  static u64 t0;
  if (!t0) t0 = t;
  return (double)(t - t0) * 1e-6;
}
ssize_t psp_pread(int fd, void *p, size_t n, off_t at) { return lseek(fd, at, SEEK_SET) < 0 ? -1 : read(fd, p, n); }
uint32_t plat_mem_free(void) { /* what malloc can still hand out, in 128 KB blocks */
  static void *b[512];
  int n = 0;
  while (n < 512 && (b[n] = malloc(128 << 10))) ++n;
  for (int i = 0; i < n; ++i) free(b[i]);
  return (uint32_t)n * (128u << 10);
}
void plat_exit(void) { sceKernelExitGame(); }
void plat_pad(int port, uint8_t *h, float *ax) {
  if (port) return;
  SceCtrlData d;
  SceCtrlLatch l; /* (a tap shorter than a slow frame) */
  static int first = 1;
  sceCtrlPeekBufferPositive(&d, 1);
  unsigned b = d.Buttons | (sceCtrlReadLatch(&l) > 0 && !first ? l.uiMake : 0);
  first = 0;
  h[BP_A] = !!(b & PSP_CTRL_CROSS), h[BP_B] = !!(b & PSP_CTRL_CIRCLE), h[BP_X] = !!(b & PSP_CTRL_SQUARE), h[BP_Y] = !!(b & PSP_CTRL_TRIANGLE);
  h[BP_BACK] = !!(b & PSP_CTRL_SELECT), h[BP_START] = !!(b & PSP_CTRL_START);
  h[BP_LT] = !!(b & PSP_CTRL_LTRIGGER), h[BP_RT] = !!(b & PSP_CTRL_RTRIGGER);
  h[BP_DUP] = !!(b & PSP_CTRL_UP), h[BP_DDOWN] = !!(b & PSP_CTRL_DOWN), h[BP_DLEFT] = !!(b & PSP_CTRL_LEFT), h[BP_DRIGHT] = !!(b & PSP_CTRL_RIGHT);
  float x = ((float)d.Lx - 127.5f) / 127.5f, y = ((float)d.Ly - 127.5f) / 127.5f;
  ax[AXIS_LEFTX] = fabsf(x) < 0.15f ? 0 : x, ax[AXIS_LEFTY] = fabsf(y) < 0.15f ? 0 : y;
  ax[AXIS_TRIGL] = h[BP_LT], ax[AXIS_TRIGR] = h[BP_RT];
}

static void (*MIX)(short *, int);
static int audio_thread(SceSize n, void *a) {
  (void)n, (void)a;
  plat_fpu();
  enum { N = 1024 };
  static short b[2][N * 2] __attribute__((aligned(64)));
  int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, N, PSP_AUDIO_FORMAT_STEREO);
  if (ch < 0) return 0;
  for (int k = 0;; k ^= 1) MIX(b[k], N), sceAudioOutputPannedBlocking(ch, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, b[k]);
}
SceUID sample_audio; /* (sample.c) */
int plat_audio(void (*mix)(short *, int)) {
  MIX = mix;
  SceUID t = sample_audio = sceKernelCreateThread("audio", audio_thread, 0x12, 0x10000, PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU, NULL);
  return t < 0 || sceKernelStartThread(t, 0, NULL) < 0 ? -1 : 0;
}
