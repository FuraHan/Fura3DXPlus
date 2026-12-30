/* The test version (docs/dev/TEST_VERSION.md): the tests it runs by itself, and its results file. Nothing of the game in it: test/testrun_test.c. The races, the
 * screens and the input are in app.c (tr_*). A test's ID is its step in the test list.
 *
 * A test is one scene or more, with '|' between them. A scene is what the hooks of docs/TESTING.md say, without their "MT3DX_", and:
 *   SECS=n    its length, from the race's first frame (or, with INTRO=1, the cars coming in to the race's start; with FINISH=1, on to "Continue?")
 *   SCALE=n   RESOLUTION SCALE's step (0 50% .. 6 100%), DYN=0|1 DYNAMIC RESOLUTION
 *   CAM=n     the Free Cam opened after 2 s with this camera (freecam_test), HUD=0|1 a watched race's RACE HUD, FOCUS=n its AUTO FOCUS (BIG_FOCUS_*)
 *   NEXTCAR=s the watched car changes every s seconds, NEXTCAM=s the camera does
 *   BENCH=1   the benchmark */
#ifndef TESTRUN_H
#define TESTRUN_H
#include <stdio.h>
#include <string.h>

typedef struct { const char *id, *title, *look, *run; } tr_test;
#define TR_NPC12 "LOCAL_TEST=12:npc_race "
static const tr_test TR_TESTS[] = {
  { "VL1", "Cars come in: NPC Versus", "Each car drives in from the side, turns to you and stops, its lane behind it. Then name, logo and HP show. A lane each over the whole width, from the left and the right in turn. Smooth.", TR_NPC12 "LOCAL_LOAD=1 INTRO=1" },
  { "VL2", "Cars come in: Local Multi", "12 cars, then 5. A lane each, from the left and the right in turn. 1P and 2P are easy to find, and every name can be read.", "LOCAL_TEST=12:cpu_split LOCAL_HUMANS=2 LOCAL_LOAD=1 INTRO=1|LOCAL_TEST=5:cpu_split LOCAL_HUMANS=2 LOCAL_LOAD=1 INTRO=1" },
  { "RS1", "2, 3 and 4 cars come in", "2 cars: half the screen each. 3 and 4: a tall lane each. Then 2 against 2 in teams: a corner each. The cars are large.", "LOCAL_TEST=2:npc_race LOCAL_LOAD=1 INTRO=1|LOCAL_TEST=3:npc_race LOCAL_LOAD=1 INTRO=1|LOCAL_TEST=4:npc_race LOCAL_LOAD=1 INTRO=1|LOCAL_TEST=4:npc_race LOCAL_TEAMS=2 LOCAL_LOAD=1 INTRO=1" },
  { "RS2", "The result page", "4 cars, then 12. After your place the winner's lane sweeps over the screen, the car drives in and the time counts up; the others follow one by one. Smooth, every word readable, then Continue?", "LOCAL_TEST=4:npc_race BENCH_KM=1 FINISH=1|" TR_NPC12 "BENCH_KM=1 FINISH=1" },
  { "RS3", "The short list in the race", "Under the distance: the leader and the cars around you, at most 5, you in orange. It agrees with your place and the boxes. Then 4 views.", TR_NPC12 "SECS=25|LOCAL_TEST=12:cpu_split LOCAL_HUMANS=4 SECS=20" },
  { "BL1", "A full race of 12", "Three rows at the start, places read n/12, on the finish screen too. All cars take the same way at a junction.", TR_NPC12 "BENCH_KM=2 FINISH=1" },
  { "BL2", "The words in the boxes", "Watch the top right. The leader, the car ahead and the car behind. No car is there twice, nothing flickers.", TR_NPC12 "SECS=40" },
  { "BL9", "12 cars, 2 to 4 people", "2, 3 and 4 views, then 4 on a table top. A view for each person, none for the CPUs. The picture runs smoothly.", "LOCAL_TEST=12:cpu_split LOCAL_HUMANS=2 SECS=12|LOCAL_TEST=12:cpu_split LOCAL_HUMANS=3 SECS=12|LOCAL_TEST=12:cpu_split LOCAL_HUMANS=4 SECS=12|LOCAL_TEST=12:cpu_split LOCAL_HUMANS=4 LOCAL_TABLETOP=1 SECS=12" },
  { "BL10", "Watching, all 12 cars", "The car changes every 3 seconds until all 12 were on. Picture and sound change with it.", "LOCAL_TEST=12:watch HUD=0 NEXTCAR=3 SECS=38" },
  { "BL11", "FPS with 12, 8 and 4 cars", "The FPS are at the bottom; their average is saved with the result. Watch for stutter.", TR_NPC12 "SECS=20|LOCAL_TEST=8:npc_race SECS=20|LOCAL_TEST=4:npc_race SECS=20|LOCAL_TEST=12:cpu_split LOCAL_HUMANS=2 SECS=20" },
  { "BL20", "AUTO FOCUS", "The watched car changes by itself: first the leader for 12 seconds, then the last car, then another one every 10 seconds.", "LOCAL_TEST=12:watch HUD=1 FOCUS=1 SECS=12|LOCAL_TEST=12:watch HUD=1 FOCUS=2 SECS=12|LOCAL_TEST=12:watch HUD=1 FOCUS=3 SECS=26" },
  { "TB1", "Teams come in", "2, 4 and 6 teams. The cars come in by team, in the team's colour with its letter.", TR_NPC12 "LOCAL_TEAMS=2 LOCAL_GRID=1 LOCAL_LOAD=1 INTRO=1|" TR_NPC12 "LOCAL_TEAMS=4 LOCAL_GRID=1 LOCAL_LOAD=1 INTRO=1|" TR_NPC12 "LOCAL_TEAMS=6 LOCAL_GRID=1 LOCAL_LOAD=1 INTRO=1" },
  { "TB3", "Boxes, team list, minimap", "TEAM is your nearest teammate, the other boxes are rivals. The teams stand over the short list on the left. Teammates are green on the minimap. Nothing lies over anything else.", TR_NPC12 "LOCAL_TEAMS=3 SECS=35" },
  { "TB4", "Who wins", "By points, then by the first car. After your place the result page says which team won and has every team's points, then Continue?", TR_NPC12 "LOCAL_TEAMS=2 BENCH_KM=1 FINISH=1|" TR_NPC12 "LOCAL_TEAMS=3:first BENCH_KM=1 FINISH=1" },
  { "TB5", "2 people, 8 cars, 2 teams", "First both people are RED, then one is RED and one BLUE. The names over the cars match.", "LOCAL_TEST=8:cpu_split LOCAL_HUMANS=2 LOCAL_TEAMS=2 SECS=15|LOCAL_TEST=8:cpu_split LOCAL_HUMANS=2 LOCAL_TEAMS=2:apart SECS=15" },
  { "TB6", "Random start order", "Three starts with another place each time, then a fixed one: you are first.", TR_NPC12 "LOCAL_GRID=1 SECS=6|" TR_NPC12 "LOCAL_GRID=1 SECS=6|" TR_NPC12 "LOCAL_GRID=1 SECS=6|" TR_NPC12 "SECS=6" },
  { "TB8", "12 dressed cars, then stock", "No stutter while the cars come in, no crash, about the same FPS in both races. The numbers are saved.", TR_NPC12 "LOCAL_PARTS=1 LOCAL_LOAD=1 SECS=25|" TR_NPC12 "LOCAL_LOAD=1 SECS=25" },
  { "LR2", "4 views at 50% resolution", "The 3D is softer, the HUD and the names as sharp as before. No lines between the views, no wrong colours, nothing upside down. (Switch: no such setting, only the views count.)", "LOCAL_TEST=4:cpu_split LOCAL_HUMANS=4 SCALE=0 SECS=20" },
  { "LR3", "Table top at 50%", "2, then 4 people. The 3D is softer (not on a Switch), and the turned views are the right way round for their players.", "LOCAL_TEST=2:cpu_split LOCAL_HUMANS=2 LOCAL_TABLETOP=1 SCALE=0 SECS=15|LOCAL_TEST=4:cpu_split LOCAL_HUMANS=4 LOCAL_TABLETOP=1 SCALE=0 SECS=15" },
  { "LR4", "Dynamic resolution, 4 views", "If the device is too slow, the picture gets softer in steps in the first 10 seconds and the FPS go up. No black picture at a step. (Switch: no such setting, the race only has to go on.)", "LOCAL_TEST=4:cpu_split LOCAL_HUMANS=4 SCALE=6 DYN=1 SECS=45" },
  { "SH1", "Race HUD while watching", "The car's own camera and the arcade's HUD, with one row of buttons at the bottom. Nothing covers the shift gate or the speed.", "LOCAL_TEST=4:watch HUD=1 SECS=20" },
  { "SH2", "Race HUD, all 12 cars", "The car changes every 3 seconds. Place, dials, name and rivals are that car's. No long stop at a change.", "LOCAL_TEST=12:watch HUD=1 NEXTCAR=3 SECS=38" },
  { "SH4", "Watching to the finish", "The watched car's place on black, then Continue? once all are in.", "LOCAL_TEST=4:watch HUD=1 BENCH_KM=1 FINISH=1" },
  { "FC2", "All cameras, one by one", "The camera changes every 4 seconds, 14 in all. None is stuck in a wall for long, none shows black.", "LOCAL_TEST=4:watch HUD=0 NEXTCAM=4 SECS=58" },
  { "FC18", "Mount, chase car, tripod", "The watched car changes every 5 seconds with each of the three cameras. The camera is on the new car at once, not under the road or in a wall.", "LOCAL_TEST=4:watch HUD=0 CAM=7 NEXTCAR=5 SECS=16|LOCAL_TEST=4:watch HUD=0 CAM=8 NEXTCAR=5 SECS=16|LOCAL_TEST=4:watch HUD=0 CAM=10 NEXTCAR=5 SECS=16" },
  { "NG1", "Nagoya's road", "By day, then at night. Grey asphalt all the way: no blue stripes, no coloured noise on the road.", "LOCAL_TEST=4:npc_race BENCH_RAMP=17 SECS=25|LOCAL_TEST=4:npc_race BENCH_RAMP=17 BENCH_ZONE=1 SECS=25" },
  { "BM1", "Benchmark", "Three races: a story race at night, 12 cars in teams, 4 views. It takes 3 to 4 minutes. Its own report is saved too.", "BENCH=1" },
};
#define TR_N ((int)(sizeof TR_TESTS / sizeof *TR_TESTS))

