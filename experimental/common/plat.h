/* plat.h: what main.c needs from each console (ps3/plat_ps3.c, psp/plat_psp.c) */
#ifndef PLAT_H
#define PLAT_H
#include <stdint.h>
int plat_init(const char *self, char *root, char *data, int cap); /* start up (self: argv[0], or NULL); the folder for save/, log.txt and env.txt, and the game's data folder */
int plat_running(void);                      /* 0: the system wants the game to stop */
double plat_time(void);                      /* seconds */
void plat_pad(int port, uint8_t *held, float *axis); /* held[BP_*] and AXIS_LEFTX..AXIS_TRIGR of a pad, 0 the first */
int plat_audio(void (*mix)(short *, int));   /* call mix from a thread of its own, 44100 or 48000 Hz stereo */
uint32_t plat_mem_free(void);                /* the largest free block of main memory, bytes */
void plat_exit(void);
extern const int PLAT_W, PLAT_H_;            /* the picture's size */
#endif
