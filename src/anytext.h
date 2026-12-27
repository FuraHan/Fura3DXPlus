/* anytext.c: words the arcade's font has no letters for (a player's own names, in any alphabet), drawn by the system's own text drawing. No font is shipped. */
#ifndef ANYTEXT_H
#define ANYTEXT_H

#include <stdint.h>

/* one line of UTF-8, bold, its letters `size` pixels high: how strong each pixel is, w x h of them, the top row first (free it), and the row its letters stand on;
 * ANYTEXT_PAD columns are free at each end. NULL: this system has none (macOS), or no memory */
#define ANYTEXT_PAD 2
#define ANYTEXT_WIDE 4096 /* (cut there) */
uint8_t *anytext(const char *s, int size, int *w, int *h, int *base);
/* Android's: MainActivity.drawText (main_android.c) */
extern uint8_t *(*anytext_android)(const char *s, int size, int *w, int *h, int *base);

#endif
