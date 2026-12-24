/* plat_ps3.c: plat.h on PSL1GHT */
#include "../common/plat.h"
#include "bind.h"
#include <audio/audio.h>
#include <io/pad.h>
#include <malloc.h>
#include <math.h>
#include <ppu-asm.h>
#include <ppu-lv2.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/event_queue.h>
#include <sys/memory.h>
#include <sys/process.h>
#include <sys/systime.h>
#include <sys/thread.h>
#include <sysmodule/sysmodule.h>
#include <sys/stat.h>
#include <sysutil/game.h>
#include <sysutil/sysutil.h>

SYS_PROCESS_PARAM(1001, 0x100000);
const int PLAT_W = 1280, PLAT_H_ = 720;
static volatile int AUDIO; /* 1 runs, 2 to stop, 0 stopped */
static int QUIT;
static volatile int AUDIO; /* 1: its thread runs, 2: it is to stop */

static void on_sys(u64 status, u64 param, void *user) {
  (void)param, (void)user;
  if (status == SYSUTIL_EXIT_GAME) QUIT = 1;
}
/* A disc (the ISO) is read-only: its saves go to a game data folder of their own on the hard disk, made and opened by the system's calls as a disc game's
 * must be; the installed game's (its own USRDIR) stay as they are. No log file is open yet: what went wrong is told by disc_note. */
#define DISC_DIR APPID "SAVE"
static char disc_note[96];
static void disc_folder(char *root, int cap) {
  static char info[128], usr[128]; /* (SYS_GAME_PATH_MAX) */
  sysGameContentSize size;
  sysGameSetInitParams init;
  memset(&size, 0, sizeof size), memset(&init, 0, sizeof init);
  int mod = sysModuleLoad(SYSMODULE_SYSUTIL_GAME);
  int have = sysGameDataCheck(3 /* game data */, DISC_DIR, &size), made = 0, ok;
  if (have == 2) { /* (2: none yet, 1: cancelled) */
    snprintf(init.title, sizeof init.title, "Fura3DXPlus save data"), snprintf(init.titleId, sizeof init.titleId, "%s", APPID), snprintf(init.version, sizeof init.version, "01.00");
    made = sysGameCreateGameData(&init, info, usr);
  }
  ok = sysGameContentPermit(info, usr);
  snprintf(disc_note, sizeof disc_note, "disc: game data %x %x %x %x", mod, have, made, ok);
  if (ok == 0 && usr[0]) {
    snprintf(root, (size_t)cap, "%s", usr);
    return;
  }
  mkdir("/dev_hdd0/game/" DISC_DIR, 0777), snprintf(root, (size_t)cap, "/dev_hdd0/game/" DISC_DIR "/USRDIR"), mkdir(root, 0777);
}
int plat_init(const char *self, char *root, char *data, int cap) {
  snprintf(root, (size_t)cap, "/dev_hdd0/game/" APPID "/USRDIR"), snprintf(data, (size_t)cap, "%s/data", root);
  if (self && !strncmp(self, "/dev_bdvd", 9)) snprintf(data, (size_t)cap, "/dev_bdvd/PS3_GAME/USRDIR/data"), disc_folder(root, cap);
  sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0, on_sys, NULL);
  ioPadInit(7);
  return 0;
}
int plat_running(void) { sysUtilCheckCallback(); return !QUIT; }
double plat_time(void) {
  static u64 hz;
  if (!hz) hz = sysGetTimebaseFrequency();
  return (double)__gettime() / (double)hz;
}
int ps3_clock_gettime(int c, struct timespec *t) {
  double s = plat_time();
  (void)c, t->tv_sec = (time_t)s, t->tv_nsec = (long)((s - (double)t->tv_sec) * 1e9);
  return 0;
}
ssize_t ps3_pread(int fd, void *p, size_t n, off_t at) { return lseek(fd, at, SEEK_SET) < 0 ? -1 : read(fd, p, n); }
uint32_t plat_mem_free(void) {
  struct { u32 total, avail; } i = { 0, 0 };
  lv2syscall1(352, (u64)(uintptr_t)&i); /* sys_memory_get_user_memory_size */
  return i.avail + (uint32_t)mallinfo().fordblks;
}
void plat_exit(void) {
  if (AUDIO == 1) AUDIO = 2;
  for (int i = 0; i < 50 && AUDIO; ++i) usleep(2000); /* (the mixer reads the music's file: not while the files close) */
  extern void be_finish(void);
  be_finish(); /* (the GPU still reads the last frame) */
  ioPadEnd();
}

