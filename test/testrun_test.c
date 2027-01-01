/* The test version's table and its results file (src/testrun.h), alone:  cc -Wall -Isrc test/testrun_test.c -o /tmp/testrun_test && /tmp/testrun_test */
#include "testrun.h"
#include <assert.h>
#include <stdlib.h>
int main(void) {
  for (int i = 0; i < TR_N; ++i) {
    for (int k = 0; k < i; ++k) assert(strcmp(TR_TESTS[i].id, TR_TESTS[k].id));
    assert(TR_TESTS[i].page >= 0 && TR_TESTS[i].page < TR_PAGES && strlen(TR_TESTS[i].id) < 12 && !TR_TESTS[i].page == !TR_TESTS[i].todo);
    if (TR_TESTS[i].todo) { /* (by hand: a page, a race, or nothing for one outside of the game) */
      assert(TR_TESTS[i].covers && (!*TR_TESTS[i].run || tr_value(TR_TESTS[i].run, "GO") || tr_value(TR_TESTS[i].run, "LOCAL_TEST")));
      continue;
    }
    for (int n = 0; tr_scene(TR_TESTS[i].run, n); ++n) { /* (a scene has something to run, and an end) */
      const char *s = tr_scene(TR_TESTS[i].run, n);
      if (tr_number(s, "BENCH", 0)) continue;
      int cars = 0;
      assert(tr_value(s, "LOCAL_TEST") && sscanf(tr_value(s, "LOCAL_TEST"), "%d:", &cars) == 1 && cars >= 2 && cars <= 12);
      assert(tr_number(s, "SECS", 0) > 0 || tr_number(s, "INTRO", 0) || tr_number(s, "FINISH", 0));
    }
  }
  for (const char *d = "LSA"; *d; ++d) /* (a page of the list has 30 places) */
    for (int p = 0, at[TR_N]; p < TR_PAGES; ++p) assert(tr_page(p, *d, at) > 0 && tr_page(p, *d, at) <= 30);
  const char *run = "LOCAL_TEST=8:npc_race TEAMS=2:first|SECS=6 LOCAL_TEST=4:watch";
  assert(!strcmp(tr_value(run, "LOCAL_TEST"), "8:npc_race") && !strcmp(tr_value(run, "TEAMS"), "2:first") && !tr_value(run, "SECS") && !tr_value(run, "TEST"));
  assert(tr_number(tr_scene(run, 1), "SECS", 0) == 6 && !strcmp(tr_value(tr_scene(run, 1), "LOCAL_TEST"), "4:watch") && !tr_scene(run, 2));

  char path[] = "/tmp/testrun_XXXXXX";
  assert(mkstemp(path) >= 0);
  tr_result r[TR_N] = { { 0 } }, q[TR_N];
  r[0].state = TR_PASS, strcpy(r[0].note, "2026-12-30 21:04, 58.9 FPS");
  r[1].state = TR_RUNNING;
  r[3].state = TR_FAIL;
  r[4].state = TR_BYHAND;
  assert(tr_write(path, r));
  tr_read(path, q);
  assert(q[0].state == TR_PASS && !strcmp(q[0].note, r[0].note) && q[1].state == TR_CRASH && q[2].state == TR_OPEN && q[3].state == TR_FAIL && q[4].state == TR_BYHAND);
  FILE *f = fopen(path, "w"); /* (a damaged one) */
  fprintf(f, "\n%s\nXX9 PASS\n%s NONSENSE\n%s PASS", TR_TESTS[0].id, TR_TESTS[2].id, TR_TESTS[3].id), fclose(f);
  tr_read(path, q);
  assert(q[0].state == TR_OPEN && q[2].state == TR_OPEN && q[3].state == TR_PASS && !q[3].note[0]);
  remove(path);
  tr_read(path, q); /* (none) */
  assert(!q[3].state);
  puts("testrun_test: ok");
  return 0;
}
