/* Time attack's online ranking: see tarank.h. One request at a time in http.h's slot 10: a run (the card's hello, then the run), or the ranking.
 * The runs wait in a short queue: one that gets no answer is sent again later, to the server it was driven for. */
#include "tarank.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <zlib.h>

#include "http.h"

#define SLOT 10
#define ROWS_MAX (16 * 10)
#define REFRESH_S 300 /* the ranking fetched again this often while on */
#define RUNS_MAX 4 /* shortcut: in memory only, runs still waiting when the game closes are lost: a file in the save folder if players ask */

enum { IDLE, HELLO, RUN, ALL };
typedef struct {
  char url[100], auth[80]; /* the server and the card it was driven for */
  tarank_run run;
  unsigned char *body; /* the run's request: its JSON, a 0 byte, the run (zlib) */
  size_t body_len;
  unsigned run_sum;
  int tries;
  time_t due;
} job;
static struct {
  char url[100];
  int phase, off_due;
  int all_due;
  job q[RUNS_MAX]; /* (the oldest first) */
  int n_q, at;     /* at: the one being sent, while phase is HELLO or RUN */
  time_t last_all;
  tarank_row rows[ROWS_MAX];
  int n;
  tarank_place place; /* the last run's, until tarank_placed takes it */
  int placed;
} T;

void tarank_set(const char *url) {
  const char *u = url && url[0] ? url : "";
  if (!strcmp(u, T.url)) return;
  http_drop(SLOT);
  T.phase = IDLE;
  snprintf(T.url, sizeof T.url, "%s", u);
  T.all_due = u[0] != 0, T.off_due = !u[0], T.last_all = 0;
  fprintf(stderr, "ta ranking: %s\n", u[0] ? u : "off");
}

static int sending(void) { return T.phase == HELLO || T.phase == RUN; }
static void job_drop(int i) {
  free(T.q[i].body);
  memmove(&T.q[i], &T.q[i + 1], sizeof T.q[0] * (size_t)(--T.n_q - i));
  if (i < T.at) --T.at;
}

void tarank_submit(const tarank_run *r, const char *token) {
  if (!T.url[0] || !token) return;
  if (T.n_q == RUNS_MAX) {
    fprintf(stderr, "ta ranking: %d runs wait, the oldest is given up\n", RUNS_MAX);
    job_drop(sending() && T.at == 0);
  }
  job *j = &T.q[T.n_q++];
  memset(j, 0, sizeof *j);
  snprintf(j->url, sizeof j->url, "%s", T.url);
  snprintf(j->auth, sizeof j->auth, "Card %s", token);
  j->run = *r;
  j->run.run = NULL, j->run.run_len = 0;
  if (r->run && r->run_len) { /* (the run compressed now: the caller's buffer goes with the next race) */
    uLongf zl = compressBound((uLong)r->run_len);
    j->body = malloc(zl);
    if (j->body && compress2(j->body, &zl, r->run, (uLong)r->run_len, 9) == Z_OK) {
      j->body_len = zl, j->run.run_len = r->run_len;
      j->run_sum = (unsigned)crc32(0, r->run, (uInt)r->run_len);
    } else
      free(j->body), j->body = NULL;
  }
}

static void name_json(char *o, size_t n, const short *nm) {
  snprintf(o, n, "[%d,%d,%d,%d,%d]", nm[0], nm[1], nm[2], nm[3], nm[4]);
}

static int start(int phase) {
  char url[160], body[600], nm[64];
  const job *j = &T.q[T.at];
  const tarank_run *r = &j->run;
  name_json(nm, sizeof nm, r->name);
  if (phase == HELLO) {
    snprintf(url, sizeof url, "%s/api/hello", T.url);
    snprintf(body, sizeof body, "{\"name\":%s,\"maker\":%d,\"car\":%d}", nm, r->maker, r->car);
  } else if (phase == RUN) {
    char sec[160] = "[";
    for (int i = 0; i < r->n_sections && i < 8; ++i) snprintf(sec + strlen(sec), sizeof sec - strlen(sec), "%s%d", i ? "," : "", r->sections[i]);
    strcat(sec, "]");
    snprintf(url, sizeof url, "%s/api/ta", T.url);
    char runf[64] = "";
    if (j->body) snprintf(runf, sizeof runf, ",\"run_len\":%u,\"run_sum\":%u", (unsigned)r->run_len, j->run_sum);
    snprintf(body, sizeof body,
             "{\"course\":%d,\"ms\":%d,\"sections\":%s,\"top_kmh\":%d,\"name\":%s,\"maker\":%d,\"car\":%d,\"color\":%d,\"power\":%d,\"handling\":%d,\"cls\":%d%s}",
             r->course, r->ms, sec, r->top_kmh, nm, r->maker, r->car, r->color, r->power, r->handling, r->cls, runf);
    if (j->body) { /* the JSON in front of the run, then a 0 byte */
      const size_t jl = strlen(body);
      unsigned char *b = malloc(jl + 1 + j->body_len);
      if (b) {
        memcpy(b, body, jl), b[jl] = 0, memcpy(b + jl + 1, j->body, j->body_len);
        T.phase = phase;
        const int ok = http_start_auth(SLOT, url, j->auth, "application/octet-stream", b, jl + 1 + j->body_len) == 0;
        free(b); /* (http.c keeps its own copy) */
        return ok;
      }
    }
  } else {
    snprintf(url, sizeof url, "%s/api/ta/all", T.url);
    T.phase = ALL;
    return http_start(SLOT, url, NULL, NULL, 0) == 0;
  }
  T.phase = phase;
  return http_start_auth(SLOT, url, j->auth, "application/json", body, strlen(body)) == 0;
}