static float stick(unsigned v) {
  float f = ((float)v - 127.5f) / 127.5f;
  return fabsf(f) < 0.12f ? 0 : f;
}
void plat_pad(int port, uint8_t *h, float *ax) {
  static padData last[4]; /* len 0: nothing new since the last read */
  padInfo2 in;
  padData n;
  if (ioPadGetInfo2(&in) || !(in.port_status[port] & 1)) return;
  if (!ioPadGetData(port, &n) && n.len > 0) last[port] = n;
  padData d = last[port];
  if (!d.len) return;
  h[BP_A] = d.BTN_CROSS, h[BP_B] = d.BTN_CIRCLE, h[BP_X] = d.BTN_SQUARE, h[BP_Y] = d.BTN_TRIANGLE;
  h[BP_BACK] = d.BTN_SELECT, h[BP_START] = d.BTN_START, h[BP_LSTICK] = d.BTN_L3, h[BP_RSTICK] = d.BTN_R3;
  h[BP_LB] = d.BTN_L1, h[BP_RB] = d.BTN_R1, h[BP_LT] = d.BTN_L2, h[BP_RT] = d.BTN_R2;
  h[BP_DUP] = d.BTN_UP, h[BP_DDOWN] = d.BTN_DOWN, h[BP_DLEFT] = d.BTN_LEFT, h[BP_DRIGHT] = d.BTN_RIGHT;
  ax[AXIS_LEFTX] = stick(d.ANA_L_H), ax[AXIS_LEFTY] = stick(d.ANA_L_V), ax[AXIS_RIGHTX] = stick(d.ANA_R_H), ax[AXIS_RIGHTY] = stick(d.ANA_R_V);
  ax[AXIS_TRIGL] = d.BTN_L2, ax[AXIS_TRIGR] = d.BTN_R2;
}

/* The port runs at 48 kHz in blocks of 256; the game's mix is 44.1 kHz, stretched here line by line. */
static void (*MIX)(short *, int);
static void audio_thread(void *arg) {
  (void)arg;
  audioPortParam p = { AUDIO_PORT_2CH, AUDIO_BLOCK_8, 0, 1.0f };
  audioPortConfig c;
  u32 port;
  sys_event_queue_t q;
  sys_ipc_key_t key;
  if (audioInit() || audioPortOpen(&p, &port) || audioGetPortConfig(port, &c) || audioCreateNotifyEventQueue(&q, &key)) { fprintf(stderr, "audio: no port\n"); sysThreadExit(0); }
  audioSetNotifyEventQueue(key);
  sysEventQueueDrain(q);
  audioPortStart(port);
  static short in[2 * 260];
  int have = 0;
  double at = 0;
  AUDIO = 1;
  for (u32 blk = 1; AUDIO == 1; blk = (blk + 1) % AUDIO_BLOCK_8) {
    sys_event_t e;
    sysEventQueueReceive(q, &e, 0);
    float *out = (float *)(u64)c.audioDataStart + blk * 2 * AUDIO_BLOCK_SAMPLES;
    int need = (int)(at + AUDIO_BLOCK_SAMPLES * 44100.0 / 48000.0) + 2; /* source frames this block looks at */
    memset(in + have * 2, 0, (size_t)(need - have) * 4);
    MIX(in + have * 2, need - have);
    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; ++i, at += 44100.0 / 48000.0) {
      int k = (int)at;
      float f = (float)(at - k);
      for (int s = 0; s < 2; ++s) out[i * 2 + s] = ((float)in[k * 2 + s] * (1 - f) + (float)in[k * 2 + 2 + s] * f) / 32768.0f;
    }
    int used = (int)at;
    have = need - used, at -= used;
    memmove(in, in + used * 2, (size_t)have * 4);
  }
  audioPortStop(port), AUDIO = 0;
  sysThreadExit(0);
}
int plat_audio(void (*mix)(short *, int)) {
  sys_ppu_thread_t id;
  if (disc_note[0]) fprintf(stderr, "%s\n", disc_note);
  MIX = mix;
  return sysModuleLoad(SYSMODULE_AUDIO) < 0 || sysThreadCreate(&id, audio_thread, NULL, 500, 0x10000, 0, (char *)"audio") ? -1 : 0;
}
