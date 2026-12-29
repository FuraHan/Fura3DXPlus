/* gcc -Wall -Wextra -o /tmp/biglobby_test test/biglobby_test.c && /tmp/biglobby_test */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/biglobby.h"

static void boxes(const float *gap, const unsigned char *on, int n, const char *want) {
  int out[3];
  char got[8] = "";
  const int k = big_boxes(gap, on, n, out);
  for (int i = 0; i < k; ++i) got[i] = (char)('a' + out[i]), got[i + 1] = 0;
  if (strcmp(got, want)) printf("boxes: %s, not %s\n", got, want), assert(0);
}

int main(void) {
  /* levels: two rows only in a big race with 4 CPUs or more; the row changed wins, the other moves along */
  assert(!big_level_rows(4, 0) && !big_level_rows(5, 2) && !big_level_rows(7, 4) && big_level_rows(5, 1) && big_level_rows(12, 4));
  for (int lo = 0; lo < 5; ++lo)
    for (int hi = lo; hi < 5; ++hi)
      for (int to = 0; to < 5; ++to) {
        int a[2] = { to, hi }, b[2] = { lo, to };
        big_levels_fix(a, lo), big_levels_fix(b, lo);
        assert(a[0] == to && a[1] == (to > hi ? to : hi));
        assert(b[1] == to && b[0] == (to < lo ? to : lo));
      }

  unsigned char on[11];
  memset(on, 1, sizeof on);
  /* a..k from the first (a, 50 m ahead of the car at 0) on, 10 m apart */
  float g[11];
  for (int i = 0; i < 11; ++i) g[i] = -50.0f + 10.0f * (float)i + (i >= 5 ? 10.0f : 0.0f);
  boxes(g, on, 11, "aef"); /* leader, ahead, behind */
  float first[11], last[11], second[11];
  for (int i = 0; i < 11; ++i) first[i] = 5.0f + (float)i, last[i] = -20.0f + (float)i, second[i] = -5.0f + 10.0f * (float)i;
  boxes(first, on, 11, "abc");   /* first itself: the three behind */
  boxes(last, on, 11, "ajk");    /* last: the leader and the two ahead */
  boxes(second, on, 11, "abc");  /* second: the leader is the one ahead */
  boxes(g, on, 2, "ab");
  on[0] = on[4] = 0;             /* gone */
  boxes(g, on, 11, "bdf");
  memset(on, 0, sizeof on);
  boxes(g, on, 11, "");
  float rev[4] = { 30, -10, 20, -40 };
  memset(on, 1, sizeof on);
  boxes(rev, on, 4, "dbc");
  /* labels: the car whose gap is given, seen from the car at 0 */
  char l[8];
  memset(on, 1, sizeof on);
#define LABEL(gaps, i, want) (big_label(gaps, on, 11, i, l), assert(!strcmp(l, want)))
  LABEL(g, 0, "1ST"), LABEL(g, 4, "AHEAD"), LABEL(g, 5, "BEHIND"), LABEL(g, 1, "2ND"), LABEL(g, 6, "8TH"), LABEL(g, 10, "12TH");
  LABEL(first, 0, "BEHIND"), LABEL(first, 1, "3RD"), LABEL(first, 2, "4TH");
  LABEL(last, 0, "1ST"), LABEL(last, 10, "AHEAD"), LABEL(last, 9, "10TH");
  LABEL(second, 0, "1ST"), LABEL(second, 1, "BEHIND"), LABEL(second, 2, "4TH");
  on[4] = 0, LABEL(g, 3, "AHEAD"), LABEL(g, 5, "BEHIND"), LABEL(g, 6, "7TH"), on[4] = 1; /* (one gone) */

  /* the list before a race: every row on the screen, its car (22 units long) and words inside it and apart, no two rows over each other */
  for (int n = 5; n <= 12; ++n)
    for (int duel = 0; duel < 2; ++duel)
      for (int i = 0; i < n; ++i) {
        const big_place p = big_cell(n, i, duel);
        const float half = 11.0f * p.size * 0.554f, a = p.text, b = a + p.text_w;
        assert(p.y >= BIG_LIST_TOP - 0.01f && p.y + p.h <= BIG_LIST_TOP + BIG_LIST_H + 0.01f && p.h > 36);
        assert(p.car - half >= 0 && p.car + half <= 640 && (p.right ? p.end < p.car - half : p.end > p.car + half)); /* (the lane goes past the car) */
        if (!duel || i) assert(p.text_w > 180 && a >= 0 && b <= 640 && (p.right ? a > p.car + half : b < p.car - half));
        for (int k = 0; k < i; ++k) {
          const big_place q = big_cell(n, k, duel);
          if (p.right != q.right) assert(p.right ? p.end > q.end : p.end < q.end);
          else assert(q.y + q.h <= p.y + 0.01f);
        }
      }

  /* AUTO FOCUS */
  unsigned rng = 1;
  int place[4] = { 2, 1, 4, 3 };
  unsigned char over[4] = { 0 };
#define FOCUS(mode, car, held) big_focus(BIG_FOCUS_##mode, car, 4, place, over, held, &rng)
  assert(FOCUS(OFF, 2, 99) == 2 && FOCUS(FIRST, 0, 2.9f) == 0 && FOCUS(FIRST, 0, 3) == 1 && FOCUS(LAST, 0, 3) == 2 && FOCUS(FIRST, 1, 50) == 1);
  assert(FOCUS(TURN, 3, 9.9f) == 3 && FOCUS(TURN, 3, 10) == 0);
  over[1] = over[2] = 1;
  assert(FOCUS(FIRST, 1, 3) == 0 && FOCUS(LAST, 2, 3) == 3 && FOCUS(TURN, 0, 10) == 3 && FOCUS(RANDOM, 0, 10) == 3);
  over[0] = 1;
  assert(FOCUS(RANDOM, 3, 10) == 3 && FOCUS(TURN, 3, 10) == 3);
  over[3] = 1;
  assert(FOCUS(RANDOM, 3, 10) == 3 && FOCUS(FIRST, 2, 10) == 2);
  memset(over, 0, sizeof over);
  for (int i = 0, car = 0, seen = 0; i < 200; ++i) {
    const int to = FOCUS(RANDOM, car, 10);
    assert(to != car && to >= 0 && to < 4);
    seen |= 1 << (car = to);
    assert(i < 100 || seen == 15);
  }
  puts("biglobby_test: ok");
  return 0;
}