/* a number after "key": in [p, e) */
static int j_num(const char *p, const char *e, const char *key, int *out) {
  char k[24];
  snprintf(k, sizeof k, "\"%s\":", key);
  const size_t kl = strlen(k);
  for (const char *q = p; q + kl < e; ++q)
    if (!memcmp(q, k, kl)) {
      *out = (int)strtol(q + kl, NULL, 10);
      return 1;
    }
  return 0;
}

static int parse_all(const char *b, size_t len) {
  const char *e = b + len, *p = strstr(b, "\"rows\"");
  if (!p) return 0;
  T.n = 0;
  while (T.n < ROWS_MAX && (p = memchr(p, '{', (size_t)(e - p))) != NULL) {
    const char *end = memchr(p, '}', (size_t)(e - p));
    if (!end) break;
    tarank_row r;
    memset(&r, 0, sizeof r);
    int ok = j_num(p, end, "course", &r.course) && j_num(p, end, "ms", &r.ms) && j_num(p, end, "maker", &r.maker) && j_num(p, end, "car", &r.car);
    j_num(p, end, "power", &r.power), j_num(p, end, "handling", &r.handling), j_num(p, end, "cls", &r.cls);
    for (int i = 0; i < 5; ++i) r.name[i] = -1;
    const char *nm = strstr(p, "\"name\":[");
    if (nm && nm < end) {
      nm += 8;
      for (int i = 0; i < 5 && *nm && *nm != ']'; ++i) {
        char *x;
        long v = strtol(nm, &x, 10);
        if (x == nm) break;
        r.name[i] = (short)(v >= 0 && v < 256 ? v : -1); /* (namedb.h's NAMEDB_N: a server's answer, not trusted) */
        nm = x;
        while (*nm == ',' || *nm == ' ') ++nm;
      }
    }
    if (ok && r.course >= 0 && r.course < 16 && r.ms > 0) T.rows[T.n++] = r;
    p = end + 1;
  }
  return 1;
}

int tarank_poll(const tarank_row **rows, int *n) {
  if (T.off_due) {
    T.off_due = 0;
    return -1;
  }
  if (!T.url[0]) return 0;
  if (T.phase == IDLE) {
    const time_t now = time(NULL);
    int i = 0;
    while (i < T.n_q && (T.q[i].due > now || strcmp(T.q[i].url, T.url))) ++i;
    if (i < T.n_q) T.at = i, start(HELLO);
    else if (T.all_due || time(NULL) - T.last_all >= REFRESH_S) T.all_due = 0, T.last_all = time(NULL), start(ALL);
    return 0;
  }
  int st = 0;
  const char *body = NULL;
  size_t len = 0;
  const int r = http_poll(SLOT, &st, &body, &len);
  if (r == 0) return 0;
  const int phase = T.phase;
  T.phase = IDLE;
  if (r != 1 || st != 200) {
    fprintf(stderr, "ta ranking: %s failed (%s%d)%s%.*s\n", phase == HELLO ? "hello" : phase == RUN ? "the run" : "the ranking", r == 1 ? "HTTP " : "", r == 1 ? st : 0,
            r == 1 && body ? ": " : "", r == 1 && body ? (int)(len < 120 ? len : 120) : 0, r == 1 && body ? body : "");
    if (phase == ALL) T.last_all = time(NULL) - REFRESH_S + 60; /* (tried again in a minute) */
    else if (r != 1 || st >= 500 || st == 429 || st == 408) { /* (nobody there, or not now: after a minute, then 2, 4 ... 32) */
      job *j = &T.q[T.at];
      j->due = time(NULL) + (60 << (j->tries < 5 ? j->tries : 5));
      ++j->tries;
    } else /* (the server does not want it) */
      job_drop(T.at);
    return 0;
  }
  if (phase == HELLO) start(RUN);
  else if (phase == RUN) {
    const int first = !T.q[T.at].tries;
    fprintf(stderr, "ta ranking: run of %d ms on course %d sent: %.*s\n", T.q[T.at].run.ms, T.q[T.at].run.course, (int)(len < 160 ? len : 160), body ? body : "");
    T.all_due = 1;
    job_drop(T.at);
    if (body && first) { /* where it stands (a server before the places: none; one that had to wait: its race is long over, no notice) */
      tarank_place *pl = &T.place;
      memset(pl, 0, sizeof *pl);
      const char *e = body + len;
      pl->kept = strstr(body, "\"kept\":true") != NULL;
      pl->flagged = strstr(body, "\"flagged\":true") != NULL;
      if (j_num(body, e, "rank", &pl->rank) && j_num(body, e, "of", &pl->of) && pl->rank >= 1 && pl->of >= pl->rank && pl->of < 10000000) {
        if (!(j_num(body, e, "car_rank", &pl->car_rank) && j_num(body, e, "car_of", &pl->car_of) && pl->car_rank >= 1 && pl->car_of >= pl->car_rank))
          pl->car_rank = pl->car_of = 0;
        T.placed = 1;
      } else if (pl->flagged)
        T.placed = 1;
    }
  } else if (parse_all(body, len)) {
    fprintf(stderr, "ta ranking: %d rows\n", T.n);
    *rows = T.rows, *n = T.n;
    return 1;
  }
  return 0;
}

int tarank_placed(tarank_place *p) {
  if (!T.placed) return 0;
  T.placed = 0, *p = T.place;
  return 1;
}
