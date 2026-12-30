/* gcc -Wall -Wextra -o /tmp/biglobby_test test/biglobby_test.c -lm && /tmp/biglobby_test */
#include <assert.h>
#include <math.h>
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

static double lum(unsigned rgb) {
  double l = 0;
  static const double W[3] = { 0.2126, 0.7152, 0.0722 };
  for (int i = 0; i < 3; ++i) {
    const double c = (rgb >> (16 - 8 * i) & 255) / 255.0;
    l += W[i] * (c <= 0.03928 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4));
  }
  return l;
}

static void teams(void) {
  char can[13][8] = { 0 };
  for (int n = 2; n <= 12; ++n)
    for (int t = 1; t <= 6; ++t)
      if (big_teams_ok(n, t)) can[n][strlen(can[n])] = (char)('0' + t);
  assert(!strcmp(can[4], "2") && !strcmp(can[6], "23") && !strcmp(can[8], "24") && !strcmp(can[9], "3") && !strcmp(can[10], "25") && !strcmp(can[12], "2346"));
  assert(!*can[2] && !*can[3] && !*can[5] && !*can[7] && !*can[11]);
  unsigned rng = 3;
  for (int n = 2; n <= 12; ++n)
    for (int t = 0; t <= 6; ++t) {
      if (!big_teams_ok(n, t)) continue;
      unsigned char human[12] = { 0 }, team[12], at[12];
      for (int people = 0; people <= 4 && people <= n; ++people)
        for (int apart = 0; apart < 2; ++apart) {
          int has[7] = { 0 }, seen = 0;
          for (int i = 0; i < n; ++i) human[i] = i >= n - people; /* (the people in the last seats) */
          big_deal_teams(n, t, human, apart, team);
          for (int i = 0; i < n; ++i) has[team[i]]++;
          for (int k = 1; k <= t; ++k) assert(has[k] == n / t);
          assert(t || has[0] == n);
          if (t && people == 2) assert((team[n - 1] == team[n - 2]) == !apart && team[n - 2] == 1);
          for (int i = 0; i < n && t; ++i) seen |= 1 << big_team_cell(n, t, team, i);
          assert(!t || seen == (1 << n) - 1);
          for (int i = 0; i < n && t && t % 2 == 0; ++i)
            for (int k = 0; k < n; ++k) assert(team[i] != team[k] || big_team_cell(n, t, team, i) % 2 == big_team_cell(n, t, team, k) % 2); /* (one side) */
        }
      int first = 0, front = 0;
      for (int go = 0; go < 400; ++go) {
        int seen = 0;
        big_grid(n, t, team, &rng, at);
        for (int i = 0; i < n; ++i) {
          seen |= 1 << at[i];
          if (!at[i]) first |= 1 << i, front |= 1 << team[i];
          for (int k = 0; k < n && t; ++k) assert((at[i] / (n / t) == at[k] / (n / t)) == (team[i] == team[k])); /* (together) */
        }
        assert(seen == (1 << n) - 1);
      }
      assert(first == (1 << n) - 1 && (!t || front == (1 << (t + 1)) - 2)); /* (every car and team is first some time) */
    }
  /* A 1st and 4th, B 2nd and 3rd: as many points, A had the first car */
  const unsigned char ab[4] = { 1, 2, 2, 1 }, ba[4] = { 2, 1, 1, 2 };
  const int place[4] = { 1, 2, 3, 4 };
  int order[6], score[7];
  big_team_rank(4, 2, ab, place, 0, order, score);
  assert(order[0] == 1 && order[1] == 2 && score[1] == 5 && score[2] == 5);
  big_team_rank(4, 2, ba, place, 0, order, score);
  assert(order[0] == 2 && order[1] == 1);
  const unsigned char six[6] = { 3, 1, 1, 2, 2, 3 }; /* C 1st and 6th, A 2nd and 3rd, B 4th and 5th */
  const int p6[6] = { 1, 2, 3, 4, 5, 6 };
  big_team_rank(6, 3, six, p6, 0, order, score);
  assert(order[0] == 1 && order[1] == 3 && order[2] == 2 && score[1] == 9 && score[3] == 7 && score[2] == 5);
  big_team_rank(6, 3, six, p6, 1, order, score);
  assert(order[0] == 3 && order[1] == 1 && order[2] == 2 && score[3] == 1 && score[1] == 2 && score[2] == 4);
  /* the boxes: a teammate leads and one is just behind; neither takes an opponent's box, the nearer one has the fourth */
  const float gap[6] = { -50, -30, -10, 5, 20, 40 };
  const unsigned char on[6] = { 1, 1, 1, 1, 1, 1 }, mate[6] = { 1, 0, 0, 1, 0, 0 }, alone[6] = { 0 }, all[6] = { 1, 1, 1, 1, 1, 1 };
  int out[4], m;
  char l[8];
  assert(big_team_boxes(gap, on, mate, 6, out, &m) == 4 && m && out[0] == 1 && out[1] == 2 && out[2] == 4 && out[3] == 3);
  assert(big_team_boxes(gap, on, alone, 6, out, &m) == 3 && !m);
  assert(big_team_boxes(gap, on, all, 6, out, &m) == 1 && m && out[0] == 3);
  big_label(gap, on, mate, 6, 1, l), assert(!strcmp(l, "2ND"));
  big_label(gap, on, mate, 6, 4, l), assert(!strcmp(l, "BEHIND"));
  big_label(gap, on, NULL, 6, 4, l), assert(!strcmp(l, "6TH"));
  for (int t = 1; t <= 6; ++t) assert(1.05 / (lum(BIG_TEAM_DARK[t]) + 0.05) >= 4.5 && (lum(BIG_TEAM_RGB[t]) + 0.05) / 0.05 >= 4.5);
}