/* scene n of a test: where it starts (NULL: it has no such scene) */
static const char *tr_scene(const char *run, int n) {
  for (; n > 0 && run; --n) run = strchr(run, '|') ? strchr(run, '|') + 1 : NULL;
  return run;
}
/* what a scene says of key, or NULL. The same place for each of four calls */
static const char *tr_value(const char *scene, const char *key) {
  static char v[4][32];
  static int at;
  const size_t k = strlen(key);
  for (const char *s = scene; s && *s && *s != '|'; s += strcspn(s, " |"), s += *s == ' ') {
    if (strncmp(s, key, k) || s[k] != '=') continue;
    char *o = v[++at & 3];
    snprintf(o, sizeof v[0], "%.*s", (int)strcspn(s + k + 1, " |"), s + k + 1);
    return o;
  }
  return NULL;
}
static int tr_number(const char *scene, const char *key, int none) {
  const char *v = tr_value(scene, key);
  int n = none;
  if (v) sscanf(v, "%d", &n);
  return n;
}

enum { TR_OPEN, TR_PASS, TR_FAIL, TR_SKIP, TR_CRASH, TR_RUNNING, TR_STATES };
static const char *const TR_WORD[TR_STATES] = { "OPEN", "PASS", "FAIL", "SKIP", "CRASHED", "RUNNING" };
typedef struct { int state; char note[160]; } tr_result; /* note: when, and the FPS */

