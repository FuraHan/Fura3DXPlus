/* tarank_test.c: runs for the online ranking that cannot be sent at once (src/tarank.c), with a made-up clock and server.
 * cc -g -fsanitize=address,undefined -Isrc test/tarank_test.c -lz -o /tmp/tarank_test && /tmp/tarank_test */
#include <time.h>
static time_t clock_now = 1000000;
static time_t fake_time(time_t *t) { (void)t; return clock_now; }
#define time fake_time
#include "../src/tarank.c"
#undef time
#include <assert.h>

static int asked, runs[16], n_runs, status = 200, answer = 1; /* answer: http_poll's */
static char url_now[200];
void http_drop(int slot) { (void)slot, asked = 0; }
int http_start(int slot, const char *url, const char *ctype, const void *body, size_t len) { return http_start_auth(slot, url, NULL, ctype, body, len); }
int http_start_auth(int slot, const char *url, const char *auth, const char *ctype, const void *body, size_t len) {
  (void)slot, (void)auth, (void)ctype, (void)len;
  snprintf(url_now, sizeof url_now, "%s", url), asked = 1;
  const char *ms = body ? strstr(body, "\"ms\":") : NULL;
  if (ms && answer == 1 && status == 200) runs[n_runs++] = atoi(ms + 5);
  return 0;
}
int http_poll(int slot, int *st, const char **body, size_t *len) {
  static const char B[] = "{\"rows\":[],\"rank\":1,\"of\":2}";
  (void)slot;
  *st = status, *body = B, *len = sizeof B - 1;
  return asked ? asked = 0, answer : 2;
}
static void frames(int n) {
  const tarank_row *r;
  int k;
  while (n--) tarank_poll(&r, &k);
}
static void drive(int ms) {
  static const unsigned char run[300] = { 1, 2, 3 };
  tarank_run r = { .course = 1, .ms = ms, .run = run, .run_len = sizeof run };
  tarank_submit(&r, "ab");
}

int main(void) {
  tarank_place p;
  tarank_set("http://a");
  /* sent at once, with its place */
  drive(1), frames(20);
  assert(n_runs == 1 && T.n_q == 0 && tarank_placed(&p) && p.rank == 1);
  /* a second one while the first is on its way: both arrive */
  drive(2), frames(2), drive(3), frames(20);
  assert(n_runs == 3 && runs[1] == 2 && runs[2] == 3 && tarank_placed(&p));
  /* nobody there, then a server in trouble: kept, asked again after 1 minute and then 2, no late notice */
  answer = -1, drive(4), frames(20);
  assert(T.n_q == 1 && T.q[0].due == clock_now + 60);
  clock_now += 61, answer = 1, status = 503, frames(20);
  assert(T.n_q == 1 && T.q[0].due == clock_now + 120);
  clock_now += 60, status = 200, frames(20);
  assert(T.n_q == 1);
  clock_now += 61, frames(20);
  assert(T.n_q == 0 && n_runs == 4 && runs[3] == 4 && !tarank_placed(&p));
  /* refused: not sent again */
  status = 400, drive(5), frames(20);
  assert(T.n_q == 0), status = 200;
  /* another server, or none: it waits for its own */
  answer = -1, drive(6), frames(20), answer = 1;
  tarank_set(NULL), clock_now += 100, frames(20);
  tarank_set("http://b"), frames(20);
  assert(T.n_q == 1 && n_runs == 4);
  tarank_set("http://a"), frames(20);
  assert(T.n_q == 0 && n_runs == 5 && runs[4] == 6);
  /* more than it holds: the oldest goes, the one being sent never */
  answer = 0, drive(10), frames(2);
  for (int i = 11; i < 16; ++i) drive(i);
  assert(T.n_q == RUNS_MAX && T.q[0].run.ms == 10 && T.q[1].run.ms == 13 && T.at == 0);
  asked = 1, answer = 1, frames(40);
  assert(T.n_q == 0 && n_runs == 9 && runs[5] == 10 && runs[6] == 13 && runs[8] == 15);
  puts("tarank_test: all passed");
  return 0;
}