int main(void) {
  teams();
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
#define LABEL(gaps, i, want) (big_label(gaps, on, NULL, 11, i, l), assert(!strcmp(l, want)))
  LABEL(g, 0, "1ST"), LABEL(g, 4, "AHEAD"), LABEL(g, 5, "BEHIND"), LABEL(g, 1, "2ND"), LABEL(g, 6, "8TH"), LABEL(g, 10, "12TH");
  LABEL(first, 0, "BEHIND"), LABEL(first, 1, "3RD"), LABEL(first, 2, "4TH");
  LABEL(last, 0, "1ST"), LABEL(last, 10, "AHEAD"), LABEL(last, 9, "10TH");
  LABEL(second, 0, "1ST"), LABEL(second, 1, "BEHIND"), LABEL(second, 2, "4TH");
  on[4] = 0, LABEL(g, 3, "AHEAD"), LABEL(g, 5, "BEHIND"), LABEL(g, 6, "7TH"), on[4] = 1; /* (one gone) */

  /* the cars before a race and the page after it: every lane on the screen, its car (22 units long) and words inside it and apart, no two lanes of a side
   * over each other, and the car no longer than the lane */
  for (int page = 0; page < 3; ++page) /* the list, the list of a team battle, the result */
    for (int narrow = 0; narrow < 2; ++narrow)
      for (int n = page == 1 ? 4 : 2; n <= 12; n += page == 1 ? 2 : 1)
        for (int i = 0; i < n; ++i) {
#define PLACE(k) (page == 2 ? big_result(n, k, narrow * 2, narrow) : big_cell(n, k, page * 2, narrow))
          const big_place p = PLACE(i);
          const float half = 11.0f * p.size * 0.554f, a = p.text, b = a + p.text_w, over = p.words == BIG_BELOW && !narrow ? 20 : 0; /* (a wide screen has more beside it) */
          assert(p.y >= BIG_LIST_TOP - 0.01f && p.y + p.h <= BIG_LIST_TOP + BIG_LIST_H + 0.01f && p.h > 33);
          assert(p.car - half >= -over && p.car + half <= 640 + over && (p.right ? p.end < p.car - half + 26 : p.end > p.car + half - 26));
          if (p.words != BIG_BELOW) assert(p.text_w > 180 && a >= 0 && b <= 640 && (p.right ? a > p.car + half - 2 : b < p.car - half));
          for (int k = 0; k < i; ++k) {
            const big_place q = PLACE(k);
            if (p.right == q.right || (!page && n > 2)) assert(q.y + q.h <= p.y + 0.01f);
            else assert(p.right ? p.end > q.end : p.end < q.end);
          }
        }
#undef PLACE

  /* the short list in the race: the leader and the cars around this one, always with it */
  for (int n = 2; n <= 12; ++n)
    for (int me = 0; me < n; ++me)
      for (int at = 0; at < n; ++at)
        for (int most = 2; most <= BIG_BOARD; ++most) { /* the cars stand in the order of their seats, me at place `at` */
          float gap[11];
          int row[BIG_BOARD], first, mine = 0;
          for (int k = 0, place = 0; k < n - 1; ++k, ++place) {
            if (place == at) ++place;
            gap[k] = 10.0f * (float)(place - at);
          }
          const int show = big_board(gap, n, me, most, row, &first);
          assert(show == (most < n ? most : n));
          for (int i = 0; i < show; ++i) {
            const int place = i ? first + i - 1 : 0; /* (from 0) */
            if (row[i] == me) assert(place == at), ++mine;
            else assert(gap[row[i] < me ? row[i] : row[i] - 1] == 10.0f * (float)(place - at));
          }
          assert(mine == 1);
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