/* the results file: a line a test, "TB1 PASS 2026-12-30 21:04, 58.9 FPS". A test still RUNNING in it is one the game did not come back from */
static void tr_read(const char *path, tr_result *r) {
  memset(r, 0, sizeof *r * (size_t)TR_N);
  FILE *f = fopen(path, "r");
  char line[200], id[12], word[12];
  while (f && fgets(line, sizeof line, f)) {
    int at = 0;
    if (sscanf(line, "%11s %11s %n", id, word, &at) < 2 || !at) continue;
    line[strcspn(line, "\r\n")] = 0;
    for (int i = 0; i < TR_N; ++i) {
      if (strcmp(id, TR_TESTS[i].id)) continue;
      for (int s = 1; s < TR_STATES; ++s)
        if (!strcmp(word, TR_WORD[s])) r[i].state = s == TR_RUNNING ? TR_CRASH : s;
      snprintf(r[i].note, sizeof r[i].note, "%.*s", (int)sizeof r[i].note - 1, line + (at < (int)strlen(line) ? at : (int)strlen(line)));
    }
  }
  if (f) fclose(f);
}
static int tr_lines(FILE *f, const tr_result *r) {
  int ok = 1;
  for (int i = 0; i < TR_N; ++i)
    if (r[i].state) ok &= fprintf(f, "%s %s %s\n", TR_TESTS[i].id, TR_WORD[r[i].state], r[i].note) > 0;
  return ok;
}
static int tr_write(const char *path, const tr_result *r) {
  char tmp[1300];
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *f = fopen(tmp, "w");
  if (!f) return 0;
  const int ok = tr_lines(f, r);
  if (fclose(f) || !ok) return 0;
#ifdef _WIN32
  remove(path);
#endif
  return rename(tmp, path) == 0;
}
#endif
