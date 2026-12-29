/* What a race of more than 4 cars needs beside the physics (src/carbig.h), without anything of the game's: test/biglobby_test.c runs it alone. */
#ifndef BIGLOBBY_H
#define BIGLOBBY_H
#include <stddef.h>

/* The arcade has boxes for three rivals: of n others (gap[i]: metres the car is behind, negative ahead; on[i]: in the race) the leader's, the one's just
 * ahead and the one's just behind, and where one of these is missing or two are the same car, the next nearest. out has them first to last on the road;
 * returns how many (3, or all there are). */
static inline int big_boxes(const float *gap, const unsigned char *on, int n, int out[3]) {
  int s[16], ns = 0, ahead = 0;
  for (int i = 0; i < n && ns < 16; ++i) {
    if (!on[i]) continue;
    int k = ns++;
    for (; k > 0 && gap[s[k - 1]] > gap[i]; --k) s[k] = s[k - 1];
    s[k] = i;
    ahead += gap[i] < 0.0f;
  }
  const int want[] = { 0, ahead - 1, ahead, ahead + 1, ahead - 2, ahead + 2 };
  unsigned take = 0;
  int got = 0;
  for (int i = 0; i < 6 && got < 3; ++i)
    if (want[i] >= 0 && want[i] < ns && !(take >> want[i] & 1u)) take |= 1u << want[i], ++got;
  got = 0;
  for (int i = 0; i < ns; ++i)
    if (take >> i & 1u) out[got++] = s[i];
  return got;
}

/* the box of others' car i (gap, on: as above): 1ST the leader, AHEAD and BEHIND the ones next to this car, else its place (4TH) */
static inline void big_label(const float *gap, const unsigned char *on, int n, int i, char out[8]) {
  int place = gap[i] < 0.0f ? 1 : 2, next = 1;
  for (int k = 0; k < n; ++k) {
    if (k == i || !on[k]) continue;
    place += gap[k] < gap[i] || (gap[k] == gap[i] && k < i);
    if ((gap[k] < 0.0f) == (gap[i] < 0.0f) && (gap[i] < 0.0f ? gap[k] > gap[i] || (gap[k] == gap[i] && k > i) : gap[k] < gap[i] || (gap[k] == gap[i] && k < i))) next = 0;
  }
  const char *s = place == 1 ? "1ST" : next ? (gap[i] < 0.0f ? "AHEAD" : "BEHIND") : NULL;
  int k = 0;
  if (!s) {
    if (place > 9) out[k++] = (char)('0' + place / 10);
    out[k++] = (char)('0' + place % 10);
    s = place == 2 ? "ND" : place == 3 ? "RD" : "TH";
  }
  while (*s) out[k++] = *s++;
  out[k] = 0;
}

/* the place of car i of n (5 .. 12) on the list before a big race (src/vslist.h; 640 x 480 points): its row, the middle of its car and that one's size,
 * the inner end of its lane, its words; right: it comes in from the right. Two columns in turn, or (duel) car 0 large on the left and the others under
 * each other. */
#define BIG_LIST_TOP 56.0f
#define BIG_LIST_H 402.0f
typedef struct { float y, h, car, size, end, text, text_w; int right; } big_place;
static inline big_place big_cell(int n, int i, int duel) {
  if (duel && !i) return (big_place){ BIG_LIST_TOP, BIG_LIST_H, 126, 11.5f, 268, 0, 0, 0 };
  const int rows = duel ? n - 1 : (n + 1) / 2, row = duel ? i - 1 : i / 2, right = duel || i % 2;
  const float most = duel ? 66.0f : 76.0f, all = BIG_LIST_H / (float)rows, h = all < most ? all : most, size = h * 0.098f;
  big_place p = { BIG_LIST_TOP + 0.5f * (BIG_LIST_H - h * (float)rows) + h * (float)row, h, 322, size < 6.2f ? size : 6.2f, 276, 392, 238, right };
  if (!duel) p.car = right ? 372 : 268, p.end = right ? 326 : 314, p.text = right ? 440 : 14, p.text_w = 186;
  return p;
}

/* AUTO FOCUS, the car a spectator's camera follows: the race's first or last (of those still racing, for 3 s at least), or another every 10 s, in turn or
 * any. place: 1 .. n; over: finished; held: seconds on this car already. Returns the car to follow. */
enum { BIG_FOCUS_OFF, BIG_FOCUS_FIRST, BIG_FOCUS_LAST, BIG_FOCUS_TURN, BIG_FOCUS_RANDOM, BIG_FOCUS_COUNT };
static inline int big_focus(int mode, int car, int n, const int *place, const unsigned char *over, float held, unsigned *rng) {
  const int by_place = mode == BIG_FOCUS_FIRST || mode == BIG_FOCUS_LAST;
  if (mode == BIG_FOCUS_OFF || held < (by_place ? 3.0f : 10.0f)) return car;
  int best = -1, others = 0;
  for (int i = 1; i <= n; ++i) { /* (the car itself last) */
    const int k = (car + i) % n;
    if (over[k]) continue;
    if (by_place ? best < 0 || (mode == BIG_FOCUS_FIRST ? place[k] < place[best] : place[k] > place[best]) : best < 0) best = k;
    others += k != car;
  }
  if (mode != BIG_FOCUS_RANDOM || !others) return best < 0 ? car : best;
  *rng = *rng * 1103515245u + 12345u;
  int pick = (int)((*rng >> 16) % (unsigned)others);
  for (int k = 0;; ++k)
    if (k != car && !over[k] && !pick--) return k;
}

/* the CPUs' levels: a row each while they are few, one row for the lowest and one for the highest from 4 on (a race of 4 keeps its rows) */
static inline int big_level_rows(int cars, int humans) { return cars > 4 && cars - humans > 3; }
/* one of the two was changed: the other moves along so that lowest <= highest (was_low: the lowest before) */
static inline void big_levels_fix(int lv[2], int was_low) {
  if (lv[0] > lv[1]) lv[lv[0] != was_low] = lv[lv[0] == was_low];
}

#endif
