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

/* the box of others' car i (gap, on: as above): 1ST the leader, AHEAD and BEHIND the ones next to this car, else its place (4TH). mate[k] (or NULL): car k
 * is on this car's team, so it is not the next one to beat */
static inline void big_label(const float *gap, const unsigned char *on, const unsigned char *mate, int n, int i, char out[8]) {
  int place = gap[i] < 0.0f ? 1 : 2, next = 1;
  for (int k = 0; k < n; ++k) {
    if (k == i || !on[k]) continue;
    place += gap[k] < gap[i] || (gap[k] == gap[i] && k < i);
    if (!(mate && mate[k]) && (gap[k] < 0.0f) == (gap[i] < 0.0f) && (gap[i] < 0.0f ? gap[k] > gap[i] || (gap[k] == gap[i] && k > i) : gap[k] < gap[i] || (gap[k] == gap[i] && k < i))) next = 0;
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

/* the place of car i of n (2 .. 12) on the screen before a local race (src/vslist.h; 640 x 480 points): its lane, the middle of its car and that one's
 * size, the inner end of its lane, its words; right: it comes in from the right. Two cars: a half each. From 3 on a lane each over the whole width, from
 * both sides in turn. Team battles: a side for each half of the cars (big_team_cell), 2 against 2 a corner each. narrow: a 4:3 screen */
#define BIG_LIST_TOP 56.0f
#define BIG_LIST_H 402.0f
enum { BIG_LINE, BIG_TWO, BIG_BELOW }; /* the words: one line or two beside the car, two below it */
typedef struct { float y, h, car, cy, size, end, text, text_w; int right, words; } big_place;
static inline big_place big_cell(int n, int i, int teams, int narrow) {
  const int right = i % 2;
  if (n == 2 || (teams && n == 4)) {
    const float h = n == 2 ? BIG_LIST_H : 0.5f * BIG_LIST_H, y = BIG_LIST_TOP + h * (float)(n == 2 ? 0 : i / 2);
    big_place p = { y, h, right ? 482 : 158, y + 0.355f * h, 10.6f, right ? 326 : 314, right ? 380 : 6, 236, right, BIG_BELOW };
    if (n == 2) p.size = narrow ? 12.9f : 15.0f, p.text = right ? 356 : 24, p.text_w = 260;
    return p;
  }
  if (teams) {
    const int rows = (n + 1) / 2;
    const float h = BIG_LIST_H / (float)rows < 76.0f ? BIG_LIST_H / (float)rows : 76.0f, y = BIG_LIST_TOP + 0.5f * (BIG_LIST_H - h * (float)rows) + h * (float)(i / 2), size = h * 0.098f;
    return (big_place){ y, h, right ? 372 : 268, y + 0.60f * h, size < 6.2f ? size : 6.2f, right ? 326 : 314, right ? 440 : 14, 186, right, BIG_TWO };
  }
  const float h = BIG_LIST_H / (float)n, y = BIG_LIST_TOP + h * (float)i;
  return (big_place){ y, h, right ? 176 : 464, y + (n > 4 ? 0.58f : 0.53f) * h, h * (n > 6 ? 0.115f : 0.098f), right ? 40 : 600, right ? 350 : 40, 256, right, h > 57 ? BIG_TWO : BIG_LINE };
}

/* the same for the page after a local race (src/vsresult.h), k its place from 0 on: the winner large on the left, the others under each other */
static inline big_place big_result(int n, int k, int teams, int narrow) {
  if (!k) return (big_place){ 84, teams ? 226 : 330, narrow ? 134 : 128, 158, narrow ? 10.6f : 12.0f, teams ? 250 : 246, 0, 0, 0, BIG_BELOW };
  const float all = BIG_LIST_H / (float)(n - 1), h = all < 100.0f ? all : 100.0f, y = BIG_LIST_TOP + 0.5f * (BIG_LIST_H - h * (float)(n - 1)) + h * (float)(k - 1), size = h * 0.098f;
  return (big_place){ y, h, h > 60 ? 340 : 322, y + 0.60f * h, size < 8.0f ? size : 8.0f, 276, h > 60 ? 409 : 376, h > 60 ? 222 : 255, 1, h > 60 ? BIG_TWO : BIG_LINE };
}

/* the short list of a race's order (hud.c): of n cars the first and the ones around car me, at most `most` in all. gap: metres each of the others is behind me
 * (negative ahead), without me. out has their seats, first to last; their places are 1, then *first + 1, *first + 2 .. */
#define BIG_BOARD 5
static inline int big_board(const float *gap, int n, int me, int most, int *out, int *first) {
  int s[16], at = 0;
#define BIG_GAP(i) ((i) == me ? 0.0f : gap[(i) < me ? (i) : (i) - 1])
  for (int i = 0; i < n; ++i) {
    int k = i;
    for (; k > 0 && BIG_GAP(s[k - 1]) > BIG_GAP(i); --k) s[k] = s[k - 1];
    s[k] = i;
  }
#undef BIG_GAP
  while (s[at] != me) ++at;
  const int show = most < n ? most : n;
  int from = at - show / 2;
  if (show == 2) from = at - 1; /* (the leader and this car) */
  if (from > n - show) from = n - show;
  if (from < 0) from = 0;
  for (int i = 0; i < show; ++i) out[i] = s[i ? from + i : 0];
  *first = from + 1;
  return show;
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

/* ---- team battles ----
 * A car's team is 1 (A) .. 6 (F), 0 without teams. All teams have the same size, 2 cars or more. */
#define BIG_TEAMS 6
static const char *const BIG_TEAM_NAME[BIG_TEAMS + 1] = { "", "RED", "BLUE", "YELLOW", "GREEN", "PURPLE", "WHITE" };
static const unsigned BIG_TEAM_RGB[BIG_TEAMS + 1] = { 0, 0xFF4B4B, 0x4FA3FF, 0xFFD234, 0x46D968, 0xC07BFF, 0xF2F2F2 };  /* on the dark strips */
static const unsigned BIG_TEAM_DARK[BIG_TEAMS + 1] = { 0, 0xA81E24, 0x1C56B0, 0x7A5C00, 0x1B6E33, 0x6A35A8, 0x5E646C }; /* behind white words */

static inline int big_teams_ok(int cars, int teams) { return !teams || (teams >= 2 && teams <= BIG_TEAMS && cars % teams == 0 && cars / teams >= 2); }

/* who is on which team: the people first, on A and on (apart: each on the next team), then the CPUs where there is room */
static inline void big_deal_teams(int cars, int teams, const unsigned char *human, int apart, unsigned char *team) {
  int has[BIG_TEAMS + 1] = { 0 }, people = 0;
  for (int cpu = 0; cpu < 2; ++cpu)
    for (int i = 0; i < cars; ++i) {
      if ((human[i] == 0) != cpu) continue;
      int t = 1;
      if (!cpu && apart && teams) t = 1 + people++ % teams;
      else while (t < teams && has[t] >= cars / teams) ++t;
      team[i] = (unsigned char)(teams ? t : 0), has[t]++;
    }
}

/* the start order by chance: place[car], 0 the first on the road. A team's cars stay together, the teams and the cars in each are mixed. */
static inline void big_grid(int cars, int teams, const unsigned char *team, unsigned *rng, unsigned char *place) {
  unsigned key[16];
  unsigned char turn[BIG_TEAMS + 1] = { 0, 1, 2, 3, 4, 5, 6 };
  for (int i = teams; i > 1; --i) {
    *rng = *rng * 1103515245u + 12345u;
    const int k = 1 + (int)((*rng >> 16) % (unsigned)i);
    const unsigned char t = turn[i];
    turn[i] = turn[k], turn[k] = t;
  }
  for (int i = 0; i < cars; ++i) *rng = *rng * 1103515245u + 12345u, key[i] = (unsigned)turn[teams ? team[i] : 0] << 24 | (*rng >> 16 & 0x7FFFu) << 8 | (unsigned)i;
  for (int i = 0; i < cars; ++i) {
    place[i] = 0;
    for (int k = 0; k < cars; ++k) place[i] += key[k] < key[i];
  }
}

/* How the teams stand: order[0 ..] the teams from the first on, score[team] its points (cars - place + 1 for each car) or, first_car, its best place.
 * As many points: the team whose car was first. place[car]: 1 .. cars. */
static inline void big_team_rank(int cars, int teams, const unsigned char *team, const int *place, int first_car, int order[BIG_TEAMS], int score[BIG_TEAMS + 1]) {
  int best[BIG_TEAMS + 1], points[BIG_TEAMS + 1] = { 0 };
  for (int t = 0; t <= BIG_TEAMS; ++t) best[t] = 99;
  for (int i = 0; i < cars; ++i) {
    points[team[i]] += cars - place[i] + 1;
    if (place[i] < best[team[i]]) best[team[i]] = place[i];
  }
  for (int t = 1; t <= teams; ++t) {
    int k = t - 1;
    for (; k > 0; --k) {
      const int o = order[k - 1];
      if (first_car || points[o] == points[t] ? best[o] < best[t] : points[o] > points[t]) break;
      order[k] = o;
    }
    order[k] = t, score[t] = first_car ? best[t] : points[t];
  }
}

/* the boxes in a team battle: up to three of the others as big_boxes() has them, then the nearest car of the own team (mate[i]). Returns how many; *mates: 1 with that one */
static inline int big_team_boxes(const float *gap, const unsigned char *on, const unsigned char *mate, int n, int out[4], int *mates) {
  unsigned char foes[16] = { 0 };
  int near = -1;
  for (int i = 0; i < n && i < 16; ++i) {
    foes[i] = on[i] && !mate[i];
    const float d = gap[i] < 0.0f ? -gap[i] : gap[i], b = near < 0 ? 0.0f : gap[near] < 0.0f ? -gap[near] : gap[near];
    if (on[i] && mate[i] && (near < 0 || d < b)) near = i;
  }
  int got = big_boxes(gap, foes, n, out);
  *mates = near >= 0;
  if (near >= 0) out[got++] = near;
  return got;
}

/* car i's cell (big_cell) on the list before the race: a side for 2 teams, a corner for 4, a third of a side for 6, else row by row */
static inline int big_team_cell(int cars, int teams, const unsigned char *team, int i) {
  int k = 0;
  for (int o = 0; o < cars; ++o) k += team[o] < team[i] || (team[o] == team[i] && o < i);
  return teams % 2 ? k : 2 * (k % (cars / 2)) + k / (cars / 2);
}

#endif
